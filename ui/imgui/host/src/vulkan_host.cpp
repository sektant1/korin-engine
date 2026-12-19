#include "korin/ui/imgui/vulkan_host.h"

#include "korin/ui/imgui/panel.h"

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_vulkan.h>

#include <cfloat>
#include <stdexcept>

namespace kr::ui::imgui {

VulkanHost::VulkanHost(app::Window& window, app::VkContext& vk) : m_window(window), m_vk(vk) {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigInputTextCursorBlink = false; // still UI: no blinking (guide, "Still")
    addFont();
    ImGui_ImplSDL3_InitForVulkan(window.sdl());
    m_format = vk.swapFormat();
    ImGui_ImplVulkan_InitInfo ii{};
    ii.ApiVersion = VK_API_VERSION_1_3;
    ii.Instance = vk.instance();
    ii.PhysicalDevice = vk.physicalDevice();
    ii.Device = vk.device();
    ii.QueueFamily = vk.queueFamily();
    ii.Queue = vk.queue();
    ii.DescriptorPoolSize = 16;
    ii.MinImageCount = 2;
    ii.ImageCount = app::VkContext::kFramesInFlight + 1;
    ii.UseDynamicRendering = true;
    ii.PipelineInfoMain.PipelineRenderingCreateInfo = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ii.PipelineInfoMain.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
    ii.PipelineInfoMain.PipelineRenderingCreateInfo.pColorAttachmentFormats = &m_format;
    if (!ImGui_ImplVulkan_Init(&ii)) {
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        throw std::runtime_error("ImGui_ImplVulkan_Init failed");
    }
}

VulkanHost::~VulkanHost() {
    vkDeviceWaitIdle(m_vk.device());
    ImGui_ImplVulkan_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
}

void VulkanHost::applyTheme(const Theme& theme, const CellMetrics& metrics) {
    m_pxPerUnit = SDL_GetWindowPixelDensity(m_window.sdl());
    imgui::applyTheme(theme, metrics, m_vk.srgbTarget(), m_pxPerUnit);
}

void VulkanHost::frame() {
    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    submitPanels(m_pxPerUnit);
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
        m_settle = 3;
    } else if (e.type >= SDL_EVENT_WINDOW_FIRST && e.type <= SDL_EVENT_WINDOW_LAST) {
        ImGui_ImplSDL3_ProcessEvent(&e);
    }
}

bool VulkanHost::settling() {
    if (m_settle <= 0) {
        return false;
    }
    --m_settle;
    return true;
}

} // namespace kr::ui::imgui
