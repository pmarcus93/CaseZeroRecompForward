// Checks runtime/host/settings_menu*.cpp, the rows shared by the launcher and the in-game
// settings panel, without a window.
//
// WHY THIS EXISTS. Every fault this menu has had was one nobody saw on their own screen:
// a French line cut off at the window's edge, a thirteenth row that pushed the panel off
// the overlay's 720 lines on macOS, a step in one menu that the other one undid. The
// layout is plain data, so all of it can be laid out here: each tab, in the four languages,
// for keys and for a pad, with every row selected and every tag showing.
//
// Build: the CMake target settings_menu_test (needs neither SDL nor Vulkan).
// Exit 1 if any prediction failed. `--dump DIR` also writes the pictures: PPM files, and SVG for
// the in-game menu (its font is named, so install thirdparty/barlow or the text looks wrong).

#include "menu_font.h"
#include "refresh_caps.h"
#include "settings.h"
#include "settings_menu.h"
#include "ui_strings.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

using namespace SettingsMenu;
namespace fs = std::filesystem;

static int g_fail = 0;

static void Check(bool ok, const std::string& what)
{
    std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    g_fail += !ok;
}

static void Env(const char* name, const char* value)
{
#if defined(_WIN32)
    _putenv_s(name, value ? value : "");
#else
    value ? setenv(name, value, 1) : unsetenv(name);
#endif
}

