// CASE ZERO GUEST ADDRESSES. See input_latency.h.
//
//   sub_82806600   polls one controller into its queue (up to 32 samples). The title calls it
//                  from a thread of its own, about every 8 ms.
//   sub_8246F9A8   the stick camera's update (its hook is in native_kbm.cpp). Its object holds the
//                  frame's time step at +80 and the angles on screen at +112 and +116. The share
//                  of the way they stay behind each frame is left at 82A570B0.
//   sub_82803E10   one input source (a button, a trigger, half a stick) takes one sample's value.
//                  It counts how long the button is held, and the gap between two taps, IN SAMPLES.
//   sub_82804AF8   once a frame: those sources become the ones the game reads, 48 bytes each from
//                  +8 (+8 how many samples the last press or pause was, +25 pressed, +26 let go).
//                  Until then they are filled at +4568.
#include "input_latency.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "../host/input_timer.h"
#include "../host/settings.h"
#include "live_guest.h"
#include "ppc_recomp_shared.h"

namespace
{
constexpr uint32_t kUserIndex = 9236, kPendingCount = 9132, kPendingSamples = 9876;
constexpr uint32_t kSampleBytes = 16, kSourceBytes = 48, kSourceX = 77;
constexpr uint32_t kRawSources = 4568, kSourceCount = 95;
constexpr uint32_t kQuickSamples = 20;   // the title's limit for a quick release
constexpr uint32_t kTimeStep = 80, kYaw = 112, kPitch = 116, kStaysBehind = 0x82A570B0;

float LoadFloat(uint8_t* base, uint32_t address)
{
    PPCRegister r;
    r.u32 = PPC_LOAD_U32(address);
    return r.f32;
}
void StoreFloat(uint8_t* base, uint32_t address, float value)
{
    PPCRegister r;
    r.f32 = value;
    PPC_STORE_U32(address, r.u32);
}
}

// What of a sample is a button to the title: the buttons, and the triggers past its own threshold.
static uint32_t Buttons(uint8_t* base, uint32_t sample)
{
    return PPC_LOAD_U16(sample + 4) | (PPC_LOAD_U8(sample + 6) > 30 ? 1u << 16 : 0) |
           (PPC_LOAD_U8(sample + 7) > 30 ? 1u << 17 : 0);
}

// READ THE CONTROLLER AS THE GAME USES IT. The title takes a frame's input once, at the start
// of the frame, and the newest sample there is whatever its polling thread last saw: up to
// 8 ms old. One more poll of its own, here, makes the newest sample the current one. The
// samples before it stay, so a short press between two frames is still seen.
//
// THE NUMBER OF SAMPLES IS THE TITLE'S CLOCK. A press counts as quick when it was let go within
// 20 of them, and only X has a command that asks. An extra sample every frame made that clock run
// faster, by more the higher the frame rate, so an ordinary tap of X came out too long. So the new
// sample takes the place of the one before it, and is one more only when a button changed. A frame
// with nothing queued (shorter than the title's poll) still gets it, for the sticks, but uncounted.
static bool g_uncounted = false;         // under the title's input lock, like all of this
void InputLatency_BeforeTake(PPCContext& ctx, uint8_t* base, uint32_t pad)
{
    static const int mode = [] {
        const char* e = getenv("CZ_INPUT_FRESH");
        const int v = e ? atoi(e) : 1;
        if (v == 0)
            fprintf(stderr, "[input] CZ_INPUT_FRESH=0: the title's own last poll, up to 8 ms "
                            "old, is the newest input of a frame\n");
        else if (v == 2)
            fprintf(stderr, "[input] CZ_INPUT_FRESH=2: one sample more in every frame, as in "
                            "v1.6.0, so the title counts a press as longer than it was\n");
        return v;
    }();
    if (mode == 0 || PPC_LOAD_U32(pad + kUserIndex) != 0)
        return;
    const uint32_t queued = PPC_LOAD_U32(pad + kPendingCount);
    const PPCContext saved = ctx;
    ctx.r3.u64 = pad;
    sub_82806600(ctx, base);
    ctx = saved;
    // No new sample: the queue was full, or the controller is gone.
    if (mode == 2 || PPC_LOAD_U32(pad + kPendingCount) != queued + 1)
        return;

    // The title holds its input lock around this and around its own poll, so nothing else is here.
    g_uncounted = false;
    static uint32_t taken = 0;           // the buttons of the last sample the title took
    const uint32_t fresh = pad + kPendingSamples + queued * kSampleBytes;
    const uint32_t before = queued ? Buttons(base, fresh - kSampleBytes) : taken;
    if (Buttons(base, fresh) == before)
    {
        g_uncounted = queued == 0;
        for (uint32_t i = 0; queued && i < kSampleBytes; i += 4)
            PPC_STORE_U32(fresh - kSampleBytes + i, PPC_LOAD_U32(fresh + i));
        if (queued)
            PPC_STORE_U32(pad + kPendingCount, queued);
    }
    taken = Buttons(base, fresh);
}

