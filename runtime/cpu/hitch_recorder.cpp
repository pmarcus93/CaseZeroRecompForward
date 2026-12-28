// The hitch recorder (hitch_recorder.h says what it is for and how to switch it on).
//
// HOW THE TITLE'S TIMINGS ARE READ. Every timed scope in the game ends in one call,
// Profiler_Submit(counter, value), and the counter starts with its own name. The hook below
// sees them all. A scope is submitted when it ENDS, so its start is now minus its value, and
// every scope already seen on that thread that started after that point ran inside it. That
// gives each scope its SELF time (its own, without the scopes inside it), which is what makes
// a ranking possible: ranked on plain time, "Update" would win every hitch.
//
// WHAT MUST NOT HAPPEN HERE is a hitch of our own. The game's threads only add to small
// tables in memory. Formatting and file writes happen on a thread of their own.
#include "hitch_recorder.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <intrin.h>
#endif

#if !defined(_WIN32)
#include <dlfcn.h>
#include <execinfo.h>
#endif

#include "../gpu/vd.h"
#include "../host/live_panel.h"
#include "guest_thread.h"
#include "ppc_recomp_shared.h"
#include "speedrun_block.h"

extern "C" PPC_FUNC(__imp__sub_8276B5F8);

namespace HitchRecorder
{
namespace
{
using Clock = std::chrono::steady_clock;

struct Row
{
    uint32_t counter;   // guest address, its name is the first field; or an index into kOurs
    double sum, self;
    uint32_t calls;
    bool scope;
};
struct Span
{
    double start, ms;
};
// One per thread that submits. Its lock is taken by its own thread and, once a frame, by the
// Main Thread, so it is almost never contended.
struct PerThread
{
    std::mutex m;
    std::string name;
    std::vector<Row> rows;
    std::vector<Span> spans;   // ended scopes not yet claimed by an outer one
};
struct Record
{
    char kind;   // F, P, D, X, C, W
    double t, ms;
    uint64_t frame = 0;
    double cpu = -1, wait = 0, longest = 0;
    int longestKind = -1;
    uint32_t draws = 0;
    const char* state = "";
    std::vector<std::pair<int, Row>> rows;   // name id, values
    std::vector<void*> stack;                // W: host return addresses, innermost first
    uint32_t fence[3] = {};
};

FILE* g_file = nullptr;
Clock::time_point g_epoch;

std::mutex g_threadsMutex;
std::vector<std::shared_ptr<PerThread>> g_threads;

std::mutex g_queueMutex;
std::condition_variable g_queueWake;
std::vector<Record> g_queue;
std::vector<std::string> g_newNames;   // N lines, written before the records that use them

thread_local std::shared_ptr<PerThread> t_mine;
// The Main Thread's waits since its last frame. Every thread adds to its own copy; only the
// Main Thread's is read.
thread_local double t_waitMs = 0, t_longestMs = 0;
thread_local int t_longestKind = -1;
thread_local bool t_isMain = false;   // set by the first GameFrame

double NowMs()
{
    return std::chrono::duration<double, std::milli>(Clock::now() - g_epoch).count();
}

// CPU time the calling thread has used since it last asked, or -1 where nothing can say. Main
// Thread only.
#if !defined(_WIN32)
double CpuSinceLastMs()
{
    static double last = -1;
    timespec ts{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) != 0)
        return -1;
    const double now = double(ts.tv_sec) * 1e3 + double(ts.tv_nsec) * 1e-6;
    const double before = std::exchange(last, now);
    return before < 0 ? -1 : now - before;
}
bool CpuCheck(double&, double&) { return false; }
#elif defined(_M_X64) || defined(__x86_64__)
// Windows' own figure, GetThreadTimes, moves in steps of about 16 ms: as long as half the
// frame being judged. QueryThreadCycleTime is exact, but it counts cycles, and Microsoft does
// not promise what a cycle is. On x64 it is taken to be a tick of the time stamp counter,
// whose rate is measured here against the performance counter.
//
// THAT IS AN ASSUMPTION, SO IT IS CHECKED ON EVERY RUN: CpuCheck gives the total by cycles and
// by GetThreadTimes, whose steps no longer matter over many seconds. Both go in the log, and
// the report drops the CPU figures if they disagree.
double g_cyclesMs = 0;      // the total by cycles since the first call
double g_coarseStart = 0;   // GetThreadTimes at the first call

double CoarseThreadMs()
{
    FILETIME created, exited, kernel, user;
    if (!GetThreadTimes(GetCurrentThread(), &created, &exited, &kernel, &user))
        return -1;
    const auto ticks = [](const FILETIME& f) {
        return (uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime;   // 100 ns each
    };
    return double(ticks(kernel) + ticks(user)) * 1e-4;
}

double CpuSinceLastMs()
{
    static uint64_t lastCycles = 0, firstTsc = 0;
    static LARGE_INTEGER firstQpc{}, frequency{};
    ULONG64 cycles = 0;
    LARGE_INTEGER qpc;
    if (!QueryThreadCycleTime(GetCurrentThread(), &cycles) || !QueryPerformanceCounter(&qpc))
        return -1;
    const uint64_t tsc = __rdtsc();
    const uint64_t before = std::exchange(lastCycles, uint64_t(cycles));
    if (firstTsc == 0)
    {
        QueryPerformanceFrequency(&frequency);
        firstTsc = tsc;
        firstQpc = qpc;
        g_coarseStart = CoarseThreadMs();
        return -1;
    }
    const double elapsedMs =
        double(qpc.QuadPart - firstQpc.QuadPart) * 1e3 / double(frequency.QuadPart);
    if (elapsedMs <= 0 || tsc <= firstTsc)
        return -1;
    const double ticksPerMs = double(tsc - firstTsc) / elapsedMs;
    const double ms = double(cycles - before) / ticksPerMs;
    g_cyclesMs += ms;
    return ms;
}

bool CpuCheck(double& byCycles, double& byThreadTimes)
{
    byCycles = g_cyclesMs;
    byThreadTimes = CoarseThreadMs() - g_coarseStart;
    return true;
}
#else
double CpuSinceLastMs() { return -1; }   // Windows on Arm: no time stamp counter to scale by
bool CpuCheck(double&, double&) { return false; }
#endif

// The guest functions on a host stack, innermost first, as "8226D4C8<8226FF00<...". Looked up
// by symbol name, because the recompiled code does not keep the guest's return addresses
// (docs/register-locals.md). A lookup is slow, so it is done here on the writer's thread.
std::string GuestCallers(const std::vector<void*>& stack)
{
    std::string out;
#if !defined(_WIN32)
    std::string last;
    int found = 0;
    for (void* pc : stack)
    {
        Dl_info di{};
        const char* at = dladdr(pc, &di) && di.dli_sname ? strstr(di.dli_sname, "sub_") : nullptr;
        if (!at || strlen(at) < 12)
            continue;
        const std::string fn(at + 4, 8);
        if (fn == last)   // a hook and the function it wraps
            continue;
        last = fn;
        if (found++ == 0)   // the wait itself
            continue;
        if (found > 9)
            break;
        out += (out.empty() ? "" : "<") + fn;
    }
#endif
    return out.empty() ? "?" : out;
}

void Writer()
{
    std::vector<Record> batch;
    std::vector<std::string> names;
    for (;;)
    {
        {
            std::unique_lock lk(g_queueMutex);
            g_queueWake.wait_for(lk, std::chrono::milliseconds(500));
            batch.swap(g_queue);
            names.swap(g_newNames);
        }
        for (const std::string& n : names)
            fputs(n.c_str(), g_file);
        for (const Record& r : batch)
        {
            if (r.kind == 'F')
            {
                fprintf(g_file, "F %.3f %llu %.3f %.3f %.3f %.3f %d %s", r.t,
                        (unsigned long long)r.frame, r.ms, r.cpu, r.wait, r.longest,
                        r.longestKind, r.state && *r.state ? r.state : "?");
                for (const auto& [id, row] : r.rows)
                    fprintf(g_file, " %d:%.3f:%.3f:%u", id, row.sum, row.self, row.calls);
                fputc('\n', g_file);
            }
            else if (r.kind == 'P')
                fprintf(g_file, "P %.3f %.3f %u\n", r.t, r.ms, r.draws);
            else if (r.kind == 'W')
                fprintf(g_file, "W %.3f %.3f %s|%s\n", r.t, r.ms, GuestCallers(r.stack).c_str(),
                        r.state);
            else if (r.kind == 'R')
                fprintf(g_file, "R %.3f %.3f %s %u/%u/%u\n", r.t, r.ms,
                        GuestCallers(r.stack).c_str(), r.fence[0], r.fence[1], r.fence[2]);
            else if (r.kind == 'C')
                fprintf(g_file, "C %.3f %.3f %.3f\n", r.t, r.ms, r.cpu);
            else if (r.kind == 'X')
                fprintf(g_file, "X %.3f\n", r.t);
            else
                fprintf(g_file, "D %.3f %.3f\n", r.t, r.ms);
        }
        if (!batch.empty())
            fflush(g_file);
        batch.clear();
        names.clear();
    }
}

bool Open()
{
    const char* e = getenv("CZ_HITCH_LOG");
    if (!e || !*e)
        return false;
    std::string path = e;
    std::error_code ec;
    if (std::filesystem::is_directory(path, ec))
    {
        const std::time_t now = std::time(nullptr);
        char stamp[32];
        std::strftime(stamp, sizeof stamp, "hitch-%m%d-%H%M%S.log", std::localtime(&now));
        path = (std::filesystem::path(path) / stamp).string();
    }
    g_file = fopen(path.c_str(), "w");
    fprintf(stderr, "[hitch] CZ_HITCH_LOG: %s -> %s\n", path.c_str(),
            g_file ? "open, one line per game frame" : "FAILED TO OPEN");
    if (!g_file)
        return false;
    fputs("# hitch log v2, read it with tools/hitch_report.py\n"
          "# N id s(cope)|c(ount) thread|name\n"
          "# F t_ms frame ms cpu_ms wait_ms longest_wait_ms wait_kind state id:ms:self_ms:calls...\n"
          "# P t_ms ms draws (present call)   D t_ms ms (on the screen)\n"
          "# X t_ms (the display took over 100 ms, or could not say: no D for this frame)\n"
          "# W t_ms ms callers|name (a long wait on the Main Thread, and who asked for it)\n"
          "# R t_ms ms callers target/issued/reached (a wait for the ring to reach a fence)\n"
          "# C t_ms cycles_ms thread_times_ms (Windows: two totals of cpu_ms that must agree)\n",
          g_file);
    std::thread(Writer).detach();
    return true;
}

void Push(Record&& r)
{
    if (!g_file)
        return;
    std::lock_guard lk(g_queueMutex);
    g_queue.push_back(std::move(r));
}

// Scopes of our own, around places that can hold up the Main Thread and that the title does
// not time by themselves (docs/symbol-map.md). In the log they start with "cz:". A guest
// counter's address is never this small, so the index can share the counter's field.
const char* const kOurs[] = {
    "cz:load callbacks (files)",        // sub_82771D70, through LoadCallbacksScope
    "cz:load callbacks (archives)",     // sub_82778108
    "cz:finish asset: world object",    // sub_8226D4C8, by the asset's type
    "cz:finish asset: clothing",
    "cz:finish asset: textures",
    "cz:finish asset: common textures",
    "cz:finish asset: colour texture",
    "cz:finish asset: other",
    "cz:wait until the renderer is idle",   // sub_827C4DF8
    "cz:wait for an audio parameter",       // sub_8270FFD0
    "cz:wait for the audio thread",         // sub_82753D00
    "cz:wait for a file",                   // sub_8276D588
};
enum Ours : uint32_t
{
    kLoadFiles, kLoadArchives, kObject, kClothing, kTextures, kCommonTextures, kColour,
    kOther, kRendererIdle, kAudioParameter, kAudioThread, kFile, kOursCount
};
static_assert(sizeof kOurs / sizeof kOurs[0] == kOursCount);

const char* RawName(const uint8_t* base, uint32_t counter)
{
    return counter < kOursCount ? kOurs[counter]
                                : reinterpret_cast<const char*>(base + counter);
}

// The counter's name, straight from guest memory. A tab or newline would break the file.
std::string NameOf(const uint8_t* base, uint32_t counter)
{
    if (counter < kOursCount)
        return kOurs[counter];
    char s[65] = {};
    memcpy(s, base + counter, 64);
    for (char* p = s; *p; ++p)
        if (*p < 32 || *p > 126)
            *p = '?';
    return s;
}

// Only a scope can contain another. The rest are counts ("Zombie Count(num)"), the frame and
// GPU totals, which are reported long after the fact, and the cinematic audio readings.
//
// Most scopes say (ms). These ten do not, and are timings all the same: each one's function
// reads the clock twice around the work, and their values in a log are fractions where every
// count is a whole number. Left out, their time would be charged to whatever contains them.
bool IsScope(const char* name)
{
    static const char* const kUntagged[] = {
        "BuildZombieUpdateList",    "CacheNumAliveZombies",         "Count updating zombies",
        "Decal:Update",             "cActorManager::PreRender",     "cActorManager::Render",
        "cZombieRenderer::Render",  "cDrawRender--RenderDrawCache", "<> Prop UpdatePriorities",
        "<> cZone::UpdatePriorities",
    };
    if (!strncmp(name, "cz:", 3))
        return true;
    for (const char* n : kUntagged)
        if (!strcmp(name, n))
            return true;
    if (!strncmp(name, "Cine.", 5) || !strncmp(name, "GPU(", 4) || !strncmp(name, "Frame(", 6))
        return false;
    return strstr(name, "(ms)") != nullptr;
}

const uint8_t* g_base = nullptr;

void Submitted(const uint8_t* base, uint32_t counter, double value)
{
    if (!t_mine)
    {
        t_mine = std::make_shared<PerThread>();
        t_mine->name = GuestThread::NameOfThisThread();
        std::lock_guard lk(g_threadsMutex);
        g_threads.push_back(t_mine);
        g_base = base;
    }
    PerThread& me = *t_mine;
    std::lock_guard lk(me.m);
    Row* row = nullptr;
    for (Row& r : me.rows)
        if (r.counter == counter)
        {
            row = &r;
            break;
        }
    if (!row)
    {
        me.rows.push_back(
            { counter, 0, 0, 0, IsScope(RawName(base, counter)) });
        row = &me.rows.back();
    }
    double self = value;
    if (row->scope)
    {
        // Inside means: its MIDDLE is after our start. The game's clock and ours are read at
        // slightly different moments, so comparing starts needs some slack, and any slack
        // claims the scope that ended just before this one. A crowd has hundreds of 10 us
        // scopes back to back; with slack they swallowed each other and the time they took
        // went to whatever contained them.
        const double start = NowMs() - value;
        while (!me.spans.empty() && me.spans.back().start + me.spans.back().ms * 0.5 >= start)
        {
            self -= me.spans.back().ms;
            me.spans.pop_back();
        }
        if (self < 0)
            self = 0;
        // For a thread that never closes an outer scope. The Main Thread starts empty every
        // frame and must not get here: what is dropped is charged to the scope around it.
        if (me.spans.size() >= 16384)
            me.spans.erase(me.spans.begin(), me.spans.begin() + 8192);
        me.spans.push_back({ start, value });
    }
    row->sum += value;
    row->self += self;
    ++row->calls;
}

// ---- for the live panel ---------------------------------------------------------------------
std::mutex g_panelMutex;
std::deque<GameFrameInfo> g_panelFrames;
double g_usualFrame = 0;
Crowd g_crowd;
double g_crowdAt = -1e9;

// One game frame's scopes and counts from the Main Thread, by the ids GameFrame gives them. Its
// usual values are running means over about twenty frames, with a frame that did not enter a
// scope counting as 0: a scope that runs once a minute is then new every time, which is the point.
struct ForPanel
{
    std::deque<std::string> names;     // by id; a deque, so that the texts never move
    std::vector<int> crowd;            // by id: which field of Crowd, -1 = none
    std::vector<float> now, usual;
    uint64_t frames = 0;

    void Name(const std::string& name)
    {
        static constexpr const char* kCrowd[] = { "Zombie Count(num)", "Zombies Rendering(num)",
                                                  "LOD1 Zombie Count", "LOD2 Zombie Count",
                                                  "LOD3 Zombie Count" };
        names.push_back(name);
        crowd.push_back(-1);
        for (int i = 0; i < 5; ++i)
            if (name == kCrowd[i])
                crowd.back() = i;
        now.push_back(0);
        usual.push_back(0);
    }
    void Take(int id, const Row& row)
    {
        if (row.scope)
            now[size_t(id)] = float(row.self);
        else if (const int i = crowd[size_t(id)]; i >= 0)
        {
            static constexpr int Crowd::*kField[] = { &Crowd::all, &Crowd::drawn, &Crowd::close,
                                                      &Crowd::middle, &Crowd::far };
            std::lock_guard lk(g_panelMutex);
            g_crowd.*kField[i] = int(row.sum);
            g_crowdAt = NowMs();
        }
    }
    void Close(const Record& r)
    {
        constexpr float kRate = 0.05f;
        GameFrameInfo f;
        f.atNs = std::chrono::nanoseconds(Clock::now().time_since_epoch()).count();
        f.ms = r.ms;
        f.cpuMs = r.cpu;
        float best[2] = { 1, 1 };      // under a millisecond more is not worth a name
        for (size_t i = 0; i < now.size(); ++i)
        {
            const float more = now[i] - usual[i];
            if (frames > 60 && more > best[1])
            {
                const int at = more > best[0] ? 0 : 1;
                if (at == 0)
                    best[1] = best[0], f.grew[1] = f.grew[0];
                best[at] = more;
                f.grew[at] = { names[i].c_str(), now[i], usual[i] };
            }
            usual[i] += (now[i] - usual[i]) * kRate;
            now[i] = 0;
        }
        ++frames;
        std::lock_guard lk(g_panelMutex);
        g_usualFrame = g_usualFrame > 0 ? g_usualFrame + (r.ms - g_usualFrame) * kRate : r.ms;
        g_panelFrames.push_back(f);
        if (g_panelFrames.size() > 512)
            g_panelFrames.pop_front();
    }
};
}   // namespace

bool On()
{
    // Not a static initialiser: cz_defaults.env is read in main(), after those have run.
    static const bool on = [] {
        g_epoch = Clock::now();
        const bool file = Open();
        return file || LivePanel::Enabled();
    }();
    return on;
}

std::vector<GameFrameInfo> FramesBetween(int64_t fromNs, int64_t toNs)
{
    std::vector<GameFrameInfo> out;
    std::lock_guard lk(g_panelMutex);
    for (const GameFrameInfo& f : g_panelFrames)
        if (f.atNs >= fromNs && f.atNs - int64_t(f.ms * 1e6) <= toNs)
            out.push_back(f);
    return out;
}

double UsualFrameMs()
{
    std::lock_guard lk(g_panelMutex);
    return g_usualFrame;
}

Crowd CrowdNow()
{
    std::lock_guard lk(g_panelMutex);
    return NowMs() - g_crowdAt < 1000 ? g_crowd : Crowd{};
}

void GameFrame()
{
    if (!On())
        return;
    t_isMain = true;
    static double lastT = -1;
    static uint64_t frame = 0;
    static std::map<std::pair<const PerThread*, uint32_t>, int> ids;

    Record r{ 'F', NowMs(), 0 };
    r.cpu = CpuSinceLastMs();
    r.frame = frame++;
    r.wait = std::exchange(t_waitMs, 0.0);
    r.longest = std::exchange(t_longestMs, 0.0);
    r.longestKind = std::exchange(t_longestKind, -1);
    r.state = SpeedrunBlock_StateName();

    static ForPanel panel;
    const bool forPanel = LivePanel::Enabled();
    std::vector<std::string> names;
    {
        std::lock_guard lk(g_threadsMutex);
        for (const auto& th : g_threads)
        {
            std::lock_guard lk2(th->m);
            for (const Row& row : th->rows)
            {
                auto [it, fresh] = ids.try_emplace({ th.get(), row.counter }, int(ids.size()));
                if (fresh && forPanel)
                    panel.Name(NameOf(g_base, row.counter));
                if (forPanel && th == t_mine)
                    panel.Take(it->second, row);
                if (!g_file)
                    continue;
                if (fresh)
                    names.push_back("N " + std::to_string(it->second) +
                                    (row.scope ? " s " : " c ") + th->name + "|" +
                                    NameOf(g_base, row.counter) + "\n");
                r.rows.emplace_back(it->second, row);
            }
            th->rows.clear();
            if (th == t_mine)
                th->spans.clear();   // nothing on this thread spans two frames
        }
    }
    const bool first = lastT < 0;
    r.ms = r.t - lastT;
    lastT = r.t;
    if (first)
        r.rows.clear();
    else if (forPanel)
        panel.Close(r);
    if (!g_file)
        return;
    {
        std::lock_guard lk(g_queueMutex);
        for (std::string& n : names)
            g_newNames.push_back(std::move(n));
        if (!first)
            g_queue.push_back(std::move(r));
    }
    double cycles, coarse;
    if (frame % 600 == 0 && CpuCheck(cycles, coarse))
    {
        Record c{ 'C', NowMs(), cycles };
        c.cpu = coarse;
        Push(std::move(c));
    }
}

void BeforeZombies()
{
    static const long every = [] {
        const char* e = getenv("CZ_HITCH_INJECT");
        return e ? atol(e) : 0L;
    }();
    static long n = 0;
    if (every > 0 && ++n % every == 0)
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
}

void Waited(int kind, uint64_t ns)
{
    if (!On())
        return;
    const double ms = double(ns) * 1e-6;
    t_waitMs += ms;
    if (ms > t_longestMs)
    {
        t_longestMs = ms;
        t_longestKind = kind;
    }
}

void Present(uint32_t draws, double ms)
{
    if (!On())
        return;
    Record r{ 'P', NowMs(), ms };
    r.draws = draws;
    Push(std::move(r));
}

void Displayed(double ms)
{
    if (On())
        Push(Record{ 'D', NowMs(), ms });
}

LoadCallbacksScope::LoadCallbacksScope(const uint8_t* b) : base(b), t0(On() ? NowMs() : -1) {}
LoadCallbacksScope::~LoadCallbacksScope()
{
    if (t0 >= 0)
        Submitted(base, kLoadFiles, NowMs() - t0);
}

void DisplayLost()
{
    if (On())
        Push(Record{ 'X', NowMs(), 0 });
}
}   // namespace HitchRecorder

