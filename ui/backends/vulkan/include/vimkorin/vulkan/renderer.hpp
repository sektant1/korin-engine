// vim-korin Vulkan renderer backend.
//
// Draws a vimkorin::DrawList (flat rects + monospace text) with one instanced draw.
// Like Dear ImGui's Vulkan backend, it renders into whatever the host engine is
// rendering to: the host owns the device, the swapchain and the frame loop.
//
//   vimkorin::vulkan::Renderer r({phys, device, color_format, frames_in_flight}, atlas);
//   // each frame, outside a rendering scope:
//   r.prepare(cmd, frame_index, theme, metrics, draw_list);
//   // inside the host's vkCmdBeginRendering(...) for a `color_format` attachment:
//   r.draw(cmd, frame_index, extent);
//
// Requires Vulkan 1.3 dynamic rendering and synchronization2 on the host device.
#pragma once

#include "vimkorin/cell_metrics.hpp"
#include "vimkorin/draw_list.hpp"
#include "vimkorin/font_atlas.hpp"
#include "vimkorin/theme.hpp"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <vector>

namespace vimkorin::vulkan {

struct InitInfo {
    VkPhysicalDevice physical_device = VK_NULL_HANDLE;
    VkDevice         device = VK_NULL_HANDLE;
    VkFormat         color_format = VK_FORMAT_UNDEFINED;  // attachment drawn into
    std::uint32_t    frames_in_flight = 2;
};

// True for *_SRGB formats: tokens are then converted to linear (guide 11.2).
bool is_srgb_format(VkFormat format);

// A token's color in the space a `format` attachment expects (for clear values).
VkClearColorValue clear_color(const Theme& theme, Token token, VkFormat format);

class Renderer {
public:
    Renderer(const InitInfo& info, FontAtlas& atlas);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // Outside any rendering scope. Uploads new glyphs (waits for the device when the
    // atlas changed, which only happens on first use of a glyph or a new scale) and
    // writes this frame's instances. The host must have waited for `frame_index`'s
    // previous use to finish, as usual for per-frame resources.
    void prepare(VkCommandBuffer cmd, std::uint32_t frame_index, const Theme& theme,
                 const CellMetrics& metrics, const DrawList& list);

    // Inside the host's rendering scope; records the draw.
    void draw(VkCommandBuffer cmd, std::uint32_t frame_index, VkExtent2D target);

private:
    struct Instance {
        float rect[4];
        float uv[4];
        float color[4];
    };
    struct FrameBuffer {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        void* mapped = nullptr;
        std::size_t capacity = 0;  // instances
        std::uint32_t count = 0;
    };

    void create_pipeline();
    void create_atlas();
    void ensure_capacity(FrameBuffer& fb, std::size_t count);
    void upload_atlas(VkCommandBuffer cmd);
    std::uint32_t memory_type(std::uint32_t bits, VkMemoryPropertyFlags props) const;
    void make_buffer(VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer& buf,
                     VkDeviceMemory& mem, void** mapped);

    InitInfo info_;
    FontAtlas& atlas_;
    bool linear_ = false;
    VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkDescriptorPool desc_pool_ = VK_NULL_HANDLE;
    VkDescriptorSet set_ = VK_NULL_HANDLE;

    VkImage atlas_image_ = VK_NULL_HANDLE;
    VkDeviceMemory atlas_memory_ = VK_NULL_HANDLE;
    VkImageView atlas_view_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkBuffer staging_ = VK_NULL_HANDLE;
    VkDeviceMemory staging_memory_ = VK_NULL_HANDLE;
    void* staging_mapped_ = nullptr;
    bool atlas_initialized_ = false;

    std::vector<FrameBuffer> frames_;
    std::vector<Instance> scratch_;
};

}  // namespace vimkorin::vulkan
