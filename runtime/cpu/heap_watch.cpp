// Names the title's heap that runs out, and measures how full each one gets.
//
// WHY THIS EXISTS (2026-12-26). A play session at WORLD DETAIL 2.5 (4.0 for its first ten
// minutes) faulted at guest 0x1C in sub_8277E778, the title's allocator, on its "AsyncLoader
// Update Thread". That address means "Failed to allocate memory!": the title asserts on the
// null block, its assert prints nowhere, and it then reads the block. The crash report cannot
// say WHICH of the ~78 heaps was full (gotcha 644 needed gdb for it), and that is the whole
// question. Two parts:
//
//   * ALWAYS ON: a failed assert inside the allocator logs its text, the heap's number and
//     name, the bytes asked, and the free and largest-free bytes. sub_8277BE30 is the
//     title's assert (r3 = heap, r4 = condition, r5 = text), and 0 is the failure.
//   * CZ_HEAP_WATCH=1: once a second, on whichever thread allocates next, every heap's total
//     and largest free bytes, printed when a heap reaches a new low. A sample walks the free
//     lists under the title's own heap lock, so quote no frame time from such a run.
//
// FOR THE LIVE PANEL (2026-12-28), the same samples once a second as a history, and a count of
// every time a heap had no room. An assert is not the only way that happens. sub_827CEE78 makes
// each streamed texture: it asks sub_8277C1A8 for the largest free piece, and when the texture is
// bigger it returns 0 and the title goes on without it (its text for that is "Over budget!"). So a
// full SW Texture heap never reached the assert, and a log with no [gameheap] line did not mean
// that nothing was missing on screen.
//
// The tables (read from sub_8277DD40, which makes a heap, and sub_8277DF48, the title's own
// "out of memory" print): size 0x82A73ED0[i], base 0x82A8AA98[i], name 0x829ECD28[i].
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>

#include "live_guest.h"
#include "live_values.h"
#include "ppc_recomp_shared.h"

extern "C" PPC_FUNC(__imp__sub_8277E778);   // allocate(size, flags, heap, ...)
extern "C" PPC_FUNC(__imp__sub_8277BE30);   // assert(heap, condition, text)
extern "C" PPC_FUNC(__imp__sub_8277C288);   // total free bytes of a heap
extern "C" PPC_FUNC(__imp__sub_8277C1A8);   // largest free block of a heap, at an alignment
extern "C" PPC_FUNC(__imp__sub_827CEE78);   // make a streamed texture; 0 = its heap has no room

