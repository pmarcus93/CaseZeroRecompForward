// The performance panel. See perf_panel.h.
#include "perf_panel.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../gpu/vd.h"
#include "dear_imgui.h"
#include "pacing_graph.h"
#include "perf_stats.h"
#include "settings.h"
#include "window.h"

namespace PerfPanel
{
namespace
{
using namespace czimgui;

// The live panel's graph colours: checked for colour blindness, and red means the same in both.
constexpr ImU32 kEven = IM_COL32(51, 140, 237, 255), kUneven = IM_COL32(240, 80, 70, 255),
    kGrid = IM_COL32(120, 120, 130, 110), kTrack = IM_COL32(120, 120, 130, 60),
    kPlain = IM_COL32(130, 150, 180, 255), kMost = IM_COL32(240, 190, 70, 255),
    kText = IM_COL32(230, 230, 230, 255), kQuiet = IM_COL32(210, 210, 218, 255);

constexpr size_t kFrames = 300;   // the graph's width, in frames
constexpr int kMoreHeld = 7;      // held[7] = seven refreshes or more

std::string Format(const char* format, ...) IM_FMTARGS(1);
std::string Format(const char* format, ...)
{
    char b[96];
    va_list args;
    va_start(args, format);
    vsnprintf(b, sizeof b, format, args);
    va_end(args);
    return b;
}

int HeldOf(float ms, float refreshMs)
{
    return std::clamp(int(std::lround(ms / refreshMs)), 1, kMoreHeld);
}

// The texts are renewed four times a second: at every frame nobody could read them.
struct Texts
{
    std::string fps, screen, spread, held, late;
    float median = 0;
    int usual = 0;                // the refreshes most frames were held, 0 = not known
};
const Texts& Latest(const std::vector<float>& frames, PacingGraph::Source source, float refreshMs,
                    const int (&late)[4])
{
    static Texts t;
    static std::chrono::steady_clock::time_point made{};
    const auto now = std::chrono::steady_clock::now();
    if (now - made < std::chrono::milliseconds(250) || frames.empty())
        return t;
    made = now;

    std::vector<float> sorted = frames;
    std::nth_element(sorted.begin(), sorted.begin() + long(sorted.size() / 2), sorted.end());
    t.median = sorted[sorted.size() / 2];
    double mean = 0, var = 0;
    for (const float v : frames)
        mean += v;
    mean /= double(frames.size());
    for (const float v : frames)
        var += (v - mean) * (v - mean);
    t.fps = Format("%.1f fps", 1000.0 / mean);
    t.spread = Format("Median %.1f ms, spread %.1f ms", t.median,
                      std::sqrt(var / double(frames.size())));

    const int us = Vd_VblankPeriodUs();    // half the frame cap's period
    t.screen = us > 1000 ? Format("cap %ld", std::lround(500000.0 / us)) : std::string("no cap");
    if (refreshMs > 0)
        t.screen += Format(", %.0f Hz", 1000.0 / refreshMs);

    // How many refreshes the frames stayed up for, the three commonest. Only the display's own times
    // say so: rounding the game's would call a steady 33.3 ms at 75 Hz (2.5 refreshes) uneven.
    t.held.clear();
    t.late.clear();
#if defined(__APPLE__)       // only there is it known (shown_frames.h)
    if (source == PacingGraph::Source::Display)
        t.late = Format("Late frames: game %d, GPU %d, screen %d", late[int(LateFrame::Game)],
                        late[int(LateFrame::Gpu)], late[int(LateFrame::Screen)]);
    else
        t.late = "No display times";
#else
    (void)late;
#endif
    t.usual = 0;
    if (refreshMs > 0 && source == PacingGraph::Source::Display)
    {
        int held[kMoreHeld + 1] = {};
        for (const float v : frames)
            ++held[HeldOf(v, refreshMs)];
        for (int n = 0; n < 3; ++n)
        {
            const int k = int(std::max_element(held, held + kMoreHeld + 1) - held);
            const long percent = std::lround(100.0 * held[k] / double(frames.size()));
            if (!percent)
                break;
            if (!n)
                t.usual = k;
            t.held += Format("%s%d%s (%ld%%)", n ? ", " : "Refreshes held: ", k,
                             k == kMoreHeld ? "+" : "", percent);
            held[k] = 0;
        }
    }
    return t;
}

void Quiet(const std::string& text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, kQuiet);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopStyleColor();
}
// `right` is the edge the text ends on, from the start of the line.
void RightOf(float left, float right, const std::string& text, ImU32 ink)
{
    ImGui::SameLine(0, 0);
    ImGui::SetCursorPosX(left + right - ImGui::CalcTextSize(text.c_str()).x);
    ImGui::PushStyleColor(ImGuiCol_Text, ink);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopStyleColor();
}

// THE LINE: one step a frame, at the height of the time it stayed up. Even pacing is flat;
// judder is a square wave between two guides. Red is a frame held for another number of refreshes
// than most or, without the display's times, one 2 ms off the median.
void DrawLine(const std::vector<float>& frames, const Texts& t, float refreshMs, ImVec2 size)
{
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImGui::Dummy(size);
    // The top follows the median, not the worst frame, and is a whole number of refreshes.
    float top = std::max(40.0f, t.median * 2.2f);
    if (refreshMs > 0)
        top = refreshMs * float(std::clamp(int(std::ceil(t.median * 2.2f / refreshMs)), 4, 24));
    const auto yOf = [&](float ms) {
        return std::floor(at.y + size.y * (1 - std::min(ms / top, 1.0f)));
    };
    const float em = ImGui::GetFontSize();
    if (refreshMs > 0)
    {
        const bool named = size.y * refreshMs / top > em * 1.1f;
        for (int k = 1; float(k) * refreshMs < top - 0.01f; ++k)
        {
            const float y = yOf(float(k) * refreshMs);
            d->AddLine({ at.x, y }, { at.x + size.x, y }, kGrid);
            if (named)
                d->AddText({ at.x, y - em }, kQuiet, std::to_string(k).c_str());
        }
    }
    d->AddLine({ at.x, at.y + size.y }, { at.x + size.x, at.y + size.y }, kGrid);

    const float step = size.x / float(kFrames), thick = std::max(2.0f, em * 0.12f);
    const auto inkOf = [&](float ms) {
        const bool usual = t.usual ? HeldOf(ms, refreshMs) == t.usual
                                   : std::fabs(ms - t.median) < 2.0f;
        return usual ? kEven : kUneven;
    };
    // Rectangles, not a smoothed line, and frames of one height and colour in one.
    float x = at.x + size.x - step * float(frames.size()), before = 0;
    ImU32 inkBefore = 0;
    for (size_t i = 0; i < frames.size();)
    {
        const float y = yOf(frames[i]);
        const ImU32 ink = inkOf(frames[i]);
        size_t end = i + 1;
        while (end < frames.size() && yOf(frames[end]) == y && inkOf(frames[end]) == ink)
            ++end;
        const float x1 = x + step * float(end - i);
        if (i && y != before)
            d->AddRectFilled({ x, std::min(y, before) }, { x + thick, std::max(y, before) + thick },
                             inkBefore == kUneven ? kUneven : ink);   // both sides of a spike
        d->AddRectFilled({ x, y }, { std::max(x1, x + thick), y + thick }, ink);
        before = y;
        inkBefore = ink;
        x = x1;
        i = end;
    }
}

void DrawPacing(float width, float graphHeight)
{
    static std::vector<float> frames;
    int late[4];
    const PacingGraph::Source source = PacingGraph::Last(kFrames, frames, late);
    const uint64_t ns = Host_DisplayRefreshNs();
    const float refreshMs = ns ? float(double(ns) * 1e-6) : 0;
    const Texts& t = Latest(frames, source, refreshMs, late);
    const float left = ImGui::GetCursorPosX();
    if (frames.empty())
    {
        Quiet("No frames yet");
        ImGui::Dummy({ width, graphHeight });
        return;
    }
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.5f);
    ImGui::TextUnformatted(t.fps.c_str());
    ImGui::PopFont();
    RightOf(left, width, t.screen, kQuiet);
    Quiet(t.spread);
    if (!t.held.empty())
        Quiet(t.held);
    if (!t.late.empty())
        Quiet(t.late);
    DrawLine(frames, t, refreshMs, { width, graphHeight });
}

