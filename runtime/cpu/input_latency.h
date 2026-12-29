#pragma once
// SHORTER INPUT DELAY: what this port changes about WHEN the title reads the controller.
// docs/input-latency.md has the reasons and the measurements.
struct PPCContext;
#include <cstdint>

// Before and after the title's stick camera update. `cam` is its camera object.
struct CameraAngles { float yaw, pitch; };
CameraAngles InputLatency_BeforeCamera(uint8_t* base, uint32_t cam);
void InputLatency_AfterCamera(uint8_t* base, uint32_t cam, CameraAngles before);

// Ahead of the title taking the frame's input out of its queue. `pad` is that controller.
void InputLatency_BeforeTake(PPCContext& ctx, uint8_t* base, uint32_t pad);

// After the title made the frame's input the one the game reads.
void InputLatency_AfterPublish(uint8_t* base, uint32_t pad);

// Around the title's conversion of one sample (sub_828070E0), which `convert` is.
void InputLatency_Convert(PPCContext& ctx, uint8_t* base, void (*convert)(PPCContext&, uint8_t*));
