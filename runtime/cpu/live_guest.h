#pragma once
// WHAT THE LIVE TUNING PANEL (host/live_panel.h) CAN REACH INSIDE THE GAME. The panel itself holds
// no guest address; they are all behind these calls, so another port replaces what implements them:
// debug_tunables.cpp (switches, time), input_latency.cpp (the camera).
#include <cstdint>
#include <string>

namespace LiveGuest
{
// The title's own debug switches: bytes that its loader leaves at 0 and its code tests as it runs.
struct Switch { const char* group; const char* name; };
int Switches();
Switch SwitchAt(int i);
bool SwitchOn(int i);
void SetSwitch(int i, bool on);

// The hour the LIGHTING uses. Held, it stands still; the mission clock runs on either way.
bool HourHeld();
float HeldHour();
void HoldHour(float hour);
void ReleaseHour();
std::string MissionClock();          // "day 0  07:03:00", or "unreadable" with no level running

// How fast the picture turns to where the stick aims it: 1 = the title's own (or QUICK CAMERA's).
float CameraFollow();
void SetCameraFollow(float times);
} // namespace LiveGuest