static std::string ReadAll(const fs::path& p)
{
    std::ifstream f(p, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

static fs::path g_file;

// Start from the defaults with these lines changed. A load keeps the current value of any
// key the file leaves out, so the defaults are written out in full.
static void Load(const std::string& lines)
{
    const CzSettingsDefaults d = Settings_Defaults();
    std::ofstream(g_file, std::ios::binary)
        << "display_mode=" << int(d.displayMode) << "\nres_w=" << d.resW << "\nres_h=" << d.resH
        << "\nvsync=" << d.vsync << "\nshadow_tier=" << d.shadowTier << "\nmsaa=" << d.msaa
        << "\nfps_cap=" << d.fpsCap << "\nfov=" << d.fov << "\nrt_shadows=0\nexposure_x10="
        << d.exposureX10 << "\ncrowd_lod_x10=" << d.crowdLodX10 << "\nworld_lod_x10="
        << d.worldLodX10 << "\nshadow_bias_x100=" << d.shadowBiasX100 << "\nmetalfx="
        << d.metalfx << "\nmouse_sens=" << d.mouseSens << "\nquick_camera=" << d.quickCamera << "\nlanguage=" << d.language
        << "\nskip_intro_logos=" << d.skipIntroLogos << "\ncontroller_layout="
        << int(d.padLayout) << "\nperf_panel=" << d.perfPanel << "\nperf_panel_corner="
        << int(d.perfPanelCorner) << "\nperf_panel_wide=" << d.perfPanelWide << "\nperf_panel_opacity=" << d.perfPanelOpacity
        << "\nmetal_hud=" << d.metalHud << "\n" << lines;
    Settings_Load(g_file.string());
}

static bool Saved(const std::string& line)
{
    const std::string all = "\n" + ReadAll(g_file);
    return all.find("\n" + line + "\n") != std::string::npos ||
           all.find("\n" + line + "\r\n") != std::string::npos;
}

static Machine Screen(uint32_t w, uint32_t h, bool inGame)
{
    Machine m;
    m.inGame = inGame;
    m.screenW = w;
    m.screenH = h;
    for (int i = 0; i < kStandardResCount; ++i)
        if (kStandardRes[i][0] <= w && kStandardRes[i][1] <= h)
            m.sizes.emplace_back(kStandardRes[i][0], kStandardRes[i][1]);
    m.refreshNs = 1'000'000'000ull / 144;
    if (inGame)
    {
        Settings_InternalRes(m.runningW, m.runningH);
        Settings_FitInternalRes(m.runningW, m.runningH, w, h);
        m.runningMsaa = std::max(1, Settings_Msaa());
    }
    return m;
}

static Cursor At(Row r, const Machine& m)
{
    Cursor c;
    for (int t = 0; t < int(Tab::Count); ++t)
    {
        const auto rows = Rows(Tab(t), m);
        for (int i = 0; i < int(rows.size()); ++i)
            if (rows[size_t(i)] == r)
            {
                c.tab = Tab(t);
                c.row = i;
            }
    }
    return c;
}

static std::string Value(Row r, const Machine& m, const Cursor& c = {}) { return Look(r, m, c).value; }

static bool Has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

static void Resolution()
{
    std::printf("Resolution\n");
    auto fit = [](uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) {
        Settings_FitInternalRes(w, h, sw, sh);
        return std::to_string(w) + "x" + std::to_string(h);
    };
    Check(fit(3840, 2160, 1920, 1080) == "1920x1080", "4K on a 1080p screen runs at 1080p");
    Check(fit(2560, 1080, 1920, 1080) == "1920x1080", "21:9 on a 16:9 screen takes the screen");
    Check(fit(1600, 900, 1920, 1080) == "1600x900", "a size that fits is left alone");
    Check(fit(1920, 1080, 1280, 1024) == "1280x800", "a 5:4 screen gets the largest standard size");
    Check(fit(1920, 1080, 1024, 600) == "1280x720", "720p is the floor");
    Check(fit(3840, 2160, 0, 0) == "3840x2160", "an unknown screen changes nothing");

    Load("res_w=3840\nres_h=2160\n");
    for (const bool inGame : { false, true })
    {
        const Machine m = Screen(1920, 1080, inGame);
        const View v = Look(Row::Resolution, m, {});
        Check(v.value == "1920 × 1080" && !v.tag && !v.canRight,
              std::string(inGame ? "panel" : "launcher") + ": the row says what runs, " + v.value);
    }
    Check(Saved("res_w=3840"), "and the file keeps the saved size");

    Load("res_w=1920\nres_h=1080\n");
    const Machine m = Screen(2560, 1440, true);
    Cursor c = At(Row::Resolution, m);
    Outcome o = Press(kRight, m, c);
    View v = Look(Row::Resolution, m, c);
    Check(o.changed == Row::Count && v.value == "2560 × 1080" && v.tag && Saved("res_w=1920"),
          "a step in game only shows the next size");
    Check(Has(v.help, "Enter") && Has(v.detail, "Now running 1920 × 1080"), v.help + " / " + v.detail);
    o = Press(kA, m, c);
    Check(o.applyW == 2560 && o.applyH == 1080 && !c.pendingW && Saved("res_w=2560"),
          "Enter applies and saves it");
    Press(kLeft, m, c);
    o = Press(kX, m, c);
    Check(o.applyW == 1920 && Saved("res_w=1920"), "X still does too");
    Press(kRight, m, c);
    Press(kLeft, m, c);
    Check(!c.pendingW, "stepping back to the running size leaves nothing to apply");
    o = Press(kX, m, c);
    Check(!o.applyW, "and X then does nothing");
    Press(kRight, m, c);
    Press(kDown, m, c);
    o = Press(kA, m, c);
    Check(o.changed == Row::DisplayMode && c.pendingW, "Enter on another row leaves it waiting");
    SetPanelCursor(c);
    Settings_SetOverlayVisible(false);
    Check(!PanelCursor().pendingW && Saved("res_w=1920"), "closing discards it");

    Load("res_w=1700\nres_h=900\n");
    c = At(Row::Resolution, m);
    Press(kRight, m, c);
    Check(Value(Row::Resolution, m, c) == "1680 × 1050",
          "a size not in the list steps to its neighbour, not to the first entry");
}

static void Values()
{
    std::printf("Values\n");
    Load("fov=30\n");
    Machine m = Screen(1920, 1080, false);
    Cursor c = At(Row::FieldOfView, m);
    Press(kRight, m, c);
    Check(Settings_Fov() == 30 && !Look(Row::FieldOfView, m, c).canRight,
          "launcher: right at +30 stays +30");
    Press(kLeft, m, c);
    Check(Settings_Fov() == 29 && Value(Row::FieldOfView, m) == "+29", "launcher: left is one degree");

    Load("exposure_x10=25\n");
    c = At(Row::Brightness, m);
    Check(Value(Row::Brightness, m) == "6", "exposure_x10=25 reads BRIGHTNESS 6");
    Press(kRight, m, c);
    Check(Saved("exposure_x10=20") && Value(Row::Brightness, m) == "7", "right is brighter: 20, 7");
    for (int i = 0; i < 20; ++i)
        Press(kRight, m, c);
    Check(Saved("exposure_x10=10") && Value(Row::Brightness, m) == "9", "it stops at 9");
    for (int i = 0; i < 20; ++i)
        Press(kLeft, m, c);
    Check(Saved("exposure_x10=50") && Value(Row::Brightness, m) == "1", "and at 1");
    Outcome o = Press(kY, m, c);
    Check(o.changed == Row::Brightness && Saved("exposure_x10=25"), "reset puts back the default");

    Load("fov=30\nworld_lod_x10=40\n");
    const Machine panel = Screen(1920, 1080, true);
    for (const Row r : { Row::FieldOfView, Row::WorldDetail })
    {
        c = At(r, panel);
        const std::string top = Value(r, panel);
        o = Press(kA, panel, c);
        Check(o.changed == Row::Count && Value(r, panel) == top,
              std::string(RowName(r)) + ": Enter at the top stays at " + top);
    }

    Load("fps_cap=60\n");
    Check(Value(Row::FrameCap, m) == "48", "a cap saved as 60 reads 48 on 144 Hz");

    // The performance panel's own rows: only while there is a panel.
    Load("");
    c = At(Row::PerfPanelCorner, m);
    Check(Press(kRight, m, c).changed == Row::Count && Press(kY, m, c).changed == Row::Count &&
              Look(Row::PerfPanelCorner, m, c).idle && Saved("perf_panel_corner=0"),
          "with the performance panel off its options are grey and do nothing");
    Env("CZ_PACING_GRAPH", "1");
    Check(!Look(Row::PerfPanelCorner, m, c).idle, "CZ_PACING_GRAPH counts as on");
    Env("CZ_PACING_GRAPH", nullptr);
    Load("perf_panel=1\n");
    Check(Value(Row::PerfPanelCorner, m) == "Top left" && Value(Row::PerfPanelOpacity, m) == "100%",
          "the performance panel starts where it always was, solid");
    c = At(Row::PerfPanelOpacity, m);
    Press(kLeft, m, c);
    Check(Saved("perf_panel_opacity=70"), "one step down is 70%");
    Press(kLeft, m, c);
    Press(kLeft, m, c);
    Check(Saved("perf_panel_opacity=50"), "then 50%, where it stops");
    c = At(Row::PerfPanelCorner, m);
    Press(kLeft, m, c);
    Check(Saved("perf_panel_corner=3") && Value(Row::PerfPanelCorner, m) == "Bottom right",
          "the corners go round");
    c = At(Row::PerfPanelLayout, m);
    Check(Value(Row::PerfPanelLayout, m) == "Vertical" && (Press(kRight, m, c), true) &&
              Saved("perf_panel_wide=1") && Value(Row::PerfPanelLayout, m) == "Horizontal",
          "and its parts go side by side");
    Load("perf_panel_opacity=60\n");
    Check(Settings_PerfPanelOpacity() == 100, "an opacity the menu does not have is refused");

    // Apple's overlay: a row on a Mac only, and the system's when its own variable is set.
    Load("");
    Check(Selected(m, At(Row::MetalHud, m)) != Row::MetalHud,
          "no metal overlay row where there is no Metal");
    m.metalHud = true;
    c = At(Row::MetalHud, m);
    Press(kRight, m, c);
    Check(Saved("metal_hud=1") && Value(Row::MetalHud, m) == "On", "the metal overlay is saved");
    Env("MTL_HUD_ENABLED", "1");
    Check(Press(kRight, m, c).changed == Row::Count && Saved("metal_hud=1"),
          "MTL_HUD_ENABLED locks the metal overlay row");
    Env("MTL_HUD_ENABLED", nullptr);
    m.metalHud = false;

    // Every row, both directions, as far as it goes and one more.
    Load("");
    m = Screen(2560, 1440, false);
    for (int r = 0; r < int(Row::Count); ++r)
    {
        const Row row = Row(r);
        if (row == Row::MetalFx)
            m.metalFx = true;
        if (row == Row::MetalHud)
            m.metalHud = true;
        if (row > Row::PerfPanel)
            Settings_SetPerfPanel(true);   // its options move only while it is on
        c = At(row, m);
        const std::string before = Value(row, m, c);
        bool honest = true;
        std::set<std::string> seen;
        for (const uint32_t b : { kRight, kLeft })
            for (int i = 0; i < 60; ++i)
            {
                const View was = Look(row, m, c);
                Press(b, m, c);
                const bool moved = Value(row, m, c) != was.value;
                honest &= moved == (b == kRight ? was.canRight : was.canLeft);
                seen.insert(Value(row, m, c));
            }
        Check(honest && seen.size() > 1, std::string(RowName(row)) + ": an arrow shows exactly when "
              "it leads somewhere (" + std::to_string(seen.size()) + " values)");
        Press(kY, m, c);
        Check(Value(row, m, c) == before && Has(Look(row, m, c).detail, before.c_str()),
              std::string(RowName(row)) + ": reset returns to " + before);
    }

    // A player's own file comes back byte for byte.
    Load("display_mode=1\nres_w=2560\nres_h=1080\nvsync=1\nshadow_tier=1\nmsaa=4\nfps_cap=75\n"
         "fov=-3\nexposure_x10=10\ncrowd_lod_x10=5\nworld_lod_x10=15\nshadow_bias_x100=100\n"
         "mouse_sens=8\nlanguage=5\nskip_intro_logos=1\nmetalfx=1\nperf_panel_corner=3\n"
         "perf_panel_wide=1\nperf_panel_opacity=50\n");
    Settings_Save();
    const std::string once = ReadAll(g_file);
    for (int t = 0; t < 3; ++t)
        for (int i = Cursor::kOnTabs; i < kLauncherRows; ++i)
        {
            Cursor k;
            k.tab = Tab(t);
            k.row = i;
            DrawPanel(Screen(2560, 1080, true), k, 1280, 720);
            DrawMenu(Screen(2560, 1080, true), k, 1280, 720);
        }
    Settings_Save();
    Check(once == ReadAll(g_file) && Saved("exposure_x10=10") && Saved("fov=-3"),
          "looking at every row changes nothing in the file");
}

static void Pins()
{
    std::printf("Pinned rows\n");
    Load("fps_cap=30\n");
    const Machine m = Screen(1920, 1080, true);
    Cursor c = At(Row::FrameCap, m);
    Env("CZ_FPS_CAP", "60");
    const Outcome o = Press(kRight, m, c);
    const View v = Look(Row::FrameCap, m, c);
    Check(o.changed == Row::Count && Settings_FpsCap() == 30, "CZ_FPS_CAP: a step is refused");
    Check(v.value.empty() && v.tag && v.detail == "Locked by CZ_FPS_CAP=60" && !v.canLeft &&
          !v.canRight, v.detail);
    Env("CZ_FPS_CAP", nullptr);
    Check(Look(Row::FrameCap, m, c).tag == nullptr, "and it is free again without it");
    Env("CZ_NO_GAME_FOV", "1");
    Check(Look(Row::FieldOfView, m, c).tag != nullptr, "CZ_NO_GAME_FOV locks FIELD OF VIEW");
    Env("CZ_NO_GAME_FOV", nullptr);
    Env("CZ_VK_RES", "banana");
    Check(Look(Row::Resolution, m, c).tag == nullptr, "a value the renderer ignores locks nothing");
    Env("CZ_VK_RES", nullptr);
}

static void NextLaunch()
{
    std::printf("Next launch\n");
    Load("msaa=2\nlanguage=1\nskip_intro_logos=0\n");
    const Machine m = Screen(1920, 1080, true);
    for (const Row r : { Row::Msaa, Row::Subtitles, Row::SkipIntroLogos })
    {
        Load("msaa=2\nlanguage=1\nskip_intro_logos=0\n");
        Cursor c = At(r, m);
        const bool quiet = !Look(r, m, c).tag;
        Press(kRight, m, c);
        Check(quiet && Look(r, m, c).tag, std::string(RowName(r)) + ": tagged once it differs");
    }
    Load("msaa=2\n");
    Cursor c = At(Row::Msaa, m);
    Press(kRight, m, c);
    Check(Has(Look(Row::Msaa, m, c).detail, "Now running 2x"), Look(Row::Msaa, m, c).detail);
}

// Hold a button for `ms` with polls 5 ms apart, the way the title polls its pad.
static int Hold(Row row, uint32_t button, int ms)
{
    const Machine m = Screen(2560, 1440, true);
    Cursor c = At(row, m);
    Repeater keys(50);
    int steps = 0;
    for (int t = 1000; t < 1000 + ms; t += 5)
        if (const uint32_t b = keys.Update(button, uint64_t(t), Repeats(Selected(m, c), m)))
            steps += Press(b, m, c).changed != Row::Count;
    return steps;
}

static void Holding()
{
    std::printf("Held keys\n");
    Load("");
    Check(Hold(Row::FieldOfView, kRight, 100) == 1, "a tap on FIELD OF VIEW is one degree");
    Load("");
    const int n = Hold(Row::FieldOfView, kRight, 2000);
    Check(n >= 10, "two seconds is " + std::to_string(n) + " degrees");
    Load("");
    Check(Hold(Row::DisplayMode, kRight, 2000) == 1, "DISPLAY MODE steps once however long it is held");
    Load("");
    Check(Hold(Row::FieldOfView, kA, 2000) == 1, "Enter does not repeat");
    Load("");
    Check(Hold(Row::Resolution, kDown | kRight, 2000) == 0, "a diagonal moves, and changes nothing");

    Repeater keys(50);
    keys.Swallow();
    int fired = 0;
    for (int t = 0; t < 2000; t += 5)
        fired += keys.Update(kA | kRight, uint64_t(t), true) != 0;
    Check(!fired, "what was held when the panel opened does nothing");
    keys.Update(0, 2000, true);
    Check(keys.Update(kRight, 2100, true) == kRight, "until it is released and pressed again");
}

// The tabs are a stop in the list, so nobody has to know about Q and E.
static void Tabs()
{
    std::printf("Tabs\n");
    Load("");
    const std::string file = ReadAll(g_file);
    for (const bool inGame : { false, true })
    {
        const std::string who = inGame ? "panel: " : "launcher: ";
        const Machine m = Screen(1920, 1080, inGame);
        Cursor c;
        auto at = [&](Tab t, int row) { return c.tab == t && c.row == row; };
        auto press = [&](std::initializer_list<uint32_t> keys) {
            for (const uint32_t k : keys)
                Press(k, m, c);
        };
        const int last = int(Rows(Tab::Display, m).size()) - 1;
        Check(at(Tab::Display, -1), who + "it opens on the tabs");
        press({ kRight });
        const bool one = at(Tab::Graphics, -1);
        press({ kRight, kRight });
        const bool round = at(Tab::Display, -1);
        press({ kLeft });
        Check(one && round && at(Tab::Game, -1), who + "left and right walk the tabs, and round");
        press({ kRight, kDown });
        const bool down = at(Tab::Display, 0);
        press({ kUp });
        Check(down && at(Tab::Display, -1), who + "down enters the rows, up from the first leaves");
        press({ kUp });
        const bool up = at(Tab::Display, last);
        press({ kDown });
        Check(up && at(Tab::Display, -1), who + "and the last row is next to the tabs too");
        press({ kRB });
        const bool stays = at(Tab::Graphics, -1);
        press({ kDown, kDown, kLB });
        Check(stays && at(Tab::Display, 0), who + "Q and E still work, from the tabs and from a row");
        press({ kUp });
        Check(Press(kY, m, c).changed == Row::Count, who + "reset on the tabs changes nothing");
        const Outcome o = Press(kA, m, c);
        Check(inGame ? at(Tab::Display, 0) && !o.primary : at(Tab::Display, -1) && o.primary,
              who + (inGame ? "Enter on the tabs goes to the first row" : "Enter on the tabs plays"));

        c = {};
        Repeater keys(50);
        for (int t = 1000; t < 3000; t += 5)
            if (const uint32_t b = keys.Update(kRight, uint64_t(t), Repeats(Selected(m, c), m)))
                Press(b, m, c);
        Check(at(Tab::Graphics, -1), who + "holding right turns one tab");
        c = At(Row::FieldOfView, m);
        for (int i = 0; i < 60; ++i)
            Press(kRight, m, c);
        Check(Selected(m, c) == Row::FieldOfView, who + "right at the end of a row stays on it");
        Load("");
    }
    Check(ReadAll(g_file) == file, "none of it is saved");
}

static void Mouse()
{
    std::printf("Mouse\n");
    Load("");
    Machine m = Screen(1920, 1080, true);
    Cursor c;
    auto find = [&](const Picture& p, auto match) {
        for (const Target& t : p.targets)
            if (match(t.action))
            {
                Action a;
                // Through Hit, so a target hidden under another one does not count.
                if (Hit(p, t.x + t.w / 2, t.y + t.h / 2, a) && match(a))
                    return a;
            }
        return Action{};
    };
    enum Which { Launcher, Panel, Plain };
    for (const Which which : { Launcher, Panel, Plain })
    {
        const std::string who = which == Launcher ? "launcher: " : which == Panel ? "panel: "
                                                                                  : "plain panel: ";
        m = Screen(1920, 1080, which != Launcher);
        c = {};
        auto draw = [&] {
            return which == Launcher ? DrawLauncher(m, c, {})
                   : which == Panel  ? DrawMenu(m, c, 1280, 720)
                                     : DrawPanel(m, c, 1280, 720);
        };
        Action a = find(draw(), [](const Action& x) { return x.tab == 1; });
        Point(a, false, m, c);
        Check(c.tab == Tab::Display, who + "hovering a tab does not switch it");
        Point(a, true, m, c);
        Check(c.tab == Tab::Graphics && c.row == Cursor::kOnTabs, who + "clicking it does");
        a = find(draw(), [](const Action& x) { return x.row == 3 && !x.button; });
        Point(a, false, m, c);
        Check(Selected(m, c) == Row::Brightness, who + "hovering a row selects it");
        a = find(draw(), [](const Action& x) { return x.row == 3 && x.button == kRight; });
        const int was = Settings_ExposureX10();
        Check(a.button == kRight && Point(a, true, m, c).changed == Row::Brightness &&
              Settings_ExposureX10() == was - 5, who + "clicking its arrow steps it");
        Check(Wheel(a, -1, m, c).changed == Row::Brightness && Settings_ExposureX10() == was,
              who + "the wheel steps it back");
        a = find(draw(), [](const Action& x) { return x.button == kB; });
        Check(a.button == kB && Point(a, true, m, c).close, who + "the last hint closes");
    }
    m = Screen(1920, 1080, false);
    c = {};
    Check(Press(kB, m, c).close, "launcher: Esc quits at once");
    m.padPrompts = true;
    Check(!Press(kB, m, c).close && c.quitAsked, "launcher: a pad's B asks first");
    Press(kDown, m, c);
    Check(!c.quitAsked && !Press(kB, m, c).close, "launcher: another button withdraws it");
    Check(Press(kB, m, c).close, "launcher: B again quits");
    Check(std::string(PadButtonName(kA, CzPadLayout::Nintendo)) == "B" &&
              std::string(PadButtonName(kB, CzPadLayout::Nintendo)) == "A" &&
              std::string(PadButtonName(kLB, CzPadLayout::PlayStation)) == "L1" &&
              std::string(PadButtonName(kA, CzPadLayout::Xbox)) == "A",
          "a button is named by what the pad has in that place");
    Settings_SetPadLayout(CzPadLayout::Auto);
    m.padDetected = CzPadLayout::Auto;
    Check(Value(Row::PadLayout, m) == "Auto", "controller layout: AUTO alone without a pad");
    m.padDetected = CzPadLayout::PlayStation;
    Check(Value(Row::PadLayout, m) == "Auto (PlayStation)", "and it names the pad it found");
    Settings_SetPadLayout(CzPadLayout::Nintendo);
    Check(Value(Row::PadLayout, m) == "Nintendo", "a chosen layout stands alone");
    Settings_SetPadLayout(CzPadLayout::Auto);
    m.inGame = true;
    c = {};
    Check(Press(kB, m, c).close, "panel: B closes at once");
    m = Screen(1920, 1080, false);
    c = {};
    Action a = find(DrawLauncher(m, c, {}), [](const Action& x) { return x.button == kA; });
    Check(Point(a, true, m, c).primary, "launcher: clicking PLAY plays");
    m = Screen(2560, 1440, true);
    c = At(Row::Resolution, m);
    Press(kRight, m, c);
    a = find(DrawMenu(m, c, 1280, 720), [](const Action& x) { return x.button == kX; });
    Check(Point(a, true, m, c).applyW, "panel: clicking Not applied applies");
    c = At(Row::VSync, m);
    a = find(DrawMenu(m, c, 1280, 720), [](const Action& x) { return x.button == kRight; });
    const bool sync = Settings_VSync();
    Check(Point(a, true, m, c).changed == Row::VSync && Settings_VSync() != sync,
          "panel: clicking a switch turns it");
    // The canvas follows the window's shape, and the same place is hit at any size of it.
    const Canvas wide = CanvasFor(3440, 1440), tall = CanvasFor(1600, 2000), four3 = CanvasFor(1024, 768), half = CanvasFor(1720, 720);
    Check(wide.h == 720 && wide.w == 1720 && half.w == wide.w && four3.w == 960 &&
              four3.h == 720 && tall.w == 800 && tall.h == 1000,
          "the canvas has 720 lines or more, and the window's shape");
}

static void Stick()
{
    std::printf("The left stick\n");
    const auto x = [](uint32_t held, int v) { return StickDirections(held, v, kLeft, kRight); };
    Check(x(0, 20000) == 0 && x(0, 32767) == kRight && x(0, -32768) == kLeft,
          "a direction needs most of the way over");
    Check(x(kRight, 12000) == kRight && x(kRight, 5000) == 0, "and stays until near the middle");
    Check(x(kRight, -32768) == kLeft, "flicked across, it is the other one alone");
    Check(x(kUp | kRight, 0) == kUp, "one axis leaves the other alone");
}

static void ClosingPress()
{
    std::printf("The press that closes the panel\n");
    HeldOver h;
    Check(h.Update(kB, false) == 0, "a press in the game is the game's");
    h.Update(0, true);
    h.Update(kB, true);
    Check(h.Update(kB, false) == kB && h.Update(kB, false) == kB,
          "B that closed the panel stays hidden while held");
    Check(h.Update(kB | kA, false) == kB, "another button gets through meanwhile");
    h.Update(0, false);
    Check(h.Update(kB, false) == 0, "and so does the next B, after letting go");
}

static void Dump(const Picture& p, int w, int h, const fs::path& file)
{
    std::vector<uint8_t> px(size_t(w) * h * 3, 60);
    for (const Fill& f : p.fills)
        for (int y = std::max(0, f.y); y < std::min(h, f.y + f.h); ++y)
            for (int x = std::max(0, f.x); x < std::min(w, f.x + f.w); ++x)
            {
                uint8_t* q = &px[(size_t(y) * w + x) * 3];
                q[0] = f.r;
                q[1] = f.g;
                q[2] = f.b;
            }
    std::ofstream o(file, std::ios::binary);
    o << "P6\n" << w << " " << h << "\n255\n";
    o.write(reinterpret_cast<const char*>(px.data()), std::streamsize(px.size()));
}

static std::string Hex(const Ink& i)
{
    char b[64];
    std::snprintf(b, sizeof b, "rgb(%d,%d,%d)", i.r, i.g, i.b);
    return b;
}

static void DumpMenu(const Picture& p, const fs::path& file)
{
    std::ofstream o(file, std::ios::binary);
    o << "<svg xmlns='http://www.w3.org/2000/svg' width='" << p.w << "' height='" << p.h
      << "'><rect width='100%' height='100%' fill='#8a7a66'/>";
    int fades = 0;
    for (const Mark& m : p.marks)
    {
        const std::string ink = Hex(m.ink);
        const float a = float(m.ink.a) / 255, l = m.slant / 2;
        const std::string line = "' fill='none' stroke='" + ink + "' stroke-opacity='" +
                                 std::to_string(a) + "' stroke-width='";
        switch (m.kind)
        {
            case Mark::Slab:
                o << "<path d='M" << m.x + l << ' ' << m.y << 'H' << m.x + m.w + l << 'L'
                  << m.x + m.w - l << ' ' << m.y + m.h << 'H' << m.x - l << "Z' fill='" << ink
                  << "' fill-opacity='" << a << "'/>";
                break;
            case Mark::Shade:
                o << "<linearGradient id='f" << ++fades << "'><stop stop-color='" << ink
                  << "' stop-opacity='" << a << "'/><stop offset='1' stop-color='" << Hex(m.ink2)
                  << "' stop-opacity='" << float(m.ink2.a) / 255 << "'/></linearGradient><rect x='"
                  << m.x << "' y='" << m.y << "' width='" << m.w << "' height='" << m.h
                  << "' fill='url(#f" << fades << ")'/>";
                break;
            case Mark::Text:
            {
                std::string t;
                for (const char c : m.text)
                    t += c == '<' ? "&lt;" : c == '&' ? "&amp;" : std::string(1, c);
                o << "<text style='white-space:pre;font-kerning:none' x='" << m.x << "' y='"
                  << m.y + m.size * 0.4f << "' font-family='Barlow Condensed' font-weight='"
                  << 600 + 100 * m.face << "' font-size='" << m.size << "' fill='" << ink << "'>" << t
                  << "</text>";
                break;
            }
            case Mark::Arrow:
                o << "<path d='M" << (m.slant < 0 ? m.x + m.w : m.x) << ' ' << m.y << 'L'
                  << (m.slant < 0 ? m.x : m.x + m.w) << ' ' << m.y + m.h / 2 << 'L'
                  << (m.slant < 0 ? m.x + m.w : m.x) << ' ' << m.y + m.h << line << "3'/>";
                break;
            default:
                o << "<rect x='" << m.x + 1 << "' y='" << m.y + 1 << "' width='" << m.w - 2
                  << "' height='" << m.h - 2 << "' rx='" << (m.kind == Mark::Cap ? 5.0f : m.w / 2)
                  << line << "2'/>";
        }
    }
    o << "</svg>";
}

static void Layout(const char* dump)
{
    std::printf("Layout\n");
    int pictures = 0;
    std::set<std::string> bad;
    auto look = [&](const Picture& p, int w, int h, const std::string& name, bool keep) {
        ++pictures;
        for (const std::string& s : p.overflow)
            bad.insert(name + ": \"" + s + "\"");
        for (const Fill& f : p.fills)
            if (f.x < p.x || f.y < p.y || f.x + f.w > p.x + p.w || f.y + f.h > p.y + p.h)
                bad.insert(name + ": something is drawn outside it");
        if (p.x < 0 || p.y < 0 || p.x + p.w > w || p.y + p.h > h)
            bad.insert(name + ": it does not fit its canvas");
        // The menu's own text ends before the game's half of the screen, one piece clear of another.
        std::vector<const Mark*> texts;
        for (const Mark& k : p.marks)
        {
            if (k.kind != Mark::Shade &&
                (k.x < 0 || k.x + k.w > kMenuRight || k.y < 0 || k.y + k.h > h))
                bad.insert(name + ": something is drawn outside the menu");
            if (k.kind == Mark::Text)
                texts.push_back(&k);
        }
        for (const Mark* a : texts)
            for (const Mark* b : texts)
                if (a < b && a->x < b->x + b->w && b->x < a->x + a->w &&
                    std::abs(a->y - b->y) < (a->size + b->size) * 0.4f)
                    bad.insert(name + ": \"" + a->text + "\" and \"" + b->text + "\" overlap");
        if (dump && keep && !p.marks.empty())
            DumpMenu(p, fs::path(dump) / (name + ".svg"));
        else if (dump && keep)
            Dump(p, w, h, fs::path(dump) / (name + ".ppm"));
    };
    static const struct { int id; const char* name; } kLanguages[] = {
        { 1, "en" }, { 4, "fr" }, { 6, "it" }, { 5, "es" } };
    // The widest values each row can hold, and the plain defaults.
    const std::string wide = "display_mode=2\nres_w=3840\nres_h=2160\nshadow_tier=1\nmsaa=4\n"
                             "fov=-10\nskip_intro_logos=1\nperf_panel=1\nperf_panel_corner=2\nperf_panel_wide=1\n";
    for (const auto& lang : kLanguages)
        for (const std::string& file : { std::string(), wide })
            for (int variant = 0; variant < 16; ++variant)
            for (int layout = 1; layout <= (variant & 2 ? 3 : 1); ++layout)
            {
                Load(file + "language=" + std::to_string(lang.id) + "\n");
                const bool inGame = variant & 1, pinned = variant & 4;
                Machine m = Screen(3840, 2160, inGame);
                m.padPrompts = variant & 2;
                m.padLayout = CzPadLayout(layout);
                m.padDetected = variant & 2 ? m.padLayout : CzPadLayout::Auto;
                m.metalFx = m.metalHud = true;
                if (variant & 8)     // everything differs from what is running
                {
                    m.runningW = inGame ? 2560 : 0;
                    m.runningH = inGame ? 1440 : 0;
                    m.runningMsaa = inGame ? 1 : 0;
                    // The labels must stay in this language, so only the others move.
                    if (inGame && Settings_BootSkipIntroLogos() == Settings_SkipIntroLogos())
                        Settings_SetSkipIntroLogos(!Settings_SkipIntroLogos());
                }
                if (pinned)
                    for (const char* n : { "CZ_VK_LUM_SCALE_FILE", "CZ_VK_SWAPCHAIN_FIFO",
                                           "CZ_VK_SHADOW_TIER", "CZ_LANGUAGE", "CZ_VK_METALFX" })
                        Env(n, "1");
                for (int t = 0; t < int(Tab::Count); ++t)
                    for (int i = Cursor::kOnTabs; i < int(Rows(Tab(t), m).size()); ++i)
                    {
                        Cursor c;
                        c.tab = Tab(t);
                        c.row = i;
                        if ((variant & 8) && inGame)
                        {
                            c.pendingW = 3440;
                            c.pendingH = 1440;
                        }
                        c.quitAsked = (variant & 8) && !inGame && m.padPrompts;
                        const std::string name = std::string(inGame ? "panel" : "launcher") +
                            "_" + lang.name + "_tab" + std::to_string(t) +
                            (i < 0 ? "_top" : "_row" + std::to_string(i)) + "_v" + std::to_string(variant) +
                            (layout > 1 ? "_pad" + std::to_string(layout) : "") +
                            (file.empty() ? "" : "_wide");
                        if (inGame)
                        {
                            look(DrawPanel(m, c, 1280, 720), 1280, 720, "plain " + name, i <= 0);
                            for (const auto& [w, h] : { std::pair(1280, 720), std::pair(800, 1000) })
                                look(DrawMenu(m, c, w, h), w, h,
                                     name + (w == 1280 ? "" : "_tall"), i <= 1);
                        }
                        else
                            look(DrawLauncher(m, c, {}), kLauncherW, kLauncherH, name, i <= 0);
                    }
                for (const char* n : { "CZ_VK_LUM_SCALE_FILE", "CZ_VK_SWAPCHAIN_FIFO",
                                       "CZ_VK_SHADOW_TIER", "CZ_LANGUAGE", "CZ_VK_METALFX" })
                    Env(n, nullptr);
                if (inGame)
                    continue;
                // The launcher's box in every state it can be in.
                using B = LauncherBox;
                std::vector<B> boxes = { { B::Install, "", "", "" } };
                for (const UiStr s : { UiStr::NotAPackage, UiStr::OtherGame, UiStr::NotInFolder,
                                       UiStr::CouldNotCopy, UiStr::InstallFailed })
                    boxes.push_back({ B::Problem, UiText(s), UiText(UiStr::RightPackage),
                                      "CONTENT / 58410A8D / 000D0000" });
                boxes.push_back({ B::Problem, UiText(UiStr::NoPicker), UiText(UiStr::DropInstead), "" });
                for (const UiStr s : { UiStr::Copying, UiStr::Unpacking })
                {
                    char line[64];
                    std::snprintf(line, sizeof line, UiText(s), 1000u, 1000u);
                    boxes.push_back({ B::Busy, UiText(UiStr::Installing), line, "", 0.6f });
                }
                for (size_t b = 0; b < boxes.size(); ++b)
                    look(DrawLauncher(m, {}, boxes[b]), kLauncherW, kLauncherH,
                         std::string("box_") + lang.name + "_" + std::to_string(b) +
                             (m.padPrompts ? "_pad" + std::to_string(layout) : ""), !variant);
            }
    for (const std::string& s : bad)
        std::printf("       %s\n", s.c_str());
    Check(bad.empty(), std::to_string(pictures) + " pictures, " + std::to_string(bad.size()) +
          " with text or boxes that do not fit");
}

// The live panel's values (Settings_Unsaved): in force, and in the file only when asked.
static void Unsaved()
{
    std::printf("values set and not saved\n");
    Load("fps_cap=60\nmsaa=2\n");
    Settings_SetFov(3);
    const std::string before = ReadAll(g_file);
    {
        Settings_Unsaved unsaved;
        Settings_SetFpsCap(120);
        Settings_SetMsaa(4);
        Settings_SetInternalRes(1920, 1080);
    }
    Check(Settings_FpsCap() == 120 && Settings_Msaa() == 4, "the values are in force");
    Check(ReadAll(g_file) == before && Settings_HasUnsaved(), "the file is untouched");
    // The player changes something else: only that reaches the file.
    Settings_SetFov(5);
    Check(Saved("fov=5") && Saved("fps_cap=60") && Saved("msaa=2") && !Saved("res_w=1920"),
          "a later save of another row leaves them out");
    // The same row, set by the player after the panel: theirs is what is saved.
    Settings_SetFpsCap(30);
    Check(Saved("fps_cap=30") && Saved("msaa=2"), "the player's own change of the row is saved");
    Settings_DropUnsaved();
    Check(Settings_Msaa() == 2 && Settings_FpsCap() == 30 && Settings_Fov() == 5 &&
              !Settings_HasUnsaved(), "going back gives what the file holds");
    {
        Settings_Unsaved unsaved;
        Settings_SetMsaa(4);
    }
    Settings_KeepUnsaved();
    Check(Saved("msaa=4") && !Settings_HasUnsaved(), "keeping them writes them");
    // Its sliders and lists: the same range and text as the menu's own rows.
    const Machine m;
    const Scale s = ScaleOf(Row::ZombieDetail, m);
    PutValue(Row::ZombieDetail, s.hi + 100, m);
    Check(ScaleOf(Row::ZombieDetail, m).now == s.hi && s.step > 0, "a value stays in its range");
    PutValue(Row::Msaa, 1, m);
    Check(Settings_Msaa() == 2 && ValueText(Row::Msaa, 1) == "2x", "a list's value and its text");
}

int main(int argc, char** argv)
{
    // The runtime's own log lines go to stderr; this program's results to stdout.
    g_file = fs::temp_directory_path() / "cz_settings_menu_test.txt";
    const char* dump = argc > 2 && std::string(argv[1]) == "--dump" ? argv[2] : nullptr;
    if (dump)
        fs::create_directories(dump);
    Resolution();
    Values();
    Pins();
    NextLaunch();
    Holding();
    Tabs();
    Mouse();
    Stick();
    ClosingPress();
    Unsaved();
    Layout(dump);
    std::error_code ec;
    fs::remove(g_file, ec);
    std::printf("%s (%d failed)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