// The title turns one sample into its sources. For an uncounted one its counters are put back: how
// long the source is held (+4), its two repeats (+27, +28), its taps and their gap (+32, +36). A
// source that changed with this sample (a stick crossing half way) keeps what the title wrote.
void InputLatency_Convert(PPCContext& ctx, uint8_t* base, void (*convert)(PPCContext&, uint8_t*))
{
    const uint32_t pad = ctx.r3.u32;
    if (!g_uncounted || PPC_LOAD_U32(pad + kUserIndex) != 0)
        return convert(ctx, base);
    g_uncounted = false;
    struct Counters { uint32_t held, taps, gap; uint8_t down, repeat, fast; } was[kSourceCount];
    const auto source = [&](uint32_t i) { return pad + kRawSources + i * kSourceBytes; };
    for (uint32_t i = 0; i < kSourceCount; ++i)
    {
        const uint32_t s = source(i);
        was[i] = { PPC_LOAD_U32(s + 4), PPC_LOAD_U32(s + 32), PPC_LOAD_U32(s + 36),
                   PPC_LOAD_U8(s + 24), PPC_LOAD_U8(s + 27), PPC_LOAD_U8(s + 28) };
    }
    convert(ctx, base);
    for (uint32_t i = 0; i < kSourceCount; ++i)
    {
        const uint32_t s = source(i);
        if (PPC_LOAD_U8(s + 24) != was[i].down)
            continue;
        PPC_STORE_U32(s + 4, was[i].held);
        PPC_STORE_U32(s + 32, was[i].taps);
        PPC_STORE_U32(s + 36, was[i].gap);
        PPC_STORE_U8(s + 27, was[i].repeat);
        PPC_STORE_U8(s + 28, was[i].fast);
    }
}

// How long the title thought each press of X was, next to how long it was: the check for the above.
void InputLatency_AfterPublish(uint8_t* base, uint32_t pad)
{
    if (!InputTimer::On() || PPC_LOAD_U32(pad + kUserIndex) != 0)
        return;
    using Clock = std::chrono::steady_clock;
    static Clock::time_point down;
    const uint32_t x = pad + 8 + kSourceX * kSourceBytes;
    if (PPC_LOAD_U8(x + 25))
        down = Clock::now();
    if (!PPC_LOAD_U8(x + 26))
        return;
    const uint32_t samples = PPC_LOAD_U32(x + 8);
    fprintf(stderr, "[input-timer] X was held for %.0f ms, %u of the title's samples: %s\n",
            std::chrono::duration<double, std::milli>(Clock::now() - down).count(), samples,
            samples < kQuickSamples ? "a quick press" : "NOT a quick press (20 or more)");
}

// THE STICK CAMERA AT ANY FRAME RATE AS QUICK AS AT 60 FPS (the QUICK CAMERA setting, off by
// default: it changes how the original feels). Each frame the title turns the picture 20% of the
// way to where the stick has aimed it, whatever the frame's length, so in a steady turn it trails
// by four frames: 133 ms at 30 fps, 67 at 60. Here a longer frame covers what the 60 fps frames
// in it would have. A shorter one is left alone, so it is never slower than the original.
//
// The title has already made its step, so its step is scaled: the target need not be known. The
// mouse camera stays only 10% behind and is left alone.
//
// The live tuning panel can make the turn faster or slower still: `times` as many 60 fps frames.
static std::atomic<float> g_follow{ 1.0f };
float LiveGuest::CameraFollow() { return g_follow.load(std::memory_order_relaxed); }
void LiveGuest::SetCameraFollow(float times) { g_follow.store(times, std::memory_order_relaxed); }

CameraAngles InputLatency_BeforeCamera(uint8_t* base, uint32_t cam)
{
    return { LoadFloat(base, cam + kYaw), LoadFloat(base, cam + kPitch) };
}

void InputLatency_AfterCamera(uint8_t* base, uint32_t cam, CameraAngles before)
{
    static const char* forced = getenv("CZ_QUICK_CAMERA");
    const bool quick = forced ? atoi(forced) != 0 : Settings_QuickCamera();
    const float times = LiveGuest::CameraFollow();
    if (!quick && times == 1)
        return;
    const float behind = LoadFloat(base, kStaysBehind);
    const float step = std::fmin(LoadFloat(base, cam + kTimeStep), 0.1f);
    const float frames = (quick && step > 1.0f / 60 ? step * 60 : 1) * times;
    if (!(behind > 0.5f && behind < 1.0f) || frames == 1)
        return;
    const float scale = (1 - std::pow(behind, frames)) / (1 - behind);

    constexpr float kPi = 3.14159265f;
    const auto wrapped = [](float a) { return a > kPi ? a - 2 * kPi : a < -kPi ? a + 2 * kPi : a; };
    const float yaw = wrapped(LoadFloat(base, cam + kYaw) - before.yaw);
    const float pitch = LoadFloat(base, cam + kPitch) - before.pitch;
    // A jump is the title placing the camera, not turning it.
    if (std::fabs(yaw) < 0.5f)
        StoreFloat(base, cam + kYaw, wrapped(before.yaw + yaw * scale));
    if (std::fabs(pitch) < 0.5f)
        StoreFloat(base, cam + kPitch, before.pitch + pitch * scale);
}
