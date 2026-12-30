// See frame_start.h.
#include "frame_start.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <thread>

#ifdef __APPLE__
#include <mach/mach.h>
#include <pthread.h>
#endif

#include "input_timer.h"

namespace FrameStart
{
namespace
{
using Clock = std::chrono::steady_clock;
int64_t Now()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               Clock::now().time_since_epoch()).count();
}

// Windows sleeps in whole milliseconds (main.cpp asks for that; the default is 15.6).
#ifdef _WIN32
constexpr bool kCoarseSleep = true;
#else
constexpr bool kCoarseSleep = false;
#endif

// macOS delays a thread's timers to save power, by some 2 ms for a whole run or not at all in
// the next. This asks for exact ones, for the calling thread.
void ExactTimers()
{
#ifdef __APPLE__
    static thread_local bool done = false;
    if (done)
        return;
    done = true;
    thread_latency_qos_policy_data_t p = { LATENCY_QOS_TIER_0 };
    thread_policy_set(pthread_mach_thread_np(pthread_self()), THREAD_LATENCY_QOS_POLICY,
                      thread_policy_t(&p), THREAD_LATENCY_QOS_POLICY_COUNT);
#endif
}

bool On()
{
    static const bool on = [] {
        const char* e = getenv("CZ_INPUT_WAIT");
        const bool v = !e || atoi(e);
        if (!v)
            fprintf(stderr, "[frame-start] CZ_INPUT_WAIT=0: under a frame cap the title reads "
                            "its input early and the frame waits after\n");
        return v;
    }();
    return on;
}

std::mutex g_m;                  // a few times a frame, never held for long
uint32_t g_next = 0;             // the frame the game thread makes next, 0 = not known yet
uint32_t g_drawing = 0;
// Which frame each swap packet belongs to. The command processor passes them in the order
// they were written, so a queue is enough.
uint32_t g_swaps[16];
uint32_t g_written = 0, g_passed = 0;

uint32_t g_released = 0;         // the last frame released, and when
int64_t g_releasedAt = 0;
int64_t g_period = 0;

// THE LEAD: how long before its release a frame starts. It begins at more than the title's
// own queue ever is, which is no wait at all.
constexpr int kMaxPeriods = 4;
int64_t g_lead = 0;
// How much of it every recent frame spent standing at the release.
int64_t g_least = INT64_MAX;
int g_frames = 0, g_hold = 0;
uint64_t g_late = 0, g_count = 0, g_slept = 0;

constexpr int kWindow = 24;      // frames looked at before the lead is cut; the last cut has
                                 // reached the release long before they are over
// After a late frame the lead is not cut for this many frames, and each further one doubles
// that: with a fixed hold it found the same limit again every few seconds, a late frame each.
constexpr int kAfterLate = 240, kAfterLateMost = 3840;
int g_afterLate = kAfterLate;
int g_calm = 0;                  // frames since the last one that was late or close to it
int g_settle = 0;                // frames begun with the old lead, still on their way
int64_t g_waited[16] = {};       // how long each frame was made to wait
int64_t Margin(int64_t period)
{
    static const int forced = [] {
        const char* e = getenv("CZ_INPUT_WAIT_MARGIN");
        return e ? atoi(e) : 0;
    }();
    return forced > 0 ? forced * 1'000'000ll : std::max<int64_t>(8'000'000, period * 45 / 100);
}

void Restart(int64_t period)
{
    g_period = period;
    g_lead = period * kMaxPeriods;
    g_least = INT64_MAX;
    g_frames = g_hold = 0;
    g_afterLate = kAfterLate;
    g_calm = 0;
    g_settle = 0;
    std::fill(std::begin(g_waited), std::end(g_waited), 0);
}
} // namespace

