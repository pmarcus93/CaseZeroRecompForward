#pragma once
// SHORTER INPUT DELAY: what this port changes about WHEN the title reads the controller.
// docs/input-latency.md has the reasons and the measurements.
struct PPCContext;
#include <cstdint>

// Ahead of the title taking the frame's input out of its queue. `pad` is that controller.
void InputLatency_BeforeTake(PPCContext& ctx, uint8_t* base, uint32_t pad);
