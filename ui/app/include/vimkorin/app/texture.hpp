// A sampled RGBA8 image uploaded once, for standalone tools and the sandbox: what an
// engine's render target is to vimkorin::vulkan::Renderer::add_texture. It is left in
// VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, encoded like the swapchain (*_SRGB view
// for an sRGB target, UNORM otherwise), so its bytes reach the screen unchanged.
#pragma once

#include "vimkorin/app/vk_context.hpp"

#include <cstdint>
#include <span>

namespace vimkorin::app {

class Texture {
public:
    // `rgba`: width * height * 4 bytes, rows top to bottom. `nearest`: no filtering.
    Texture(VkContext& vk, int width, int height, std::span<const std::uint8_t> rgba,
            bool nearest = false);
    ~Texture();
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    VkImageView view() const { return view_; }
    VkSampler sampler() const { return sampler_; }
    int width() const { return width_; }
    int height() const { return height_; }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkImage image_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
    VkImageView view_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    int width_ = 0, height_ = 0;
};

}  // namespace vimkorin::app
