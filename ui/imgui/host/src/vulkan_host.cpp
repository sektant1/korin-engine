#include "korin/ui/imgui/vulkan_host.h"

#include "korin/ui/imgui/panel.h"

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_vulkan.h>

#include <cfloat>
#include <stdexcept>

namespace kr::ui::imgui {

VulkanHost::VulkanHost(app::Window& window, app::VkContext& vk) : window_(window), vk_(vk) {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigInputTextCursorBlink = false; // still UI: no blinking (guide, "Still")
    add_font();
    ImGui_ImplSDL3_InitForVulkan(window.sdl());
    format_ = vk.swap_format();
    ImGui_ImplVulkan_InitInfo ii{};
    ii.ApiVersion = VK_API_VERSION_1_3;
    ii.Instance = vk.instance();
    ii.PhysicalDevice = vk.physical_device();
    ii.Device = vk.device();
    ii.QueueFamily = vk.queue_family();
    ii.Queue = vk.queue();
    ii.DescriptorPoolSize = 16;
    ii.MinImageCount = 2;
    ii.ImageCount = app::VkContext::kFramesInFlight + 1;
    ii.UseDynamicRendering = true;
    ii.PipelineInfoMain.PipelineRenderingCreateInfo = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ii.PipelineInfoMain.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
    ii.PipelineInfoMain.PipelineRenderingCreateInfo.pColorAttachmentFormats = &format_;
    if (!ImGui_ImplVulkan_Init(&ii)) {
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        throw std::runtime_error("ImGui_ImplVulkan_Init failed");
    }
}

VulkanHost::~VulkanHost() {
    vkDeviceWaitIdle(vk_.device());
    ImGui_ImplVulkan_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
}

void VulkanHost::apply_theme(const Theme& theme, const CellMetrics& metrics) {
    px_per_unit_ = SDL_GetWindowPixelDensity(window_.sdl());
    imgui::apply_theme(theme, metrics, vk_.srgb_target(), px_per_unit_);
}

void VulkanHost::frame() {
    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    submit_panels(px_per_unit_);
    ImGui::Render();
}

void VulkanHost::render(VkCommandBuffer cmd) {
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);
}

void VulkanHost::event(const SDL_Event& e, bool routed, bool panel) {
    if (routed) {
        if (panel) {
            ImGui_ImplSDL3_ProcessEvent(&e);
        } else if (e.type == SDL_EVENT_MOUSE_MOTION) {
            ImGui::GetIO().AddMousePosEvent(-FLT_MAX, -FLT_MAX);
        }
        settle_ = 3;
    } else if (e.type >= SDL_EVENT_WINDOW_FIRST && e.type <= SDL_EVENT_WINDOW_LAST) {
        ImGui_ImplSDL3_ProcessEvent(&e);
    }
}

bool VulkanHost::settling() {
    if (settle_ <= 0) {
        return false;
    }
    --settle_;
    return true;
}

} // namespace kr::ui::imgui