// The smaller panels' frame rate, over the last second. The full panel's is over its graph's 300
// frames, which is ten seconds at 30 fps: too slow for a panel with nothing else to show a drop.
const std::string& LatestFps()
{
    static std::string text;
    static std::chrono::steady_clock::time_point made{};
    const auto now = std::chrono::steady_clock::now();
    if (now - made < std::chrono::milliseconds(250))
        return text;
    made = now;
    static std::vector<PacingGraph::Sample> samples;
    PacingGraph::Recent(1.0, samples);
    double ms = 0;
    for (const PacingGraph::Sample& s : samples)
        ms += s.ms;
    text = samples.empty() ? "- fps" : Format("%.1f fps", 1000.0 * double(samples.size()) / ms);
    return text;
}

// The frame rate alone, or with the full panel's graph under it and none of its texts.
void DrawSmall(bool graph)
{
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.5f);
    ImGui::TextUnformatted(LatestFps().c_str());
    ImGui::PopFont();
    if (!graph)
        return;
    const float em = ImGui::GetFontSize();
    const ImVec2 size(em * 21, em * 5);
    static std::vector<float> frames;
    int late[4];
    const PacingGraph::Source source = PacingGraph::Last(kFrames, frames, late);
    const uint64_t ns = Host_DisplayRefreshNs();
    const float refreshMs = ns ? float(double(ns) * 1e-6) : 0;
    if (frames.empty())
        ImGui::Dummy(size);
    else
        DrawLine(frames, Latest(frames, source, refreshMs, late), refreshMs, size);
}

