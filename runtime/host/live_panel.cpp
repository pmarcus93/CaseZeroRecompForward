// The live tuning panel. See live_panel.h.
#include "live_panel.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "../cpu/hitch_recorder.h"
#include "../cpu/live_guest.h"
#include "../cpu/speedrun_block.h"
#include "../gpu/vd.h"
#include "../gpu/vk_renderer.h"
#include "../kernel/vfs.h"
#include "dear_imgui.h"
#include "hitch_list.h"
#include "input_timer.h"
#include "pacing_graph.h"
#include "perf_panel.h"
#include "perf_stats.h"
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
        shadows = 0, fov = 0, quickCamera = 0, brightness = 0, shadowBias = 0, mouse = 0,
        follow = 0, cutsceneWide = 1;
    bool operator==(const Values&) const = default;
};
struct Field { const char* name; int Values::*at; };
constexpr Field kFields[] = {
    { "fps_cap", &Values::cap },        { "vsync", &Values::vsync },
    { "frames_in_flight", &Values::fif }, { "res_w", &Values::w },
    { "res_h", &Values::h },            { "msaa", &Values::msaa },
    { "crowd_lod_x10", &Values::zombies }, { "world_lod_x10", &Values::world },
    { "shadow_tier", &Values::shadows },   { "fov", &Values::fov },
    { "quick_camera", &Values::quickCamera }, { "exposure_x10", &Values::brightness },
    { "shadow_bias_x100", &Values::shadowBias }, { "mouse_sens", &Values::mouse },
    { "camera_follow_x10", &Values::follow }, { "cutscenes_wide", &Values::cutsceneWide },
};

