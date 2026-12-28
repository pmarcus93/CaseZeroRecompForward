#pragma once
#include <cstdint>
#include <vector>

// CZ_HITCH_LOG=<file or folder>: what was the game doing in the frame that hitched?
//
// The title times its own subsystems on every frame and the retail build never shows the
// result (docs/symbol-map.md). This records those timings, next to what our side knows: how
// long each game frame took, how much of it the title's main thread was running, how much it
// was waiting, and when each frame reached the screen. tools/hitch_report.py turns the file
// into a ranked list of causes.
//
// Every frame is written, not only the slow ones: a scope is only "slow" against its own
// normal value. Off, each entry point is one predictable branch. A folder gets a new file per
// run, so the setting can stay in cz_defaults.env without a session erasing the last one.
//
// With the live panel on (CZ_LIVE_PANEL=1) it runs without the file too, and keeps the last few
// seconds for the panel's list of long frames: which of the title's scopes grew in each frame.
//
// CZ_HITCH_INJECT=<n> is the control: every n game frames the main thread sleeps 40 ms just
// before the zombie update. The report must find those, or its silence means nothing.
struct PPCContext;

namespace HitchRecorder
{
bool On();

// For the panel. Any thread.
struct GameFrameInfo
{
    int64_t atNs = 0;                  // steady_clock, when it ended
    double ms = 0, cpuMs = -1;         // the title's main thread; cpuMs -1 = not told here
    struct
    {
        const char* name = nullptr;    // null = no such; the text lasts for the whole run
        float ms = 0, usual = 0;       // the scope's own time, without the scopes inside it
    } grew[2];                         // the scopes that took the most more than they usually do
};
std::vector<GameFrameInfo> FramesBetween(int64_t fromNs, int64_t toNs);
double UsualFrameMs();                 // a running mean; 0 until there is one
// The title's own count of its crowd, -1 where it has not said for a second.
struct Crowd { int all = -1, drawn = -1, close = -1, middle = -1, far = -1; };
Crowd CrowdNow();

// The game loop's update is about to start: one game frame ends and the next begins. Main
// Thread only.
void GameFrame();
void BeforeZombies();                          // CZ_HITCH_INJECT
void Waited(int kind, uint64_t ns);            // a guest wait on the calling thread ended
void Present(uint32_t draws, double ms);       // a present call; ms since the last, -1 first
void Displayed(double ms);                     // a frame reached the screen; ms since the last
void DisplayLost();                            // the wait for a frame gave up (100 ms)

// The end of a wait for the ring to reach a fence (sub_82845160), on whatever thread.
void RingWait(double ms, uint32_t target, uint32_t issued, uint32_t reached);

// CZ_IDLE_INJECT=N, a test arm: the title's own wait for an idle renderer, asked for by us
// every N game frames in play. The real ones there need a player to cause them.
void InjectIdleWait(const PPCContext& ctx, uint8_t* base);

// Times the enclosing block as "cz:load callbacks (files)". For sub_82771D70, whose hook
// lives in guest_probe.cpp; the other places we time are hooked in hitch_recorder.cpp.
struct LoadCallbacksScope
{
    const uint8_t* base;
    double t0;   // negative when the recorder is off
    explicit LoadCallbacksScope(const uint8_t* base);
    ~LoadCallbacksScope();
};
}   // namespace HitchRecorder
