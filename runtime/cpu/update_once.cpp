// THE LEVEL IS UPDATED ONCE A FRAME (docs/idle-wait.md, "The menu flicker").
//
// The title keeps 18 update lists (sub_82497280), each with its own clock, and the level is a
// member of most of them. The walk updates a member whenever a list's clock is past the one the
// member was last updated to, so of several lists only the first should count. But lists that
// were held for a moment run behind the others for good. Held for more than a frame, they are
// never past the member and nothing happens. Held for LESS than one, they are: the level is
// updated for them, and again for the lists that were not held, every frame from then on. The
// two steps add up to the right time, but the renderer then draws some frames with the
// zombies missing or in pieces.
//
// So a list that is behind another one holding the same level is hidden from the walk: its clock
// reads as the level's own until the level's update starts. That leaves one update, with the
// whole step, which is what the title does whenever the hold was longer.
//
// CZ_LEVEL_UPDATE_ONCE=0 is the control. CZ_LAYER_TRACE=file writes the number of level updates
// of every frame.
#include "ppc_recomp_shared.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

extern "C" PPC_FUNC(__imp__sub_82497280);
extern "C" PPC_FUNC(__imp__sub_82496810);

namespace
{
constexpr uint32_t kLists = 18;
constexpr uint32_t kListCount = 20, kListMembers = 24, kListClock = 1000;
constexpr uint32_t kMemberClock = 24;
constexpr uint32_t kUpdateSlot = 28;               // the first of the two calls the walk makes
constexpr uint32_t kLevelUpdate = 0x82496810;

// The Main Thread only: the walk and the updates inside it.
struct Hidden { uint32_t list; uint64_t clock; };
Hidden g_hidden[kLists];
uint32_t g_hiddenCount = 0;
uint32_t g_levelUpdates = 0;

void Restore(uint8_t* base)
{
    for (uint32_t i = 0; i < g_hiddenCount; ++i)
        PPC_STORE_U64(g_hidden[i].list + kListClock, g_hidden[i].clock);
    g_hiddenCount = 0;
}

// The list's only member, if that is the level; 0 otherwise. A list with other members is left
// alone, because hiding it would hold those back too.
uint32_t OnlyLevel(uint8_t* base, uint32_t list)
{
    if (!list || PPC_LOAD_U32(list + kListCount) != 1)
        return 0;
    const uint32_t member = PPC_LOAD_U32(list + kListMembers);
    if (!member)
        return 0;
    return PPC_LOAD_U32(PPC_LOAD_U32(member) + kUpdateSlot) == kLevelUpdate ? member : 0;
}

void HideListsBehind(uint8_t* base, uint32_t lists)
{
    uint32_t level = 0;
    int64_t newest = 0;
    for (uint32_t i = 0; i < kLists; ++i)
    {
        const uint32_t list = PPC_LOAD_U32(lists + i * 4);
        const uint32_t member = OnlyLevel(base, list);
        if (!member || (level && member != level))
            continue;
        level = member;
        newest = std::max(newest, int64_t(PPC_LOAD_U64(list + kListClock)));
    }
    if (!level)
        return;
    const int64_t done = int64_t(PPC_LOAD_U64(level + kMemberClock));
    for (uint32_t i = 0; i < kLists; ++i)
    {
        const uint32_t list = PPC_LOAD_U32(lists + i * 4);
        if (OnlyLevel(base, list) != level)
            continue;
        const int64_t clock = int64_t(PPC_LOAD_U64(list + kListClock));
        if (clock <= done || clock >= newest)
            continue;
        g_hidden[g_hiddenCount++] = { list, uint64_t(clock) };
        PPC_STORE_U64(list + kListClock, uint64_t(done));
    }
    static bool said = false;
    if (g_hiddenCount && !said)
    {
        said = true;
        fprintf(stderr, "[level] %u update lists run less than a frame behind: the level is kept "
                        "to one update a frame (CZ_LEVEL_UPDATE_ONCE=0 is the control)\n",
                g_hiddenCount);
    }
}
} // namespace

PPC_FUNC(sub_82496810)
{
    Restore(base);   // the walk is past the lists behind: nothing inside may see a wrong clock
    ++g_levelUpdates;
    __imp__sub_82496810(ctx, base);
}

PPC_FUNC(sub_82497280)
{
    static const bool once = [] {
        const char* e = getenv("CZ_LEVEL_UPDATE_ONCE");
        return !e || atoi(e) != 0;
    }();
    static FILE* const trace = [] {
        const char* e = getenv("CZ_LAYER_TRACE");
        return e ? fopen(e, "w") : nullptr;
    }();
    g_levelUpdates = 0;
    if (once)
        HideListsBehind(base, PPC_LOAD_U32(ctx.r3.u32 + 48));
    __imp__sub_82497280(ctx, base);
    Restore(base);
    if (trace)
        fprintf(trace, "%u\n", g_levelUpdates);
}
