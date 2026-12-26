// FILLING THE ZOMBIE STOCK WITHOUT THE THROWN-AWAY PICKS (docs/zombie-fill.md).
//
// When a level starts the title fills a stock of zombies (cZombieWarehouse, sub_82403E60) in one
// frame. For each one sub_823E1CF8 looks for a place: 32 times it picks a random point in a
// volume (sub_82398668), and until one is good it tests the point (sub_82386808). Once one is
// good it stops testing but goes on picking, and never reads the points. Those picks are left
// out here. The point used is the one the title would have used; its random generator is asked
// fewer times, so the zombies after the first get other random places than they would have.
//
// On by default; CZ_SPAWN_SHORT_SEARCH=0 is the control. CZ_SPAWN_TRACE=1 prints one line per
// fill.
#include "ppc_recomp_shared.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

extern "C" PPC_FUNC(__imp__sub_82403E60);   // fill the stock
extern "C" PPC_FUNC(__imp__sub_823E1CF8);   // find places and make r8 zombies
extern "C" PPC_FUNC(__imp__sub_82398668);   // a random point in a volume
extern "C" PPC_FUNC(__imp__sub_82386808);   // is this point good? r3 = 0 or 1

namespace
{
using Clock = std::chrono::steady_clock;
// The search's two calls are told from any deeper ones by the caller's stack frame and the local
// they are given (this build does not write the return address at every call).
constexpr uint32_t kFrame = 720, kPickLocal = 144, kTestLocal = 128;
constexpr uint32_t kPicks = 32;

struct Search { uint32_t frame; bool found; uint32_t picks; };
thread_local Search t_search{};
thread_local uint32_t t_zombies = 0, t_tests = 0, t_unused = 0;

bool Flag(const char* name, bool unset)
{
    const char* e = getenv(name);
    return e ? atoi(e) != 0 : unset;
}
bool On()
{
    static const bool on = [] {
        const bool v = Flag("CZ_SPAWN_SHORT_SEARCH", true);
        fprintf(stderr, "[spawn] CZ_SPAWN_SHORT_SEARCH %s\n",
                v ? "ON: the search for a zombie's place ends at the first good one"
                  : "off: the search picks all 32 points");
        return v;
    }();
    return on;
}
}   // namespace

PPC_FUNC(sub_82403E60)
{
    static const bool trace = Flag("CZ_SPAWN_TRACE", false);
    t_zombies = t_tests = t_unused = 0;
    const auto t0 = Clock::now();
    __imp__sub_82403E60(ctx, base);
    if (trace)
        fprintf(stderr, "[spawn] stock filled: %u zombies in %.1f ms, %u places tested, %u unused picks %s\n",
                t_zombies, std::chrono::duration<double, std::milli>(Clock::now() - t0).count(),
                t_tests, t_unused, On() ? "left out" : "made");
}

PPC_FUNC(sub_823E1CF8)
{
    const Search outer = t_search;
    t_search = { ctx.r1.u32 - kFrame, false, 0 };
    if (ctx.r8.s32 > 0)
        t_zombies += ctx.r8.u32;
    __imp__sub_823E1CF8(ctx, base);
    t_search = outer;
}

PPC_FUNC(sub_82398668)
{
    if (t_search.frame && ctx.r1.u32 == t_search.frame && ctx.r3.u32 == t_search.frame + kPickLocal)
    {
        if (t_search.picks++ % kPicks == 0)
            t_search.found = false;   // the next zombie
        if (t_search.found)
        {
            ++t_unused;
            if (On())
                return;   // the caller reads neither the point nor r3 now
        }
    }
    __imp__sub_82398668(ctx, base);
}

PPC_FUNC(sub_82386808)
{
    const bool ours = t_search.frame && ctx.r1.u32 == t_search.frame && ctx.r3.u32 == t_search.frame + kTestLocal;
    __imp__sub_82386808(ctx, base);
    if (ours)
    {
        ++t_tests;
        if (ctx.r3.u8)
            t_search.found = true;
    }
}
