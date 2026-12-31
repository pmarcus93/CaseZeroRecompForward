// The processor check for -DCZ_PPC_X64_V3=ON (runtime/CMakeLists.txt, docs/x86-64-v3.md).
//
// That option compiles the recompiled game code for x86-64-v3. A processor without those
// instructions dies on the first one with an illegal-instruction fault, which a player sees as
// "the game does not start" with nothing to go on. So main() asks here first and says why.
// This file belongs to the runtime, which is never built for v3, so it is safe to run anywhere.
//
// CPUID by hand and not __builtin_cpu_supports(): that one needs a symbol from compiler-rt,
// which clang-cl does not link.
#include "cpu_features.h"

#include <cstdint>
#include <cstdlib>

namespace
{
#if defined(CZ_PPC_X64_V3)
struct Regs
{
    uint32_t a = 0, b = 0, c = 0, d = 0;
};

Regs Cpuid(uint32_t leaf, uint32_t sub)
{
    Regs r;
    __asm__ volatile("cpuid" : "=a"(r.a), "=b"(r.b), "=c"(r.c), "=d"(r.d) : "a"(leaf), "c"(sub));
    return r;
}

// XCR0: which register states the operating system saves on a thread switch. A processor can
// have AVX while the system (or a virtual machine) does not save its registers. Only valid
// when CPUID reports OSXSAVE.
uint32_t Xcr0()
{
    uint32_t lo, hi;
    __asm__ volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
    return lo;
}
#endif
} // namespace

const char* CpuFeatures::CodeLevel()
{
#if defined(CZ_PPC_X64_V3)
    return "x86-64-v3";
#elif defined(__x86_64__) || defined(_M_X64)
    return "x86-64 with AVX";
#else
    return "arm64";
#endif
}

std::string CpuFeatures::Missing()
{
    std::string missing;
#if defined(CZ_PPC_X64_V3)
    const uint32_t maxLeaf = Cpuid(0, 0).a;
    Regs one = Cpuid(1, 0);
    // An unsupported leaf answers with another leaf's data, not zeros, so ask the limits first.
    Regs seven = maxLeaf >= 7 ? Cpuid(7, 0) : Regs{};
    const Regs ext = Cpuid(0x80000000u, 0).a >= 0x80000001u ? Cpuid(0x80000001u, 0) : Regs{};

    // The control arm: answer as an Ivy Bridge (2012) would, which runs the ordinary build.
    if (const char* e = getenv("CZ_CPU_PRETEND_OLD"); e && *e && *e != '0')
    {
        one.c &= ~(1u << 12 | 1u << 22);
        seven.b &= ~(1u << 3 | 1u << 5 | 1u << 8);
    }

    const struct
    {
        const char* name;
        bool present;
    } needed[] = {
        { "SSE4.2", (one.c >> 20 & 1) != 0 },
        { "POPCNT", (one.c >> 23 & 1) != 0 },
        { "AVX", (one.c >> 28 & 1) && (one.c >> 27 & 1) && (Xcr0() & 6) == 6 },
        { "F16C", (one.c >> 29 & 1) != 0 },
        { "FMA", (one.c >> 12 & 1) != 0 },
        { "MOVBE", (one.c >> 22 & 1) != 0 },
        { "LZCNT", (ext.c >> 5 & 1) != 0 },
        { "BMI1", (seven.b >> 3 & 1) != 0 },
        { "AVX2", (seven.b >> 5 & 1) != 0 },
        { "BMI2", (seven.b >> 8 & 1) != 0 },
    };
    for (const auto& n : needed)
        if (!n.present)
            missing += (missing.empty() ? "" : " ") + std::string(n.name);
#endif
    return missing;
}
