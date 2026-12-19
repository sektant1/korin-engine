// Korin UI Vulkan renderer backend.
//
// Draws a kr::ui::DrawList (flat rects, monospace text and host images): tessellates
// it into kr::ui::DrawData and records one indexed draw per DrawBatch. A renderer for
// another API can follow the same shape (see <korin/ui/draw_data.h>).
// Like Dear ImGui's Vulkan backend, it renders into whatever the host engine is
// rendering to: the host owns the device, the swapchain and the frame loop.
//
//   kr::ui::vulkan::Renderer r({phys, device, color_format, frames_in_flight}, atlas);
//   // each frame, outside a rendering scope:
//   r.prepare(cmd, frame_index, theme, metrics, draw_list);
//   // inside the host's vkCmdBeginRendering(...) for a `colorFormat` attachment:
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
//   kr::ui::TextureId game = r.addTexture(scene_color_view);
//   canvas.image(rect, game);                 // from a kr::ui::Buffer's draw()
//   // before r.draw(): the image is in VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL and the
//   // host's barrier made its writes visible to fragment shader reads.
//   r.removeTexture(game);                   // once no frame in flight uses it
//
// The view's color encoding should match the target's: an *_SRGB view for an *_SRGB
// target, UNORM for UNORM. Images are drawn opaque (alpha ignored).
//
// Requires Vulkan 1.3 dynamic rendering and synchronization2 on the host device.
#pragma once

#include "korin/ui/cell_metrics.h"
#include "korin/ui/draw_data.h"
#include "korin/ui/draw_list.h"
#include "korin/ui/font_atlas.h"
#include "korin/ui/theme.h"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

namespace kr::ui::vulkan {

struct InitInfo {
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkFormat colorFormat = VK_FORMAT_UNDEFINED; // attachment drawn into
    std::uint32_t framesInFlight = 2;
};

// True for *_SRGB formats: tokens are then converted to linear (guide 11.2).
bool isSrgbFormat(VkFormat format);

// A token's color in the space a `format` attachment expects (for clear values).
VkClearColorValue clearColor(const Theme& theme, Token token, VkFormat format);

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

    TextureId id() const { return m_id; }

    void replace(VkImageView, VkSampler = VK_NULL_HANDLE, std::function<void()> released = {});
    void reset() noexcept;

  private:
    friend class Renderer;

    TextureRegistration(Renderer& renderer, TextureId id) : m_renderer(&renderer), m_id(id) {}

    Renderer* m_renderer = nullptr;
    TextureId m_id = kNoTexture;
};

class Renderer {
  public:
    Renderer(const InitInfo& info, FontAtlas& atlas);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // Outside any rendering scope. Records the upload of new glyphs (if any) into `cmd`
    // and writes this frame's instances for `target`. The host must have waited for
    // `frameIndex`'s previous use to finish, as usual for per-frame resources.
    void prepare(VkCommandBuffer cmd,
                 std::uint32_t frameIndex,
                 const Theme& theme,
                 const CellMetrics& metrics,
                 const DrawList& list,
                 std::uint32_t target = 0);

    // Inside the host's rendering scope; records the draw of what prepare() wrote for
    // the same frame_index and target.
    void draw(VkCommandBuffer cmd, std::uint32_t frameIndex, VkExtent2D extent, std::uint32_t target = 0);

    // A host image for ImageCmd / Canvas::image. `sampler` null: linear, clamp to edge.
    // The view and sampler stay the host's; they must outlive the id. At most
    // kMaxTextures at once (throws beyond).
    TextureId addTexture(VkImageView view, VkSampler sampler = VK_NULL_HANDLE);
    TextureRegistration
    registerTexture(VkImageView, VkSampler = VK_NULL_HANDLE, std::function<void()> released = {});
    void completeFrame(std::uint32_t slot);
    // The host has made sure no frame in flight still draws it (e.g. after waiting for
    // every frame slot, as when recreating the render target). Unknown ids: no-op.
    void removeTexture(TextureId id);

    // Images whose id is unknown are skipped, so a stale id never crashes a frame.
    bool hasTexture(TextureId id) const { return m_textures.contains(id); }

    static constexpr std::uint32_t kMaxTextures = 256;

  private:
    friend class TextureRegistration;

    // A DrawBatch with its texture resolved to a descriptor set.
    struct Batch {
        std::uint32_t indexOffset = 0, indexCount = 0;
        VkDescriptorSet set = VK_NULL_HANDLE;
        bool opaque = false;
    };

    // Vertices at offset 0, indices at `indexOffset`, in one host-visible buffer.
    struct FrameBuffer {
        std::vector<Batch> batches;
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        void* mapped = nullptr;
        std::size_t capacity = 0; // bytes
        VkDeviceSize indexOffset = 0;
    };

    void createPipeline();
    VkDescriptorSet makeSet(VkImageView image, VkSampler sampler);
    void createAtlas();
    void ensureCapacity(FrameBuffer& fb, std::size_t bytes);
    FrameBuffer& slot(std::uint32_t frameIndex, std::uint32_t target);
    void uploadAtlas(VkCommandBuffer cmd, std::uint32_t frameIndex);
    std::uint32_t memoryType(std::uint32_t bits, VkMemoryPropertyFlags props) const;
    void makeBuffer(
        VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer& buf, VkDeviceMemory& mem, void** mapped);

    InitInfo m_info;
    FontAtlas& m_atlas;
    bool m_linear = false;
    VkDescriptorSetLayout m_setLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
    VkDescriptorPool m_descPool = VK_NULL_HANDLE;
    VkDescriptorSet m_set = VK_NULL_HANDLE;

    VkImage m_atlasImage = VK_NULL_HANDLE;
    VkDeviceMemory m_atlasMemory = VK_NULL_HANDLE;
    VkImageView m_atlasView = VK_NULL_HANDLE;
    VkSampler m_sampler = VK_NULL_HANDLE;
    VkSampler m_imageSampler = VK_NULL_HANDLE; // default for host images
    std::unordered_map<TextureId, VkDescriptorSet> m_textures;
    TextureId m_nextTexture = 1;
    std::unique_ptr<TextureUsage> m_usage;

    // One per frame slot, laid out like the atlas: an upload copies its dirty rect
    // from the same place, so two uploads in one frame never overwrite each other.
    struct Staging {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        void* mapped = nullptr;
    };

    std::vector<Staging> m_staging;
    bool m_atlasInitialized = false;

    std::vector<FrameBuffer> m_frames; // [target * frames_in_flight + frame_index]
    DrawData m_data;                   // reused by prepare()
};

} // namespace kr::ui::vulkan
