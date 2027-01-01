#include "audio_out.h"

#include "audio_ring.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

#ifdef CZ_HAVE_SDL
#include <SDL.h>
#endif
#if defined(_WIN32) && defined(CZ_HAVE_SDL)
#include <string>
#include <thread>

#include "audio_route_win.h"
#endif
#if defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
#include "audio_route_ios.h"
#endif
#endif

// The XAudio render-driver frame format, from the title's own mixing loop
// (sub_828867E8, quoted in kernel/audio.cpp): 48 kHz, 6 channels, 256 samples per
// frame, PLANAR big-endian float32 with a 1024-byte channel stride.
namespace {

constexpr int kHz = 48000;
constexpr int kChannels = 6;
constexpr int kSamples = 256;

bool g_inited = false;
bool g_disabled = false;

#ifdef CZ_HAVE_SDL
// More than this waiting means the device is slower than 48 kHz or stopped: new frames are
// dropped rather than let the delay grow without end.
constexpr size_t kMaxQueued = kHz / 5;   // 200 ms

// Each device has its own queue, so a replaced one cannot take sound from the new one.
struct Output
{
    SDL_AudioDeviceID dev = 0;
    AudioRing ring{ kMaxQueued + kSamples };
};
Output* g_out = nullptr;
std::mutex g_devLock;   // g_out is replaced while playing when the output changes (Windows)

void SDLCALL Play(void* ring, Uint8* out, int bytes)
{
    static_cast<AudioRing*>(ring)->Pull(reinterpret_cast<float*>(out),
                                        size_t(bytes) / (2 * sizeof(float)));
}

int Queued()
{
    std::lock_guard<std::mutex> lock(g_devLock);
    return g_disabled || !g_out ? -1 : int(g_out->ring.Queued());
}
#endif
std::once_flag g_initOnce;

inline float SwapF(uint32_t beBits)
{
    const uint32_t le = __builtin_bswap32(beBits);
    float f;
    memcpy(&f, &le, sizeof f);
    return f;
}

#ifdef CZ_HAVE_SDL
// `name` null is the system's default output, which SDL follows when it changes.
Output* OpenOutput(const char* name)
{
    auto* const o = new Output;
    SDL_AudioSpec want{}, have{};
    want.freq = kHz;
    want.format = AUDIO_F32SYS;
    want.channels = 2;   // downmix 5.1 -> stereo: the widest host compatibility
    want.samples = 2048; // ~43 ms device buffer, to absorb scheduling jitter
    want.callback = Play;
    want.userdata = &o->ring;
    o->dev = SDL_OpenAudioDevice(name, 0, &want, &have, 0);
    if (!o->dev)
    {
        fprintf(stderr, "[audio] SDL_OpenAudioDevice(%s) failed: %s\n",
                name ? name : "default", SDL_GetError());
        delete o;
        return nullptr;
    }
    SDL_PauseAudioDevice(o->dev, 0);
    fprintf(stderr,
            "[audio] output open: %d Hz stereo (device freq=%d ch=%d samples=%d) "
            "driver='%s' output='%s'\n",
            kHz, have.freq, have.channels, have.samples,
            SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "(null)",
            name ? name : "default");
    return o;
}

#ifdef _WIN32
// Opens what AudioRoute_Pick asked for. SDL opens the DEFAULT output for a name it does not
// know, which here would be the pad again under another name in the log, so check first.
Output* OpenRoute(const std::string& name)
{
    if (name.empty())
        return OpenOutput(nullptr);
    for (int i = 0, n = SDL_GetNumAudioDevices(0); i < n; i++)
    {
        const char* known = SDL_GetAudioDeviceName(i, 0);
        if (known && name == known)
        {
            fprintf(stderr, "[audio] the default output is a controller; using '%s' "
                            "(CZ_PAD_SPEAKER=1 lets the controller have it)\n", name.c_str());
            return OpenOutput(name.c_str());
        }
    }
    fprintf(stderr, "[audio] the default output is a controller, and SDL does not list '%s'\n",
            name.c_str());
    return nullptr;
}

// A pad can come and go during play. One look a second, on a thread of its own because
// opening a device can take longer than the guest's audio thread can wait.
void WatchRoute(std::string current)
{
    for (;;)
    {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        std::string want = AudioRoute_Pick();
        if (want == current)
            continue;
        current = want;   // also after a failure: one attempt and one log line per change
        Output* const next = OpenRoute(want);
        if (!next)
            continue;     // the old output stays
        Output* old;
        {
            std::lock_guard<std::mutex> lock(g_devLock);
            old = g_out;
            g_out = next;
        }
        SDL_CloseAudioDevice(old->dev);   // returns after its last callback
        delete old;
    }
}
#endif
#endif

// CZ_NO_AUDIO_OUT=1 keeps the whole pipeline — pump, decode, mix — and opens no
// device. It is the same-binary control arm for every claim of the form "you can
// now hear X", and it is also what a headless gate run wants: a CI machine with no
// sound card must not be a different code path from a desktop with one.
void EnsureDevice()
{
    std::call_once(g_initOnce, [] {
        g_inited = true;
        if (getenv("CZ_NO_AUDIO_OUT"))
        {
            g_disabled = true;
            fprintf(stderr, "[audio] output disabled (CZ_NO_AUDIO_OUT) — frames are "
                            "mixed and dropped\n");
            return;
        }
#ifndef CZ_HAVE_SDL
        g_disabled = true;
        fprintf(stderr, "[audio] no SDL in this build — no output device\n");
#else
        if (!SDL_WasInit(SDL_INIT_AUDIO) && SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
        {
            g_disabled = true;
            fprintf(stderr, "[audio] SDL_InitSubSystem(AUDIO) failed: %s\n", SDL_GetError());
            return;
        }
#ifdef _WIN32
        const std::string route = AudioRoute_Pick();
        g_out = OpenRoute(route);
        if (!g_out && !route.empty())
            g_out = OpenOutput(nullptr);
#else
        g_out = OpenOutput(nullptr);
#endif
        if (!g_out)
        {
            g_disabled = true;
            return;
        }
#ifdef _WIN32
        std::thread(WatchRoute, route).detach();
#endif
#if defined(__APPLE__) && TARGET_OS_IPHONE
        AudioRoute_Watch(Queued);
#endif
#endif
    });
}

std::atomic<uint64_t> g_allCount{ 0 }, g_allFrames{ 0 };   // dropouts, and frames missing

#ifdef CZ_HAVE_SDL
// One line for the sound that went missing, at most every 10 s, and none while nothing does.
// Called as each frame arrives; the caller holds g_devLock.
void LogGaps(AudioRing& ring)
{
    using Clock = std::chrono::steady_clock;
    static Clock::time_point lastFrame = Clock::now(), lastLine = lastFrame;
    static double longestMs = 0.0;
    const auto now = Clock::now();
    longestMs = std::max(longestMs,
                         std::chrono::duration<double, std::milli>(now - lastFrame).count());
    lastFrame = now;
    const double seconds = std::chrono::duration<double>(now - lastLine).count();
    if (seconds < 10.0)
        return;
    const AudioRing::Gaps g = ring.TakeGaps();
    if (g.missingFrames)
    {
        const uint64_t allCount = g_allCount += g.count;
        const uint64_t allFrames = g_allFrames += g.missingFrames;
        fprintf(stderr,
                "[audio] %llu dropouts, %.0f ms of sound missing in the last %.0f s (longest wait "
                "for the game %.0f ms) | since start: %llu, %.0f ms\n",
                (unsigned long long)g.count, g.missingFrames * 1000.0 / kHz, seconds, longestMs,
                (unsigned long long)allCount, allFrames * 1000.0 / kHz);
    }
    lastLine = now;
    longestMs = 0.0;
}
#endif

} // namespace

bool Audio_Out_Available()
{
    EnsureDevice();
#ifdef CZ_HAVE_SDL
    return Queued() >= 0;
#else
    return false;
#endif
}

void Audio_Out_Dropouts(uint64_t& count, double& missingMs)
{
    count = g_allCount.load();
    missingMs = g_allFrames.load() * 1000.0 / kHz;
}

int Audio_Out_QueuedFrames()
{
#ifdef CZ_HAVE_SDL
    EnsureDevice();
    return Queued();
#else
    return -1;
#endif
}

// CZ_AUDIO_DUMP=file: every frame the title mixed, as raw 48 kHz stereo floats, whether or not
// a device plays it. Front and centre only: enough to compare two runs. In the order and at
// the rate the title hands them over, so a second of the file is a second of the game's sound.
static void DumpFrame(const void* hostSamples)
{
    static FILE* const f = [] {
        const char* e = getenv("CZ_AUDIO_DUMP");
        return e ? fopen(e, "wb") : nullptr;
    }();
    if (!f || !hostSamples)
        return;
    const auto* planar = reinterpret_cast<const uint32_t*>(hostSamples);
    constexpr int kFrame = 256;
    float out[kFrame * 2];
    for (int i = 0; i < kFrame; i++)
    {
        float v[3];
        for (int c = 0; c < 3; c++)
        {
            const uint32_t raw = __builtin_bswap32(planar[c * kFrame + i]);
            memcpy(&v[c], &raw, sizeof raw);
        }
        out[i * 2 + 0] = v[0] + 0.707f * v[2];
        out[i * 2 + 1] = v[1] + 0.707f * v[2];
    }
    fwrite(out, sizeof out, 1, f);
    fflush(f);
}

void Audio_Out_SubmitFrame(const void* hostSamples)
{
    DumpFrame(hostSamples);
#ifdef CZ_HAVE_SDL
    if (!hostSamples)
        return;
    EnsureDevice();
    std::lock_guard<std::mutex> lock(g_devLock);
    if (g_disabled || !g_out)
        return;
    LogGaps(g_out->ring);
    if (g_out->ring.Queued() > kMaxQueued)
        return;

    const auto* planar = reinterpret_cast<const uint32_t*>(hostSamples);
    float stereo[kSamples * 2];
    // XAudio 5.1 channel order: 0=FL 1=FR 2=FC 3=LFE 4=BL 5=BR.
    for (int i = 0; i < kSamples; i++)
    {
        const float fl = SwapF(planar[0 * kSamples + i]);
        const float fr = SwapF(planar[1 * kSamples + i]);
        const float fc = SwapF(planar[2 * kSamples + i]);
        const float lfe = SwapF(planar[3 * kSamples + i]);
        const float bl = SwapF(planar[4 * kSamples + i]);
        const float br = SwapF(planar[5 * kSamples + i]);
        float l = fl + 0.707f * fc + 0.707f * bl + 0.5f * lfe;
        float r = fr + 0.707f * fc + 0.707f * br + 0.5f * lfe;
        stereo[i * 2 + 0] = l < -1.f ? -1.f : (l > 1.f ? 1.f : l);
        stereo[i * 2 + 1] = r < -1.f ? -1.f : (r > 1.f ? 1.f : r);
    }
    g_out->ring.Push(stereo, kSamples);
#else
    (void)hostSamples;
#endif
}
