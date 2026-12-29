#pragma once
// WHEN EACH FRAME REALLY REACHED THE SCREEN, AND WHOSE FAULT A LATE ONE IS. For macOS and iPadOS,
// where MoltenVK is the only source of display times and two things about it mislead.
//
// 1. VK_KHR_present_wait is not a display time there: it ends when the GPU has finished. A frame
//    that was ready in time and shown a refresh late looked perfect on the panels, which is
//    exactly the drop a player sees at 75 fps on a 75 Hz screen (docs/present-pacing.md, section 10).
// 2. VK_GOOGLE_display_timing has the real time, Metal's own `presentedTime`, but only when Metal
//    gives one. When it does not, MoltenVK silently puts in the time its callback ran.
//
// REAL OR NOT is told from the times alone. A screen shows frames on its refreshes, so real times
// lie whole refreshes apart to well under a microsecond, and callback times do not. A run of
// frames has to be on that grid before any is believed, and one off it ends the belief. A screen
// with a variable refresh rate has no grid, so its times are never believed: that loses a
// measurement, where believing a made-up one would show a flat line over a stutter.
//
// WHOSE FAULT. A frame has to be finished some time before its refresh, more in a window or when
// macOS draws the screen itself. How long is learnt from the frames that made it. One that had
// that and still came late was dropped by the system (Screen). If not, the larger delay names
// the cause: the present call behind its schedule (Game: the title or our renderer's thread) or
// the GPU slower than usual (Gpu). It is also the GPU when each of the frames before
// took it longer than a frame lasts, since the renderer then waits for it and calls late.
//
// No Vulkan and no Apple call in here: tools/shown_frames_test.cpp checks it, and replays a
// CZ_VK_PACE_TRACE file through it.
#include <cstdint>

enum class LateFrame : uint8_t
{
    No,
    Game,
    Gpu,
    Screen,
};
const char* LateFrame_Text(LateFrame late);   // "" for No

class ShownFrames
{
public:
    struct Frame
    {
        uint32_t id = 0;                                // consecutive presents, consecutive ids
        uint64_t callNs = 0, doneNs = 0, shownNs = 0;   // one clock; doneNs 0 = not known
    };
    struct Result
    {
        bool real = false;      // `ms` and `late` mean something
        double ms = 0;          // since the frame before it was shown
        LateFrame late = LateFrame::No;
    };
    Result Next(const Frame& frame, uint64_t refreshNs);
    void Reset() { *this = {}; }

private:
    static constexpr int kKept = 64;
    Frame m_last[4];            // newest first
    int m_lasts = 0;
    int m_onGrid = 0;           // frames in a row that were whole refreshes apart
    int m_held[kKept] = {};     // refreshes each of the last ones stayed up for
    int64_t m_work[kKept] = {}; // present call to GPU done
    int64_t m_spare[kKept] = {};// GPU done to shown, frames that were on time
    uint32_t m_count = 0, m_spares = 0;
};
