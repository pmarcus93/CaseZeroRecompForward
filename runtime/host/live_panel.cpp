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
#include <vector>

#include "../gpu/vd.h"
#include "../gpu/vk_renderer.h"
#include "dear_imgui.h"
#include "input_timer.h"
#include "pacing_graph.h"
#include "settings.h"
#include "refresh_caps.h"
#include "settings_menu.h"
#include "window.h"

namespace LivePanel
{
namespace
{
using namespace czimgui;
using MenuRow = SettingsMenu::Row;

std::atomic<bool> g_open{ false };
std::mutex g_m;                  // everything below down to the input queue: the thread that draws
                                 // changes it, and Shift+F5 does from the window thread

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

void Swap()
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
std::string g_preset;            // the one the list shows
constexpr size_t kNameMax = 24;

std::string NextToSettings(const char* name)
{
    const std::string s = Settings_Path();
    const size_t slash = s.find_last_of("/\\");
    return (slash == std::string::npos ? std::string() : s.substr(0, slash + 1)) + name;
}
std::string PresetPath() { return NextToSettings("live_panel_presets.txt"); }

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

// ---- the values -----------------------------------------------------------------------
std::string g_note;              // what the last button did

// Something was set by hand, outside the settings file.
template <typename Set> void ByHand(const char* what, Set&& set)
{
    const Values was = Now();
    {
        Settings_Unsaved unsaved;
        set();
    }
    const Values is = Now();
    if (is == was)
        return;
    Tell(was, is);
    Changed();
    Log(what);
}

// Dear ImGui greys the widget out; the reason goes where the pointer already is.
void Why(const char* text)
{
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_ForTooltip))
        ImGui::SetTooltip("%s", text);
}
constexpr const char* kPinned = "An environment variable holds this value for the whole run.";

