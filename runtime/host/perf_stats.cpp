#include "perf_stats.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <thread>

#include "../cpu/guest_thread.h"
#include "../gpu/pump_split.h"
#include "../kernel/heap.h"

#if defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#include "win_compat.h"   // clock_gettime
#else
#include <sys/resource.h>
#include <unistd.h>
#endif
#if defined(__APPLE__)
#include <mach/mach.h>
#include "device_heat.h"
#endif

namespace PerfStats
{
namespace
{

using Clock = std::chrono::steady_clock;

std::mutex g_mutex;
Snapshot g_shown;
double g_panelMsSum = 0.0;   // renderer thread only, like everything in Frame()
Memory g_lastMemory;            // under g_mutex
std::atomic<int64_t> g_memoryAsked{ 0 };   // steady_clock ticks of the last MemoryNow
bool g_memoryLogDue = false; // renderer thread only

double ThisThreadCpuSeconds()
{
    timespec ts{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) != 0)
        return -1.0;
    return double(ts.tv_sec) + 1e-9 * double(ts.tv_nsec);
}

double ProcessCpuSeconds()
{
#if defined(_WIN32)
    FILETIME c, e, k, u;
    if (!GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u))
        return -1.0;
    auto s = [](const FILETIME& f) {
        return double((uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime) * 1e-7;
    };
    return s(k) + s(u);
#else
    rusage r{};
    if (getrusage(RUSAGE_SELF, &r) != 0)
        return -1.0;
    return double(r.ru_utime.tv_sec + r.ru_stime.tv_sec) +
           1e-6 * double(r.ru_utime.tv_usec + r.ru_stime.tv_usec);
#endif
}

double MemoryMb()
{
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS m{};
    if (!K32GetProcessMemoryInfo(GetCurrentProcess(), &m, sizeof m))
        return -1.0;
    return double(m.WorkingSetSize) / 1048576.0;
#elif defined(__APPLE__)
    // The footprint, which is the figure iPadOS ends an app by.
    task_vm_info_data_t info{};
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO, task_info_t(&info), &count) != KERN_SUCCESS)
        return -1.0;
    return double(info.phys_footprint) / 1048576.0;
#else
    double mb = -1.0;
    if (FILE* f = fopen("/proc/self/statm", "r"))
    {
        long total = 0, resident = 0;
        if (fscanf(f, "%ld %ld", &total, &resident) == 2)
            mb = double(resident) * double(sysconf(_SC_PAGESIZE)) / 1048576.0;
        fclose(f);
    }
    return mb;
#endif
}

// Windows: what the process has committed. The working set above leaves out pages the system
// has taken back, so a leak nobody touches would not show in it. -1 elsewhere.
double PrivateMb()
{
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS_EX m{};
    if (K32GetProcessMemoryInfo(GetCurrentProcess(),
                                reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m), sizeof m))
        return double(m.PrivateUsage) / 1048576.0;
#endif
    return -1.0;
}

// What the system could still give out without swapping. -1 where it is not told.
double SystemFreeMb()
{
#if defined(_WIN32)
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof m;
    if (GlobalMemoryStatusEx(&m))
        return double(m.ullAvailPhys) / 1048576.0;
#elif !defined(__APPLE__)
    double mb = -1.0;
    if (FILE* f = fopen("/proc/meminfo", "r"))
    {
        char line[128];
        unsigned long long kb = 0;
        while (mb < 0.0 && fgets(line, sizeof line, f))
            if (sscanf(line, "MemAvailable: %llu kB", &kb) == 1)
                mb = double(kb) / 1024.0;
        fclose(f);
    }
    return mb;
#endif
    return -1.0;
}

struct Totals
{
    double part[Gpu];
    double process;
    Clock::time_point at;
};

Totals Now()
{
    Totals t;
    t.part[GameMain] = GuestThread::CpuSecondsOf("Main Thread");
    t.part[GameDraw] = GuestThread::CpuSecondsOf("Draw Thread");
    t.part[Commands] = split::WalkCpuSeconds();
    t.part[Renderer] = ThisThreadCpuSeconds();
    t.process = ProcessCpuSeconds();
    t.at = Clock::now();
    return t;
}

}   // namespace