Values Now()
{
    Values v;
    uint32_t w, h;
    Settings_InternalRes(w, h);
    v = { Settings_FpsCap(), Settings_VSync(), VkRenderer_FramesInFlight(), int(w), int(h),
          Settings_Msaa(), Settings_CrowdLodX10(), Settings_WorldLodX10(), Settings_ShadowRow(),
          Settings_Fov(), Settings_QuickCamera(), Settings_ExposureX10(),
          Settings_ShadowBiasX100(), Settings_MouseSens(),
          int(std::lround(LiveGuest::CameraFollow() * 10)), VkRenderer_CutsceneWide() };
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
        Settings_SetExposureX10(v.brightness);
        Settings_SetShadowBiasX100(v.shadowBias);
        Settings_SetMouseSens(v.mouse);
        LiveGuest::SetCameraFollow(float(std::clamp(v.follow, 2, 50)) * 0.1f);
        VkRenderer_SetCutsceneWide(v.cutsceneWide != 0);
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

// WHERE SOMETHING CHANGED, for the graphs: a line across both.
struct Mark { int64_t at; std::string text; };
std::deque<Mark> g_marks;
int64_t NowNs()
{
    return std::chrono::nanoseconds(std::chrono::steady_clock::now().time_since_epoch()).count();
}
void MarkHere(const std::string& what, const std::string& value)
{
    const std::string text = value.empty() ? what : what + ": " + value;
    // A slider being dragged is one change, with the value it ends on.
    if (!g_marks.empty() && g_marks.back().text.rfind(what, 0) == 0 &&
        NowNs() - g_marks.back().at < 1'000'000'000)
        g_marks.pop_back();
    g_marks.push_back({ NowNs(), text });
    HitchList::Note(text);
    if (g_marks.size() > 200)
        g_marks.pop_front();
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
    MarkHere("Side", g_at ? "B" : "A");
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
template <typename Set> void ByHand(const std::string& what, const std::string& value, Set&& set)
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
    Log(what.c_str());
    MarkHere(what, value);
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
        ByHand(std::string(label, strcspn(label, "(#")), Plain(SettingsMenu::ValueText(row, v)),
               [&] { SettingsMenu::PutValue(row, v, m); });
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
        ByHand("Frame cap", capText(cap), [&] { Settings_SetFpsCap(cap); });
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
        MarkHere("Frames in flight", std::to_string(fif));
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
        ByHand("Resolution", SizeText(size >> 16, size & 0xFFFF), [&] {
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
    float follow = LiveGuest::CameraFollow();
    if (ImGui::SliderFloat("Camera follow", &follow, 0.2f, 5.0f, "%.1f x",
                           ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_NoInput))
    {
        follow = std::round(follow * 10) * 0.1f;
        ByHand("Camera follow", Ms(follow) + " x", [&] { LiveGuest::SetCameraFollow(follow); });
    }
    Why("How fast the picture turns to where the stick aims. 1 is the game's own. Not a setting: "
        "it is never saved there.");
    const bool wideSize = v.w * 9 > v.h * 16;
    bool wide = v.cutsceneWide != 0;
    ImGui::BeginDisabled(!wideSize);
    if (ImGui::Checkbox("Ultrawide cutscenes", &wide))
        ByHand("Cutscenes", wide ? "ultrawide" : "16:9", [&] { VkRenderer_SetCutsceneWide(wide); });
    ImGui::EndDisabled();
    Why(wideSize ? "On fills the screen. Off shows only the 16:9 picture the scene was made for, "
                   "with black bars. Not a setting: it is never saved there."
                 : "Only for a resolution wider than 16:9.");
    MenuValue("Brightness", MenuRow::Brightness, As::Slider, m);
    MenuValue("Shadow bias", MenuRow::ShadowBias, As::Slider, m);
    MenuValue("Mouse sensitivity", MenuRow::MouseSensitivity, As::Slider, m);
}

// ---- the game's own switches and the hour -------------------------------------------------
void DrawGame()
{
    ImGui::SeparatorText("Time of day");
    bool held = LiveGuest::HourHeld();
    if (ImGui::Checkbox("Hold the light at", &held))
    {
        if (held)
            LiveGuest::HoldHour(LiveGuest::HeldHour());
        else
            LiveGuest::ReleaseHour();
        MarkHere("Light", held ? "held" : "follows the clock");
    }
    ImGui::SameLine();
    // The slider counts quarters of an hour.
    int quarter = int(std::lround(LiveGuest::HeldHour() * 4)) % 96;
    const auto clock = [&] {
        char b[16];
        snprintf(b, sizeof b, "%02d:%02d", quarter / 4, quarter % 4 * 15);
        return std::string(b);
    };
    if (ImGui::SliderInt("##hour", &quarter, 0, 95, clock().c_str(), ImGuiSliderFlags_NoInput))
    {
        LiveGuest::HoldHour(float(quarter) / 4);
        MarkHere("Light", clock());
    }
    ImGui::TextDisabled("The mission clock runs on: %s", LiveGuest::MissionClock().c_str());

    ImGui::SeparatorText("The studio's debug switches");
    static ImGuiTextFilter filter;
    filter.Draw("Search");
    ImGui::SameLine();
    if (ImGui::Button("All off"))
        for (int i = 0; i < LiveGuest::Switches(); ++i)
            if (LiveGuest::SwitchOn(i))
                LiveGuest::SetSwitch(i, false);
    ImGui::TextDisabled("These act on the game: an unlock can reach a save.");
    if (!ImGui::BeginChild("switches"))
    {
        ImGui::EndChild();
        return;
    }
    const char* group = nullptr;
    for (int i = 0; i < LiveGuest::Switches(); ++i)
    {
        const LiveGuest::Switch s = LiveGuest::SwitchAt(i);
        if (!filter.PassFilter(s.name))
            continue;
        if (group != s.group)
        {
            group = s.group;
            ImGui::TextDisabled("%s", Plain(std::string(group, strcspn(group, ">"))).c_str());
        }
        bool on = LiveGuest::SwitchOn(i);
        if (ImGui::Checkbox(Plain(s.name).c_str(), &on))
        {
            LiveGuest::SetSwitch(i, on);
            MarkHere(Plain(s.name), on ? "on" : "off");
        }
    }
    ImGui::EndChild();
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
            MarkHere("Preset", g_preset);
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
        g_note = "Saved, all but frames in flight, camera follow and cutscenes.";
    }
    ImGui::SameLine();
    if (ImGui::Button("Back to my settings"))
    {
        const Values was = Now();
        Settings_DropUnsaved();
        Tell(was, Now());
        Changed();
        Log("back to the saved settings");
        MarkHere("Back to my settings", "");
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled(unsaved ? "Changed here, not saved." : "Same as the settings file.");
}

bool g_readout = true, g_graphs = true;
void DrawTools()
{
    ImGui::Checkbox("Graphs", &g_graphs);
    ImGui::SameLine();
    ImGui::Checkbox("Numbers while playing", &g_readout);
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

// The performance panel's own rows, as the settings menu has them, and Apple's overlay beside it.
void DrawPerformance()
{
    const SettingsMenu::Machine m = Host_PanelMachine();
    // Not MenuValue: like F6, this also works in a run that CZ_PACING_GRAPH decides for.
    static const std::vector<Item> kSizes = {
        { "Off", int(CzPerfPanel::Off) },
        { "Frame rate", int(CzPerfPanel::Fps) },
        { "Frame rate and graph", int(CzPerfPanel::Graph) },
        { "Full", int(CzPerfPanel::Full) },
    };
    int shown = int(PacingGraph::Shown());
    const auto at = std::find_if(kSizes.begin(), kSizes.end(),
                                 [&](const Item& i) { return i.value == shown; });
    if (List("Show (F6)", at->text, kSizes, shown))
    {
        Settings_Unsaved unsaved;
        PacingGraph::Show(CzPerfPanel(shown));
    }
    if (m.metalHud)
        MenuValue("Metal overlay", MenuRow::MetalHud, As::Box, m);
    ImGui::BeginDisabled(shown == int(CzPerfPanel::Off));
    MenuValue("Position", MenuRow::PerfPanelCorner, As::List, m);
    ImGui::BeginDisabled(shown != int(CzPerfPanel::Full));   // where its readings go
    MenuValue("Layout", MenuRow::PerfPanelLayout, As::List, m);
    ImGui::EndDisabled();
    MenuValue("Opacity", MenuRow::PerfPanelOpacity, As::List, m);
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
    ImGui::TextDisabled("Side %c counts when the panel is closed, from 2 s after a change.",
                        'A' + g_at);
}

// Until the side in force counts. The frames matter only below 15 fps.
double SettleLeft()
{
    const std::chrono::duration<double> gone = std::chrono::steady_clock::now() - g_changed;
    return std::max(std::chrono::duration<double>(kSettle).count() - gone.count(), 0.0);
}

// ---- the graphs ---------------------------------------------------------------------------
// Colours checked for colour blindness against the dark plot; the steps keep theirs always.
constexpr ImU32 kPlot = IM_COL32(25, 25, 25, 255), kGrid = IM_COL32(62, 62, 62, 255),
    kInk = IM_COL32(200, 200, 200, 255), kBlue = IM_COL32(51, 140, 237, 255),
    kOrange = IM_COL32(231, 102, 36, 255), kAqua = IM_COL32(0, 168, 136, 255),
    kLong = IM_COL32(240, 80, 70, 255), kMarkInk = IM_COL32(235, 205, 110, 255);
constexpr ImU32 kStepInk[] = { kBlue, kOrange, kAqua };

struct GraphData
{
    int64_t now = 0;
    PacingGraph::Source source{};
    std::vector<PacingGraph::Sample> frames;
    std::vector<InputTimer::Finished> presses;
    std::deque<Mark> marks;
};
GraphData g_graph;
bool g_paused = false;
int g_seconds = 10;

struct Plot
{
    ImVec2 at, size;
    float top;                   // ms at the top edge
    ImDrawList* d;
    float Y(float ms) const { return at.y + size.y * (1 - std::min(ms / top, 1.0f)); }
    bool Hovered(float& x) const
    {
        x = ImGui::GetIO().MousePos.x - at.x;
        return ImGui::IsItemHovered();
    }
};
Plot MakePlot(const char* id, float height, float top)
{
    Plot p{ ImGui::GetCursorScreenPos(), { ImGui::GetContentRegionAvail().x, height }, top,
            ImGui::GetWindowDrawList() };
    p.size.x = std::max(p.size.x, 60.0f);
    ImGui::InvisibleButton(id, p.size);
    p.d->AddRectFilled(p.at, p.at + p.size, kPlot);
    return p;
}
void Guide(const Plot& p, float ms, const char* text)
{
    const float y = std::floor(p.Y(ms));
    p.d->AddLine({ p.at.x, y }, { p.at.x + p.size.x, y }, kGrid);
    if (y > p.at.y + ImGui::GetFontSize())       // above that is where the changes are named
        p.d->AddText({ p.at.x + 4, y + 1 }, kInk, text);
}
// `room` is where the last label ended: one that would run into it stays in the tooltip only.
void MarkLine(const Plot& p, float x, const Mark& m, float& room)
{
    p.d->AddLine({ x, p.at.y }, { x, p.at.y + p.size.y }, kMarkInk);
    const float w = ImGui::CalcTextSize(m.text.c_str()).x;
    const float tx = std::min(x + 3, p.at.x + p.size.x - w);
    if (tx < room)
        return;
    p.d->AddRectFilled({ tx - 1, p.at.y }, { tx + w + 2, p.at.y + ImGui::GetFontSize() },
                       kPlot);
    p.d->AddText({ tx, p.at.y }, kMarkInk, m.text.c_str());
    room = tx + w + 8;
}

void DrawFrameGraph(float height)
{
    const GraphData& g = g_graph;
    std::vector<float> all;
    for (const PacingGraph::Sample& s : g.frames)
        all.push_back(s.ms);
    const double median = Percentile(all, 0.5);
    const float refresh = Host_DisplayRefreshNs() ? float(Host_DisplayRefreshNs() / 1e6) : 1000 / 60.f;
    // The lines are whole refreshes, thinned out when they would crowd. The top follows the median,
    // not the worst frame: one hitch must not flatten the rest.
    const float top = std::max(refresh * 2, float(std::max(median, 0.0)) * 2.2f);
    // A frame half as long again as the usual one is a hitch a player can see.
    const float limit = float(median) * 1.5f;
    const int slow = int(std::count_if(all.begin(), all.end(), [&](float v) { return v > limit; }));
    if (all.empty())
        ImGui::TextDisabled("Frame time: no frames yet");
    else
        ImGui::Text("Frame time: median %.1f ms (%.0f fps), worst %.1f ms, %d long (red). %s",
                    median, 1000 / median, *std::max_element(all.begin(), all.end()), slow,
                    g.source == PacingGraph::Source::Display ? "As displayed." : "As presented.");
#if defined(__APPLE__)
    int late[4] = {};
    for (const PacingGraph::Sample& s : g.frames)
        ++late[int(s.late)];
    if (g.source == PacingGraph::Source::Display)
        ImGui::Text("Late because of: the game %d, the GPU %d, the screen (ready in time) %d",
                    late[int(LateFrame::Game)], late[int(LateFrame::Gpu)],
                    late[int(LateFrame::Screen)]);
    else
        ImGui::TextDisabled("macOS gives no display times now, so a drop on the screen can be missing");
#endif
    const Plot p = MakePlot("frames", height, top);
    ImGui::PushClipRect(p.at, p.at + p.size, true);
    const int by = std::max(1, int(std::ceil(ImGui::GetFontSize() * 1.6f /
                                             (p.size.y * refresh / top))));
    for (int i = by; float(i) * refresh < top; i += by)
        Guide(p, float(i) * refresh, (Ms(i * refresh) + " ms").c_str());
    const auto xOf = [&](int64_t at) {
        return p.size.x * (1 - float(double(g.now - at) / (g_seconds * 1e9)));
    };
    // One column per pixel, the longest frame in it: a hitch cannot fall between two pixels.
    std::vector<float> column(size_t(p.size.x) + 1, 0);
    for (const PacingGraph::Sample& s : g.frames)
    {
        const int x1 = std::clamp(int(xOf(s.atNs)), 0, int(column.size()) - 1);
        const int x0 = std::clamp(int(xOf(s.atNs - int64_t(s.ms * 1e6))), 0, x1);
        for (int x = x0; x < std::max(x1, x0 + 1); ++x)
            column[size_t(x)] = std::max(column[size_t(x)], s.ms);
    }
    for (size_t x = 0; x < column.size();)
    {
        size_t end = x + 1;
        while (end < column.size() && column[end] == column[x])
            ++end;
        if (column[x] > 0)
        {
            const float y = p.Y(column[x]);
            const ImU32 ink = column[x] > limit ? kLong : kBlue;
            p.d->AddRectFilled({ p.at.x + float(x), y }, { p.at.x + float(end), p.at.y + p.size.y },
                               (ink & ~IM_COL32_A_MASK) | IM_COL32(0, 0, 0, 90));
            p.d->AddRectFilled({ p.at.x + float(x), y }, { p.at.x + float(end), y + 2 }, ink);
        }
        x = end;
    }
    float room = p.at.x;
    for (const Mark& m : g.marks)
        if (xOf(m.at) >= 0)
            MarkLine(p, p.at.x + xOf(m.at), m, room);
    ImGui::PopClipRect();
    float hx;
    if (p.Hovered(hx))
    {
        p.d->AddLine({ p.at.x + hx, p.at.y }, { p.at.x + hx, p.at.y + p.size.y }, kInk);
        std::string text;
        for (const PacingGraph::Sample& s : g.frames)
            if (xOf(s.atNs) >= hx)
            {
                text = Ms(s.ms) + " ms, " + Ms(double(g.now - s.atNs) / 1e9) + " s ago";
                if (s.late != LateFrame::No)
                    text += std::string("\n") + LateFrame_Text(s.late);
                break;
            }
        for (const Mark& m : g.marks)
            if (std::abs(xOf(m.at) - hx) < 5)
                text += (text.empty() ? "" : "\n") + m.text;
        if (!text.empty())
            ImGui::SetTooltip("%s", text.c_str());
    }
}

void DrawPressGraph(float height)
{
    static constexpr const char* kStep[] = { "Host to game", "Game to submit", "Submit to screen" };
    const GraphData& g = g_graph;
    ImGui::TextUnformatted("Input delay, one bar per press:");
    for (int i = 0; i < 3; ++i)
    {
        ImGui::SameLine();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float s = ImGui::GetFontSize() * 0.7f;
        ImGui::GetWindowDrawList()->AddRectFilled({ at.x, at.y + s * 0.25f },
                                                  { at.x + s, at.y + s * 1.25f }, kStepInk[i]);
        ImGui::Dummy({ s, s });
        ImGui::SameLine(0, 4);
        ImGui::TextUnformatted(kStep[i]);
    }
    const auto known = [](const InputTimer::Finished& f) {
        float sum = 0;
        for (int i = 0; i < 3; ++i)
            sum += float(std::max(f.ms[i], 0.0));
        return sum;
    };
    float longest = 40;
    for (const InputTimer::Finished& f : g.presses)
        longest = std::max(longest, known(f));
    const Plot p = MakePlot("presses", height, longest * 1.25f);
    ImGui::PushClipRect(p.at, p.at + p.size, true);
    const float by = longest > 400 ? 200 : longest > 160 ? 100 : longest > 80 ? 50 : 20;
    for (float ms = by; ms < p.top; ms += by)
        Guide(p, ms, (std::to_string(int(ms)) + " ms").c_str());
    if (g.presses.empty())
        p.d->AddText(p.at + ImVec2(60, p.size.y / 2), kInk, "Press something on the controller.");
    // Newest on the right. A bar is as wide as fits 40, whatever came in.
    const float pitch = p.size.x / 40;
    const float first = p.at.x + p.size.x - pitch * float(g.presses.size());
    float room = p.at.x;
    const InputTimer::Finished* under = nullptr;
    float hx = 0;
    const bool hovered = p.Hovered(hx);
    size_t mark = 0;
    for (size_t i = 0; i < g.presses.size(); ++i)
    {
        const InputTimer::Finished& f = g.presses[i];
        const float x = first + pitch * float(i);
        // The changes made before this press; before the first one shown they say nothing.
        std::string text;
        for (; mark < g.marks.size() && g.marks[mark].at < f.atNs; ++mark)
            text = g.marks[mark].text;
        if (i && !text.empty())
            MarkLine(p, x, { 0, text }, room);
        float ms = 0;
        for (int step = 0; step < 3; ++step)
            if (f.ms[step] > 0)
            {
                const float y0 = p.Y(ms);
                ms += float(f.ms[step]);
                p.d->AddRectFilled({ x + 2, p.Y(ms) }, { x + pitch - 1, std::max(y0 - 1, p.Y(ms) + 1) },
                                   kStepInk[step]);
            }
        if (hovered && hx + p.at.x >= x && hx + p.at.x < x + pitch)
            under = &f;
    }
    ImGui::PopClipRect();
    if (under)
        ImGui::SetTooltip("%s\nHost to game: %s ms\nGame to submit: %s ms\nSubmit to screen: %s ms\n"
                          "Total: %s ms", under->name, Ms(under->ms[0]).c_str(),
                          Ms(under->ms[1]).c_str(), Ms(under->ms[2]).c_str(),
                          Ms(under->ms[3]).c_str());
    // A bar of two steps looks like a fast press unless it is said.
    if (std::any_of(g.presses.begin(), g.presses.end(),
                    [](const InputTimer::Finished& f) { return f.ms[InputTimer::kTotal] < 0; }))
        ImGui::TextDisabled("A bar without a colour has no measurement for that step: it is not zero.");
    else
        ImGui::TextDisabled("Point at a bar or a line for its numbers.");
}

void DrawGraphs()
{
    if (!g_paused)
    {
        g_graph.now = NowNs();
        g_graph.source = PacingGraph::Recent(g_seconds, g_graph.frames);
        g_graph.presses = InputTimer::Recent(40);
        g_graph.marks = g_marks;
    }
    ImGui::Checkbox("Pause", &g_paused);
    for (const int s : { 10, 30 })
    {
        ImGui::SameLine();
        ImGui::BeginDisabled(g_paused);
        if (ImGui::RadioButton(s == 10 ? "10 seconds" : "30 seconds", g_seconds == s))
            g_seconds = s;
        ImGui::EndDisabled();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Yellow lines: something changed.");
    // The two share what the window has, less their two lines of text and the last one.
    const float left = ImGui::GetContentRegionAvail().y - 3 * ImGui::GetTextLineHeightWithSpacing() -
                       2 * ImGui::GetStyle().ItemSpacing.y;
    const float each = std::max(left / 2, ImGui::GetFontSize() * 4);
    DrawFrameGraph(each);
    DrawPressGraph(each);
}

// ---- the title's named values --------------------------------------------------------------
using Named = std::vector<LiveGuest::Value>;

// One control for the values from `from` up to `to`, which share a name: moving it sets them all.
void NamedControl(const Named& all, size_t from, size_t to)
{
    const LiveGuest::Value& v = all[from];
    double next = v.now;
    bool set = false;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    if (v.kind == LiveGuest::Value::Flag)
    {
        bool on = v.now != 0;
        set = ImGui::Checkbox("##v", &on);
        next = on;
    }
    else if (v.kind == LiveGuest::Value::Whole)
    {
        int n = int(v.now);
        set = ImGui::DragInt("##v", &n, 0.1f);
        next = n;
    }
    else
    {
        float f = float(v.now);
        set = ImGui::DragFloat("##v", &f, std::max(std::fabs(f) * 0.01f, 0.001f), 0, 0, "%.4g");
        next = f;
    }
    char text[32];
    snprintf(text, sizeof text, "%.4g", next);
    if (set)
        for (size_t i = from; i < to; ++i)
            if (LiveGuest::SetValue(all[i].id, v.name, next) && i == from)
                MarkHere(v.name, text);
    if (std::any_of(all.begin() + long(from), all.begin() + long(to),
                    [](const auto& x) { return x.changed; }))
    {
        ImGui::SameLine();
        if (ImGui::SmallButton("Undo"))
        {
            for (size_t i = from; i < to; ++i)
                if (all[i].changed)
                    LiveGuest::SetValue(all[i].id, v.name, all[i].before);
            MarkHere(v.name, "back");
        }
    }
}

void DrawNamed()
{
    static char text[64];
    ImGui::InputTextWithHint("##find", "zombie, speed, camera...", text, sizeof text);
    const Named all = LiveGuest::FindValues(text);
    ImGui::TextWrapped("%s", *text ? "Grey: not tried yet. Many are read once, at a load, and do "
                                     "nothing now. A wrong value can crash the game."
                                   : "Known to act at once, and what you changed. Type to search "
                                     "all of them.");
    if (!ImGui::BeginChild("named"))
    {
        ImGui::EndChild();
        return;
    }
    const float edge = ImGui::GetContentRegionAvail().x - ImGui::GetFontSize() * 9.5f;
    for (size_t from = 0, to; from < all.size(); from = to)
    {
        const LiveGuest::Value& v = all[from];
        bool same = true;
        for (to = from; to < all.size() && all[to].name == v.name && all[to].kind == v.kind; ++to)
            same = same && all[to].now == v.now;
        ImGui::PushID(v.name.c_str());
        ImGui::PushID(int(v.kind));
        const bool known = v.tried || v.changed;
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(
                                                 known ? ImGuiCol_Text : ImGuiCol_TextDisabled));
        bool each = false;
        if (to - from == 1)
            ImGui::TextUnformatted(v.name.c_str());
        else
            each = ImGui::TreeNodeEx("##each", ImGuiTreeNodeFlags_SpanAvailWidth |
                                     ImGuiTreeNodeFlags_AllowOverlap, "%s x%zu", v.name.c_str(),
                                     to - from);
        ImGui::PopStyleColor();
        ImGui::SameLine(edge);
        // Values that differ are not made alike by a slip of the mouse: open them, or go one by one.
        if (same)
            NamedControl(all, from, to);
        else
            ImGui::TextDisabled("they differ");
        if (each)
        {
            for (size_t i = from; i < to; ++i)
            {
                ImGui::PushID(int(all[i].id));
                ImGui::TextDisabled("%zu", i - from + 1);
                ImGui::SameLine(edge);
                NamedControl(all, i, i + 1);
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
        ImGui::PopID();
    }
    ImGui::EndChild();
}

// ---- the game's memory -----------------------------------------------------------------------
std::string Ago(int64_t atNs)
{
    const int64_t s = std::max<int64_t>((NowNs() - atNs) / 1'000'000'000, 0);
    return s < 60 ? std::to_string(s) + " s ago" : std::to_string(s / 60) + " min ago";
}

// The areas drawn over time, picked in the table below. These three are where trouble shows first.
std::set<std::string> g_heapGraphs{ "SW Texture heap", "Streaming world heap", "Zombie heap" };
int g_heapMinutes = 2;

void DrawHeapGraph(const LiveGuest::Heap& h, float height)
{
    const int64_t now = NowNs(), span = int64_t(g_heapMinutes) * 60'000'000'000;
    static std::vector<LiveGuest::HeapPoint> points;
    LiveGuest::HeapHistory(h.number, now - span, points);
    const float full = std::max(float(h.size), 1.0f);
    const Plot p = MakePlot(h.name.c_str(), height, full);
    ImGui::PushClipRect(p.at, p.at + p.size, true);
    const auto xOf = [&](int64_t at) { return p.size.x * (1 - float(double(now - at) / double(span))); };
    std::vector<ImVec2> line;
    const auto flush = [&] {
        if (line.size() > 1)
            p.d->AddPolyline(line.data(), int(line.size()), kBlue, 1.5f);
        line.clear();
    };
    int64_t last = 0;
    for (const LiveGuest::HeapPoint& q : points)
    {
        // No sample for a while: the area was gone, or nothing was allocated. Not a straight line.
        if (last && q.atNs - last > 4'000'000'000)
            flush();
        last = q.atNs;
        // Three pixels clear of the edge, so that a full area is a line and not a missing one.
        line.push_back({ p.at.x + xOf(q.atNs),
                         p.at.y + 3 + (p.size.y - 4) * (1 - std::min(float(q.used) / full, 1.0f)) });
    }
    flush();
    for (const Mark& m : g_marks)
        if (xOf(m.at) >= 0)
            p.d->AddLine({ p.at.x + xOf(m.at), p.at.y }, { p.at.x + xOf(m.at), p.at.y + p.size.y },
                         (kMarkInk & ~IM_COL32_A_MASK) | IM_COL32(0, 0, 0, 110));
    const std::string label = h.name + ": " + Ms((h.size - h.free) / 1048576.0) + " of " +
                              Ms(h.size / 1048576.0) + " MB";
    const ImVec2 at{ p.at.x + 4, p.at.y + p.size.y - ImGui::GetFontSize() - 2 };
    p.d->AddRectFilled(at - ImVec2(2, 0), at + ImGui::CalcTextSize(label.c_str()) + ImVec2(2, 0),
                       (kPlot & ~IM_COL32_A_MASK) | IM_COL32(0, 0, 0, 190));
    p.d->AddText(at, kInk, label.c_str());
    ImGui::PopClipRect();
    float hx;
    if (!p.Hovered(hx) || points.empty())
        return;
    const auto near = std::min_element(points.begin(), points.end(), [&](const auto& a, const auto& b) {
        return std::abs(xOf(a.atNs) - hx) < std::abs(xOf(b.atNs) - hx);
    });
    std::string text = Ms(near->used / 1048576.0) + " MB used, " + Ago(near->atNs);
    for (const Mark& m : g_marks)
        if (std::abs(xOf(m.at) - hx) < 5)
            text += "\n" + m.text;
    ImGui::SetTooltip("%s", text.c_str());
}

void DrawHeapGraphs(const std::vector<LiveGuest::Heap>& heaps)
{
    ImGui::SeparatorText("Over time");
    for (const int m : { 2, 10, 30 })
    {
        if (m != 2)
            ImGui::SameLine();
        if (ImGui::RadioButton((std::to_string(m) + " min").c_str(), g_heapMinutes == m))
            g_heapMinutes = m;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("The top is full.");
    for (const LiveGuest::Heap& h : heaps)
        if (g_heapGraphs.count(h.name))
            DrawHeapGraph(h, ImGui::GetFontSize() * 3.2f);
}

void DrawShortages()
{
    ImGui::SeparatorText("No room");
    const std::vector<LiveGuest::Shortage> all = LiveGuest::Shortages();
    if (all.empty())
        ImGui::TextDisabled("Nothing was refused or failed so far.");
    // Most of these are a few KB, which reads as 0.0 MB.
    const auto size = [](double bytes) {
        return bytes < 1048576.0 ? std::to_string(int(bytes / 1024.0 + 0.5)) + " KB"
                                 : Ms(bytes / 1048576.0) + " MB";
    };
    for (const LiveGuest::Shortage& s : all)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, s.failed ? kLong : kMarkInk);
        ImGui::TextWrapped("%s: %u %s", s.name.c_str(), s.times,
                           s.failed ? "failed, and the game crashes after one"
                           : s.times == 1 ? "texture left out" : "textures left out");
        ImGui::PopStyleColor();
        ImGui::TextDisabled("  last %s: asked %s, biggest piece %s", Ago(s.atNs).c_str(),
                            size(s.last).c_str(), size(s.largest).c_str());
        Why(("Most asked at once: " + size(s.biggest) + ". A texture that is left out "
             "is asked for again, so one can count more than once.").c_str());
    }
}

void DrawPortMemory()
{
    ImGui::SeparatorText("The port");
    const PerfStats::Memory m = PerfStats::MemoryNow();
    if (!m.ready)
    {
        ImGui::TextDisabled("Not read yet.");
        return;
    }
    ImGui::Text("Console memory: %.1f of %.0f MB free", m.consoleFreeMb, m.consoleMb);
    Why(("The block that stands for the console's 512 MB. The game's areas are inside it. Biggest "
         "free piece: " + Ms(m.consoleLargestMb) + " MB.").c_str());
    std::string s = "This process: " + (m.processMb < 0 ? std::string("N/A")
                                                        : std::to_string(int(m.processMb)) + " MB");
    if (m.systemFreeMb >= 0)
        s += ", " + std::to_string(int(m.systemFreeMb)) + " MB free in the system";
    ImGui::TextUnformatted(s.c_str());
    ImGui::Text("Textures: %.0f MB in %zu, %.0f MB set aside", m.gpu.textureMb, m.gpu.textures,
                m.gpu.blockMb);
    if (m.gpu.usedMb >= 0)
        ImGui::Text("Graphics memory: %.0f of %.0f MB", m.gpu.usedMb, m.gpu.budgetMb);
}

// ---- what is on screen, where, and what is being loaded ------------------------------------------
void DrawScene()
{
    const HitchList::Scene s = HitchList::Now();
    ImGui::SeparatorText("Where");
    const LiveGuest::Place p = LiveGuest::Where();
    if (!p.known)
        ImGui::TextDisabled("No level is running.");
    else
    {
        ImGui::Text("Chuck: %.1f, %.1f, %.1f", double(p.x), double(p.y), double(p.z));
        ImGui::SameLine();
        if (ImGui::SmallButton("Write to the log"))
        {
            fprintf(stderr, "[live-panel] here: %.2f %.2f %.2f, zone %d (%.1f away), %u draws, %s\n",
                    double(p.x), double(p.y), double(p.z), p.zone, double(p.zoneDistance), s.draws,
                    LiveGuest::MissionClock().c_str());
            g_note = "Written to the log.";
        }
        if (p.zone < 0)
            ImGui::TextDisabled("Zone: not known yet");
        else
            ImGui::Text("Zone %d, by the scenery around him. %d of %d loaded.", p.zone, p.zonesReady,
                        p.zones);
        Why("The game streams its world in zones. Where two meet, this can name either.");
    }
    ImGui::SeparatorText("In the picture");
    ImGui::Text("Draw calls: %u", s.draws);
    const HitchRecorder::Crowd c = HitchRecorder::CrowdNow();
    if (c.all < 0 && c.drawn < 0)
        ImGui::TextDisabled("Zombies: the game is not counting any.");
    else
    {
        const auto n = [](int v) { return v < 0 ? std::string("N/A") : std::to_string(v); };
        ImGui::Text("Zombies: %s in the level, %s drawn", n(c.all).c_str(), n(c.drawn).c_str());
        ImGui::Text("  detail: %s close, %s middle, %s far", n(c.close).c_str(),
                    n(c.middle).c_str(), n(c.far).c_str());
        Why("The game's own count for its three models of each zombie. Zombie detail moves it.");
    }
    ImGui::Text("New textures: %u this frame, %u in the last second (%.1f MB)", s.textures,
                s.texturesSecond, s.textureMbSecond);
    ImGui::SeparatorText("Loading");
    ImGui::Text("%.1f MB/s in %u reads", s.readMbSecond, s.readsSecond);
    if (!ImGui::BeginTable("files", 3, kTable | ImGuiTableFlags_ScrollY))
        return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("File", 0, 2.6f);
    ImGui::TableSetupColumn("MB", 0, 0.7f);
    ImGui::TableSetupColumn("Read", 0, 1.1f);
    ImGui::TableHeadersRow();
    for (const FileUse& u : FileUse_Latest())
    {
        Cell(u.name);
        Cell(Ms(double(u.bytes) / 1048576));
        // Most reads end within a millisecond: one a moment ago counts as still going on.
        Cell(u.reading || NowNs() - u.lastNs < 500'000'000 ? "now" : Ago(u.lastNs));
    }
    ImGui::EndTable();
}

// ---- the long frames ----------------------------------------------------------------------------
void DrawHitches()
{
    static bool onlyPlay = true;
    ImGui::TextWrapped("Frames that took half as long again as the usual one, and what happened "
                       "around them: suspects, not proof. Also kept while this panel is closed.");
    ImGui::Checkbox("Only while playing", &onlyPlay);
    ImGui::SameLine();
    if (ImGui::Button("Clear"))
        HitchList::Clear();
    if (!ImGui::BeginChild("hitches"))
    {
        ImGui::EndChild();
        return;
    }
    int shown = 0;
    const std::deque<HitchList::Hitch>& all = HitchList::Latest();
    for (auto h = all.rbegin(); h != all.rend() && shown < 12; ++h)
    {
        if (onlyPlay && !h->playing)
            continue;
        ++shown;
        std::string head = Ms(h->ms) + " ms, usually " + Ms(h->usual) + ". " + Ago(h->toNs);
        if (h->frames > 1)
            head += ", " + std::to_string(h->frames) + " in a row";
        if (!h->playing)
            head += std::string(" (") + h->state + ")";
        ImGui::Separator();
        ImGui::PushStyleColor(ImGuiCol_Text, kLong);
        ImGui::TextUnformatted(head.c_str());
        ImGui::PopStyleColor();
        for (const std::string& a : h->around)
            ImGui::TextWrapped("%s", a.c_str());
    }
    if (!shown)
        ImGui::TextDisabled("None so far.");
    ImGui::EndChild();
}

void DrawMemory()
{
    static bool small = false;
    std::vector<LiveGuest::Heap> heaps = LiveGuest::Heaps();
    const auto mb = [](uint32_t bytes) { return Ms(bytes / 1048576.0); };
    ImGui::TextWrapped("The game shares one fixed block between these areas, as on the console. "
                       "One that is full cannot take from another. Red: it changes as you play and is "
                       "nearly full.");
    ImGui::Checkbox("Show areas under 4 MB", &small);
    if (heaps.empty())
    {
        ImGui::TextDisabled("Waiting for the game to allocate something.");
        return;
    }
    // By size, so that a row stays where it is while its numbers move.
    std::stable_sort(heaps.begin(), heaps.end(), [](const auto& a, const auto& b) {
        return a.size > b.size;
    });
    DrawHeapGraphs(heaps);
    DrawShortages();
    DrawPortMemory();
    ImGui::SeparatorText("Every area");
    if (!ImGui::BeginTable("heaps", 4, kTable | ImGuiTableFlags_ScrollY,
                           ImVec2(0, std::max(ImGui::GetContentRegionAvail().y,
                                              ImGui::GetFontSize() * 14))))
        return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Area", 0, 2.2f);
    ImGui::TableSetupColumn("Used, MB", 0, 2.0f);
    ImGui::TableSetupColumn("Free", 0, 0.8f);
    ImGui::TableSetupColumn("Lowest", 0, 0.9f);
    ImGui::TableHeadersRow();
    for (const LiveGuest::Heap& h : heaps)
    {
        if (!h.size || (!small && h.size < 4u << 20))
            continue;
        const float used = 1 - float(h.free) / float(h.size);
        ImGui::TableNextColumn();
        const bool graphed = g_heapGraphs.count(h.name) != 0;
        if (ImGui::Selectable((h.name + "##" + std::to_string(h.number)).c_str(), graphed))
        {
            if (graphed)
                g_heapGraphs.erase(h.name);
            else
                g_heapGraphs.insert(h.name);
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s\nBiggest single free piece: %s MB\nClick: over time, or not",
                              h.name.c_str(),
                              mb(h.largest).c_str());
        ImGui::TableNextColumn();
        // Many are made exactly as large as the one thing they hold. Full is a warning only in an
        // area that fills and empties as the game runs.
        const bool full = used > 0.95f && h.highest - h.lowest > h.size / 100;
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, full ? IM_COL32(190, 60, 52, 255)
                                                           : IM_COL32(38, 98, 166, 255));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 0));
        ImGui::ProgressBar(used, ImVec2(-1, ImGui::GetTextLineHeight()),
                           (mb(h.size - h.free) + " of " + mb(h.size)).c_str());
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        Cell(mb(h.free));
        Cell(mb(h.lowest));
    }
    ImGui::EndTable();
}

void DrawReadout(float scale)
{
    const ImGuiIO& io = ImGui::GetIO();
    // Under the performance panel when that has the corner.
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 16 * scale,
                                   std::max(PerfPanel::TopRightEnd() + 8 * scale, 16 * scale)),
                            ImGuiCond_Always,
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
            ImGui::Text("Side %c: counting in %.1f s", 'A' + g_at, SettleLeft());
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
    LiveGuest::KeepHeapHistory();
    FileUse_Keep();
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
    HitchList::Note(g_open ? "this panel opened" : "this panel closed");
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
                io.MouseDrawCursor = i.drawn;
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
    ImGui::GetStyle().MouseCursorScale = scale;
    const bool touchpad = ImGui::GetIO().MouseDrawCursor;
    bool keep = true;
    const auto place = [&](float x, float y, float w, float h) {
        ImGui::SetNextWindowPos(ImVec2(x * scale, y * scale), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(w * scale, h * scale), ImGuiCond_FirstUseEver);
    };
    place(16, 16, 440, 700);
    if (ImGui::Begin("Live panel", &keep, ImGuiWindowFlags_NoCollapse))
    {
        if (g_note.empty())
            ImGui::TextDisabled(touchpad ? "A press with two fingers closes. Two fingers scroll."
                                         : "F5 closes. The controller still plays the game.");
        else
            ImGui::TextColored(ImVec4(0.5f, 0.9f, 0.7f, 1), "%s", g_note.c_str());
        ImGui::PushItemWidth(ImGui::GetFontSize() * 13);
        if (ImGui::BeginTabBar("tabs"))
        {
            if (ImGui::BeginTabItem("Settings"))
            {
                ImGui::SeparatorText("Compare");
                DrawSides();
                ImGui::SeparatorText("Values");
                DrawValues();
                ImGui::SeparatorText("Presets");
                DrawPresets();
                ImGui::SeparatorText("My settings");
                DrawSettingsFile();
                ImGui::SeparatorText("Performance panel");
                DrawPerformance();
                ImGui::SeparatorText("Tools");
                DrawTools();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Game"))
            {
                DrawGame();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Values"))
            {
                DrawNamed();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Memory"))
            {
                DrawMemory();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Scene"))
            {
                DrawScene();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Hitches"))
            {
                DrawHitches();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::PopItemWidth();
    }
    ImGui::End();
    place(472, 16, 520, 220);
    if (ImGui::Begin("Numbers", nullptr, ImGuiWindowFlags_NoCollapse))
        DrawNumbers();
    ImGui::End();
    if (g_graphs)
    {
        place(472, 246, 790, 400);
        if (ImGui::Begin("Graphs", &g_graphs, ImGuiWindowFlags_NoCollapse))
            DrawGraphs();
        ImGui::End();
    }
    if (!keep)           // the title bar's X
    {
        g_open = false;
        Unsettle();
    }
    g_wantsText = ImGui::GetIO().WantTextInput;
    g_busy = ImGui::IsAnyItemActive() ||
             ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
}

void Frame(double ms, const HitchList::Rendered& drawn)
{
    if (!Enabled() || ms <= 0)
        return;
    LiveGuest::ValuesTick();
    std::lock_guard<std::mutex> lock(g_m);
    // A loading screen explains a drop in a heap and a long frame alike.
    static std::string state = "?";
    if (const char* now = SpeedrunBlock_StateName(); state != now)
    {
        state = now;
        MarkHere("Game", state);
    }
    HitchList::Frame(ms, drawn);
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
