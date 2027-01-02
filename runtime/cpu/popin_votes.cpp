// WHAT THE TITLE DECIDES TO LOAD BY DISTANCE, for the pop-in detector (gpu/popin.h).
//
// sub_82175040(zone, i) answers 1 when the camera is FAR from static-geometry volume i of a zone and
// 0 when near, and the zone loader brings in the detailed version of the near ones. cpu/world_lod.cpp
// has the layout and scales the distance. This hook only listens: it reads the answer and changes nothing. Without
// CZ_VK_POPIN it is one branch.
#include <cmath>
#include <cstring>

#include "../gpu/popin.h"
#include "ppc_recomp_shared.h"

extern "C" PPC_FUNC(__imp__sub_82175040);

namespace
{
float ReadF(const uint8_t* base, uint32_t va)
{
    uint32_t bits;
    memcpy(&bits, base + va, 4);
    bits = __builtin_bswap32(bits);
    float v;
    memcpy(&v, &bits, 4);
    return v;
}
}   // namespace

PPC_FUNC(sub_82175040)
{
    if (!Popin::Armed())
    {
        __imp__sub_82175040(ctx, base);
        return;
    }
    const uint32_t zone = ctx.r3.u32, index = ctx.r4.u32;
    __imp__sub_82175040(ctx, base);

    const uint32_t volume = PPC_LOAD_U32(zone + 0x124) + index * 0xD0;
    const uint32_t camera = PPC_LOAD_U32(0x82A46294);
    Popin::Switch s;
    s.volume = volume;
    s.nowNear = ctx.r3.u32 == 0;   // it answers 1 for FAR
    float d = 0;
    for (uint32_t k = 0; k < 3; ++k)
    {
        s.centre[k] = ReadF(base, volume + 0x80 + k * 4);
        const float away = ReadF(base, camera + 0x40 + k * 4) - s.centre[k];
        d += away * away;
    }
    s.radius = ReadF(base, volume + 0x8C);
    s.limit = ReadF(base, volume + 0xA8);
    s.distance = std::sqrt(d) - s.radius;
    Popin::NoteVote(s);
}
