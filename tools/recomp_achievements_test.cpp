// The check of runtime/host/recomp_achievements.*: what is RecompLauncher told, and is an
// achievement the title writes again after a restart told apart from a new one? Each case is one
// run of the game, read back from the library's own test log. Exit 1 = a prediction failed.
#include "recomp_achievements.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>

namespace fs = std::filesystem;
namespace RA = RecompAchievements;

namespace
{
int g_failed = 0;
fs::path g_dir;

void Env(const char* name, const std::string& value)
{
#ifdef _WIN32
    _putenv_s(name, value.c_str());
#else
    value.empty() ? unsetenv(name) : setenv(name, value.c_str(), 1);
#endif
}

void Check(const char* what, bool ok)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    g_failed += !ok;
}

std::string Read(const fs::path& path)
{
    std::ostringstream text;
    text << std::ifstream(path).rdbuf();
    return text.str();
}

std::string Session(const std::function<void()>& play)
{
    RA::Start(g_dir, "1.0.0");
    play();
    RA::Frame();
    RA::Shutdown();
    return Read(g_dir / "log.txt");
}

bool Has(const std::string& log, const char* line) { return log.find(line) != std::string::npos; }
} // namespace

int main()
{
    g_dir = fs::temp_directory_path() / "cz_recomp_achievements_test";
    fs::remove_all(g_dir);
    fs::create_directories(g_dir);
    for (const char* name : { "RL_SESSION", "RECOMPLAUNCHER_DATA", "RL_ACH_TEST", "CZ_DEBUG_MENU",
                              "CZ_DEBUG_FLAGS", "CZ_LIVE_PANEL", "CZ_AUTOCHUCK", "CZ_FAKE_PRESS_SEQ" })
        Env(name, "");
    Env("RL_ACH_TEST_LOG", (g_dir / "log.txt").string());

    Session([] { RA::Earned({ 66 }); });
    Check("without the launcher nothing is written", fs::is_empty(g_dir));

    Env("RL_ACH_TEST", "1");
    std::string log = Session([] { RA::Earned({ 66, 71 }); });
    Check("a new one is told as new", Has(log, "Native achievement 66\n") && Has(log, "Native achievement 71\n"));
    Check("and kept", Read(g_dir / "recomp_achievements.txt") == "66\n71\n");

    log = Session([] {
        RA::SaveLoaded();
        RA::Earned({ 66 });
        RA::Earned({ 67 });
    });
    Check("the load is told", Has(log, "Save loaded"));
    Check("one the title repeats after a load is never told as new", !Has(log, "Native achievement 66\n"));
    Check("a new one after a load is", Has(log, "Native achievement 67\n"));
    Check("each is kept once", Read(g_dir / "recomp_achievements.txt") == "66\n71\n67\n");

    log = Session([] { RA::Earned({ 66 }); });
    Check("earned again in a new game, it is told as new", Has(log, "Native achievement 66\n"));
    Check("a normal session is not Casual", !Has(log, "count as Casual (debug)"));

    Env("CZ_DEBUG_MENU", "1");
    Check("one with the debug menu is", Has(Session([] {}), "count as Casual (debug)"));

    fs::remove_all(g_dir);
    return g_failed ? 1 : 0;
}