// Drawn here because the font has no pictures: a chip with its pins, a card with its fan, a
// memory stick with its contacts, a thermometer, a bolt, and a window with a graph in it.
void CpuIcon(ImDrawList* d, ImVec2 at, float s, ImU32 ink)
{
    const float line = std::max(1.0f, s * 0.08f), in = s * 0.2f;
    d->AddRect(at + ImVec2(in, in), at + ImVec2(s - in, s - in), ink, s * 0.08f, line);
    d->AddRectFilled(at + ImVec2(s * 0.38f, s * 0.38f), at + ImVec2(s * 0.62f, s * 0.62f), ink);
    for (int i = 0; i < 3; ++i)
    {
        const float a = s * (0.32f + 0.18f * float(i)), h = line / 2;
        d->AddRectFilled(at + ImVec2(a - h, 0), at + ImVec2(a + h, in), ink);
        d->AddRectFilled(at + ImVec2(a - h, s - in), at + ImVec2(a + h, s), ink);
        d->AddRectFilled(at + ImVec2(0, a - h), at + ImVec2(in, a + h), ink);
        d->AddRectFilled(at + ImVec2(s - in, a - h), at + ImVec2(s, a + h), ink);
    }
}
void GpuIcon(ImDrawList* d, ImVec2 at, float s, ImU32 ink)
{
    const float line = std::max(1.0f, s * 0.08f);
    d->AddRectFilled(at + ImVec2(0, s * 0.1f), at + ImVec2(line, s * 0.9f), ink);   // the bracket
    d->AddRect(at + ImVec2(line, s * 0.2f), at + ImVec2(s, s * 0.74f), ink, s * 0.06f, line);
    d->AddCircle(at + ImVec2(s * 0.62f, s * 0.47f), s * 0.17f, ink, 0, line);
    d->AddRectFilled(at + ImVec2(s * 0.22f, s * 0.36f), at + ImVec2(s * 0.34f, s * 0.58f), ink);
    d->AddRectFilled(at + ImVec2(s * 0.25f, s * 0.74f), at + ImVec2(s * 0.65f, s * 0.86f), ink);
}

void RamIcon(ImDrawList* d, ImVec2 at, float s, ImU32 ink)
{
    const float line = std::max(1.0f, s * 0.08f);
    d->AddRect(at + ImVec2(0, s * 0.22f), at + ImVec2(s, s * 0.68f), ink, s * 0.06f, line);
    for (int i = 0; i < 3; ++i)
    {
        const float x = s * (0.18f + 0.24f * float(i));
        d->AddRectFilled(at + ImVec2(x, s * 0.34f), at + ImVec2(x + s * 0.15f, s * 0.56f), ink);
    }
    for (int i = 0; i < 5; ++i)
    {
        const float x = s * (0.1f + 0.18f * float(i));
        d->AddRectFilled(at + ImVec2(x, s * 0.68f), at + ImVec2(x + line, s * 0.84f), ink);
    }
}