namespace
{
// A wait worth explaining: who asked for it goes in the log too. Main Thread only.
constexpr double kLongWaitMs = 3;
void NoteLongWait(uint32_t id, double ms)
{
#if !defined(_WIN32)
    if (!HitchRecorder::g_file || id < HitchRecorder::kRendererIdle || ms < kLongWaitMs ||
        !HitchRecorder::t_isMain)
        return;
    void* pcs[40];
    const int n = backtrace(pcs, 40);
    HitchRecorder::Record r{ 'W', HitchRecorder::NowMs(), ms };
    r.state = HitchRecorder::kOurs[id];
    r.stack.assign(pcs, pcs + std::max(0, n));
    HitchRecorder::Push(std::move(r));
#else
    (void)id, (void)ms;
#endif
}

}   // namespace

void HitchRecorder::RingWait(double ms, uint32_t target, uint32_t issued, uint32_t reached)
{
#if !defined(_WIN32)
    if (!On() || !g_file || ms < kLongWaitMs)
        return;
    void* pcs[40];
    const int n = backtrace(pcs, 40);
    Record r{ 'R', NowMs(), ms };
    r.fence[0] = target, r.fence[1] = issued, r.fence[2] = reached;
    r.stack.assign(pcs, pcs + std::max(0, n));
    Push(std::move(r));
#else
    (void)ms, (void)target, (void)issued, (void)reached;
#endif
}

