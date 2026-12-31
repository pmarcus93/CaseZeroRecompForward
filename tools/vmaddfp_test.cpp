// Does ppc_vmaddfp round once, in the build it is compiled for?
//
// Why it exists: ppc_vmaddfp / ppc_vnmsubfp (XenonRecomp patch 0017) have two bodies. With FMA
// they are the processor's fused instruction; without it they go through double precision.
// -DCZ_PPC_X64_V3=ON switches the recompiled code from the second to the first, so this says
// what that changes. The reference is the C library's fmaf, called through a volatile pointer
// so that the compiler cannot replace it with the instruction under test.
//
//   X=<XenonRecomp>
//   clang++ -std=c++20 -O2 -Ippc -I$X/thirdparty/simde -msse4.1 -mavx \
//       tools/vmaddfp_test.cpp -o /tmp/t_avx && /tmp/t_avx
//   clang++ -std=c++20 -O2 -Ippc -I$X/thirdparty/simde -march=x86-64-v3 \
//       -ffp-contract=off tools/vmaddfp_test.cpp -o /tmp/t_v3 && /tmp/t_v3
//
// Exit 1 when the v3 build differs from the reference at all, when the AVX build is off by more
// than one step, or when the control (a separate multiply and add) fails to differ: a test that
// cannot tell those two apart proves nothing.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "ppc_config.h" // the generated one; ppc_context.h refuses to go first
#include "ppc_context.h"

static float (*volatile g_fmaf)(float, float, float) = fmaf;

static uint64_t g_state = 0x9E3779B97F4A7C15ull;
static uint32_t Next()
{
    g_state ^= g_state << 13;
    g_state ^= g_state >> 7;
    g_state ^= g_state << 17;
    return uint32_t(g_state >> 16);
}
// Exponents near 1, where products and sums have similar sizes and rounding matters.
static float Value()
{
    const uint32_t r = Next();
    const uint32_t bits = (r & 0x807FFFFFu) | ((117 + (Next() >> 8) % 21) << 23);
    float f;
    memcpy(&f, &bits, 4);
    return f;
}
static int64_t Steps(float a, float b)
{
    int32_t x, y;
    memcpy(&x, &a, 4);
    memcpy(&y, &b, 4);
    const int64_t i = x < 0 ? int64_t(INT32_MIN) - x : x, j = y < 0 ? int64_t(INT32_MIN) - y : y;
    return i > j ? i - j : j - i;
}

int main()
{
    uint64_t cases = 0, madd = 0, nmsub = 0, split = 0;
    int64_t worst = 0;
    for (int n = 0; n < 10'000'000; n++)
    {
        alignas(16) float a[4], b[4], c[4], m[4], s[4], p[4];
        for (int i = 0; i < 4; i++)
            a[i] = Value(), b[i] = Value(), c[i] = Value();
        const simde__m128 va = simde_mm_load_ps(a), vb = simde_mm_load_ps(b), vc = simde_mm_load_ps(c);
        simde_mm_store_ps(m, ppc_vmaddfp(va, vb, vc));
        simde_mm_store_ps(s, ppc_vnmsubfp(va, vb, vc));
        simde_mm_store_ps(p, simde_mm_add_ps(simde_mm_mul_ps(va, vb), vc));
        for (int i = 0; i < 4; i++)
        {
            const float wantM = g_fmaf(a[i], b[i], c[i]), wantS = g_fmaf(-a[i], b[i], c[i]);
            const int64_t dm = Steps(m[i], wantM), ds = Steps(s[i], wantS);
            cases++;
            madd += dm != 0;
            nmsub += ds != 0;
            split += Steps(p[i], wantM) != 0;
            worst = dm > worst ? dm : worst;
            worst = ds > worst ? ds : worst;
        }
    }
#if defined(__FMA__)
    const char* build = "fused instruction";
    const bool ok = madd == 0 && nmsub == 0;
#else
    const char* build = "double precision";
    const bool ok = worst <= 1;
#endif
    printf("%s: %llu cases, vmaddfp differs in %llu, vnmsubfp in %llu, worst %lld step(s); "
           "control (multiply, then add) differs in %llu\n",
           build, (unsigned long long)cases, (unsigned long long)madd, (unsigned long long)nmsub,
           (long long)worst, (unsigned long long)split);
    return ok && split != 0 ? 0 : 1;
}
