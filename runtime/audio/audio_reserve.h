#pragma once

// How long the render-driver pump waits before it asks the game for the next frame.
//
// The pump follows a clock, and time lost to a stall is never made up (kernel/audio.cpp says
// why). On its own that leaves the queue with whatever it happened to hold, often nothing, so any
// stall is heard. So while less than `reserveFrames` is waiting to be played, ask twice as often:
// the game mixes ahead until the reserve is there, and again after a stall has used it. The sound
// keeps its pitch, it is only asked for earlier. The price is that much more delay.
//
// The other way too: the clock is a hair fast (5333 us for 5333.3), and a sound card can be a hair
// slow, so over an hour the queue would fill to its limit and frames would be thrown away. Above
// the reserve and the 2048 frames a device takes at once, ask a little less often.
//
// `queuedFrames` is -1 with no output device, where nothing empties the queue: the clock alone.
inline int Audio_FrameWaitUs(int queuedFrames, int reserveFrames, int frameUs)
{
    if (queuedFrames < 0 || reserveFrames <= 0)
        return frameUs;
    if (queuedFrames < reserveFrames)
        return frameUs / 2;
    return queuedFrames > reserveFrames + 2560 ? frameUs * 9 / 8 : frameUs;
}
