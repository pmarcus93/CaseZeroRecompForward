#include "pacing_graph.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <mutex>
#include <vector>

#include "../cpu/hitch_recorder.h"
#include "settings.h"

namespace PacingGraph
{
namespace
{

struct Ring
{
    static constexpr int kKeep = 4096;   // the live panel looks back 30 seconds
    Sample at[kKeep] = {};
    int next = 0;
    int count = 0;
    std::chrono::steady_clock::time_point last{};
    void Add(double v, int64_t atNs, LateFrame late)
    {
        last = std::chrono::steady_clock::now();
        at[next] = { atNs ? atNs : std::chrono::nanoseconds(last.time_since_epoch()).count(),
                     float(v), late };
        next = (next + 1) % kKeep;
        count = std::min(count + 1, kKeep);
    }
    bool Flowing() const
    {
        return count > 0 &&
               std::chrono::steady_clock::now() - last < std::chrono::seconds(1);
    }
};

std::mutex g_mutex;
Ring g_cpu, g_display;
// CZ_PACING_GRAPH decides for its run and leaves the saved setting alone: a CzPerfPanel,
// the full panel until F6 steps on, or -1 = the variable is unset and the setting decides.
std::atomic<int> g_forced{ getenv("CZ_PACING_GRAPH") ? int(CzPerfPanel::Full) : -1 };

}   // namespace

void AddSample(double ms, Source src, int64_t atNs, LateFrame late)
{
    if (!(ms > 0.0) || ms > 1000.0)
        return;
    std::lock_guard<std::mutex> lock(g_mutex);
    (src == Source::Display ? g_display : g_cpu).Add(ms, atNs, late);
}

Source Recent(double seconds, std::vector<Sample>& out)
{
    out.clear();
    const int64_t from = std::chrono::nanoseconds(
                             std::chrono::steady_clock::now().time_since_epoch()).count() -
                         int64_t(seconds * 1e9);
    std::lock_guard<std::mutex> lock(g_mutex);
    const Source src = g_display.Flowing() ? Source::Display : Source::Cpu;
    const Ring& r = src == Source::Display ? g_display : g_cpu;
    for (int i = r.count; i > 0; --i)
    {
        const Sample& s = r.at[(r.next - i + Ring::kKeep) % Ring::kKeep];
        if (s.atNs >= from)
            out.push_back(s);
    }
    return src;
}

Source Last(size_t most, std::vector<float>& out, int (&late)[4])
{
    out.clear();
    std::fill(std::begin(late), std::end(late), 0);
    std::lock_guard<std::mutex> lock(g_mutex);
    const Source src = g_display.Flowing() ? Source::Display : Source::Cpu;
    const Ring& r = src == Source::Display ? g_display : g_cpu;
    for (int i = std::min(r.count, int(most)); i > 0; --i)
    {
        const Sample& s = r.at[(r.next - i + Ring::kKeep) % Ring::kKeep];
        out.push_back(s.ms);
        ++late[int(s.late)];
    }
    return src;
}

namespace
{

// The CZ_PACING_LOG file, opened at the first call and announced either way: a log armed
// and silently not written costs a whole benchmark run before anyone notices.
struct Log
{
    FILE* f = nullptr;
    std::mutex m;
    std::chrono::steady_clock::time_point epoch = std::chrono::steady_clock::now();
    unsigned sinceFlush = 0;

    Log()
    {
        const char* path = getenv("CZ_PACING_LOG");
        if (!path || !*path)
            return;
        f = fopen(path, "w");
        fprintf(stderr, "[pacing] CZ_PACING_LOG: %s -> %s\n", path,
                f ? "open, one line per present and per display sample"
                  : "FAILED TO OPEN");
    }
    double Ms() const
    {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() -
                                                         epoch)
            .count();
    }
    // Flushed every 64 lines rather than every line: a reader that kills the process
    // loses at most the last ~64 lines, and the present path pays a write syscall about
    // once a second at 60 fps instead of once a frame.
    void Wrote()
    {
        if (++sinceFlush >= 64)
        {
            fflush(f);
            sinceFlush = 0;
        }
    }
};

Log& TheLog()
{
    static Log log;
    return log;
}

}   // namespace

void LogPresent(uint64_t frame, uint64_t presentId, uint32_t draws, double cpuMs,
                int refreshHz, double capFps, const char* state)
{
    HitchRecorder::Present(draws, cpuMs);
    Log& L = TheLog();
    if (!L.f)
        return;
    std::lock_guard<std::mutex> lock(L.m);
    // The cap with two decimals: refresh-aware caps are not whole numbers (28.8 fps is
    // 144 Hz / 5), and a reader rounding it to 29 scores the wrong cadence.
    fprintf(L.f, "P %.3f %llu %llu %u %.3f %d %.2f %s\n", L.Ms(), (unsigned long long)frame,
            (unsigned long long)presentId, draws, cpuMs, refreshHz, capFps,
            state && *state ? state : "?");
    L.Wrote();
}

void LogDisplay(uint64_t presentId, double ms)
{
    HitchRecorder::Displayed(ms);
    Log& L = TheLog();
    if (!L.f)
        return;
    std::lock_guard<std::mutex> lock(L.m);
    fprintf(L.f, "D %.3f %llu %.3f\n", L.Ms(), (unsigned long long)presentId, ms);
    L.Wrote();
}

void LogDisplayReset(uint64_t presentId)
{
    HitchRecorder::DisplayLost();
    Log& L = TheLog();
    if (!L.f)
        return;
    std::lock_guard<std::mutex> lock(L.m);
    fprintf(L.f, "X %.3f %llu\n", L.Ms(), (unsigned long long)presentId);
    L.Wrote();
}

CzPerfPanel Shown()
{
    const int forced = g_forced.load(std::memory_order_relaxed);
    return forced >= 0 ? CzPerfPanel(forced) : Settings_PerfPanel();
}

void Show(CzPerfPanel shown)
{
    if (g_forced.load(std::memory_order_relaxed) >= 0)
        g_forced.store(int(shown), std::memory_order_relaxed);
    else
        Settings_SetPerfPanel(shown);
    static constexpr const char* kNames[] = { "off", "full", "frame rate", "frame rate and graph" };
    fprintf(stderr, "[pacing] performance panel: %s (F6)\n", kNames[int(shown)]);
}

void Next()
{
    const auto* at = std::find(std::begin(kPerfPanelOrder), std::end(kPerfPanelOrder), Shown());
    Show(at + 1 < std::end(kPerfPanelOrder) ? at[1] : kPerfPanelOrder[0]);
}

}   // namespace PacingGraph
