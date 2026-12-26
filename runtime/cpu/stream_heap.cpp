// The "Streaming world heap" grown by 8 MiB, taken from the streamed world textures' heap.
//
// WHY THIS EXISTS (2026-12-26). The title crashes when this heap runs out: its allocator
// asserts into a print that goes nowhere, then reads the null block (guest 0x1C in
// sub_8277E778). The title makes it 27,036,672 bytes, and loading the Case 0-2 street leaves
// 1.3 MB of it free, at any WORLD DETAIL. A play session faulted at that address on the
// "AsyncLoader Update Thread"; its log could not name the heap, but making this one 3 MB
// smaller gave the same fault on a plain load.
//
// WHERE THE MEMORY COMES FROM. The "SW Texture heap", as in zombie_heap.cpp, which explains
// the title's one fixed block. That heap survives running full: made 64 MiB smaller it fell
// to 0.4 MB free and the title played on. Both sizes are leaf functions with one caller
// (0x8242E0FC and 0x8242E104, once at boot, this one first): sub_82483848 returns GROWTH
// more, and zombie_heap.cpp's sub_82483860 returns GROWTH less.
//
// CZ_STREAM_HEAP_GROWTH_MB=N picks another amount (0..32); 0 is the title's size, the control.
// With CZ_ZOMBIE_HEAP_GROWTH_MB set (mods) the default is 0: that setup takes its bytes from
// the same heap, and was measured without this.
#include "stream_heap.h"

#include <cstdio>
#include <cstdlib>

#include "ppc_recomp_shared.h"

extern "C" PPC_FUNC(__imp__sub_82483848);

uint32_t StreamHeapGrowth()
{
    static const uint32_t g = [] {
        if (const char* e = getenv("CZ_STREAM_HEAP_GROWTH_MB"); e && *e)
        {
            char* end = nullptr;
            const long v = strtol(e, &end, 10);
            if (!*end && v >= 0 && v <= 32)
                return uint32_t(v) << 20;
            fprintf(stderr, "[streamheap] CZ_STREAM_HEAP_GROWTH_MB=%s ignored (0..32)\n", e);
        }
        const char* mods = getenv("CZ_ZOMBIE_HEAP_GROWTH_MB");
        return mods && *mods ? 0u : 8u << 20;
    }();
    return g;
}

PPC_FUNC(sub_82483848)
{
    __imp__sub_82483848(ctx, base);
    const uint32_t g = StreamHeapGrowth(), was = ctx.r3.u32;
    if (!g)
        return;
    ctx.r3.u64 = was + g;
    fprintf(stderr, "[streamheap] Streaming world heap: %u -> %u bytes, from the SW Texture heap "
                    "(CZ_STREAM_HEAP_GROWTH_MB=0 keeps both)\n", was, ctx.r3.u32);
}