void HeatIcon(ImDrawList* d, ImVec2 at, float s, ImU32 ink)
{
    const float line = std::max(1.0f, s * 0.08f), x = s * 0.42f;
    d->AddRect(at + ImVec2(x - s * 0.12f, 0), at + ImVec2(x + s * 0.12f, s * 0.72f), ink, s * 0.12f,
               line);
    d->AddCircleFilled(at + ImVec2(x, s * 0.78f), s * 0.21f, ink);
    d->AddRectFilled(at + ImVec2(x - line / 2, s * 0.3f), at + ImVec2(x + line / 2, s * 0.7f), ink);
    for (int i = 0; i < 3; ++i)
    {
        const float y = s * (0.14f + 0.16f * float(i));
        d->AddRectFilled(at + ImVec2(s * 0.66f, y), at + ImVec2(s * 0.84f, y + line), ink);
    }
}
void PowerIcon(ImDrawList* d, ImVec2 at, float s, ImU32 ink)
{
    const auto p = [&](float x, float y) { return at + ImVec2(s * x, s * y); };
    d->AddTriangleFilled(p(0.62f, 0), p(0.18f, 0.58f), p(0.54f, 0.58f), ink);
    d->AddTriangleFilled(p(0.38f, 1), p(0.82f, 0.42f), p(0.46f, 0.42f), ink);
}
void PanelIcon(ImDrawList* d, ImVec2 at, float s, ImU32 ink)
{
    const float line = std::max(1.0f, s * 0.08f);
    const auto p = [&](float x, float y) { return at + ImVec2(s * x, s * y); };
    d->AddRect(p(0, 0.12f), p(1, 0.88f), ink, s * 0.08f, line);
    d->AddRectFilled(p(0, 0.12f), p(1, 0.28f), ink, s * 0.08f);
    const ImVec2 graph[] = { p(0.16f, 0.7f), p(0.38f, 0.48f), p(0.58f, 0.64f), p(0.84f, 0.42f) };
    d->AddPolyline(graph, 4, ink, line);
}

struct Reading
{
    const char* name;
    void (*icon)(ImDrawList*, ImVec2, float, ImU32);
    std::string value;
    ImU32 ink = kText;
};
void Box(ImDrawList* d, ImVec2 at, ImVec2 size, const Reading& r)
{
    const float em = ImGui::GetFontSize(), s = em * 1.6f;
    d->AddRectFilled(at, at + size, kTrack, em * 0.25f);
    d->AddRect(at, at + size, kGrid, em * 0.25f);
    r.icon(d, at + ImVec2(em * 0.4f, (size.y - s) / 2), s, r.ink);
    const ImVec2 text = at + ImVec2(em * 0.4f + s + em * 0.75f, (size.y - em * 2.1f) / 2);
    d->AddText(text, kQuiet, r.name);
    d->AddText(text + ImVec2(0, em * 1.05f), r.ink, r.value.c_str());
}

// The bars are shares of the frame, and overlap in time. The longest is coloured, red when that
// part is busy for nearly the whole frame and so is what holds it back.
void DrawBars(const PerfStats::Snapshot& s, float width, float pitch)
{
    constexpr const char* kNames[PerfStats::kParts] = { "Game logic", "Game drawing", "Commands",
                                                        "Renderer", "GPU" };
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float em = ImGui::GetFontSize(), numbers = em * 10.6f, bar = em * 11.2f;
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImGui::Dummy({ width, pitch * float(PerfStats::kParts) });
    const int longest = int(std::max_element(s.ms, s.ms + PerfStats::kParts) - s.ms);
    for (int i = 0; i < PerfStats::kParts; ++i)
    {
        const bool known = s.ready && s.ms[i] >= 0, most = known && i == longest;
        const ImU32 ink = most ? kText : kQuiet;
        const ImVec2 row = at + ImVec2(0, pitch * float(i) + (pitch - em) / 2);
        d->AddText(row, ink, kNames[i]);
        const std::string ms = known ? Format("%.1f ms", s.ms[i]) : s.ready ? "no data" : "";
        d->AddText(row + ImVec2(numbers - ImGui::CalcTextSize(ms.c_str()).x, 0), ink, ms.c_str());
        const ImVec2 from = row + ImVec2(bar, em * 0.2f), size(width - bar, em * 0.6f);
        d->AddRectFilled(from, from + size, kTrack);
        if (!known)
            continue;
        const float share = float(std::min(1.0, s.ms[i] / s.frameMs));
        d->AddRectFilled(from, from + ImVec2(size.x * share, size.y),
                         !most ? kPlain : share >= 0.9f ? kUneven : kMost);
    }
}

