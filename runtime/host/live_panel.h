#pragma once
// THE LIVE TUNING PANEL (F5), for development: change what a run is made of while it runs,
// compare two sets of values in the same scene, and keep sets by name.
//
// It does not exist for a player: without CZ_LIVE_PANEL=1 the key does nothing and nothing
// here runs. docs/live-panel.md is the manual.
//
// WHAT IT REUSES. The settings rows, their ranges, steps and names are the settings menu's own
// (host/settings_menu.h), driven through the same Press(). The numbers come from the input
// delay timer (host/input_timer.h). It is drawn the way the F4 and settings panels are: a list
// of rectangles and the 5x7 font, which the renderer already knows how to put on screen. Why
// that and not Dear ImGui: docs/live-panel.md.
//
// WHAT IT NEVER DOES. A value set here is not written to the player's settings file
// (Settings_Unsaved in host/settings.h) until SAVE TO MY SETTINGS is pressed.
//
// WHO GETS THE INPUT. The keyboard and the mouse belong to the panel while it is open. The
// controller stays with the game, so a value can be changed while playing.
//
// No guest address in here either: another port takes the file as it is.
#include <vector>

#include "settings_menu.h"

namespace LivePanel
{
bool Enabled();                  // CZ_LIVE_PANEL=1, read once
void Start();                    // once, before the window loop, with the settings loaded
bool Open();

// The window thread.
enum class Key { Toggle, Swap, Up, Down, Left, Right, Enter, Escape, Backspace, Text };
void Press(Key key, char text = 0);
enum class Mouse { Move, Click, Wheel };
void Pointer(int x, int y, Mouse what, int notches = 0);    // on the 1280x720 canvas

// The renderer thread. The first rectangle is the whole panel; empty = nothing to show.
std::vector<SettingsMenu::Fill> Draw();
void Frame(double ms);           // one present interval
} // namespace LivePanel
