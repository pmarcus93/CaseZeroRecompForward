// The check of runtime/audio/audio_ring.h and audio_reserve.h: does the queue count exactly the
// sound it could not supply, and does the reserve hide a stall, come back after one, and stay
// bounded? The pump and the device are simulated on one clock. Exit 1 = a prediction failed.
#include "audio_reserve.h"
#include "audio_ring.h"

#include <cstdio>
#include <random>

namespace
{
int g_failed = 0;
void Check(const char* what, bool ok)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    g_failed += !ok;
}

struct Result { uint64_t gaps, missing; size_t highest; uint64_t refused; };

// The pump is up to 1 ms late each time and stops for `stallMs` every `everyS`;
// the device takes 2048 frames at a time, its clock off by `ppm`. Counted from second 5.
Result Run(int reserveMs, double stallMs, double everyS, double ppm, double seconds = 300)
{
    AudioRing ring(9600 + 256);
    std::mt19937 rng(1);
    std::uniform_real_distribution<double> late(0, 1000);
    const float frame[512] = {};
    float out[4096];
    const double pullUs = 2048 / 48000.0 * 1e6 / (1 + ppm * 1e-6);
    double deadline = 0, pump = 0, pull = 20000, stall = everyS * 1e6;
    Result r{};
    bool counting = false;
    while (pump < seconds * 1e6)
    {
        while (pull <= pump)
        {
            ring.Pull(out, 2048);
            pull += pullUs;
        }
        if (!counting && pump > 5e6)
        {
            ring.TakeGaps();
            counting = true;
        }
        if (ring.Queued() <= 9600)
            ring.Push(frame, 256);
        else
            ++r.refused;
        r.highest = std::max(r.highest, ring.Queued());
        deadline += Audio_FrameWaitUs(int(ring.Queued()), reserveMs * 48, 5333);
        deadline = std::max(deadline, pump);
        pump = deadline + late(rng);
        if (stallMs > 0 && pump >= stall)
        {
            pump += stallMs * 1000;
            stall += everyS * 1e6;
        }
    }
    const auto g = ring.TakeGaps();
    r.gaps = g.count;
    r.missing = g.missingFrames;
    return r;
}
}

int main()
{
    {
        AudioRing ring(8);
        const float in[12] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
        float out[12];
        ring.Pull(out, 4);
        Check("silence before the first sound is not a dropout", ring.TakeGaps().count == 0);
        Check("what does not fit is refused", ring.Push(in, 6) && !ring.Push(in, 3));
        ring.Pull(out, 6);
        Check("the order is kept", out[0] == 1 && out[11] == 12);
        ring.Push(in, 6);   // wraps
        ring.Pull(out, 6);
        Check("and across the end of the ring", out[0] == 1 && out[5] == 6 && out[11] == 12);
        Check("nothing missing so far", ring.TakeGaps().missingFrames == 0);
        ring.Push(in, 2);
        ring.Pull(out, 6);
        ring.Pull(out, 6);
        const auto g = ring.TakeGaps();
        Check("one dropout over two pulls counts once, 10 frames", g.count == 1 && g.missingFrames == 10);
        Check("the missing part is silence", out[0] == 0 && out[11] == 0);
        ring.Push(in, 6);
        ring.Pull(out, 6);
        ring.Pull(out, 1);
        Check("a second one, after sound again, is a new one", ring.TakeGaps().count == 1);
    }
    for (const double ppm : { -200.0, 0.0, 200.0, 16000.0 })
    {
        printf("device clock %+.0f ppm\n", ppm);
        const Result none = Run(100, 0, 1e9, ppm), old = Run(0, 60, 20, ppm),
                     one = Run(100, 60, 20, ppm), fast = Run(100, 90, 1, ppm),
                     lng = Run(100, 400, 20, ppm);
        printf("      60 ms stall every 20 s: %llu dropouts without a reserve, %llu with\n",
               (unsigned long long)old.gaps, (unsigned long long)one.gaps);
        Check("no stall, no dropout", none.gaps == 0);
        Check("without a reserve a 60 ms stall is heard", old.gaps >= 10);
        Check("with one it is not, each time", one.gaps == 0);
        Check("nor is a 90 ms stall every second", fast.gaps == 0);
        Check("a 400 ms stall still is, and is counted", lng.gaps >= 10 && lng.missing > 48000);
        Check("the delay stays under 160 ms", std::max({ none.highest, one.highest, lng.highest }) < 7680);
    }
    const Result hour = Run(100, 0, 1e9, 0, 3600);
    Check("an hour: no dropout, and the delay has not grown", hour.gaps == 0 && hour.highest < 7680);
    for (const int ms : { 140, 150 })
    {
        const Result most = Run(ms, 0, 1e9, -200, 1200);
        printf("      reserve %d ms, slow device, 20 minutes: %llu frames thrown away\n", ms,
               (unsigned long long)most.refused);
        // 150 is past what the runtime allows, and shows that this check can fail.
        Check(ms == 140 ? "the largest reserve allowed throws nothing away" : "a larger one would",
              (most.refused == 0) == (ms == 140));
    }
    return g_failed != 0;
}
