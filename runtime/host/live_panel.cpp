// The live tuning panel. See live_panel.h.
#include "live_panel.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>

#include "../gpu/vd.h"
#include "../gpu/vk_renderer.h"
#include "input_timer.h"
#include "pacing_graph.h"
#include "settings.h"
#include "ui_font.h"
#include "window.h"

namespace LivePanel
{
namespace
{
using SettingsMenu::Fill;
using MenuRow = SettingsMenu::Row;

std::atomic<bool> g_open{ false };
std::mutex g_m;                  // everything below: the window thread changes it, the
                                 // renderer thread draws it

// ---- one set of values --------------------------------------------------------------
struct Values
{
    int cap = 0, vsync = 0, fif = 0, w = 0, h = 0, msaa = 0, zombies = 0, world = 0,
        shadows = 0, fov = 0, quickCamera = 0;
    bool operator==(const Values&) const = default;
};
struct Field { const char* name; int Values::*at; };
constexpr Field kFields[] = {
    { "fps_cap", &Values::cap },        { "vsync", &Values::vsync },
    { "frames_in_flight", &Values::fif }, { "res_w", &Values::w },
    { "res_h", &Values::h },            { "msaa", &Values::msaa },
    { "crowd_lod_x10", &Values::zombies }, { "world_lod_x10", &Values::world },
    { "shadow_tier", &Values::shadows },   { "fov", &Values::fov },
    { "quick_camera", &Values::quickCamera },
};

Values Now()
{
    Values v;
    uint32_t w, h;
    Settings_InternalRes(w, h);
    v = { Settings_FpsCap(), Settings_VSync(), VkRenderer_FramesInFlight(), int(w), int(h),
          Settings_Msaa(), Settings_CrowdLodX10(), Settings_WorldLodX10(), Settings_ShadowRow(),
          Settings_Fov(), Settings_QuickCamera() };
    return v;
}

// Tell the parts that do not read their setting every frame. The rest pick it up themselves.
void Tell(const Values& was, const Values& is)
{
    if (is.cap != was.cap)
        Vd_SetFpsCapLive(is.cap);
    if (is.vsync != was.vsync)
        VkRenderer_RequestSwapchainRebuild();
    if (is.fif != was.fif)
        VkRenderer_RequestFramesInFlight(is.fif);
    if (is.w != was.w || is.h != was.h)
        VkRenderer_RequestInternalRes(uint32_t(is.w), uint32_t(is.h));
}

void Put(const Values& v)
{
    const Values was = Now();
    {
        Settings_Unsaved unsaved;
        Settings_SetFpsCap(v.cap);
        Settings_SetVSync(v.vsync != 0);
        Settings_SetInternalRes(uint32_t(v.w), uint32_t(v.h));
        Settings_SetMsaa(v.msaa);
        Settings_SetCrowdLodX10(v.zombies);
        Settings_SetWorldLodX10(v.world);
        Settings_SetShadowRow(v.shadows);
        Settings_SetFov(v.fov);
        Settings_SetQuickCamera(v.quickCamera != 0);
    }
    // What the setters accepted, not what was asked: a hand-edited preset may hold anything.
    Values is = Now();
    is.fif = v.fif;
    Tell(was, is);
}

// ---- the two sides --------------------------------------------------------------------
struct Side
{
    Values values;
    bool set = false;
    std::vector<float> frames;   // present intervals, ms
};
Side g_side[2];
int g_at = 0;                    // the side in force
constexpr size_t kFrames = 7200;

// THE FRAMES JUST AFTER A CHANGE BELONG TO NEITHER SIDE: the frames in flight were made with
// the old values, a new resolution rebuilds its images over several frames, and a new frame
// cap moves the title's own queue. Two seconds and thirty frames, whichever is later.
std::chrono::steady_clock::time_point g_changed{};
int g_settleFrames = 0;
constexpr auto kSettle = std::chrono::seconds(2);
constexpr int kSettleFrames = 30;
bool g_counting = false;

void Unsettle()
{
    g_changed = std::chrono::steady_clock::now();
    g_settleFrames = 0;
    g_counting = false;
    InputTimer::SetGroup(InputTimer::kNoGroup);
}

void ClearSide(int s)
{
    g_side[s].frames.clear();
    InputTimer::ClearGroup(s);
}

// A value was changed by hand: the side it belongs to starts again.
void Changed()
{
    g_side[g_at].values = Now();
    g_side[g_at].set = true;
    ClearSide(g_at);
    Unsettle();
}

void Log(const char* what)
{
    const Values v = Now();
    std::string line;
    for (const Field& f : kFields)
        line += std::string(" ") + f.name + "=" + std::to_string(v.*f.at);
    fprintf(stderr, "[live-panel] %s, side %c:%s\n", what, 'A' + g_at, line.c_str());
}

double Percentile(std::vector<float> v, double p)
{
    if (v.empty())
        return -1;
    const size_t k = std::min(v.size() - 1, size_t(p * double(v.size())));
    std::nth_element(v.begin(), v.begin() + long(k), v.end());
    return v[k];
}

std::string Ms(double ms)
{
    if (ms < 0)
        return "N/A";
    char b[24];
    snprintf(b, sizeof b, "%.1f", ms);
    return b;
}

void LogSide(int s)
{
    InputTimer::Stat t[InputTimer::kSteps];
    InputTimer::Read(s, t);
    fprintf(stderr, "[live-panel] side %c: %zu frames, median %s ms, p99 %s ms | input: game to "
                    "submit %s ms, total %s ms, worst %s ms (n=%d)\n", 'A' + s,
            g_side[s].frames.size(), Ms(Percentile(g_side[s].frames, 0.5)).c_str(),
            Ms(Percentile(g_side[s].frames, 0.99)).c_str(),
            Ms(t[InputTimer::kGameToSubmit].n ? t[InputTimer::kGameToSubmit].median : -1).c_str(),
            Ms(t[InputTimer::kTotal].n ? t[InputTimer::kTotal].median : -1).c_str(),
            Ms(t[InputTimer::kTotal].n ? t[InputTimer::kTotal].worst : -1).c_str(),
            t[InputTimer::kGameToSubmit].n);
}

void SwapSides()
{
    g_side[g_at].values = Now();
    g_side[g_at].set = true;
    LogSide(g_at);
    const int to = 1 - g_at;
    if (!g_side[to].set)
        g_side[to].values = g_side[g_at].values, g_side[to].set = true;
    g_at = to;
    Put(g_side[to].values);
    Unsettle();
    Log("switched");
}

// ---- presets: named sets in a file of their own ---------------------------------------
std::map<std::string, Values> g_presets;
std::string g_preset;            // the one the row shows
constexpr size_t kNameMax = 16;

std::string PresetPath()
{
    const std::string s = Settings_Path();
    const size_t slash = s.find_last_of("/\\");
    return (slash == std::string::npos ? std::string() : s.substr(0, slash + 1)) +
           "live_panel_presets.txt";
}

void LoadPresets()
{
    FILE* f = fopen(PresetPath().c_str(), "r");
    if (!f)
        return;
    char line[512];
    std::string name;
    while (fgets(line, sizeof line, f))
    {
        line[strcspn(line, "\r\n")] = 0;
        char* eq = strchr(line, '=');
        if (line[0] == '[' && strchr(line, ']'))
        {
            name.assign(line + 1, strchr(line, ']'));
            g_presets[name] = Now();       // a key the file leaves out keeps today's value
        }
        else if (line[0] != '#' && eq && !name.empty())
        {
            *eq = 0;
            for (const Field& field : kFields)
                if (!strcmp(line, field.name))
                    g_presets[name].*field.at = atoi(eq + 1);
        }
    }
    fclose(f);
    if (!g_presets.empty())
        g_preset = g_presets.begin()->first;
}

bool SavePresets()
{
    FILE* f = fopen(PresetPath().c_str(), "w");
    if (!f)
    {
        fprintf(stderr, "[live-panel] COULD NOT WRITE %s\n", PresetPath().c_str());
        return false;
    }
    fprintf(f, "# The live tuning panel's presets (F5, docs/live-panel.md). Not the game's\n"
               "# settings: those are in cz_settings.txt, and this file never changes them.\n");
    for (const auto& [name, v] : g_presets)
    {
        fprintf(f, "\n[%s]\n", name.c_str());
        for (const Field& field : kFields)
            fprintf(f, "%s=%d\n", field.name, v.*field.at);
    }
    fclose(f);
    return true;
}

// ---- the rows -------------------------------------------------------------------------
enum class Row
{
    Cap, VSync, Fif, Resolution, Msaa, Zombies, World, Shadows, Fov, QuickCamera,
    SwapSide, Copy, Clear, Preset, SaveAs, SaveMine, BackToMine,
    Readout, Perf, Jump, DebugMenu, Count
};
int g_row = 0;
bool g_redraw = true;
bool g_readout = true, g_typing = false;
std::string g_typed, g_note;
uint32_t g_pendingW = 0, g_pendingH = 0;

struct MenuPlace { Row row; MenuRow menu; SettingsMenu::Tab tab; };
constexpr MenuPlace kMenu[] = {
    { Row::Cap, MenuRow::FrameCap, SettingsMenu::Tab::Display },
    { Row::VSync, MenuRow::VSync, SettingsMenu::Tab::Display },
    { Row::Resolution, MenuRow::Resolution, SettingsMenu::Tab::Display },
    { Row::Msaa, MenuRow::Msaa, SettingsMenu::Tab::Graphics },
    { Row::Zombies, MenuRow::ZombieDetail, SettingsMenu::Tab::Graphics },
    { Row::World, MenuRow::WorldDetail, SettingsMenu::Tab::Graphics },
    { Row::Shadows, MenuRow::Shadows, SettingsMenu::Tab::Graphics },
    { Row::Fov, MenuRow::FieldOfView, SettingsMenu::Tab::Display },
    { Row::QuickCamera, MenuRow::QuickCamera, SettingsMenu::Tab::Game },
};
const MenuPlace* MenuOf(Row r)
{
    for (const MenuPlace& p : kMenu)
        if (p.row == r)
            return &p;
    return nullptr;
}

SettingsMenu::Cursor MenuCursor(const MenuPlace& p, const SettingsMenu::Machine& m)
{
    SettingsMenu::Cursor c;
    c.tab = p.tab;
    const auto rows = SettingsMenu::Rows(p.tab, m);
    c.row = int(std::find(rows.begin(), rows.end(), p.menu) - rows.begin());
    c.pendingW = g_pendingW;
    c.pendingH = g_pendingH;
    return c;
}

// The label, what it is now, a remark, and whether left / right do something.
struct Look { std::string label, value, tag; bool steps = false; };
Look LookOf(Row r, const SettingsMenu::Machine& m)
{
    if (const MenuPlace* p = MenuOf(r))
    {
        const SettingsMenu::View v = SettingsMenu::Look(p->menu, m, MenuCursor(*p, m));
        std::string tag = v.tag ? v.tag : "";
        // One EDRAM image and every pipeline state their sample count: a restart, and a
        // restart reads the file.
        if (r == Row::Msaa && std::max(1, Settings_Msaa()) != std::max(1, m.runningMsaa))
            tag = "SAVE AND RESTART";
        if (r == Row::Resolution && g_pendingW)
            tag = "ENTER APPLIES";
        return { v.label, v.value.empty() ? "?" : v.value, tag, v.canLeft || v.canRight };
    }
    switch (r)
    {
        case Row::Fif:
        {
            const bool can = VkRenderer_FramesInFlightMax() > 1;
            return { "FRAMES IN FLIGHT", std::to_string(VkRenderer_FramesInFlight()),
                     can ? "" : "LOCKED BY AN INSTRUMENT", can };
        }
        case Row::SwapSide:
            return { "SIDE (SHIFT+F5)", g_at ? "B" : "A",
                     g_counting ? "MEASURING" : "SETTLING", true };
        case Row::Copy: return { g_at ? "COPY B TO A" : "COPY A TO B", "", "", false };
        case Row::Clear: return { "CLEAR BOTH SIDES' NUMBERS", "", "", false };
        case Row::Preset:
            return { "PRESET", g_preset.empty() ? "NONE SAVED" : g_preset,
                     g_preset.empty() ? "" : "ENTER LOADS", g_presets.size() > 1 };
        case Row::SaveAs:
            return { "SAVE AS A PRESET", g_typing ? g_typed + "_" : "",
                     g_typing ? "TYPE A NAME, ENTER" : "", false };
        case Row::SaveMine:
            return { "SAVE TO MY SETTINGS", "",
                     Settings_HasUnsaved() ? "CHANGED, NOT SAVED" : "SAME AS SAVED", false };
        case Row::BackToMine: return { "BACK TO MY SETTINGS", "", "", false };
        case Row::Readout: return { "NUMBERS WHILE PLAYING", g_readout ? "ON" : "OFF", "", true };
        case Row::Perf:
            return { "PERFORMANCE PANEL (F6)", PacingGraph::Visible() ? "ON" : "OFF", "", true };
        // Both belong to the title's own debug menus, which are built at boot or not at all.
        case Row::Jump:
            return { "LEVEL JUMP (F2)", "", getenv("CZ_DEBUG_MENU") ? "" : "NEEDS CZ_DEBUG_MENU=1",
                     false };
        case Row::DebugMenu:
            return { "DEBUG MENU (F4)", "", getenv("CZ_DEBUG_MENU") ? "" : "NEEDS CZ_DEBUG_MENU=1",
                     false };
        default: return {};
    }
}

// dir: -1 or +1 for the arrows, 0 for Enter or a click.
void Act(Row r, int dir)
{
    using namespace SettingsMenu;
    g_note.clear();
    if (const MenuPlace* p = MenuOf(r))
    {
        const Machine m = Host_PanelMachine();
        Cursor c = MenuCursor(*p, m);
        const Values was = Now();
        Outcome o;
        {
            Settings_Unsaved unsaved;
            o = SettingsMenu::Press(dir < 0 ? kLeft : dir > 0 ? kRight : kA, m, c);
        }
        g_pendingW = c.pendingW;
        g_pendingH = c.pendingH;
        if (o.applyW)
            VkRenderer_RequestInternalRes(o.applyW, o.applyH);
        else if (o.changed != MenuRow::Count && r != Row::Resolution)
            Tell(was, Now());
        if (o.changed != MenuRow::Count)
        {
            Changed();
            Log(RowName(o.changed));
        }
        return;
    }
    switch (r)
    {
        case Row::Fif:
        {
            const int most = VkRenderer_FramesInFlightMax(), now = VkRenderer_FramesInFlight();
            if (most <= 1)
                return;
            const int next = dir ? std::clamp(now + dir, 1, most) : now % most + 1;
            if (next == now)
                return;
            VkRenderer_RequestFramesInFlight(next);
            Changed();
            Log("frames in flight");
            return;
        }
        case Row::SwapSide: SwapSides(); return;
        case Row::Copy:
            if (dir)
                return;
            g_side[1 - g_at].values = Now();
            g_side[1 - g_at].set = true;
            ClearSide(1 - g_at);
            g_note = g_at ? "A IS NOW A COPY OF B" : "B IS NOW A COPY OF A";
            return;
        case Row::Clear:
            if (dir)
                return;
            ClearSide(0);
            ClearSide(1);
            Unsettle();
            return;
        case Row::Preset:
        {
            const auto it = g_presets.find(g_preset);
            if (it == g_presets.end())
                return;
            if (!dir)
            {
                Put(it->second);
                Changed();
                Log(("preset " + g_preset).c_str());
                g_note = "LOADED " + g_preset;
                return;
            }
            auto next = it;
            if (dir > 0)
                next = std::next(it) == g_presets.end() ? g_presets.begin() : std::next(it);
            else
                next = std::prev(it == g_presets.begin() ? g_presets.end() : it);
            g_preset = next->first;
            return;
        }
        case Row::SaveAs:
            if (!dir)
                g_typing = true, g_typed.clear();
            return;
        case Row::SaveMine:
            if (dir)
                return;
            Settings_KeepUnsaved();
            g_note = "SAVED. FRAMES IN FLIGHT IS NOT A SETTING AND WAS NOT";
            return;
        case Row::BackToMine:
        {
            if (dir)
                return;
            const Values was = Now();
            Settings_DropUnsaved();
            Tell(was, Now());
            Changed();
            Log("back to the saved settings");
            return;
        }
        case Row::Readout: g_readout = !g_readout; return;
        case Row::Perf:
        {
            Settings_Unsaved unsaved;
            PacingGraph::Toggle();
            return;
        }
        case Row::Jump: g_open = false; Host_RequestDebugJump(); return;
        case Row::DebugMenu: g_open = false; Host_RequestDebugMenu(); return;
        default: return;
    }
}

// ---- drawing --------------------------------------------------------------------------
constexpr int kX = 28, kY = 28, kW = 660, kRowH = 20, kHead = 44, kPad = 14;
constexpr int kRows = int(Row::Count);
constexpr int kH = kHead + kRows * kRowH + 12 + 10 * 18 + 10;
constexpr int kValueX = kX + 330, kChar = 12;
int RowY(int i) { return kY + kHead + i * kRowH; }

struct Ink { uint8_t r, g, b; };
constexpr Ink kBack{ 18, 22, 20 }, kEdge{ 90, 200, 150 }, kText{ 210, 215, 210 },
    kDim{ 140, 150, 145 }, kBright{ 255, 255, 255 }, kPick{ 35, 75, 60 }, kWarn{ 240, 180, 80 };

struct Painter
{
    std::vector<Fill>& out;
    void Box(int x, int y, int w, int h, Ink c, uint8_t a = 255)
    {
        out.push_back({ x, y, w, h, c.r, c.g, c.b, a });
    }
    void Frame(int x, int y, int w, int h)
    {
        Box(x, y, w, h, kBack, 232);
        Box(x, y, w, 1, kEdge);
        Box(x, y + h - 1, w, 1, kEdge);
        Box(x, y, 1, h, kEdge);
        Box(x + w - 1, y, 1, h, kEdge);
    }
    void Text(int x, int y, const std::string& s, Ink c)
    {
        for (const char ch : s)
        {
            if (const char* bits = UiGlyph(ch))
                for (int row = 0; row < 7; ++row)
                    for (int col = 0; col < 5;)
                    {
                        int run = 0;
                        while (col + run < 5 && bits[row * 5 + col + run] == '1')
                            ++run;
                        if (run)
                            Box(x + col * 2, y + row * 2, run * 2, 2, c);
                        col += run + 1;
                    }
            x += kChar;
        }
    }
};

void DrawTimer(Painter& d, int x, int y, int group)
{
    d.Text(x, y, "INPUT DELAY, MS     LAST MEDIAN  WORST", kDim);
    for (const std::string& line : InputTimer::Table(group))
        d.Text(x, y += 18, line, kText);
}

void DrawSides(Painter& d, int x, int y)
{
    d.Text(x, y, "SIDE   FRAME    P99  FRAMES  INPUT  WORST  PRESSES", kDim);
    for (int s = 0; s < 2; ++s)
    {
        InputTimer::Stat t[InputTimer::kSteps];
        InputTimer::Read(s, t);
        const InputTimer::Stat& total = t[InputTimer::kTotal];
        char b[96];
        snprintf(b, sizeof b, "%c%c%10s%7s%8zu%7s%7s%9d", 'A' + s, s == g_at ? '<' : ' ',
                 Ms(Percentile(g_side[s].frames, 0.5)).c_str(),
                 Ms(Percentile(g_side[s].frames, 0.99)).c_str(), g_side[s].frames.size(),
                 Ms(total.n ? total.median : -1).c_str(), Ms(total.n ? total.worst : -1).c_str(),
                 total.n);
        d.Text(x, y += 18, b, s == g_at ? kBright : kText);
    }
}
} // namespace

bool Enabled()
{
    static const bool on = [] {
        const char* e = getenv("CZ_LIVE_PANEL");
        return e && strcmp(e, "0");
    }();
    return on;
}

void Start()
{
    if (!Enabled())
        return;
    std::lock_guard<std::mutex> lock(g_m);
    LoadPresets();
    InputTimer::SetOn(true);
    Unsettle();
    fprintf(stderr, "[live-panel] on: F5 opens it, Shift+F5 switches between sides A and B. "
                    "Presets in %s (%zu)\n", PresetPath().c_str(), g_presets.size());
}

bool Open() { return g_open.load(std::memory_order_acquire); }

void Press(Key key, char text)
{
    if (!Enabled())
        return;
    std::lock_guard<std::mutex> lock(g_m);
    g_redraw = true;
    if (key == Key::Swap)
    {
        SwapSides();
        return;
    }
    if (key == Key::Toggle)
    {
        g_open = !g_open;
        g_typing = false;
        g_pendingW = g_pendingH = 0;
        // The panel's own drawing costs frame time, so nothing is counted under it.
        Unsettle();
        return;
    }
    if (!g_open)
        return;
    if (g_typing)
    {
        if (key == Key::Escape)
            g_typing = false;
        else if (key == Key::Backspace && !g_typed.empty())
            g_typed.pop_back();
        else if (key == Key::Text && g_typed.size() < kNameMax &&
                 (isalnum(uint8_t(text)) || text == '-' || (text == ' ' && !g_typed.empty())))
            g_typed += char(toupper(uint8_t(text)));
        else if (key == Key::Enter && !g_typed.empty())
        {
            g_presets[g_typed] = Now();
            g_note = SavePresets() ? "SAVED " + g_typed : "COULD NOT WRITE THE PRESET FILE";
            g_preset = g_typed;
            g_typing = false;
        }
        return;
    }
    switch (key)
    {
        case Key::Up: g_row = (g_row + kRows - 1) % kRows; break;
        case Key::Down: g_row = (g_row + 1) % kRows; break;
        case Key::Left: Act(Row(g_row), -1); break;
        case Key::Right: Act(Row(g_row), 1); break;
        case Key::Enter: Act(Row(g_row), 0); break;
        case Key::Escape: g_open = false; Unsettle(); break;
        default: break;
    }
}

void Pointer(int x, int y, Mouse what, int notches)
{
    if (!Open())
        return;
    std::lock_guard<std::mutex> lock(g_m);
    if (x < kX || x >= kX + kW || y < RowY(0) || y >= RowY(kRows) || g_typing)
        return;
    g_redraw = true;
    g_row = (y - RowY(0)) / kRowH;
    const Row r = Row(g_row);
    if (what == Mouse::Wheel)
        Act(r, notches > 0 ? 1 : -1);
    else if (what == Mouse::Click)
    {
        // On the value: its left end steps down, the rest up. On the label: what Enter does,
        // but a plain value row has no Enter of its own there.
        const bool steps = LookOf(r, Host_PanelMachine()).steps;
        if (steps && x >= kValueX - 2 * kChar)
            Act(r, x < kValueX + kChar ? -1 : 1);
        else if (!steps || r == Row::Preset || r == Row::Resolution)
            Act(r, 0);
    }
}

std::vector<Fill> Draw()
{
    if (!Enabled())
        return {};
    std::lock_guard<std::mutex> lock(g_m);
    // The numbers are medians over thousands of frames and nobody reads faster than this, so
    // the list is made ten times a second, or at once after a press. It is asked for twice a
    // frame, and must be the same list both times.
    static std::vector<Fill> out;
    static std::chrono::steady_clock::time_point made{};
    const auto now = std::chrono::steady_clock::now();
    if (!g_redraw && now - made < std::chrono::milliseconds(100))
        return out;
    made = now;
    g_redraw = false;
    out.clear();
    Painter d{ out };
    if (!g_open)
    {
        if (!g_readout)
            return out;
        constexpr int w = 38 * kChar + 2 * kPad, h = 6 * 18 + 2 * 10;
        constexpr int x = 1280 - 28 - w, y = 28;
        d.Frame(x, y, w, h);
        char b[64];
        snprintf(b, sizeof b, "SIDE %c %s", 'A' + g_at,
                 g_counting ? ("FRAME " + Ms(Percentile(g_side[g_at].frames, 0.5)) + " MS").c_str()
                            : "SETTLING");
        d.Text(x + kPad, y + 10, b, kBright);
        DrawTimer(d, x + kPad, y + 28, g_at);
        return out;
    }
    d.Frame(kX, kY, kW, kH);
    d.Text(kX + kPad, kY + 8, "LIVE PANEL", kBright);
    d.Text(kX + kPad, kY + 25,
           g_note.empty() ? "ARROWS OR MOUSE, ENTER, F5 CLOSES. PAD STAYS LIVE" : g_note,
           g_note.empty() ? kDim : kWarn);
    const SettingsMenu::Machine m = Host_PanelMachine();
    for (int i = 0; i < kRows; ++i)
    {
        const Look l = LookOf(Row(i), m);
        const int y = RowY(i);
        if (i == g_row)
            d.Box(kX + 6, y, kW - 12, kRowH - 1, kPick);
        const Ink ink = i == g_row ? kBright : kText;
        d.Text(kX + kPad, y + 3, l.label, ink);
        if (l.steps)
            d.Text(kValueX - kChar - 4, y + 3, "<", kDim);
        d.Text(kValueX, y + 3, l.value, ink);
        if (l.steps)
            d.Text(kValueX + int(l.value.size()) * kChar + 4, y + 3, ">", kDim);
        if (!l.tag.empty())
            d.Text(kX + kW - kPad - int(l.tag.size()) * kChar, y + 3, l.tag, kWarn);
    }
    int y = RowY(kRows) + 10;
    d.Box(kX + kPad, y - 6, kW - 2 * kPad, 1, kDim);
    DrawSides(d, kX + kPad, y);
    DrawTimer(d, kX + kPad, y + 3 * 18 + 8, InputTimer::kAll);
    return out;
}

void Frame(double ms)
{
    if (!Enabled() || ms <= 0)
        return;
    std::lock_guard<std::mutex> lock(g_m);
    if (g_open)
        return;
    if (!g_counting)
    {
        ++g_settleFrames;
        if (g_settleFrames < kSettleFrames ||
            std::chrono::steady_clock::now() - g_changed < kSettle)
            return;
        g_counting = true;
        InputTimer::SetGroup(g_at);
        return;
    }
    std::vector<float>& f = g_side[g_at].frames;
    if (f.size() < kFrames)
        f.push_back(float(ms));
}
} // namespace LivePanel