void Frame(uint64_t gpuNs)
{
    static Totals start{};
    static Clock::time_point lastFrame{};
    static uint64_t frames = 0;
    static double gpuMs = 0.0;

    const auto now = Clock::now();
    // The panel was hidden, or the game stood still: a window across the gap would average it.
    if (!start.at.time_since_epoch().count() || now - lastFrame > std::chrono::seconds(1))
    {
        start = Now();
        frames = 0;
        gpuMs = g_panelMsSum = 0.0;
        lastFrame = now;
        std::lock_guard<std::mutex> lock(g_mutex);
        g_shown.ready = false;
        return;
    }
    lastFrame = now;
    ++frames;
    gpuMs += double(gpuNs) * 1e-6;
    if (now - start.at < std::chrono::seconds(1))
        return;

    const Totals t = Now();
    const double seconds = std::chrono::duration<double>(t.at - start.at).count();
    Snapshot s;
    s.ready = true;
    s.frameMs = seconds * 1e3 / double(frames);
    for (int i = 0; i < Gpu; ++i)
        s.ms[i] = t.part[i] < 0.0 || start.part[i] < 0.0
                      ? -1.0
                      : (t.part[i] - start.part[i]) * 1e3 / double(frames);
    s.ms[Gpu] = gpuMs > 0.0 ? gpuMs / double(frames) : -1.0;
    s.cores = int(std::max(1u, std::thread::hardware_concurrency()));
    if (t.process >= 0.0 && start.process >= 0.0)
        s.cpuPercent = (t.process - start.process) * 100.0 / (seconds * s.cores);
    s.memoryMb = MemoryMb();
    s.panelMs = g_panelMsSum / double(frames);
#if defined(__APPLE__)
    s.heat = DeviceHeat_Name();
    s.lowPower = DeviceHeat_LowPowerMode();
#endif
    start = t;
    frames = 0;
    gpuMs = g_panelMsSum = 0.0;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_shown = s;
}

void PanelCost(double ms)
{
    g_panelMsSum += ms;
}

Snapshot Read()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_shown;
}

Memory MemoryNow()
{
    g_memoryAsked.store(Clock::now().time_since_epoch().count(), std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_lastMemory;
}

bool MemoryLogDue()
{
    static Clock::time_point next{}, nextAsked{};
    const auto now = Clock::now();
    g_memoryLogDue = now >= next;
    if (g_memoryLogDue)
        next = now + std::chrono::seconds(10);
    const Clock::time_point asked{ Clock::duration(g_memoryAsked.load(std::memory_order_relaxed)) };
    const bool wanted = now - asked < std::chrono::seconds(2) && now >= nextAsked;
    if (wanted)
        nextAsked = now + std::chrono::seconds(1);
    return g_memoryLogDue || wanted;
}

void MemoryLog(const GpuMemory& gpu)
{
    {
        constexpr double kMb = 1048576.0;
        size_t free = 0, largest = 0, size = 0;
        g_heap.PhysicalFree(free, largest, size);
        const Memory m{ true, gpu, MemoryMb(), SystemFreeMb(), double(size) / kMb,
                        double(free) / kMb, double(largest) / kMb };
        std::lock_guard<std::mutex> lock(g_mutex);
        g_lastMemory = m;
    }
    if (!g_memoryLogDue)
        return;
    static const Clock::time_point start = Clock::now();
    char priv[32] = "", sys[40] = "", used[64] = "";
    if (const double mb = PrivateMb(); mb >= 0.0)
        snprintf(priv, sizeof priv, " (private %.0f)", mb);
    if (const double mb = SystemFreeMb(); mb >= 0.0)
        snprintf(sys, sizeof sys, ", system free %.0f", mb);
    if (gpu.usedMb >= 0.0)
        snprintf(used, sizeof used, " | gpu %.0f of %.0f", gpu.usedMb, gpu.budgetMb);
    fprintf(stderr,
            "[mem] %.0f s, MB: process %.0f%s, game heap %.0f%s%s | textures %zu in %.0f "
            "(blocks %.0f, freed %llu, rebuilt %llu) | pipelines %zu\n",
            std::chrono::duration<double>(Clock::now() - start).count(), MemoryMb(), priv,
            double(g_heap.UsedBytes()) / 1048576.0, sys, used, gpu.textures, gpu.textureMb,
            gpu.blockMb, (unsigned long long)gpu.texturesFreed,
            (unsigned long long)gpu.texturesFreedBack, gpu.pipelines);
}

}   // namespace PerfStats
