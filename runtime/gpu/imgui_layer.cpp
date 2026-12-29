// See imgui_layer.h.
#include "imgui_layer.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <string>

#include "../host/dear_imgui.h"
#include "../host/live_panel.h"
#include "../host/pacing_graph.h"
#include "../host/perf_panel.h"
#include "../host/perf_stats.h"
#include "../host/settings.h"
#include "../host/settings_menu.h"
#include "../host/settings_menu_imgui.h"

namespace ImGuiLayer
{
namespace
{
using namespace czimgui;

bool g_ready = false, g_failed = false;
VkFormat g_format = VK_FORMAT_UNDEFINED;   // the pipeline is made for it
uint64_t g_generation = 0;
float g_scale = 0;
std::map<VkImage, VkImageView> g_views;

void Check(VkResult rc)
{
    if (rc != VK_SUCCESS)
        fprintf(stderr, "[imgui] a Vulkan call failed (%d)\n", int(rc));
}

ImGui_ImplVulkan_PipelineInfo PipelineFor(const VkFormat* format)
{
    ImGui_ImplVulkan_PipelineInfo p{};
    p.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    p.PipelineRenderingCreateInfo = { VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
    p.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
    p.PipelineRenderingCreateInfo.pColorAttachmentFormats = format;
    return p;
}

bool Init(const Gpu& gpu, VkFormat format)
{
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NoMouseCursorChange;
    // Where the live panel's windows were left. The performance panel has nothing to keep, and a
    // player gets no file for it.
    static const std::string layout = LivePanel::Enabled() ? LivePanel::LayoutPath() : "";
    io.IniFilename = layout.empty() ? nullptr : layout.c_str();
    io.Fonts->AddFontDefaultVector();      // first, so it is the panels'
    MenuPanel::AddFonts();

    g_format = format;
    ImGui_ImplVulkan_InitInfo info{};
    info.ApiVersion = VK_API_VERSION_1_3;
    info.Instance = gpu.instance;
    info.PhysicalDevice = gpu.physical;
    info.Device = gpu.device;
    info.QueueFamily = gpu.queueFamily;
    info.Queue = gpu.queue;
    info.DescriptorPoolSize = 16;
    info.MinImageCount = 2;
    info.ImageCount = std::max(2u, gpu.framesInFlight + 1);
    info.UseDynamicRendering = true;
    info.PipelineInfoMain = PipelineFor(&g_format);
    info.CheckVkResultFn = Check;
    if (!ImGui_ImplVulkan_Init(&info))
    {
        ImGui::DestroyContext();
        return false;
    }
    fprintf(stderr, "[imgui] Dear ImGui %s ready, format %d\n", ImGui::GetVersion(), int(format));
    return true;
}

VkImageView ViewOf(VkDevice device, VkImage image)
{
    VkImageView& view = g_views[image];
    if (!view)
    {
        VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vi.image = image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = g_format;
        vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        if (vkCreateImageView(device, &vi, nullptr, &view) != VK_SUCCESS)
            view = VK_NULL_HANDLE;
    }
    return view;
}

// The windows were laid out for 800 lines; a taller picture gets larger ones, or the text would
// shrink with every step up in resolution.
void Scale(uint32_t height)
{
    const float scale = std::clamp(float(height) / 800.0f, 1.0f, 3.0f);
    if (scale == g_scale)
        return;
    g_scale = scale;
    ImGuiStyle& style = ImGui::GetStyle();
    style = ImGuiStyle();
    ImGui::StyleColorsDark();
    style.WindowRounding = 6;
    style.FrameRounding = style.GrabRounding = 3;
    style.WindowBorderSize = style.FrameBorderSize = 1;    // or an empty box cannot be seen
    style.Colors[ImGuiCol_WindowBg].w = 0.90f;
    style.ScaleAllSizes(scale);
    style.FontScaleMain = scale;
}

void Turn(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to)
{
    const bool in = to == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    constexpr VkAccessFlags kCopy = VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    constexpr VkAccessFlags kDraw =
        VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    constexpr VkPipelineStageFlags kDrawStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkImageMemoryBarrier b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    b.srcAccessMask = in ? kCopy : kDraw;
    b.dstAccessMask = in ? kDraw : kCopy;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vkCmdPipelineBarrier(cmd, in ? VK_PIPELINE_STAGE_TRANSFER_BIT : kDrawStage,
                         in ? kDrawStage : VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                         nullptr, 1, &b);
}
} // namespace

bool Draw(const Gpu& gpu, VkCommandBuffer cmd, VkImage image, VkFormat format, uint32_t width,
          uint32_t height, uint64_t generation)
{
    const bool live = LivePanel::Visible(), perf = PacingGraph::Visible(),
               menu = Settings_OverlayVisible() &&
                      SettingsMenu::PanelDrawnWith() == SettingsMenu::PanelArt::Menu;
    if (g_failed || !(live || perf || menu) || !width || !height)
        return false;
    if (!g_ready)
    {
        if (!Init(gpu, format))
        {
            g_failed = true;
            fprintf(stderr, "[imgui] could not start: the F5 and F6 panels cannot be drawn, and "
                            "the settings menu is the plain one\n");
            SettingsMenu::SetPanelDrawnWith(SettingsMenu::PanelArt::Plain);
            return false;
        }
        g_ready = true;
        g_generation = generation;
    }
    if (generation != g_generation || format != g_format)
    {
        vkDeviceWaitIdle(gpu.device);
        for (const auto& [img, view] : g_views)
            vkDestroyImageView(gpu.device, view, nullptr);
        g_views.clear();
        g_generation = generation;
        if (format != g_format)
        {
            g_format = format;
            const ImGui_ImplVulkan_PipelineInfo p = PipelineFor(&g_format);
            ImGui_ImplVulkan_CreateMainPipeline(&p);
        }
    }
    const VkImageView view = ViewOf(gpu.device, image);
    if (!view)
        return false;

    ImGuiIO& io = ImGui::GetIO();
    static auto last = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    io.DeltaTime = std::clamp(std::chrono::duration<float>(now - last).count(), 0.001f, 0.25f);
    last = now;
    io.DisplaySize = ImVec2(float(width), float(height));
    Scale(height);
    if (live)
        LivePanel::TakeInput(io);          // before NewFrame, which is what applies it
    ImGui_ImplVulkan_NewFrame();
    ImGui::NewFrame();
    PerfPanel::Build(g_scale, menu ? MenuPanel::Build() : 0);
    if (live)
        LivePanel::Build(g_scale);
    ImGui::Render();
    ImDrawData* data = ImGui::GetDrawData();
    if (!data || !data->TotalVtxCount)
        return false;

    Turn(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
         VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkRenderingAttachmentInfo color{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    color.imageView = view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea = { { 0, 0 }, { width, height } };
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &color;
    vkCmdBeginRendering(cmd, &ri);
    ImGui_ImplVulkan_RenderDrawData(data, cmd);
    vkCmdEndRendering(cmd);
    Turn(cmd, image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    // The performance panel says what drawing it costs, the live panel's windows with it.
    if (perf)
        PerfStats::PanelCost(std::chrono::duration<double, std::milli>(
                                 std::chrono::steady_clock::now() - now)
                                 .count());
    return true;
}
} // namespace ImGuiLayer
