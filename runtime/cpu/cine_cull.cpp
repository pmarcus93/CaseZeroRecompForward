// CUTSCENES ARE CULLED TO WHAT THE SCREEN SHOWS, NOT TO 16:9.
//
// WHY. Off 16:9 a cutscene shows its whole 16:9 frame and the scene goes on past it (g_cineFraming
// in gpu/vk_renderer.cpp). The title knows nothing of that part and leaves out what is in it, so
// things appear and vanish as they cross the 16:9 edge. camera_fov.cpp solves the same thing for the
// roaming camera by widening its fov, which the renderer then takes back out. A cutscene's camera is animated and cuts, so here only
// the CULLING is widened. The camera and the picture are not touched, and nothing has to agree
// with the renderer about which frame is which.
//
// WHERE. Every view volume of the title is built by sub_827AFDA0 (11 callers, and the only caller of
// sub_827A24D8, which does the work). From Case West (b008864), where it
// is sub_82749628. The three functions have the same instructions here, and one match each.
//
//     r3 the object   r4 eye   r5 forward   r10 view-projection, rows as in the shaders' c0..c3
//     f1 vertical fov in degrees   f2 aspect   f3 near   f4 far
//     +0x00  the matrix, 64 bytes, copied from r10
//     +0x40  eye   +0x4C  bounding sphere: centre, radius   (f1 and f2 are used for the radius only)
//     +0x5C  6 normalised planes: the four sides, near and far
//     +0xBC  18 words: each plane normal's signs, for the box test
//     +0x108 near, far
//
// sub_82793750 makes the planes and the signs from the matrix at +0x00 and reads nothing else. So:
// scale that matrix's row, have the title rebuild the planes, and put the matrix back, because
// others read the camera from it.
//
// CZ_NO_CINE_CULL=1 is the control arm.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../gpu/vk_renderer.h"
#include "ppc_recomp_shared.h"
#include "speedrun_block.h"

extern "C" PPC_FUNC(__imp__sub_827AFDA0);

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

void WriteF(uint8_t* base, uint32_t va, float v)
{
    uint32_t bits;
    memcpy(&bits, &v, 4);
    bits = __builtin_bswap32(bits);
    memcpy(base + va, &bits, 4);
}

// A 16:9 perspective view, as SceneXformForm tests it. A light's or a shadow's is left alone.
bool Is169View(const uint8_t* base, uint32_t matrix)
{
    float n[4] = {};
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 3; ++c)
        {
            const float v = ReadF(base, matrix + uint32_t(r * 16 + c * 4));
            n[r] += v * v;
        }
    return std::fabs(n[3] - 1.0f) < 0.01f && n[1] > 0.0f && std::fabs(std::sqrt(n[0] / n[1]) - 0.5625f) < 0.002f;
}
}   // namespace

PPC_FUNC(sub_827AFDA0)
{
    static const bool off = [] {
        const bool o = getenv("CZ_NO_CINE_CULL") != nullptr;
        if (o)
            fprintf(stderr, "[cinecull] CZ_NO_CINE_CULL=1: cutscenes are culled to the title's own 16:9 view\n");
        return o;
    }();
    // How much more than 16:9 the screen shows: of the width, or of the height at 16:10.
    const float k = off ? 1.0f : VkRenderer_WideFovFactor();
    bool widen = k > 1.0f && Is169View(base, ctx.r10.u32);
    if (widen)
        widen = Cinematic_InGameExclusive(base) || Cinematic_FrontEndExclusive(base);
    if (!widen)
    {
        __imp__sub_827AFDA0(ctx, base);
        return;
    }
    const bool taller = VkRenderer_NarrowMode();
    if (taller)
    {
        ctx.f1.f64 = 2.0 * std::atan(k * std::tan(ctx.f1.f64 * 0.00872664626)) * 57.2957795;
        ctx.f2.f64 /= k;
    }
    else
        ctx.f2.f64 *= k;
    __imp__sub_827AFDA0(ctx, base);

    const uint32_t volume = ctx.r3.u32;
    const uint32_t row = volume + (taller ? 16 : 0);
    uint8_t kept[16];
    memcpy(kept, base + row, sizeof kept);
    for (uint32_t i = 0; i < 4; ++i)
        WriteF(base, row + i * 4, ReadF(base, row + i * 4) / k);
    const auto lr = ctx.lr;
    sub_82793750(ctx, base);
    ctx.lr = lr;
    ctx.r3.u64 = volume;
    memcpy(base + row, kept, sizeof kept);

    static bool said = false;
    if (!said)
    {
        said = true;
        fprintf(stderr, "[cinecull] a cutscene is culled %.4f times %s than 16:9\n", k, taller ? "taller" : "wider");
    }
}