namespace
{
constexpr uint32_t kHeaps = 128;
constexpr uint32_t kSizes = 0x82A73ED0, kBases = 0x82A8AA98, kNames = 0x829ECD28;

thread_local uint32_t t_size = 0;     // the allocation in progress on this thread
thread_local bool t_inside = false;   // our own queries assert too: no recursion

const char* Name(uint8_t* base, uint32_t heap)
{
    const uint32_t p = heap < kHeaps ? PPC_LOAD_U32(kNames + heap * 4) : 0;
    return p >= 0x82000000u && p < 0x82B40000u ? reinterpret_cast<const char*>(base + p) : "?";
}

// Ask on a COPY of the context: the title's registers must not move under its caller.
uint32_t Ask(PPCFunc* fn, const PPCContext& ctx, uint8_t* base, uint32_t heap)
{
    PPCContext c = ctx;
    c.r1.u64 = c.r1.u32 - 0x200;
    c.r3.u64 = heap;
    c.r4.u64 = 16;
    fn(c, base);
    return c.r3.u32;
}

void Sample(const PPCContext& ctx, uint8_t* base)
{
    static uint32_t low[kHeaps];
    static bool seen[kHeaps];
    static const auto start = std::chrono::steady_clock::now();
    const double at =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    for (uint32_t h = 0; h < kHeaps; ++h)
    {
        if (!PPC_LOAD_U32(kBases + h * 4))
            continue;
        const uint32_t size = PPC_LOAD_U32(kSizes + h * 4);
        const uint32_t largest = Ask(__imp__sub_8277C1A8, ctx, base, h);
        if (seen[h] && largest >= low[h])
            continue;
        const bool first = !seen[h];
        // A new low is a line only when it moved by 1% of the heap, or the log is all lows.
        if (!first && low[h] - largest < size / 100)
            continue;
        seen[h] = true;
        low[h] = largest;
        fprintf(stderr, "[heapwatch] %.0f s heap %u \"%s\": size %u, free %u, largest free %u%s\n",
                at, h, Name(base, h), size, Ask(__imp__sub_8277C288, ctx, base, h), largest,
                first ? " (first)" : "");
    }
}

int64_t NowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

// The live panel's samples: taken only while it keeps asking.
std::atomic<int64_t> g_wantedUntil{ 0 };
std::mutex g_m;
std::vector<LiveGuest::Heap> g_heaps;
std::atomic<bool> g_keepHistory{ false };
std::map<uint32_t, std::deque<LiveGuest::HeapPoint>> g_history;   // by heap number
constexpr size_t kHistory = 1800;                                 // half an hour
std::map<std::pair<uint32_t, bool>, LiveGuest::Shortage> g_shortages;

int64_t NowNs()
{
    return std::chrono::nanoseconds(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void NoteShortage(uint8_t* base, uint32_t heap, bool failed, uint32_t asked, uint32_t largest)
{
    std::lock_guard<std::mutex> lock(g_m);
    LiveGuest::Shortage& s = g_shortages[{ heap, failed }];
    s.number = heap;
    s.name = Name(base, heap);
    s.failed = failed;
    ++s.times;
    s.last = asked;
    s.biggest = std::max(s.biggest, asked);
    s.largest = largest;
    s.atNs = NowNs();
}

void SampleForPanel(const PPCContext& ctx, uint8_t* base)
{
    std::vector<LiveGuest::Heap> now;
    for (uint32_t h = 0; h < kHeaps; ++h)
        if (PPC_LOAD_U32(kBases + h * 4))
        {
            const uint32_t free = Ask(__imp__sub_8277C288, ctx, base, h);
            now.push_back({ h, Name(base, h), PPC_LOAD_U32(kSizes + h * 4), free,
                            Ask(__imp__sub_8277C1A8, ctx, base, h), free, free });
        }
    const int64_t at = NowNs();
    std::lock_guard<std::mutex> lock(g_m);
    if (g_keepHistory.load(std::memory_order_relaxed))
        for (const LiveGuest::Heap& n : now)
        {
            std::deque<LiveGuest::HeapPoint>& h = g_history[n.number];
            h.push_back({ at, n.size - std::min(n.free, n.size), n.size });
            if (h.size() > kHistory)
                h.pop_front();
        }
    for (LiveGuest::Heap& n : now)
        for (const LiveGuest::Heap& was : g_heaps)
            if (was.number == n.number && was.size == n.size)
            {
                n.lowest = std::min(n.lowest, was.lowest);
                n.highest = std::max(n.highest, was.highest);
            }
    g_heaps = std::move(now);
}
}   // namespace

std::vector<LiveGuest::Heap> LiveGuest::Heaps()
{
    g_wantedUntil.store(NowMs() + 2000, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(g_m);
    return g_heaps;
}

void LiveGuest::KeepHeapHistory() { g_keepHistory.store(true, std::memory_order_relaxed); }

void LiveGuest::HeapHistory(uint32_t number, int64_t fromNs, std::vector<HeapPoint>& out)
{
    out.clear();
    std::lock_guard<std::mutex> lock(g_m);
    const auto it = g_history.find(number);
    if (it == g_history.end())
        return;
    for (const HeapPoint& p : it->second)
        if (p.atNs >= fromNs)
            out.push_back(p);
}

std::vector<LiveGuest::Shortage> LiveGuest::Shortages()
{
    std::vector<Shortage> out;
    std::lock_guard<std::mutex> lock(g_m);
    for (const auto& [key, s] : g_shortages)
        out.push_back(s);
    return out;
}

PPC_FUNC(sub_8277BE30)
{
    if (ctx.r4.u32 == 0 && !t_inside)
    {
        // The limit is per heap, and counted only for a line that prints: one noisy heap must
        // not use up the line that names the heap a crash is about.
        static std::atomic<uint32_t> logged[kHeaps];
        const uint32_t heap = ctx.r3.u32, text = ctx.r5.u32;
        if (heap < kHeaps && PPC_LOAD_U32(kBases + heap * 4) && logged[heap].fetch_add(1) < 6)
        {
            t_inside = true;
            const uint32_t free = Ask(__imp__sub_8277C288, ctx, base, heap);
            const uint32_t largest = Ask(__imp__sub_8277C1A8, ctx, base, heap);
            t_inside = false;
            fprintf(stderr, "[gameheap] \"%s\" heap %u \"%s\" (size %u): asked %u bytes, free %u, "
                            "largest free %u\n",
                    text >= 0x82000000u && text < 0x82B40000u
                        ? reinterpret_cast<const char*>(base + text) : "?",
                    heap, Name(base, heap), PPC_LOAD_U32(kSizes + heap * 4), t_size, free, largest);
            fflush(stderr);
            if (text >= 0x82000000u && text < 0x82B40000u &&
                !strcmp(reinterpret_cast<const char*>(base + text), "Failed to allocate memory!"))
                NoteShortage(base, heap, true, t_size, largest);
        }
    }
    __imp__sub_8277BE30(ctx, base);
}

PPC_FUNC(sub_8277E778)
{
    static const bool watch = [] {
        const char* e = getenv("CZ_HEAP_WATCH");
        return e && *e && *e != '0';
    }();
    const bool keep = g_keepHistory.load(std::memory_order_relaxed);
    if ((watch || keep || g_wantedUntil.load(std::memory_order_relaxed)) && !t_inside)
    {
        static std::atomic<int64_t> next{ 0 };
        const int64_t now = NowMs();
        const bool panel = keep || now < g_wantedUntil.load(std::memory_order_relaxed);
        int64_t due = next.load(std::memory_order_relaxed);
        if ((watch || panel) && now >= due && next.compare_exchange_strong(due, now + 1000))
        {
            t_inside = true;
            if (watch)
                Sample(ctx, base);
            if (panel)
                SampleForPanel(ctx, base);
            t_inside = false;
        }
    }
    // Restored after: a failed assert dumps the heap (sub_8277AEE8), and that allocates too,
    // before the failed allocation's own assert logs its size.
    const uint32_t outer = t_size;
    t_size = ctx.r3.u32;
    __imp__sub_8277E778(ctx, base);
    LiveValues_Allocated(ctx.r3.u32, t_size);
    t_size = outer;
}

// CZ_TEXTURE_REFUSE=N, the control for the count below: every Nth streamed texture is told that its
// heap has no room, so that a count of 0 means something. The title's own streaming slows down
// before that heap is full, and making the heap 96 MiB smaller did not refuse one.
static thread_local bool t_refuse = false;
PPC_FUNC(sub_8277C1A8)
{
    __imp__sub_8277C1A8(ctx, base);
    if (t_refuse)
        ctx.r3.u64 = 0;
}

// Makes one streamed texture. The size it needs goes out through r8, before it looks for room.
PPC_FUNC(sub_827CEE78)
{
    static const long every = [] {
        const char* e = getenv("CZ_TEXTURE_REFUSE");
        return e ? atol(e) : 0L;
    }();
    static std::atomic<long> made{ 0 };
    const uint32_t sizeAt = ctx.r8.u32;
    t_refuse = every > 0 && ++made % every == 0;
    __imp__sub_827CEE78(ctx, base);
    t_refuse = false;
    if (ctx.r3.u32 & 0xFF)
        return;
    // Which heap, as the function itself works it out: a table by the memory mode in force.
    const uint32_t heap = PPC_LOAD_U32(0x82A8AE20 + PPC_LOAD_U32(0x82A8AEEC) * 4);
    const uint32_t asked = sizeAt ? PPC_LOAD_U32(sizeAt) : 0;
    if (heap >= kHeaps || !PPC_LOAD_U32(kBases + heap * 4))
        return;
    const bool outer = t_inside;
    t_inside = true;
    const uint32_t largest = Ask(__imp__sub_8277C1A8, ctx, base, heap);
    t_inside = outer;
    NoteShortage(base, heap, false, asked, largest);
    static std::atomic<uint32_t> logged{ 0 };
    if (logged.fetch_add(1) < 6)
        fprintf(stderr, "[gameheap] a texture was left out: heap %u \"%s\" has no piece of %u bytes "
                        "(largest free %u)\n", heap, Name(base, heap), asked, largest);
}
