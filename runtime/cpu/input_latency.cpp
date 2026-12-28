// CASE ZERO GUEST ADDRESSES. See input_latency.h.
//
//   sub_82806600   polls one controller into its queue (up to 32 samples). The title calls it
//                  from a thread of its own, about every 8 ms.
//   sub_8246F9A8   the stick camera's update (its hook is in native_kbm.cpp). Its object holds the
//                  frame's time step at +80 and the angles on screen at +112 and +116. The share
//                  of the way they stay behind each frame is left at 82A570B0.
#include "input_latency.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "../host/settings.h"
#include "live_guest.h"
#include "ppc_recomp_shared.h"

namespace
{
constexpr uint32_t kUserIndex = 9236;
constexpr uint32_t kTimeStep = 80, kYaw = 112, kPitch = 116, kStaysBehind = 0x82A570B0;

float LoadFloat(uint8_t* base, uint32_t address)
{
    PPCRegister r;
    r.u32 = PPC_LOAD_U32(address);
    return r.f32;
}
void StoreFloat(uint8_t* base, uint32_t address, float value)
{
    PPCRegister r;
    r.f32 = value;
    PPC_STORE_U32(address, r.u32);
}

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

// THE STICK CAMERA AT ANY FRAME RATE AS QUICK AS AT 60 FPS (the QUICK CAMERA setting, off by
// default: it changes how the original feels). Each frame the title turns the picture 20% of the
// way to where the stick has aimed it, whatever the frame's length, so in a steady turn it trails
// by four frames: 133 ms at 30 fps, 67 at 60. Here a longer frame covers what the 60 fps frames
// in it would have. A shorter one is left alone, so it is never slower than the original.
//
// The title has already made its step, so its step is scaled: the target need not be known. The
// mouse camera stays only 10% behind and is left alone.
//
// The live tuning panel can make the turn faster or slower still: `times` as many 60 fps frames.
static std::atomic<float> g_follow{ 1.0f };
float LiveGuest::CameraFollow() { return g_follow.load(std::memory_order_relaxed); }
void LiveGuest::SetCameraFollow(float times) { g_follow.store(times, std::memory_order_relaxed); }

CameraAngles InputLatency_BeforeCamera(uint8_t* base, uint32_t cam)
{
    return { LoadFloat(base, cam + kYaw), LoadFloat(base, cam + kPitch) };
}

void InputLatency_AfterCamera(uint8_t* base, uint32_t cam, CameraAngles before)
{
    static const char* forced = getenv("CZ_QUICK_CAMERA");
    const bool quick = forced ? atoi(forced) != 0 : Settings_QuickCamera();
    const float times = LiveGuest::CameraFollow();
    if (!quick && times == 1)
        return;
    const float behind = LoadFloat(base, kStaysBehind);
    const float step = std::fmin(LoadFloat(base, cam + kTimeStep), 0.1f);
    const float frames = (quick && step > 1.0f / 60 ? step * 60 : 1) * times;
    if (!(behind > 0.5f && behind < 1.0f) || frames == 1)
        return;
    const float scale = (1 - std::pow(behind, frames)) / (1 - behind);

    constexpr float kPi = 3.14159265f;
    const auto wrapped = [](float a) { return a > kPi ? a - 2 * kPi : a < -kPi ? a + 2 * kPi : a; };
    const float yaw = wrapped(LoadFloat(base, cam + kYaw) - before.yaw);
    const float pitch = LoadFloat(base, cam + kPitch) - before.pitch;
    // A jump is the title placing the camera, not turning it.
    if (std::fabs(yaw) < 0.5f)
        StoreFloat(base, cam + kYaw, wrapped(before.yaw + yaw * scale));
    if (std::fabs(pitch) < 0.5f)
        StoreFloat(base, cam + kPitch, before.pitch + pitch * scale);
}