void Wait(uint64_t periodNs)
{
    if (!On())
        return;
    int64_t until = 0;
    const int64_t now = Now();
    {
        std::lock_guard<std::mutex> lock(g_m);
        const int64_t period = int64_t(periodNs);
        // The cap following the screen (Vd_RefreshMeasured) moves it by parts per million: the
        // lead learnt so far still holds.
        if (std::abs(period - g_period) * 1000 > g_period)
            Restart(period);
        g_period = period;
        g_waited[g_next % 16] = 0;
        // Nothing released for a while: a load, or a screen that does not swap.
        if (!period || !g_next || !g_released || now - g_releasedAt > period * kMaxPeriods)
            return;
        const int32_t ahead = int32_t(g_next - g_released);
        if (ahead < 1 || ahead > kMaxPeriods)
            return;
        until = g_releasedAt + ahead * period - g_lead;
        // One period more than a frame's own can never be right.
        until = std::min(until, now + 2 * period);
        if (until > now)
        {
            g_slept += uint64_t(until - now);
            g_waited[g_next % 16] = until - now;
        }
    }
    // AT THE EXACT TIME, because the title measures its time step from here: one long sleep woke
    // up to 5 ms late on macOS, and each step was that much too long or too short, although
    // every frame was shown on time. A system may be late by a share of the sleep, so each
    // sleep is for most of what is left, and the last fraction of a millisecond is waited out.
    if (until > now)
        ExactTimers();
    for (int64_t left = until - now; left > 0; left = until - Now())
    {
        if (left > 1'500'000)
            std::this_thread::sleep_for(std::chrono::nanoseconds(left * 3 / 4 - 500'000));
        else if (left > 300'000 && !kCoarseSleep)
            std::this_thread::sleep_for(std::chrono::nanoseconds(left / 2));
        else
            std::this_thread::yield();
    }
}

void HandedOff(uint32_t frame)
{
    if (!On())
        return;
    std::lock_guard<std::mutex> lock(g_m);
    g_next = frame + 1;
}

void Drawing(uint32_t frame)
{
    if (!On())
        return;
    std::lock_guard<std::mutex> lock(g_m);
    g_drawing = frame;
}

void SwapWritten()
{
    if (!On())
        return;
    std::lock_guard<std::mutex> lock(g_m);
    g_swaps[g_written++ % 16] = g_drawing;
}

void Released(uint64_t heldNs)
{
    if (!On())
        return;
    const int64_t now = Now();
    std::lock_guard<std::mutex> lock(g_m);
    if (g_passed == g_written)
        return;                  // written before the first frame was counted
    const uint32_t frame = g_swaps[g_passed++ % 16];
    const int64_t gap = now - g_releasedAt;
    const bool next = g_released && frame == g_released + 1;
    g_released = frame;
    g_releasedAt = now;
    if (!g_period || !next || gap > g_period * kMaxPeriods)
        return;

    const int64_t held = int64_t(heldNs), margin = Margin(g_period);
    const int64_t most = g_period * kMaxPeriods;
    ++g_count;
    g_least = std::min(g_least, held);
    ++g_frames;
    if (g_hold)
        --g_hold;
    // LATE, OR CLOSE TO IT: BECAUSE OF THE WAIT? Only if this frame waited for longer than it
    // was late by. If not, the title would have been late anyway, and giving the lead back for
    // each of its own hitches had it at no wait at all after a minute in a crowd. One hitch
    // makes several frames late, and they are one event: those behind it began with the old lead.
    const int64_t waited = g_waited[frame % 16];
    const bool ours = !g_settle && waited > std::max<int64_t>(gap - g_period, 0);
    if (g_settle)
        --g_settle;
    if (++g_calm >= 2 * g_afterLate)
    {
        g_afterLate = std::max(kAfterLate, g_afterLate / 2);
        g_calm = 0;
    }
    if (gap > g_period * 5 / 4)
    {
        // Give back a good part at once: another late frame is worse than the delay.
        ++g_late;
        if (ours)
        {
            g_lead = std::min(most, g_lead + g_period / 3);
            g_calm = 0;
            g_settle = kMaxPeriods;
            g_hold = g_afterLate;
            g_afterLate = std::min(g_afterLate * 2, kAfterLateMost);
        }
        g_least = INT64_MAX;
        g_frames = 0;
    }
    else if (held < margin / 2)
    {
        if (ours)
        {
            g_lead = std::min(most, g_lead + margin / 2);
            g_calm = 0;
            g_settle = kMaxPeriods;
            g_hold = std::max(g_hold, g_afterLate / 2);
        }
        g_least = INT64_MAX;
        g_frames = 0;
    }
    else if (g_frames >= kWindow)
    {
        if (!g_hold && g_least > margin)
            g_lead -= std::min((g_least - margin) / 2 + 250'000, g_period / 2);
        g_least = INT64_MAX;
        g_frames = 0;
    }
    if (InputTimer::On() && g_count % 250 == 0)
    {
        fprintf(stderr, "[frame-start] a frame starts %.1f ms before its release (period %.1f, "
                        "margin %.1f); held there now %.1f; waited %.1f ms a frame; %llu late "
                        "of 250\n", double(g_lead) / 1e6, double(g_period) / 1e6,
                double(margin) / 1e6, double(held) / 1e6, double(g_slept) / 250e6,
                (unsigned long long)g_late);
        g_late = g_slept = 0;
    }
}
} // namespace FrameStart
