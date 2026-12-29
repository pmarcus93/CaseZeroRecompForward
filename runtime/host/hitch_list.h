#pragma once
// THE LIVE PANEL'S LIST OF LONG FRAMES (host/live_panel.h), each with what happened around it.
//
// WHY. A frame graph shows that a frame was long and not why, and by the time a log has been read
// nobody remembers which spike it was. This keeps the last ones with everything the runtime saw in
// the same moment: the title's own frame and which of its parts grew, files, textures, pipelines,
// the GPU, heaps with no room left, and what was changed in the panel.
//
// WHAT IT DOES NOT SAY. "Around" is not "because of". A file read in the same tenth of a second is a
// suspect; tools/hitch_report.py over a CZ_HITCH_LOG, or an A/B, is what convicts it.
//
// WHICH FRAMES. Half as long again as the median of the last 120, and 5 ms longer: what the frame
// graph draws in red, less the jitter of a very fast frame rate. Long frames within a quarter of a
// second are one entry.
//
// Not thread-safe: the panel calls it with its own lock held.
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "shown_frames.h"

namespace HitchList
{
// From the renderer, once a frame. All but `draws` and `gpuNs` count up from the start of the run.
struct Rendered
{
    uint32_t draws = 0;                 // in the frame just finished
    uint64_t textures = 0, textureBytes = 0;
    uint64_t pipelines = 0, pipelineNs = 0;   // built while a draw waited for them
    uint64_t gpuNs = 0;                 // the latest frame the GPU finished
};
void Frame(double ms, const Rendered& drawn);   // ms since the last present call, -1 at first
void Note(const std::string& what);     // something was changed by hand, or the game's state did

struct Hitch
{
    int64_t fromNs = 0, toNs = 0;       // steady_clock: the first long frame's start, the last's end
    float ms = 0, usual = 0;            // the longest of them, and the median then
    int frames = 1;
    LateFrame late = LateFrame::No;     // whose fault the longest was, where that is known
    const char* state = "?";            // the engine's own state name
    bool playing = false;               // that state is play, not a menu or a loading screen
    std::vector<std::string> around;
    bool closed = false;                // no more frames can join it; it is in the log
};
const std::deque<Hitch>& Latest();      // oldest first
void Clear();

// The last frame, and the last second.
struct Scene
{
    uint32_t draws = 0, textures = 0, texturesSecond = 0, readsSecond = 0;
    double textureMbSecond = 0, readMbSecond = 0;
};
Scene Now();
} // namespace HitchList
