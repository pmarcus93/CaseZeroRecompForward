// CASE ZERO GUEST ADDRESSES. See input_latency.h.
//
//   sub_82806600   polls one controller into its queue (up to 32 samples). The title calls it
//                  from a thread of its own, about every 8 ms.
#include "input_latency.h"

#include <cstdio>
#include <cstdlib>

#include "ppc_recomp_shared.h"

namespace
{
constexpr uint32_t kUserIndex = 9236;

bool Off(const char* name)
{
    const char* e = getenv(name);
    return e && !atoi(e);
}
}

// READ THE CONTROLLER AS THE GAME USES IT. The title takes a frame's input once, at the start
// of the frame, and the newest sample there is whatever its polling thread last saw: up to
// 8 ms old. One more poll of its own, here, makes the newest sample the current one. The
// samples before it stay, so a short press between two frames is still seen.
void InputLatency_BeforeTake(PPCContext& ctx, uint8_t* base, uint32_t pad)
{
    static const bool off = [] {
        const bool v = Off("CZ_INPUT_FRESH");
        if (v)
            fprintf(stderr, "[input] CZ_INPUT_FRESH=0: the title's own last poll, up to 8 ms "
                            "old, is the newest input of a frame\n");
        return v;
    }();
    if (off || PPC_LOAD_U32(pad + kUserIndex) != 0)
        return;
    const PPCContext saved = ctx;
    ctx.r3.u64 = pad;
    sub_82806600(ctx, base);
    ctx = saved;
}
