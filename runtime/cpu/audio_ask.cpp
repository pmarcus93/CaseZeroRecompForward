// AN ANSWER FROM THE AUDIO THREAD WITHOUT WAITING FOR ITS NEXT TICK (docs/audio-wait.md).
//
// The title's Main Thread can ask its Audio Thread a question and stand still until the answer
// comes (Audio_AskAndWait, sub_82753D00). The Audio Thread (sub_82761740) reads its messages,
// updates, and sleeps for the rest of a 10 ms tick, so a question asked just after it went to
// sleep costs a whole tick, and questions asked one after another cost one each: 13 in a row
// when some objects with sounds are set up (128 ms), 76 when a game is left (317 ms).
//
// So while somebody waits, the sleep is interrupted: the Audio Thread reads its messages, with
// the call its next tick would have begun with, and sleeps on. Its ticks stay where they were.
//
// On by default; CZ_AUDIO_ASK_FAST=0 is the control.
#include "ppc_recomp_shared.h"

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <mutex>

extern "C" PPC_FUNC(__imp__sub_82761740);   // the Audio Thread's loop, r3 = the audio system
extern "C" PPC_FUNC(__imp__sub_82710568);   // one turn of the wait: housekeeping, then 1 ms
extern "C" PPC_FUNC(__imp__sub_82787908);   // sleep: r3 = ms, r4 = alertable
PPC_FUNC(sub_82753B68);                      // read the messages

namespace
{
using Clock = std::chrono::steady_clock;

std::mutex g_mutex;
std::condition_variable g_asked, g_answered;
uint64_t g_questions = 0, g_reads = 0;   // turns of a wait; the last one the thread has read for

// Only two sleeps are touched: the one that ends the loop's tick and the one that ends a turn of
// the wait. Both functions reach others through what they call (the audio update can sleep for a
// free parameter, a turn runs load callbacks), and reading messages in the middle of an update
// is something the title never does. The sleep's caller is known by its stack frame.
constexpr uint32_t kLoopFrame = 160, kTurnFrame = 96;
thread_local uint32_t t_audioSystem = 0, t_loopFrame = 0;   // on the Audio Thread, in its loop
thread_local uint32_t t_turnFrame = 0;                      // on a thread inside a turn

bool On()
{
    static const bool on = [] {
        const char* e = getenv("CZ_AUDIO_ASK_FAST");
        const bool v = !e || atoi(e) != 0;
        fprintf(stderr, "[audio] CZ_AUDIO_ASK_FAST %s\n",
                v ? "ON: a question to the audio thread is read at once"
                  : "off: a question to the audio thread waits for its next tick");
        return v;
    }();
    return on;
}
}   // namespace

PPC_FUNC(sub_82761740)
{
    t_audioSystem = ctx.r3.u32;
    t_loopFrame = ctx.r1.u32 - kLoopFrame;
    __imp__sub_82761740(ctx, base);
    t_loopFrame = 0;
}

// Called only by a wait whose question is already queued and not yet answered.
PPC_FUNC(sub_82710568)
{
    const uint32_t outer = t_turnFrame;
    t_turnFrame = On() ? ctx.r1.u32 - kTurnFrame : 0;
    __imp__sub_82710568(ctx, base);
    t_turnFrame = outer;
}

PPC_FUNC(sub_82787908)
{
    if (t_turnFrame && ctx.r1.u32 == t_turnFrame)
    {
        // The turn's 1 ms, cut short once the messages have been read.
        std::unique_lock lock(g_mutex);
        const uint64_t mine = ++g_questions;
        g_asked.notify_one();
        g_answered.wait_for(lock, std::chrono::milliseconds(ctx.r3.u32),
                            [&] { return g_reads >= mine; });
        return;
    }
    if (!t_loopFrame || ctx.r1.u32 != t_loopFrame || !On() || ctx.r3.s32 <= 0)
    {
        __imp__sub_82787908(ctx, base);
        return;
    }
    const auto until = Clock::now() + std::chrono::milliseconds(ctx.r3.u32);
    std::unique_lock lock(g_mutex);
    while (g_asked.wait_until(lock, until, [] { return g_questions != g_reads; }))
    {
        const uint64_t upTo = g_questions;
        lock.unlock();
        PPCContext call = ctx;   // never the loop's registers
        call.r3.u64 = t_audioSystem;
        sub_82753B68(call, base);
        lock.lock();
        g_reads = upTo;
        g_answered.notify_all();
    }
}
