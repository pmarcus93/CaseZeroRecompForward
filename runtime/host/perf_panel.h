#pragma once
// THE PERFORMANCE PANEL (F6, the settings menu's PERFORMANCE PANEL row, or CZ_PACING_GRAPH=1):
// how evenly the frames reach the screen, and what each part of the machine spends on them.
//
// For players too, unlike the live tuning panel (host/live_panel.h), but drawn the same way: a Dear
// ImGui window over the finished frame (gpu/imgui_layer.h). It takes no input. The samples and
// whether it is shown are host/pacing_graph.h's, the readings host/perf_stats.h's.
// docs/instruments.md says how to read it.
namespace PerfPanel
{
// The thread that draws, between NewFrame and Render. `scale` is the windows' own. The left corners
// start `left` pixels in: the settings menu is there while it is open.
void Build(float scale, float left = 0);
// How far down it reaches from the top right corner, 0 when it is not there: for whatever else
// wants that corner.
float TopRightEnd();
} // namespace PerfPanel
