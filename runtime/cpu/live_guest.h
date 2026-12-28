#pragma once
// WHAT THE LIVE TUNING PANEL (host/live_panel.h) CAN REACH INSIDE THE GAME. The panel itself holds
// no guest address; they are all behind these calls, so another port replaces what implements them:
// debug_tunables.cpp (switches, time), input_latency.cpp (the camera), heap_watch.cpp (memory).
#include <cstdint>
#include <string>
#include <vector>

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

// THE TITLE'S HEAPS, all carved at boot from one fixed block. Asking wakes a sample, taken about
// once a second by whichever of the title's threads allocates next: empty until the first.
struct Heap
{
    uint32_t number = 0;
    std::string name;
    uint32_t size = 0, free = 0, largest = 0;   // bytes; `largest` = the biggest single free piece
    uint32_t lowest = 0, highest = 0;           // the least and most `free` since sampling began
};
std::vector<Heap> Heaps();
} // namespace LiveGuest
