// The live panel's list of long frames (hitch_list.h).
#include "hitch_list.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>

#include "../cpu/hitch_recorder.h"
#include "../cpu/live_guest.h"
#include "../cpu/speedrun_block.h"
#include "../kernel/vfs.h"
#include "pacing_graph.h"

namespace HitchList
{
namespace
{
constexpr int64_t kMs = 1'000'000;
constexpr int64_t kJoin = 250 * kMs;    // long frames closer than this are one entry
constexpr size_t kKept = 60;

// What one present added. `at` is when it was called.
struct Step
{
    int64_t at;
    uint32_t draws;
    uint64_t textures, textureBytes, pipelines, pipelineNs, reads, readBytes, readNs;
    double gpuMs;
};
std::deque<Step> g_steps;
std::deque<std::pair<int64_t, std::string>> g_notes;
std::deque<Hitch> g_list;
std::deque<float> g_recent;             // frame times, for the median
int64_t g_seen = 0;                     // the newest pacing sample looked at

int64_t NowNs()
{
    return std::chrono::nanoseconds(std::chrono::steady_clock::now().time_since_epoch()).count();
}

template <typename T> double MedianOf(std::vector<T> v)
{
    if (v.empty())
        return 0;
    std::nth_element(v.begin(), v.begin() + long(v.size() / 2), v.end());
    return double(v[v.size() / 2]);
}

std::string F(const char* format, auto... a)
{
    char b[256];
    snprintf(b, sizeof b, format, a...);
    return b;
}

// The title's counter names say "(ms)", and ours start with "cz:".
std::string ScopeName(const char* name)
{
    std::string s = strncmp(name, "cz:", 3) ? name : name + 3;
    if (const size_t at = s.find("(ms)"); at != std::string::npos)
        s.erase(at);
    return s;
}

// Everything seen from a little before the long frame began: what is late on screen was made two or
// three frames earlier.
void Explain(Hitch& h)
{
    h.around.clear();
    const int64_t lead = std::clamp(int64_t(h.usual * 3 * float(kMs)), 50 * kMs, 150 * kMs);
    const int64_t from = h.fromNs - lead, to = h.toNs;
    const auto say = [&](std::string s) { h.around.push_back(std::move(s)); };

    if (h.late != LateFrame::No)
        say(LateFrame_Text(h.late));
    for (const auto& [at, what] : g_notes)
        if (at >= from && at <= to)
            say("Changed: " + what);

    // The title's own frame first: late there, the rest is detail.
    const std::vector<HitchRecorder::GameFrameInfo> game = HitchRecorder::FramesBetween(from, to);
    const double usualGame = HitchRecorder::UsualFrameMs();
    const auto worst = std::max_element(game.begin(), game.end(), [](const auto& a, const auto& b) {
        return a.ms < b.ms;
    });
    bool onTime = false;
    if (worst == game.end())
        say("The game finished no frame of its own");
    else if (worst->ms > usualGame * 1.4 && worst->ms > usualGame + 4)
    {
        std::string s = F("The game's own frame: %.0f ms, usually %.0f", worst->ms, usualGame);
        if (worst->cpuMs >= 0)
            s += F(" (working %.0f, standing still %.0f)", worst->cpuMs,
                   std::max(worst->ms - worst->cpuMs, 0.0));
        say(std::move(s));
        for (const auto& g : worst->grew)
            if (g.name)
                say(F("  %s: %.1f ms, usually %.1f", ScopeName(g.name).c_str(), double(g.ms),
                      double(g.usual)));
    }
    else
    {
        onTime = true;
        say(F("The game's own frames were on time (%.0f ms)", worst->ms));
    }

    Step sum{};
    double gpu = 0;
    std::vector<double> gpuUsual;
    for (const Step& s : g_steps)
    {
        gpuUsual.push_back(s.gpuMs);
        if (s.at < from || s.at > to)
            continue;
        sum.textures += s.textures;
        sum.textureBytes += s.textureBytes;
        sum.pipelines += s.pipelines;
        sum.pipelineNs += s.pipelineNs;
        sum.reads += s.reads;
        sum.readBytes += s.readBytes;
        sum.readNs += s.readNs;
        gpu = std::max(gpu, s.gpuMs);
    }
    if (sum.pipelines)
        say(F("New shaders: %llu built on the spot, %.1f ms", (unsigned long long)sum.pipelines,
              double(sum.pipelineNs) / 1e6));
    if (sum.textures >= 20 || sum.textureBytes >= 2u << 20)
        say(F("Textures: %llu new, %.1f MB", (unsigned long long)sum.textures,
              double(sum.textureBytes) / 1048576));
    // Music and speech are read in small pieces all the time: those are not news.
    if (sum.readBytes >= 512u << 10 || sum.readNs >= 4 * uint64_t(kMs))
    {
        std::string s = F("Files: %.1f MB in %llu reads, %.1f ms",
                          double(sum.readBytes) / 1048576, (unsigned long long)sum.reads,
                          double(sum.readNs) / 1e6);
        int named = 0;
        for (const FileUse& u : FileUse_Latest())
            if (u.lastNs >= from && u.firstNs <= to && named < 3)
                s += (named++ ? ", " : ": ") + u.name;
        say(std::move(s));
    }
    if (const double usual = MedianOf(gpuUsual); gpu > usual * 1.5 && gpu > usual + 3)
        say(F("The GPU: %.1f ms for a frame, usually %.1f", gpu, usual));

    for (const LiveGuest::Shortage& s : LiveGuest::Shortages())
        if (s.atNs >= from && s.atNs <= to)
            say(F("No room in %s for %.1f MB", s.name.c_str(), double(s.last) / 1048576));
    // Only a heap that fills and empties: many are made full, and stay so. The Primary heap is only
    // split into the others, so full is normal there.
    for (const LiveGuest::Heap& x : LiveGuest::Heaps())
        if (x.name != "Primary heap" && x.size >= 4u << 20 && x.highest - x.lowest > x.size / 100 && x.free < x.size / 20)
            say(F("%s nearly full: %.1f MB free", x.name.c_str(), double(x.free) / 1048576));
    if (h.around.size() == (h.late != LateFrame::No ? 2u : 1u) && onTime)
        say("Nothing else that is measured stood out");
}

void Long(int64_t fromNs, int64_t toNs, float ms, float usual, LateFrame late = LateFrame::No)
{
    if (!g_list.empty() && !g_list.back().closed && fromNs - g_list.back().toNs < kJoin)
    {
        Hitch& h = g_list.back();
        // One freeze can arrive twice, as a display time and as a present call.
        if (fromNs >= h.toNs - 2 * kMs)
            ++h.frames;
        h.fromNs = std::min(h.fromNs, fromNs);
        h.toNs = std::max(h.toNs, toNs);
        if (late != LateFrame::No && (h.late == LateFrame::No || ms > h.ms))
            h.late = late;
        h.ms = std::max(h.ms, ms);
        Explain(h);
        return;
    }
    Hitch h;
    h.fromNs = fromNs;
    h.toNs = toNs;
    h.ms = ms;
    h.usual = usual;
    h.late = late;
    h.state = SpeedrunBlock_StateName();
    h.playing = !strncmp(h.state, "InGame", 6) || !strcmp(h.state, "GameShow");
    Explain(h);
    g_list.push_back(std::move(h));
    if (g_list.size() > kKept)
        g_list.pop_front();
}

void Close(Hitch& h)
{
    Explain(h);                          // the frames after it can still add to the picture
    h.closed = true;
    std::string s;
    for (const std::string& a : h.around)
        s += (s.empty() ? "" : "; ") + a.substr(a.find_first_not_of(' '));
    fprintf(stderr, "[longframe] %.1f ms, usually %.1f (%d in a row, %s): %s\n", double(h.ms),
            double(h.usual), h.frames, h.state, s.c_str());
}
} // namespace

void Note(const std::string& what)
{
    g_notes.push_back({ NowNs(), what });
    if (g_notes.size() > 50)
        g_notes.pop_front();
}

void Frame(double ms, const Rendered& d)
{
    static Rendered was;
    static uint64_t wasReads = 0, wasBytes = 0, wasNs = 0;
    static bool first = true;
    const int64_t now = NowNs();
    const uint64_t reads = g_fileReads.load(std::memory_order_relaxed),
                   bytes = g_fileReadBytes.load(std::memory_order_relaxed),
                   ns = g_fileReadNs.load(std::memory_order_relaxed);
    if (!first)
        g_steps.push_back({ now, d.draws, d.textures - was.textures,
                            d.textureBytes - was.textureBytes, d.pipelines - was.pipelines,
                            d.pipelineNs - was.pipelineNs, reads - wasReads, bytes - wasBytes,
                            ns - wasNs, double(d.gpuNs) / 1e6 });
    first = false;
    was = d;
    wasReads = reads, wasBytes = bytes, wasNs = ns;
    while (g_steps.size() > 1 && now - g_steps.front().at > 3000 * kMs)
        g_steps.pop_front();

    static std::vector<PacingGraph::Sample> samples;
    const PacingGraph::Source source = PacingGraph::Recent(1.0, samples);
    const float usual = float(MedianOf(std::vector<float>(g_recent.begin(), g_recent.end())));
    const auto isLong = [&](double v) {
        return g_recent.size() >= 60 && v > usual * 1.5 && v > usual + 5;
    };
    for (const PacingGraph::Sample& s : samples)
    {
        if (s.atNs <= g_seen)
            continue;
        g_seen = s.atNs;
        if (isLong(s.ms))
            Long(s.atNs - int64_t(s.ms * float(kMs)), s.atNs, s.ms, usual, s.late);
        g_recent.push_back(s.ms);
        if (g_recent.size() > 120)
            g_recent.pop_front();
    }
    // The longest freezes are missing from the samples: the wait for the display gives up after
    // 100 ms, and nothing over a second is kept. The present call saw them.
    if (ms > (source == PacingGraph::Source::Display ? 100 : 1000) && isLong(ms))
        Long(now - int64_t(ms * double(kMs)), now, float(ms), usual);

    if (!g_list.empty() && !g_list.back().closed && now - g_list.back().toNs > kJoin)
        Close(g_list.back());
}

const std::deque<Hitch>& Latest() { return g_list; }
void Clear() { g_list.clear(); }

Scene Now()
{
    Scene s;
    if (g_steps.empty())
        return s;
    s.draws = g_steps.back().draws;
    s.textures = uint32_t(g_steps.back().textures);
    const int64_t from = NowNs() - 1000 * kMs;
    for (const Step& p : g_steps)
        if (p.at >= from)
        {
            s.texturesSecond += uint32_t(p.textures);
            s.textureMbSecond += double(p.textureBytes) / 1048576;
            s.readsSecond += uint32_t(p.reads);
            s.readMbSecond += double(p.readBytes) / 1048576;
        }
    return s;
}
} // namespace HitchList
