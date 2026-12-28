#pragma once
// WITH A FRAME CAP, WAIT BEFORE THE INPUT IS READ AND NOT AFTER.
//
// The cap releases one frame per period. The title starts the next frame as soon as it can, so
// it reads the controller early and the finished frame then queues for its release: behind the
// game thread, behind the draw thread, and at the release itself, a period each. Here the
// frame starts later instead, by just as much as it would have queued.
//
// THE ONE SIGNAL is how long each frame stood at its release (`heldNs`). While every recent
// frame stood there longer than a margin, the next ones may start later. A frame that came
// close, or missed, makes them start earlier at once. In a scene that cannot hold the cap
// nothing stands there, so nothing is delayed and the title runs as it always did.
//
// No guest address here; cpu/input_timer_guest.cpp has the hooks. docs/input-latency.md is
// the record. CZ_INPUT_WAIT=0 is the control.
#include <cstdint>

namespace FrameStart
{
// The game thread, at the top of its loop: returns when the frame should begin.
// `periodNs` is the cap's, 0 = there is no cap.
void Wait(uint64_t periodNs);
void HandedOff(uint32_t frame);    // the game thread is done with `frame`
void Drawing(uint32_t frame);      // the draw thread begins it
void SwapWritten();                // ...and has written its swap packet
void Released(uint64_t heldNs);    // the command processor passed a swap packet, in order
} // namespace FrameStart
