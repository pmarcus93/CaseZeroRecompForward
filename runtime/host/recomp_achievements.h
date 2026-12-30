// The title's achievements, passed on to RecompLauncher (docs/recomplauncher.md, Achievements).
//
// The game decides when one is earned; this only reports it. RecompLauncher shows the
// notification, reads the names and scores from the player's own copy, and keeps the record.
//
// Nothing here runs for a player who does not use that launcher: Start does nothing unless
// RL_SESSION, RECOMPLAUNCHER_DATA or RL_ACH_TEST (the library's test mode) is set, and until
// Start has run every other call returns at once.
#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace RecompAchievements
{
// Before any guest code runs. `folder` holds the record of what was earned; `version` is ours.
void Start(const std::filesystem::path& folder, const char* version);

// The title wrote these (XUserWriteAchievements).
void Earned(const std::vector<uint16_t>& ids);

// The title opened a saved game.
void SaveLoaded();

// Once per frame: reads the launcher's messages, and sends what it was too slow to take.
void Frame();

// Gives what is still waiting a moment (at most 250 ms) to go out.
void Shutdown();
}
