// CASE ZERO GUEST ADDRESSES, for the input delay timer (host/input_timer.h).
//
// This file is the timer's only part that belongs to this title. A port of another game on
// the same engine finds the same three functions in its own image and replaces the numbers;
// everything else is shared.
//
// The title's input and frame, as far as the timer needs them:
//
//   sub_82806E28   a controller moves everything it has polled since the last frame (up to 32
//                  XInput states, 16 bytes each, first word the packet number) from its
//                  pending queue to the one it converts this frame. Early in the update.
//   sub_827CC770   end of the render half: waits for the draw thread to finish the previous
//                  frame, counts this one at +2896 and signals the draw thread.
//   sub_827D2FC0   the draw thread plays one frame. The next hand-off waits for it, so the
//                  counter read here is the number of the frame being drawn.
#include "ppc_recomp_shared.h"

#include "../host/input_timer.h"
#include "input_latency.h"

extern "C" PPC_FUNC(__imp__sub_82806E28);
extern "C" PPC_FUNC(__imp__sub_827CC770);
extern "C" PPC_FUNC(__imp__sub_827D2FC0);

namespace
{
constexpr uint32_t kPendingSamples = 9876, kPendingCount = 9132, kUserIndex = 9236;
constexpr uint32_t kSampleBytes = 16, kMaxSamples = 32;
constexpr uint32_t kFrameCounter = 2896;
}

PPC_FUNC(sub_82806E28)
{
    InputLatency_BeforeTake(ctx, base, ctx.r3.u32);
    if (InputTimer::On())
    {
        const uint32_t pad = ctx.r3.u32;
        uint32_t n = PPC_LOAD_U32(pad + kPendingCount);
        if (n > kMaxSamples)
            n = kMaxSamples;
        if (n && PPC_LOAD_U32(pad + kUserIndex) == 0)
            InputTimer::GameTook(
                PPC_LOAD_U32(pad + kPendingSamples + (n - 1) * kSampleBytes), int(n));
    }
    __imp__sub_82806E28(ctx, base);
}

PPC_FUNC(sub_827CC770)
{
    // Numbered before the call: only this thread moves the counter, and the draw thread may
    // be through the frame's first packets by the time the call returns.
    if (InputTimer::On())
        InputTimer::FrameHandedOff(PPC_LOAD_U32(ctx.r3.u32 + kFrameCounter) + 1);
    __imp__sub_827CC770(ctx, base);
}

PPC_FUNC(sub_827D2FC0)
{
    if (InputTimer::On())
        InputTimer::FrameDrawing(PPC_LOAD_U32(ctx.r3.u32 + kFrameCounter));
    __imp__sub_827D2FC0(ctx, base);
}
