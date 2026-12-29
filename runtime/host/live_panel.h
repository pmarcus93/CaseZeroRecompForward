#pragma once
// THE LIVE TUNING PANEL (F5), for development: change what a run is made of while it runs,
// compare two sets of values in the same scene, and keep sets by name.
//
// It does not exist for a player: without CZ_LIVE_PANEL=1 the key does nothing and nothing
// here runs. docs/live-panel.md is the manual.
//
// WHAT IT REUSES. The settings rows' ranges, steps and values are the settings menu's own
// (host/settings_menu.h). The numbers come from the input delay timer (host/input_timer.h). The
// windows are Dear ImGui's (host/dear_imgui.h), drawn over the frame by gpu/imgui_layer.h.
//
// WHAT IT NEVER DOES. A value set here is not written to the player's settings file
// (Settings_Unsaved in host/settings.h) until "Save to my settings" is pressed.
//
// WHO GETS THE INPUT. The keyboard and the mouse belong to the panel while it is open. The
// controller stays with the game, so a value can be changed while playing; only a PlayStation
// pad's touchpad, which the game does not know, is the panel's (LivePanelTouchpad, window.cpp).
//
// No guest address in here either: another port takes the file as it is.
#include <string>

#include "hitch_list.h"

namespace czimgui { struct ImGuiIO; }

namespace LivePanel
{
bool Enabled();                  // CZ_LIVE_PANEL=1, read once
void Start();                    // once, before the first frame, with the settings loaded
bool Open();

// The window thread. It only queues: Dear ImGui belongs to the thread that draws.
void Toggle();
void SwapSides();
struct Input
{
    enum Kind { Move, Button, Wheel, Key, Text } kind = Move;
    float x = 0, y = 0;          // Move: 0..1 across the window. Wheel: notches
    int code = 0;                // Button: 0 left, 1 right, 2 middle. Key: a USB (= SDL) scancode
    bool down = false;
    std::string text;            // UTF-8
    bool drawn = false;          // Move: no system pointer follows it, so the panel draws one
};
void Feed(Input in);
bool WantsText();                // a text box has the keyboard

// The thread that draws.
bool Visible();                  // there is something to draw this frame
std::string LayoutPath();        // where the windows' places are kept
void TakeInput(czimgui::ImGuiIO& io);
void Build(float scale);         // between NewFrame and Render
void Frame(double ms, const HitchList::Rendered& drawn);   // one present interval, and its frame
} // namespace LivePanel
