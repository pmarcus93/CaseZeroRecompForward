// The check of runtime/host/shown_frames.*: are real display times told from made-up ones, and does
// each kind of late frame get its own name? Exit 1 = a prediction failed.
//
//   shown_frames_test               the made-up cases below
//   shown_frames_test TRACE [HZ]    replay a CZ_VK_PACE_TRACE file and list its late frames
#include "shown_frames.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

namespace
{
constexpr double kRefresh = 13'334'896, kListed = 13'333'333;   // the LG, and what macOS calls it
int g_failed = 0;
void Check(const char* what, bool ok)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    g_failed += !ok;
}

struct Seen { int real = 0, late[4] = {}; };
// 600 frames a refresh apart, done 5 ms after the call and shown at the second refresh after it;
// frame 300 is changed.
Seen Run(double callLateMs, double gpuLateMs, int heldMore, double jitterUs, int each = 1)
{
    ShownFrames s;
    Seen seen;
    std::mt19937 rng(1);
    std::normal_distribution<double> noise(0, jitterUs * 1000);
    double extra = 0;
    for (uint32_t i = 1; i <= 600; ++i)
    {
        const bool odd = i == 300;
        if (odd)
            extra = heldMore * kRefresh;
        const double call = 1e12 + i * kRefresh * each + (odd ? callLateMs * 1e6 : 0);
        const double done = call + 5e6 + (odd ? gpuLateMs * 1e6 : 0);
        const double shown = 1e12 + (i * each + 2) * kRefresh + extra + noise(rng);
        const auto r = s.Next({ i, uint64_t(call), uint64_t(done), uint64_t(shown) },
                              uint64_t(kListed));
        seen.real += r.real;
        ++seen.late[int(r.late)];
    }
    return seen;
}

// A scene the GPU cannot draw in a refresh, from frame 200 on: the renderer waits for it before
// each call, and a frame is shown at the first free refresh after it is done.
Seen Overloaded(double gpuMs, int inFlight)
{
    ShownFrames s;
    Seen seen;
    std::mt19937 rng(3);
    std::normal_distribution<double> noise(0, 0.6e6);
    double call = 1e12, done = call, shown = call, ends[4] = {};
    for (uint32_t i = 1; i <= 500; ++i)
    {
        call = std::max({ call + 2e6, ends[i % inFlight], shown - 2 * kRefresh });
        done = std::max(call, done) + (i < 200 ? 8e6 : gpuMs * 1e6) + noise(rng);
        ends[i % inFlight] = done;
        shown = std::max(shown + kRefresh,
                         1e12 + std::ceil((done + 0.5e6 - 1e12) / kRefresh) * kRefresh);
        const auto r = s.Next({ i, uint64_t(call), uint64_t(done), uint64_t(shown) },
                              uint64_t(kListed));
        seen.real += r.real;
        ++seen.late[int(r.late)];
    }
    return seen;
}

// A GPU that keeps up, one heavy frame (299), then a late call: the game is late, not the GPU.
Seen HeavyThenLate(double usualGpuMs)
{
    ShownFrames s;
    Seen seen;
    for (uint32_t i = 1; i <= 400; ++i)
    {
        const double call = 1e12 + i * kRefresh + (i == 300 ? 20e6 : 0);
        const double done = call + (i == 299 ? 20e6 : usualGpuMs * 1e6);
        const double shown = 1e12 + (i + 2 + (i >= 300)) * kRefresh;
        const auto r = s.Next({ i, uint64_t(call), uint64_t(done), uint64_t(shown) },
                              uint64_t(kListed));
        seen.real += r.real;
        ++seen.late[int(r.late)];
    }
    return seen;
}

int Replay(const char* path, double hz)
{
    FILE* f = fopen(path, "r");
    if (!f)
        return perror(path), 2;
    ShownFrames s;
    char line[512];
    int n = 0, real = 0, late[4] = {};
    unsigned long long first = 0;
    while (fgets(line, sizeof line, f))
    {
        unsigned id;
        unsigned long long before, after, target, desired, actual, seen, wait, done, gpu, refresh;
        if (sscanf(line, "%u %llu %llu %llu %llu %llu %llu %llu %llu %llu %llu", &id, &before, &after,
                   &target, &desired, &actual, &seen, &wait, &done, &gpu, &refresh) != 11)
            continue;
        if (!first)
            first = before;
        const auto r = s.Next({ id, before, done, actual }, hz > 0 ? uint64_t(1e9 / hz) : refresh);
        ++n;
        real += r.real;
        ++late[int(r.late)];
        if (r.late != LateFrame::No)
            printf("%8.2f s  frame %-6u %6.1f ms  %s\n", double(before - first) / 1e9, id, r.ms,
                   LateFrame_Text(r.late));
    }
    fclose(f);
    printf("%d frames, %d with a real display time; late: game %d, GPU %d, screen %d\n", n, real,
           late[1], late[2], late[3]);
    return 0;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc > 1)
        return Replay(argv[1], argc > 2 ? atof(argv[2]) : 0);
    const Seen even = Run(0, 0, 0, 0);
    Check("even frames are believed after the first few", even.real > 570);
    Check("...and none is late", !even.late[1] && !even.late[2] && !even.late[3]);
    const Seen screen = Run(0, 0, 1, 0);
    Check("ready in time, shown a refresh late: the screen", screen.late[3] == 1 && !screen.late[1] && !screen.late[2]);
    const Seen game = Run(12, 0, 1, 0);
    Check("handed over 12 ms late: the game", game.late[1] == 1 && !game.late[2] && !game.late[3]);
    const Seen gpu = Run(0, 12, 1, 0);
    Check("12 ms more on the GPU: the GPU", gpu.late[2] == 1 && !gpu.late[1] && !gpu.late[3]);
    const Seen capped = Run(0, 0, 1, 0, 3);
    Check("at 25 fps, 3 refreshes is even and 4 is late", capped.late[3] == 1 && capped.real > 570);
    for (const double ms : { 14.5, 18.0, 21.0 })
        for (const int inFlight : { 2, 3 })
        {
            const Seen slow = Overloaded(ms, inFlight);
            const int all = slow.late[1] + slow.late[2] + slow.late[3];
            printf("      GPU %.1f ms, %d in flight: game %d, GPU %d, screen %d\n", ms, inFlight,
                   slow.late[1], slow.late[2], slow.late[3]);
            Check("a GPU too slow for the refresh rate is the GPU's fault, not the game's",
                  all > 0 && slow.late[2] >= all * 9 / 10);
        }
    {
        const Seen late = HeavyThenLate(12.8);
        Check("a late call after one heavy GPU frame is still the game's fault",
              late.late[1] == 1 && !late.late[2] && !late.late[3]);
    }
    // What MoltenVK reports without Metal's time: its callback's, some 0.05 ms of jitter.
    const Seen fake = Run(0, 0, 1, 40);
    Check("callback times are not believed", fake.real < 6);
    return g_failed ? 1 : 0;
}
