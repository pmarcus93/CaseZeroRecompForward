// The frame pacing samples, and whether the performance panel that draws them is shown
// (host/perf_panel.h). The live tuning panel's graph reads the same samples.
//
// A sample is the interval between consecutive frames as the DISPLAY showed them.
//
// WHY DISPLAY TIMES AND NOT PRESENT CALLS. Capped at 60 fps on a 144 Hz panel the game
// calls present every 16.7 ms like clockwork, and FIFO shows those frames for 2, 3, 2, 3
// refreshes (13.9 / 20.8 ms): judder. A graph of present CALLS would be a flat line over
// exactly the defect it exists to show. So the samples come from VK_KHR_present_wait (the
// moment a present completed on the display, gpu/vk_renderer.cpp's waiter thread). Where
// the device has no present_wait the graph falls back to present-call intervals and says
// so, so it is never mistaken for the display's. On macOS and iPadOS present_wait ends when the
// GPU does, so there the samples are Metal's own display times (host/shown_frames.h).
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "settings.h"
#include "shown_frames.h"

namespace PacingGraph
{

enum class Source
{
    Cpu,       // interval between present calls
    Display,   // interval between the times the display showed them
};

// Record one frame interval in milliseconds. Any thread. `atNs` is when the frame ended
// (steady_clock), 0 = now; `late` is whose fault a late one is, where that is known.
void AddSample(double ms, Source src, int64_t atNs = 0, LateFrame late = LateFrame::No);

// The samples of the last seconds, oldest first, and which source they came from: the display's
// whenever they are flowing.
struct Sample
{
    int64_t atNs;     // steady_clock, when the frame ended
    float ms;
    LateFrame late = LateFrame::No;
};
Source Recent(double seconds, std::vector<Sample>& out);
// The same by count, for the performance panel: the last `most` intervals in ms, oldest first.
// `late` counts them by cause, indexed by LateFrame.
Source Last(size_t most, std::vector<float>& out, int (&late)[4]);

// CZ_PACING_LOG=<file>: the same samples the graph is fed, one line each, so a run can be
// judged offline with the graph's own rules (tools/title_bench.py reads it). Free when
// the variable is unset: one null-pointer check per call. Lines, space-separated:
//   P t_ms frame present_id draws cpu_ms refresh_hz cap_fps state
//       a present call (render thread). cpu_ms is the interval since the previous
//       present call, -1 on the first; present_id is 0 when present_wait is off.
//   D t_ms present_id ms
//       that present reaching the display (present_wait waiter; on Apple systems Metal's time,
//       reported some frames later): ms is the interval the graph plots.
//   X t_ms present_id
//       the wait for that present timed out or failed: the interval chain restarts, and
//       the next D line's interval is measured from a later present.
// t_ms is a steady clock in milliseconds since the log opened. State is the engine's own
// state name (SpeedrunBlock_StateName), "?" when it is not known.
void LogPresent(uint64_t frame, uint64_t presentId, uint32_t draws, double cpuMs,
                int refreshHz, double capFps, const char* state);
void LogDisplay(uint64_t presentId, double ms);
void LogDisplayReset(uint64_t presentId);

// How much of the performance panel is shown, and F6's step to the next (kPerfPanelOrder).
CzPerfPanel Shown();
void Show(CzPerfPanel shown);
void Next();
inline bool Visible() { return Shown() != CzPerfPanel::Off; }

}   // namespace PacingGraph
