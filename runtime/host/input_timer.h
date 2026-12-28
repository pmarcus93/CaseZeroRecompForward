#pragma once
// THE INPUT DELAY TIMER: how long a press takes to reach the display, and where it waits.
//
// One press is followed through the port, every time on one clock (steady_clock):
//
//   a  the host sees it       (host/window.cpp, the controller read)
//   b  the game reads it      (kernel/imports.cpp, XamInputGetState)
//   c  its frame is submitted (gpu/vk_renderer.cpp, after vkQueueSubmit)
//   d  that frame is on the display (present feedback, where the driver gives it)
//
// HOW A PRESS IS TIED TO ITS FRAME. Nothing is matched by time. The XInput packet number
// names the press from (a) to the moment the title takes it out of its own input queue; the
// title's own frame counter names the frame that did; that number is written into the frame's
// swap packet (gpu/vd.cpp) and so travels with it through the command stream, the pump and
// the renderer; and the present id names it at the display. docs/input-delay-timer.md has the
// whole route, how it was checked, and what this cannot see.
//
// A step that cannot be measured is N/A (time 0 here), never an estimate.
//
// NOTHING IN THIS FILE KNOWS A GUEST ADDRESS, so another port of the same engine can take it
// as it is. The four calls that need one are in cpu/input_timer_guest.cpp.
//
// Off (the default) every call is one relaxed load and a branch. CZ_INPUT_TIMER=1 or the live
// panel (host/live_panel.h) turns it on.
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace InputTimer
{
extern std::atomic<bool> g_on;
inline bool On() { return g_on.load(std::memory_order_relaxed); }
void Init();          // reads the switches; call once before the window loop
void SetOn(bool on);

// XInput's gamepad fields.
struct Pad
{
    uint16_t buttons;
    uint8_t lt, rt;
    int16_t lx, ly, rx, ry;
};

// ---- a: the window thread ---------------------------------------------------------
void HostLoop();                                    // once per loop: how often it looks
void HostSample(const Pad& pad);                    // what the controller says now
void HostPublished(uint32_t packet, const Pad& pad);   // the game can see it from here

// ---- b and the title's own frame --------------------------------------------------
// The answer the title was just given for user 0. `synthetic`: made by CZ_FAKE_PRESS_SEQ,
// which never went through the host, so step a is N/A.
void GameRead(uint32_t packet, const Pad& pad, bool synthetic);
void GameTook(uint32_t newestPacket, int samples);  // out of the title's input queue
void FrameHandedOff(uint32_t frame);                // the game thread is done with `frame`
void FrameDrawing(uint32_t frame);                  // the draw thread begins `frame`
uint32_t SwapTag();                                 // for the swap packet being written; 0 = none

// ---- c and d: the renderer thread -------------------------------------------------
void SwapReached(uint32_t tag);                     // the swap packet, at the renderer
void Submitted(const float camera[12]);             // 12 numbers that move with the camera
// `id` is whatever the display feedback will name this present by, 0 = there is none.
// `beforeNs` / `afterNs` are the present call, on the feedback's clock.
void Presented(uint64_t id, uint64_t beforeNs, uint64_t afterNs);
// The driver's report. `nowNs` is the feedback clock at the time of this call.
void Displayed(uint64_t id, uint64_t shownNs, uint64_t nowNs);

// ---- results ----------------------------------------------------------------------
enum Step { kHostToGame, kGameToSubmit, kSubmitToDisplay, kTotal, kSteps };
struct Stat
{
    int n = 0;
    double last = 0, median = 0, worst = 0;   // ms; last < 0 = N/A for the latest press
};
// Presses belong to the group that was set when they were made, and count only if it is still
// set when they finish: that is how an A/B keeps its two sides apart. -1 = count nowhere but
// in the overall numbers.
constexpr int kAll = -2, kNoGroup = -1;
void SetGroup(int group);
void ClearGroup(int group);                         // kAll clears everything
void Read(int group, Stat out[kSteps]);
struct Finished
{
    int64_t atNs;                                   // steady_clock, when its last step was known
    const char* name;                               // the input: RSRIGHT, A, ...
    double ms[kSteps];                              // < 0 = N/A
};
std::vector<Finished> Recent(int most);             // oldest first

// ---- the proof: a known delay, added on purpose -----------------------------------
// CZ_INPUT_TIMER_TEST=read:MS | submit:MS | show:MS holds the press back inside one step.
int TestReadMs();
int TestSubmitMs();
void TestShowDelay();                               // between the submit and the present

// ---- a repeatable press, made at the host -----------------------------------------
// CZ_INPUT_TIMER_PRESS=INPUT[:START_S[:EVERY_MS]] presses one input again and again as if the
// controller had, so step a is covered without a person. See docs/instruments.md.
bool Robot(Pad& pad);                               // merges it in; true once it has started
bool RobotRunning();                                // the synthetic sequence yields to it
} // namespace InputTimer
