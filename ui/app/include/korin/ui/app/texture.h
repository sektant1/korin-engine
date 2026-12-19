// A sampled RGBA8 image uploaded once, for standalone tools and the sandbox: what an
// engine's render target is to kr::ui::vulkan::Renderer::add_texture. It is left in
// VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, encoded like the swapchain (*_SRGB view
// for an sRGB target, UNORM otherwise), so its bytes reach the screen unchanged.
#pragma once

#include "korin/ui/app/vk_context.h"

#include <cstdint>
#include <span>

namespace kr::ui::app {

class Texture {
  public:
    // `rgba`: width * height * 4 bytes, rows top to bottom. `nearest`: no filtering.
    Texture(VkContext& vk, int width, int height, std::span<const std::uint8_t> rgba, bool nearest = false);
    ~Texture();
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    VkImageView view() const { return m_view; }

    VkSampler sampler() const { return m_sampler; }

    int width() const { return m_width; }

    int height() const { return m_height; }

  private:
    VkDevice m_device = VK_NULL_HANDLE;
    VkImage m_image = VK_NULL_HANDLE;
    VkDeviceMemory m_memory = VK_NULL_HANDLE;
    VkImageView m_view = VK_NULL_HANDLE;
    VkSampler m_sampler = VK_NULL_HANDLE;
    int m_width = 0, m_height = 0;
};

} // namespace kr::ui::app