// The machine as a whole, two boxes a row.
std::vector<Reading> Machine(const PerfStats::Snapshot& s)
{
    const auto percent = [&](const char* name, auto icon, double v) {
        return s.ready && v >= 0 ? Reading{ name, icon, Format("%.0f%%", v), v >= 90 ? kUneven : kText }
                                 : Reading{ name, icon, "-" };
    };
    const double gpu = s.ms[PerfStats::Gpu];
    std::vector<Reading> all = {
        percent("CPU", CpuIcon, s.cpuPercent),
        percent("GPU", GpuIcon, gpu < 0 ? -1 : std::min(100.0, 100 * gpu / s.frameMs)),
        { "RAM", RamIcon, s.ready && s.memoryMb >= 0 ? Format("%.1f GB", s.memoryMb / 1024) : "-" }
    };
#if defined(__APPLE__)       // only Apple systems tell these two
    const bool hot = s.heat && (!strcmp(s.heat, "serious") || !strcmp(s.heat, "critical"));
    all.push_back({ "Heat", HeatIcon, s.heat ? s.heat : "-", hot ? kUneven : kText });
    all.push_back({ "Power", PowerIcon, !s.ready ? "-" : s.lowPower ? "low" : "normal",
                    s.lowPower ? kMost : kText });
#endif
    // Drawn by the renderer's own thread, so its cost is inside Renderer.
    all.push_back({ "Panel", PanelIcon, s.ready ? Format("%.2f ms", s.panelMs) : "-" });
    return all;
}

void DrawParts(float width)
{
    const PerfStats::Snapshot s = PerfStats::Read();
    const std::vector<Reading> machine = Machine(s);
    const float em = ImGui::GetFontSize(), gap = em * 0.4f;
    const ImVec2 box(em * 7.4f, em * 2.6f);
    const int rows = int(machine.size() + 1) / 2;
    const float boxes = 2 * box.x + gap, height = float(rows) * (box.y + gap) - gap;
    // The bars are spread over the height of the boxes, unless that would crowd them.
    DrawBars(s, width - boxes - em, std::max(height / float(PerfStats::kParts), em * 1.2f));
    ImGui::SameLine(0, em);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::Dummy({ boxes, height });
    for (size_t i = 0; i < machine.size(); ++i)
        Box(ImGui::GetWindowDrawList(),
            at + ImVec2(float(i % 2) * (box.x + gap), float(i / 2) * (box.y + gap)), box, machine[i]);
}

float g_topRightEnd = 0;
} // namespace

float TopRightEnd() { return g_topRightEnd; }

void Build(float scale)
{
    g_topRightEnd = 0;
    const CzPerfPanel shown = PacingGraph::Shown();
    if (shown == CzPerfPanel::Off)
        return;
    const CzPanelCorner corner = Settings_PerfPanelCorner();
    const bool right = corner == CzPanelCorner::TopRight || corner == CzPanelCorner::BottomRight,
               bottom = corner == CzPanelCorner::BottomLeft || corner == CzPanelCorner::BottomRight;
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float gap = 8 * scale;
    ImGui::SetNextWindowPos({ right ? screen.x - gap : gap, bottom ? screen.y - gap : gap },
                            ImGuiCond_Always, { right ? 1.0f : 0.0f, bottom ? 1.0f : 0.0f });
    ImGui::SetNextWindowBgAlpha(float(Settings_PerfPanelOpacity()) / 100);
    // Behind the live panel's windows, whichever was opened first.
    if (ImGui::Begin("Performance", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                         ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                         ImGuiWindowFlags_NoBringToFrontOnFocus))
    {
        const float em = ImGui::GetFontSize(), width = em * 32;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(em * 0.5f, em * 0.15f));
        if (shown != CzPerfPanel::Full)
            DrawSmall(shown == CzPerfPanel::Graph);
        else if (Settings_PerfPanelWide())
        {
            ImGui::BeginGroup();
            DrawPacing(em * 21, em * 5);
            ImGui::EndGroup();
            ImGui::SameLine(0, em * 1.2f);
            ImGui::BeginGroup();
            DrawParts(width);
            ImGui::EndGroup();
        }
        else
        {
            DrawPacing(width, em * 6);
            ImGui::Dummy({ width, em * 0.2f });
            DrawParts(width);
        }
        ImGui::PopStyleVar();
        if (right && !bottom)
            g_topRightEnd = ImGui::GetWindowPos().y + ImGui::GetWindowSize().y;
    }
    ImGui::End();
}
} // namespace PerfPanel