struct Item { std::string text; int value; };
// A list; returns true with the picked value in `value`.
bool List(const char* label, const std::string& shown, const std::vector<Item>& items, int& value)
{
    bool picked = false;
    if (ImGui::BeginCombo(label, shown.c_str(), ImGuiComboFlags_HeightLarge))
    {
        for (const Item& i : items)
        {
            const bool at = i.value == value;
            if (ImGui::Selectable(i.text.c_str(), at) && !at)
                value = i.value, picked = true;
            if (at)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    return picked;
}

// The settings menu's font has capitals only, and so do its values.
std::string Plain(std::string s)
{
    for (size_t i = 1; i < s.size(); ++i)
        s[i] = char(tolower(uint8_t(s[i])));
    return s;
}

enum class As { Box, List, Slider };
void MenuValue(const char* label, MenuRow row, As as, const SettingsMenu::Machine& m)
{
    const SettingsMenu::Scale s = SettingsMenu::ScaleOf(row, m);
    int v = s.now;
    bool changed = false;
    ImGui::BeginDisabled(s.pinned);
    if (as == As::Box)
    {
        bool on = v != 0;
        changed = ImGui::Checkbox(label, &on);
        v = on;
    }
    else if (as == As::List)
    {
        std::vector<Item> items;
        for (int i = s.lo; i <= s.hi; i += s.step)
            items.push_back({ Plain(SettingsMenu::ValueText(row, i)), i });
        changed = List(label, Plain(SettingsMenu::ValueText(row, v)), items, v);
    }
    else
    {
        // The slider counts steps, so it can only stop where the settings menu can.
        int at = (v - s.lo) / s.step;
        changed = ImGui::SliderInt(label, &at, 0, (s.hi - s.lo) / s.step,
                                   SettingsMenu::ValueText(row, v).c_str(),
                                   ImGuiSliderFlags_NoInput);
        v = s.lo + at * s.step;
    }
    ImGui::EndDisabled();
    if (s.pinned)
        Why(kPinned);
    if (changed)
        ByHand(SettingsMenu::RowName(row), [&] { SettingsMenu::PutValue(row, v, m); });
}

std::string SizeText(int w, int h) { return std::to_string(w) + " x " + std::to_string(h); }

void DrawValues()
{
    const SettingsMenu::Machine m = Host_PanelMachine();
    const Values v = Now();

    // The caps this screen can show evenly, from the settings menu's own ladder.
    const auto capText = [&](int cap) {
        return cap ? RefreshCaps::MenuLabel(cap, m.refreshNs) + " fps" : std::string("Off");
    };
    std::vector<Item> caps{ { capText(0), 0 } };
    for (int cap = 0; caps.size() < 32;)
    {
        const int next = RefreshCaps::Step(cap, m.refreshNs, 1, false);
        if (next == cap)
            break;
        cap = next;
        caps.push_back({ capText(cap), cap });
    }
    const bool capPinned = SettingsMenu::ScaleOf(MenuRow::FrameCap, m).pinned;
    int cap = v.cap;
    ImGui::BeginDisabled(capPinned);
    if (List("Frame cap", capText(cap), caps, cap))
        ByHand("frame cap", [&] { Settings_SetFpsCap(cap); });
    ImGui::EndDisabled();
    if (capPinned)
        Why(kPinned);

    MenuValue("VSync", MenuRow::VSync, As::Box, m);

    const int most = VkRenderer_FramesInFlightMax();
    int fif = v.fif;
    ImGui::BeginDisabled(most <= 1);
    if (ImGui::SliderInt("Frames in flight", &fif, 1, std::max(most, 1), "%d",
                         ImGuiSliderFlags_NoInput) && fif != v.fif)
    {
        VkRenderer_RequestFramesInFlight(fif);
        Changed();
        Log("frames in flight");
    }
    ImGui::EndDisabled();
    if (most <= 1)
        Why("An instrument in this run needs one frame in flight.");

    const bool sizePinned = SettingsMenu::ScaleOf(MenuRow::Resolution, m).pinned;
    std::vector<Item> sizes;
    for (const auto& [w, h] : m.sizes)
        sizes.push_back({ SizeText(int(w), int(h)), int(w << 16 | h) });
    int size = v.w << 16 | v.h;
    ImGui::BeginDisabled(sizePinned);
    if (List("Resolution", SizeText(v.w, v.h), sizes, size))
        ByHand("resolution", [&] {
            Settings_SetInternalRes(uint32_t(size) >> 16, uint32_t(size) & 0xFFFF);
        });
    ImGui::EndDisabled();
    if (sizePinned)
        Why(kPinned);

    // One sample count makes the render target and every pipeline, and a restart reads the file.
    // Said in the label, so that no row moves under the pointer. After ### is the widget's name.
    MenuValue(std::max(1, Settings_Msaa()) == std::max(1, m.runningMsaa)
                  ? "Anti-aliasing###msaa" : "Anti-aliasing (save, restart)###msaa",
              MenuRow::Msaa, As::List, m);
    MenuValue("Zombie detail", MenuRow::ZombieDetail, As::Slider, m);
    MenuValue("World detail", MenuRow::WorldDetail, As::Slider, m);
    MenuValue("Shadows", MenuRow::Shadows, As::List, m);
    MenuValue("Field of view", MenuRow::FieldOfView, As::Slider, m);
    MenuValue("Quick camera", MenuRow::QuickCamera, As::Box, m);
}

// ---- the sides, the presets, the settings file, the other tools ---------------------------
void DrawSides()
{
    for (int s = 0; s < 2; ++s)
    {
        if (s)
            ImGui::SameLine();
        if (ImGui::RadioButton(s ? "Side B" : "Side A", g_at == s) && g_at != s)
            Swap();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Shift+F5");
    if (ImGui::Button(g_at ? "Copy B to A" : "Copy A to B"))
    {
        g_side[1 - g_at].values = Now();
        g_side[1 - g_at].set = true;
        ClearSide(1 - g_at);
        g_note = g_at ? "A is now a copy of B." : "B is now a copy of A.";
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear the numbers"))
    {
        ClearSide(0);
        ClearSide(1);
        Unsettle();
    }
}

void DrawPresets()
{
    if (g_presets.empty())
        ImGui::TextDisabled("None saved yet.");
    else
    {
        if (ImGui::BeginCombo("##preset", g_preset.c_str()))
        {
            for (const auto& [name, values] : g_presets)
                if (ImGui::Selectable(name.c_str(), name == g_preset))
                    g_preset = name;
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button("Load"))
        {
            Put(g_presets[g_preset]);
            Changed();
            Log(("preset " + g_preset).c_str());
            g_note = "Loaded " + g_preset + ".";
        }
    }
    static char typed[kNameMax + 1] = "";
    // The name is a line of the preset file: letters, digits, dash and space.
    const bool enter = ImGui::InputTextWithHint(
        "##name", "a name", typed, sizeof typed,
        ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackCharFilter,
        [](ImGuiInputTextCallbackData* d) {
            const ImWchar c = d->EventChar;
            return c < 0x80 && (isalnum(int(c)) || c == '-' || c == ' ') ? 0 : 1;
        });
    ImGui::SameLine();
    std::string name = typed;
    name.erase(0, name.find_first_not_of(' '));
    ImGui::BeginDisabled(name.empty());
    if ((ImGui::Button("Save") || enter) && !name.empty())
    {
        g_presets[name] = Now();
        g_preset = name;
        g_note = SavePresets() ? "Saved " + name + "." : "Could not write the preset file.";
        typed[0] = 0;
    }
    ImGui::EndDisabled();
}

void DrawSettingsFile()
{
    const bool unsaved = Settings_HasUnsaved();
    ImGui::BeginDisabled(!unsaved);
    if (ImGui::Button("Save to my settings"))
    {
        Settings_KeepUnsaved();
        g_note = "Saved, all but frames in flight.";
    }
    ImGui::SameLine();
    if (ImGui::Button("Back to my settings"))
    {
        const Values was = Now();
        Settings_DropUnsaved();
        Tell(was, Now());
        Changed();
        Log("back to the saved settings");
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled(unsaved ? "Changed here, not saved." : "Same as the settings file.");
}

bool g_readout = true;
void DrawTools()
{
    ImGui::Checkbox("Numbers while playing", &g_readout);
    bool perf = PacingGraph::Visible();
    if (ImGui::Checkbox("Performance panel (F6)", &perf))
    {
        Settings_Unsaved unsaved;
        PacingGraph::Toggle();
    }
    // Both belong to the title's own debug menus, which are built at boot or not at all.
    static const bool debug = getenv("CZ_DEBUG_MENU") != nullptr;
    ImGui::BeginDisabled(!debug);
    if (ImGui::Button("Level jump (F2)"))
        g_open = false, Host_RequestDebugJump();
    if (!debug)
        Why("Start the game with CZ_DEBUG_MENU=1.");
    ImGui::SameLine();
    if (ImGui::Button("Debug menu (F4)"))
        g_open = false, Host_RequestDebugMenu();
    if (!debug)
        Why("Start the game with CZ_DEBUG_MENU=1.");
    ImGui::EndDisabled();
}

// ---- the numbers ------------------------------------------------------------------------
// Medians over thousands of frames, which nobody reads faster than this: worked out four times
// a second.
struct Numbers
{
    struct { double median, p99; size_t frames; InputTimer::Stat input[InputTimer::kSteps]; } side[2];
    InputTimer::Stat all[InputTimer::kSteps];
};
const Numbers& Latest()
{
    static Numbers n;
    static std::chrono::steady_clock::time_point made{};
    const auto now = std::chrono::steady_clock::now();
    if (now - made < std::chrono::milliseconds(250))
        return n;
    made = now;
    for (int s = 0; s < 2; ++s)
    {
        n.side[s].median = Percentile(g_side[s].frames, 0.5);
        n.side[s].p99 = Percentile(g_side[s].frames, 0.99);
        n.side[s].frames = g_side[s].frames.size();
        InputTimer::Read(s, n.side[s].input);
    }
    InputTimer::Read(InputTimer::kAll, n.all);
    return n;
}

constexpr ImGuiTableFlags kTable =
    ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp;

void Header(std::initializer_list<const char*> names)
{
    for (const char* n : names)
        ImGui::TableSetupColumn(n);
    ImGui::TableHeadersRow();
}
void Cell(const std::string& text)
{
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(text.c_str());
}

void DrawInputDelay(const InputTimer::Stat* t)
{
    static constexpr const char* kStep[InputTimer::kSteps] = { "Host to game", "Game to submit",
                                                               "Submit to screen", "Total" };
    if (!ImGui::BeginTable("delay", 4, kTable))
        return;
    Header({ "Input delay, ms", "Last", "Median", "Worst" });
    for (int i = 0; i < InputTimer::kSteps; ++i)
    {
        Cell(kStep[i]);
        Cell(Ms(t[i].n ? t[i].last : -1));
        Cell(Ms(t[i].n ? t[i].median : -1));
        Cell(Ms(t[i].n ? t[i].worst : -1));
    }
    ImGui::EndTable();
}

void DrawNumbers()
{
    const Numbers& n = Latest();
    if (ImGui::BeginTable("sides", 7, kTable))
    {
        Header({ "Side", "Frame, ms", "P99", "Frames", "Input, ms", "Worst", "Presses" });
        for (int s = 0; s < 2; ++s)
        {
            const InputTimer::Stat& total = n.side[s].input[InputTimer::kTotal];
            Cell(std::string(1, char('A' + s)) + (s == g_at ? " (now)" : ""));
            Cell(Ms(n.side[s].median));
            Cell(Ms(n.side[s].p99));
            Cell(std::to_string(n.side[s].frames));
            Cell(Ms(total.n ? total.median : -1));
            Cell(Ms(total.n ? total.worst : -1));
            Cell(std::to_string(total.n));
        }
        ImGui::EndTable();
    }
    ImGui::Spacing();
    DrawInputDelay(n.all);
    ImGui::TextDisabled("Nothing is counted while the panel is open.");
}

void DrawReadout(float scale)
{
    const ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 16 * scale, 16 * scale), ImGuiCond_Always,
                            ImVec2(1, 0));
    ImGui::SetNextWindowSize(ImVec2(330 * scale, 0));
    ImGui::SetNextWindowBgAlpha(0.65f);
    if (ImGui::Begin("Readout", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav |
                         ImGuiWindowFlags_NoFocusOnAppearing))
    {
        const Numbers& n = Latest();
        if (g_counting)
            ImGui::Text("Side %c: frame %s ms", 'A' + g_at, Ms(n.side[g_at].median).c_str());
        else
            ImGui::Text("Side %c: settling", 'A' + g_at);
        DrawInputDelay(n.side[g_at].input);
    }
    ImGui::End();
}

// ---- the input queue: filled by the window thread, emptied by the one that draws ------------
std::mutex g_inputMutex;
std::vector<Input> g_input;
std::atomic<bool> g_wantsText{ false };
bool g_wasOpen = false;          // from here on, the drawing thread's alone
bool g_busy = false;             // a widget was in use at the end of the last frame

ImGuiKey KeyOf(int code)         // USB HID usages, which is what SDL's scancodes are
{
    if (code >= 4 && code <= 29) return ImGuiKey(ImGuiKey_A + code - 4);
    if (code >= 30 && code <= 38) return ImGuiKey(ImGuiKey_1 + code - 30);
    if (code >= 58 && code <= 69) return ImGuiKey(ImGuiKey_F1 + code - 58);
    switch (code)
    {
        case 39: return ImGuiKey_0;
        case 40: return ImGuiKey_Enter;
        case 41: return ImGuiKey_Escape;
        case 42: return ImGuiKey_Backspace;
        case 43: return ImGuiKey_Tab;
        case 44: return ImGuiKey_Space;
        case 73: return ImGuiKey_Insert;
        case 74: return ImGuiKey_Home;
        case 75: return ImGuiKey_PageUp;
        case 76: return ImGuiKey_Delete;
        case 77: return ImGuiKey_End;
        case 78: return ImGuiKey_PageDown;
        case 79: return ImGuiKey_RightArrow;
        case 80: return ImGuiKey_LeftArrow;
        case 81: return ImGuiKey_DownArrow;
        case 82: return ImGuiKey_UpArrow;
        case 88: return ImGuiKey_KeypadEnter;
        case 224: return ImGuiKey_LeftCtrl;
        case 225: return ImGuiKey_LeftShift;
        case 226: return ImGuiKey_LeftAlt;
        case 227: return ImGuiKey_LeftSuper;
        case 228: return ImGuiKey_RightCtrl;
        case 229: return ImGuiKey_RightShift;
        case 230: return ImGuiKey_RightAlt;
        case 231: return ImGuiKey_RightSuper;
        default: return ImGuiKey_None;
    }
}
ImGuiKey ModOf(int code)
{
    switch (code)
    {
        case 224: case 228: return ImGuiMod_Ctrl;
        case 225: case 229: return ImGuiMod_Shift;
        case 226: case 230: return ImGuiMod_Alt;
        case 227: case 231: return ImGuiMod_Super;
        default: return ImGuiKey_None;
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
    static std::atomic<bool> started{ false };
    if (!Enabled() || started.exchange(true))
        return;
    std::lock_guard<std::mutex> lock(g_m);
    LoadPresets();
    InputTimer::SetOn(true);
    Unsettle();
    fprintf(stderr, "[live-panel] on: F5 opens it, Shift+F5 switches between sides A and B. "
                    "Presets in %s (%zu)\n", PresetPath().c_str(), g_presets.size());
}

bool Open() { return g_open.load(std::memory_order_acquire); }
bool WantsText() { return Open() && g_wantsText.load(std::memory_order_relaxed); }
std::string LayoutPath() { return NextToSettings("live_panel_layout.ini"); }

void Toggle()
{
    if (!Enabled())
        return;
    std::lock_guard<std::mutex> lock(g_m);
    g_open = !g_open;
    g_note.clear();
    Unsettle();          // the panel's own drawing costs frame time: nothing counts under it
}

void SwapSides()
{
    if (!Enabled())
        return;
    std::lock_guard<std::mutex> lock(g_m);
    Swap();
}

void Feed(Input in)
{
    std::lock_guard<std::mutex> lock(g_inputMutex);
    if (g_input.size() < 1024)   // nobody takes it while the renderer is stopped
        g_input.push_back(std::move(in));
}

bool Visible()
{
    if (!Enabled() || Host_OtherPanelUp())
        return false;
    std::lock_guard<std::mutex> lock(g_m);
    return g_open || g_wasOpen || g_readout;
}

void TakeInput(ImGuiIO& io)
{
    std::vector<Input> in;
    {
        std::lock_guard<std::mutex> lock(g_inputMutex);
        in.swap(g_input);
    }
    if (Open() != g_wasOpen)
    {
        // A key held across the change must not stay down in here.
        g_wasOpen = Open();
        io.ClearInputKeys();
        io.ClearInputMouse();
    }
    if (!g_wasOpen)
        return;
    for (const Input& i : in)
        switch (i.kind)
        {
            case Input::Move:
                io.AddMousePosEvent(i.x * io.DisplaySize.x, i.y * io.DisplaySize.y);
                break;
            case Input::Button: io.AddMouseButtonEvent(i.code, i.down); break;
            case Input::Wheel: io.AddMouseWheelEvent(i.x, i.y); break;
            case Input::Text: io.AddInputCharactersUTF8(i.text.c_str()); break;
            case Input::Key:
                if (const ImGuiKey mod = ModOf(i.code))
                    io.AddKeyEvent(mod, i.down);
                if (const ImGuiKey key = KeyOf(i.code))
                    io.AddKeyEvent(key, i.down);
                break;
        }
}

void Build(float scale)
{
    std::lock_guard<std::mutex> lock(g_m);
    if (!g_open)
    {
        g_wantsText = false;
        g_busy = false;
        if (g_readout)
            DrawReadout(scale);
        return;
    }
    // Escape leaves a text box or a list first, and only then the panel.
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !g_busy)
    {
        g_open = false;
        Unsettle();
        return;
    }
    const auto place = [&](float x, float y, float w, float h) {
        ImGui::SetNextWindowPos(ImVec2(x * scale, y * scale), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(w * scale, h * scale), ImGuiCond_FirstUseEver);
    };
    place(16, 16, 440, 620);
    if (ImGui::Begin("Live panel", nullptr, ImGuiWindowFlags_NoCollapse))
    {
        if (g_note.empty())
            ImGui::TextDisabled("F5 closes. The controller still plays the game.");
        else
            ImGui::TextColored(ImVec4(0.5f, 0.9f, 0.7f, 1), "%s", g_note.c_str());
        ImGui::PushItemWidth(ImGui::GetFontSize() * 13);
        ImGui::SeparatorText("Compare");
        DrawSides();
        ImGui::SeparatorText("Values");
        DrawValues();
        ImGui::SeparatorText("Presets");
        DrawPresets();
        ImGui::SeparatorText("My settings");
        DrawSettingsFile();
        ImGui::SeparatorText("Tools");
        DrawTools();
        ImGui::PopItemWidth();
    }
    ImGui::End();
    place(472, 16, 520, 220);
    if (ImGui::Begin("Numbers", nullptr, ImGuiWindowFlags_NoCollapse))
        DrawNumbers();
    ImGui::End();
    g_wantsText = ImGui::GetIO().WantTextInput;
    g_busy = ImGui::IsAnyItemActive() ||
             ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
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
