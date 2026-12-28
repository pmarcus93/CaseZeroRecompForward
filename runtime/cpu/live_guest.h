#pragma once
// WHAT THE LIVE TUNING PANEL (host/live_panel.h) CAN REACH INSIDE THE GAME. The panel itself holds
// no guest address; they are all behind these calls, so another port replaces what implements them:
// debug_tunables.cpp (switches, time), input_latency.cpp (the camera), heap_watch.cpp (memory),
// live_values.cpp (named values).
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

// The title's own named values: numbers and flags its objects read from text files, live. `id` is
// good only together with the name, and only until the object goes.
struct Value
{
    enum Kind { Decimal, Whole, Flag };
    uint32_t id = 0;
    std::string name;           // not one of a kind: every item has a value of the same name
    Kind kind = Decimal;
    double now = 0;
    bool tried = false;         // seen to act at once when changed
    bool changed = false;       // by SetValue; `before` is what it was
    double before = 0;
};
// Those whose name holds `text`, by name; with no text, the tried and the changed.
std::vector<Value> FindValues(const std::string& text);
bool SetValue(uint32_t id, const std::string& name, double v);   // false: it is gone
void ValuesTick();                                               // CZ_LIVE_VALUES, once a frame
} // namespace LiveGuest
