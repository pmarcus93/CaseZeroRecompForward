#pragma once
// DEAR IMGUI OVER THE FINISHED FRAME, for the settings menu (host/settings_menu_imgui.h), the
// performance panel (host/perf_panel.h) and the live tuning panel (host/live_panel.h).
//
// One call, from the thread that records the frame, after everything else is in the picture. The
// image comes in as TRANSFER_DST and goes back as TRANSFER_DST, so what follows (a dump, the
// present) needs to know nothing. Drawn with dynamic rendering: no render pass, and none of the
// renderer's pipelines. Nothing is created until one of them is first shown.
#include <cstdint>

#include <vulkan/vulkan.h>

namespace ImGuiLayer
{
struct Gpu
{
    VkInstance instance;
    VkPhysicalDevice physical;
    VkDevice device;
    uint32_t queueFamily;
    VkQueue queue;
    uint32_t framesInFlight;     // the most there can be: how many vertex buffers to rotate
};
// `generation` changes whenever the images do (a rebuilt swapchain), with the device idle.
// The image needs COLOR_ATTACHMENT usage. True = drawn.
bool Draw(const Gpu& gpu, VkCommandBuffer cmd, VkImage image, VkFormat format, uint32_t width,
          uint32_t height, uint64_t generation);
} // namespace ImGuiLayer
