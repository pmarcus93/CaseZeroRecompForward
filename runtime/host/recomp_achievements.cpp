#include "recomp_achievements.h"

#include <rl_achievements.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <set>

namespace
{
// Its id in RecompLauncher's catalogue.
constexpr const char* kGameId = "casezerorecompforward";

std::atomic<bool> g_on{ false };
std::mutex g_mutex; // the library is called from the title's threads and from its frame
std::filesystem::path g_file;

// WHY WE KEEP A RECORD. The title remembers what it has written only until it exits
// (sub_825C3EB8 looks in the list that sub_825C3F80 fills). After a restart it writes an old
// achievement again, whenever it next checks the condition: "100 zombies" may be at the next
// zombie, long after the save was loaded. The launcher takes an unlock for an old one only in the
// first ten seconds after a load, so later than that it would count as earned now, for its
// leaderboards too.
std::set<uint16_t> g_earned;
bool g_saveLoaded = false;

bool Set(const char* name)
{
    const char* value = std::getenv(name);
    return value && *value;
}
} // namespace

void RecompAchievements::Start(const std::filesystem::path& folder, const char* version)
{
    if (g_on || !(Set("RL_SESSION") || Set("RECOMPLAUNCHER_DATA") || Set("RL_ACH_TEST")))
        return;

    std::lock_guard lock(g_mutex);
    g_file = folder / "recomp_achievements.txt";
    g_earned.clear();
    g_saveLoaded = false;
    std::ifstream file(g_file);
    for (unsigned id; file >> id;)
        if (id <= 0xFFFF)
            g_earned.insert(uint16_t(id));

    rl_ach_set_info(kGameId, version);
    const bool connected = rl_ach_init("x360", nullptr, nullptr) != 0;
    fprintf(stderr, "[achievements] RecompLauncher: %s, %zu earned before\n",
            connected ? "connected" : "not connected", g_earned.size());

    // What a session without a connection earned reaches the launcher here. It keeps each one once.
    for (const uint16_t id : g_earned)
        rl_ach_native_earlier(id);

    // Tools that can hand the player an achievement. Their unlocks stay off the leaderboards.
    for (const char* name : { "CZ_DEBUG_MENU", "CZ_DEBUG_FLAGS", "CZ_LIVE_PANEL", "CZ_AUTOCHUCK",
                              "CZ_FAKE_PRESS_SEQ" })
        if (Set(name))
        {
            rl_ach_casual("debug");
            break;
        }
    g_on = true;
}

void RecompAchievements::Earned(const std::vector<uint16_t>& ids)
{
    if (!g_on)
        return;
    std::lock_guard lock(g_mutex);
    for (const uint16_t id : ids)
    {
        const bool first = g_earned.insert(id).second;
        // A known one after a load is the title repeating itself. Without a load this is a new
        // game, and the player earned it again.
        if (!first && g_saveLoaded)
            rl_ach_native_earlier(id);
        else
            rl_ach_native(id);
        if (first && !(std::ofstream(g_file, std::ios::app) << id << '\n'))
            fprintf(stderr, "[achievements] cannot write %s\n", g_file.string().c_str());
    }
}

void RecompAchievements::SaveLoaded()
{
    if (!g_on)
        return;
    std::lock_guard lock(g_mutex);
    g_saveLoaded = true;
    rl_ach_save_loaded();
}

void RecompAchievements::Frame()
{
    if (!g_on)
        return;
    std::lock_guard lock(g_mutex);
    rl_ach_frame();
}

void RecompAchievements::Shutdown()
{
    if (!g_on.exchange(false))
        return;
    std::lock_guard lock(g_mutex);
    rl_ach_shutdown();
}
