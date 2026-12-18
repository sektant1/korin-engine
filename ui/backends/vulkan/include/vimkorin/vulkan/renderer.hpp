// vim-korin Vulkan renderer backend.
//
// Draws a vimkorin::DrawList (flat rects, monospace text and host images): tessellates
// it into vimkorin::DrawData and records one indexed draw per DrawBatch. A renderer for
// another API can follow the same shape (see <vimkorin/draw_data.hpp>).
// Like Dear ImGui's Vulkan backend, it renders into whatever the host engine is
// rendering to: the host owns the device, the swapchain and the frame loop.
//
//   vimkorin::vulkan::Renderer r({phys, device, color_format, frames_in_flight}, atlas);
//   // each frame, outside a rendering scope:
//   r.prepare(cmd, frame_index, theme, metrics, draw_list);
//   // inside the host's vkCmdBeginRendering(...) for a `color_format` attachment:
//   r.draw(cmd, frame_index, extent);
//
// Several draw lists in one frame (viewports, tool windows, an overlay): give each its
// own `target` number in prepare() and draw(). Targets are cheap; their buffers grow
// on first use.
//
// The renderer never waits for the device after construction. New glyphs go to the
// GPU in the host's command buffer: only the atlas texels that changed, through a
// staging buffer per frame slot, ordered after earlier frames' reads by a barrier
// (so the host submits the UI on one queue, as usual).
//
// Host images (a game view): register an image view once, draw it by id.
//
//   vimkorin::TextureId game = r.add_texture(scene_color_view);
//   canvas.image(rect, game);                 // from a vimkorin::Buffer's draw()
//   // before r.draw(): the image is in VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL and the
//   // host's barrier made its writes visible to fragment shader reads.
//   r.remove_texture(game);                   // once no frame in flight uses it
//
// The view's color encoding should match the target's: an *_SRGB view for an *_SRGB
// target, UNORM for UNORM. Images are drawn opaque (alpha ignored).
//
// Requires Vulkan 1.3 dynamic rendering and synchronization2 on the host device.
#pragma once

#include "vimkorin/cell_metrics.hpp"
#include "vimkorin/draw_data.hpp"
#include "vimkorin/draw_list.hpp"
#include "vimkorin/font_atlas.hpp"
#include "vimkorin/theme.hpp"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>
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

class Renderer;
class TextureUsage;

class TextureRegistration {
public:
    TextureRegistration() = default;
    ~TextureRegistration();
    TextureRegistration(const TextureRegistration&) = delete;
    TextureRegistration& operator=(const TextureRegistration&) = delete;
    TextureRegistration(TextureRegistration&&) noexcept;
    TextureRegistration& operator=(TextureRegistration&&) noexcept;
    TextureId id() const { return id_; }
    void replace(VkImageView, VkSampler = VK_NULL_HANDLE, std::function<void()> released = {});
    void reset() noexcept;

private:
    friend class Renderer;
    TextureRegistration(Renderer& renderer, TextureId id) : renderer_(&renderer), id_(id) {}
    Renderer* renderer_ = nullptr;
    TextureId id_ = kNoTexture;
};

class Renderer {
public:
    Renderer(const InitInfo& info, FontAtlas& atlas);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // Outside any rendering scope. Records the upload of new glyphs (if any) into `cmd`
    // and writes this frame's instances for `target`. The host must have waited for
    // `frame_index`'s previous use to finish, as usual for per-frame resources.
    void prepare(VkCommandBuffer cmd, std::uint32_t frame_index, const Theme& theme,
                 const CellMetrics& metrics, const DrawList& list, std::uint32_t target = 0);

    // Inside the host's rendering scope; records the draw of what prepare() wrote for
    // the same frame_index and target.
    void draw(VkCommandBuffer cmd, std::uint32_t frame_index, VkExtent2D extent,
              std::uint32_t target = 0);

    // A host image for ImageCmd / Canvas::image. `sampler` null: linear, clamp to edge.
    // The view and sampler stay the host's; they must outlive the id. At most
    // kMaxTextures at once (throws beyond).
    TextureId add_texture(VkImageView view, VkSampler sampler = VK_NULL_HANDLE);
    TextureRegistration register_texture(VkImageView, VkSampler = VK_NULL_HANDLE,
                                         std::function<void()> released = {});
    void complete_frame(std::uint32_t slot);
    // The host has made sure no frame in flight still draws it (e.g. after waiting for
    // every frame slot, as when recreating the render target). Unknown ids: no-op.
    void remove_texture(TextureId id);
    // Images whose id is unknown are skipped, so a stale id never crashes a frame.
    bool has_texture(TextureId id) const { return textures_.contains(id); }

    static constexpr std::uint32_t kMaxTextures = 256;

private:
    friend class TextureRegistration;
    // A DrawBatch with its texture resolved to a descriptor set.
    struct Batch {
        std::uint32_t index_offset = 0, index_count = 0;
        VkDescriptorSet set = VK_NULL_HANDLE;
        bool opaque = false;
    };
    // Vertices at offset 0, indices at `index_offset`, in one host-visible buffer.
    struct FrameBuffer {
        std::vector<Batch> batches;
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        void* mapped = nullptr;
        std::size_t capacity = 0;  // bytes
        VkDeviceSize index_offset = 0;
    };

    void create_pipeline();
    VkDescriptorSet make_set(VkImageView image, VkSampler sampler);
    void create_atlas();
    void ensure_capacity(FrameBuffer& fb, std::size_t bytes);
    FrameBuffer& slot(std::uint32_t frame_index, std::uint32_t target);
    void upload_atlas(VkCommandBuffer cmd, std::uint32_t frame_index);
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
    VkSampler image_sampler_ = VK_NULL_HANDLE;  // default for host images
    std::unordered_map<TextureId, VkDescriptorSet> textures_;
    TextureId next_texture_ = 1;
    std::unique_ptr<TextureUsage> usage_;
    // One per frame slot, laid out like the atlas: an upload copies its dirty rect
    // from the same place, so two uploads in one frame never overwrite each other.
    struct Staging {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        void* mapped = nullptr;
    };
    std::vector<Staging> staging_;
    bool atlas_initialized_ = false;

    std::vector<FrameBuffer> frames_;  // [target * frames_in_flight + frame_index]
    DrawData data_;  // reused by prepare()
};

}  // namespace vimkorin::vulkan
