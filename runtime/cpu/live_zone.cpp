// Which of the level's zones the player is in, for the live panel.
//
// WHY. A zone is the unit the title streams scenery by, so "pop-in near the pawnshop" becomes "zone
// 3", which the archives and the zone probes (guest_probe.cpp) speak too.
//
// HOW. The title keeps no "current zone" that we know of: in a level every zone stays loaded
// (phase5-notes 6bw). What it does keep is each zone's list of scenery volumes, spheres it measures
// the camera's distance to. So the zone given here is the one with the SMALLEST sphere around the
// player, or the nearest sphere when none is. Not simply the nearest edge: zone 0 has a sphere
// hundreds of units across, and that rule said "zone 0" everywhere. THIS IS OUR READING, not the
// title's word, and where two zones meet it can name either one.
//
// Read on the title's own thread, in the streaming update (sub_82272128), which is handed the zone
// manager: its lists cannot be freed under us there. Twice a second, and only while the panel asks.
//
//   manager +0x134  zones in the level, +0x138 their entries (0x84 bytes; +0x6C state, 3 = loaded)
//           +0x834C zone number -> slot; a slot's record is manager + slot * 0x3F0
//   record  +0x910  its volumes: count at +0x120, array at +0x124, 0xD0 bytes each with the sphere
//                   (x, y, z, radius) at +0x80
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>

#include "live_guest.h"
#include "ppc_recomp_shared.h"

extern "C" PPC_FUNC(__imp__sub_82272128);
bool LiveGuest_PlayerAt(float out[3]);   // debug_tunables.cpp

namespace
{
std::atomic<int64_t> g_wantedUntil{ 0 };
std::mutex g_m;
LiveGuest::Place g_place;                // its zone half; the position is asked for fresh
int64_t g_placeAt = 0;

int64_t NowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

float F32(const uint8_t* base, uint32_t at)
{
    const uint32_t bits = PPC_LOAD_U32(at);
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
}

bool Heapish(uint32_t p) { return p >= 0x10000u && p < 0xFFFF0000u && !(p & 3); }

void Sample(uint8_t* base, uint32_t manager)
{
    LiveGuest::Place p;
    float at[3];
    if (!LiveGuest_PlayerAt(at))
        return;
    const uint32_t zones = PPC_LOAD_U32(manager + 0x134), entries = PPC_LOAD_U32(manager + 0x138);
    if (zones > 64 || !Heapish(entries))
        return;
    p.zones = int(zones);
    float around = 0;                    // the radius of the smallest sphere around the player
    for (uint32_t z = 0; z < zones; ++z)
    {
        if (PPC_LOAD_U32(entries + z * 0x84 + 0x6C) != 3)
            continue;
        ++p.zonesReady;
        const uint32_t slot = PPC_LOAD_U32(manager + 0x834C + 4 * z);
        if (slot > 32)
            continue;
        const uint32_t volumes = PPC_LOAD_U32(manager + slot * 0x3F0 + 0x910);
        if (!Heapish(volumes))
            continue;
        const uint32_t count = PPC_LOAD_U32(volumes + 0x120), list = PPC_LOAD_U32(volumes + 0x124);
        if (count > 4096 || !Heapish(list))
            continue;
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint32_t s = list + i * 0xD0 + 0x80;
            const float r = F32(base, s + 12);
            const float d = std::hypot(at[0] - F32(base, s), at[1] - F32(base, s + 4),
                                       at[2] - F32(base, s + 8)) - r;
            if (!std::isfinite(d))
                continue;
            const bool better = d <= 0 ? around == 0 || r < around
                                       : around == 0 && (p.zone < 0 || d < p.zoneDistance);
            if (better)
            {
                p.zone = int(z), p.zoneDistance = std::max(d, 0.0f);
                if (d <= 0)
                    around = r;
            }
        }
    }
    std::lock_guard<std::mutex> lock(g_m);
    g_place = p;
    g_placeAt = NowMs();
}
}   // namespace

LiveGuest::Place LiveGuest::Where()
{
    const int64_t now = NowMs();
    g_wantedUntil.store(now + 2000, std::memory_order_relaxed);
    Place p;
    {
        std::lock_guard<std::mutex> lock(g_m);
        if (now - g_placeAt < 2000)      // older: no level is running
            p = g_place;
    }
    float at[3];
    // While a level loads the player is there already, at exactly nowhere.
    p.known = LiveGuest_PlayerAt(at) && (at[0] || at[1] || at[2]);
    if (p.known)
        p.x = at[0], p.y = at[1], p.z = at[2];
    return p;
}

PPC_FUNC(sub_82272128)
{
    static int64_t next = 0;             // the Main Thread's alone
    const int64_t until = g_wantedUntil.load(std::memory_order_relaxed);
    if (until)
        if (const int64_t now = NowMs(); now < until && now >= next)
        {
            next = now + 500;
            Sample(base, ctx.r3.u32);
        }
    __imp__sub_82272128(ctx, base);
}
