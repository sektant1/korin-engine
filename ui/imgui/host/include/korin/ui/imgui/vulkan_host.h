// kr::ui::imgui::VulkanHost: Dear ImGui with its own SDL3 + Vulkan backends on a
// kr::ui::app window, set up the way the ui panels expect (no .ini, keyboard nav, no
// caret blink, the theme's font). For the ui sandbox and the engine editor; an engine
// that already runs Dear ImGui keeps its own setup and calls submit_panels itself.
#pragma once

#include "korin/ui/app/vk_context.h"
#include "korin/ui/app/window.h"

#include <SDL3/SDL_events.h>

namespace kr::ui {
struct CellMetrics;
struct Theme;
} // namespace kr::ui

namespace kr::ui::imgui {

class VulkanHost {
  public:
    // Throws std::runtime_error when the Vulkan backend cannot start.
    VulkanHost(app::Window& window, app::VkContext& vk);
    ~VulkanHost();
    VulkanHost(const VulkanHost&) = delete;
    VulkanHost& operator=(const VulkanHost&) = delete;

    // Colors and sizes from the theme, for the window's current pixel density. Call
    // again when the display scale changes.
    void applyTheme(const Theme& theme, const CellMetrics& metrics);

    // One ImGui frame: the panels the last Workspace::frame drew, over their windows.
    void frame();

    // Record the frame's draw data into `cmd`, inside the swapchain's rendering pass.
    void render(VkCommandBuffer cmd);

    // Forward one SDL event; `panel`: the ui routed it to an ImGui panel. Events that
    // went elsewhere still move ImGui's mouse away; window events (`routed` false) reach it.
    void event(const SDL_Event& e, bool routed, bool panel);

    // Whether ImGui needs another frame for queued input (it takes keys one frame at a
    // time); counts down, so call once per wake.
    bool settling();

  private:
    app::Window& m_window;
    app::VkContext& m_vk;
    VkFormat m_format = VK_FORMAT_UNDEFINED;
    float m_pxPerUnit = 1;
    int m_settle = 0;
};

} // namespace kr::ui::imgui