namespace
{
struct Timed
{
    const uint8_t* base;
    uint32_t id;
    double t0;
    Timed(const uint8_t* b, uint32_t i) : base(b), id(i), t0(HitchRecorder::NowMs()) {}
    ~Timed()
    {
        const double ms = HitchRecorder::NowMs() - t0;
        HitchRecorder::Submitted(base, id, ms);
        NoteLongWait(id, ms);
    }
};
}   // namespace

#define CZ_TIMED(addr, id)                                                           \
    extern "C" PPC_FUNC(__imp__sub_##addr);                                          \
    PPC_FUNC(sub_##addr)                                                             \
    {                                                                                \
        if (!HitchRecorder::On())                                                    \
        {                                                                            \
            __imp__sub_##addr(ctx, base);                                            \
            return;                                                                  \
        }                                                                            \
        Timed timed(base, id);                                                       \
        __imp__sub_##addr(ctx, base);                                                \
    }
CZ_TIMED(82778108, HitchRecorder::kLoadArchives)
CZ_TIMED(8270FFD0, HitchRecorder::kAudioParameter)
CZ_TIMED(82753D00, HitchRecorder::kAudioThread)
CZ_TIMED(8276D588, HitchRecorder::kFile)
// Finishing one streamed asset: the type is the top four bits of the word at +4.
CZ_TIMED(8226D4C8, [&] {
    switch (PPC_LOAD_U32(ctx.r3.u32 + 4) >> 28)
    {
    case 3: return HitchRecorder::kObject;
    case 6: return HitchRecorder::kClothing;
    case 8: return HitchRecorder::kTextures;
    case 9: return HitchRecorder::kCommonTextures;
    case 10: return HitchRecorder::kColour;
    default: return HitchRecorder::kOther;
    }
}())
#undef CZ_TIMED

// Render_WaitUntilIdle. Not only timed: Vd_IdleWait is what lets it end early (gpu/vd.cpp).
extern "C" PPC_FUNC(__imp__sub_827C4DF8);
static std::atomic<uint32_t> g_renderer{ 0 };   // the object the title last waited with
PPC_FUNC(sub_827C4DF8)
{
    struct Waiting
    {
        Waiting() { Vd_IdleWait(true); }
        ~Waiting() { Vd_IdleWait(false); }
    };
    std::optional<Timed> timed;
    if (HitchRecorder::On())
        timed.emplace(base, HitchRecorder::kRendererIdle);
    const Waiting waiting;
    g_renderer.store(ctx.r3.u32, std::memory_order_relaxed);
    __imp__sub_827C4DF8(ctx, base);
}

void HitchRecorder::InjectIdleWait(const PPCContext& ctx, uint8_t* base)
{
    static const long every = [] {
        const char* e = getenv("CZ_IDLE_INJECT");
        return e ? atol(e) : 0L;
    }();
    static long n = 0;
    if (every <= 0 || strcmp(SpeedrunBlock_StateName(), "InGame") || ++n % every)
        return;
    PPCContext call = ctx;   // never the caller's registers
    call.r3.u64 = g_renderer.load(std::memory_order_relaxed);
    if (call.r3.u32)
        sub_827C4DF8(call, base);
}

// Profiler_Submit(counter, value): the end of every timed scope in the title.
PPC_FUNC(sub_8276B5F8)
{
    if (HitchRecorder::On())
        HitchRecorder::Submitted(base, ctx.r3.u32, ctx.f1.f64);
    __imp__sub_8276B5F8(ctx, base);
}
