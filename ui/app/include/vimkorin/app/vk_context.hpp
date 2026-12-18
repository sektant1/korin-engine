// App helper: Vulkan 1.3 instance, surface, device, swapchain and frame pacing, so a
// standalone tool can host vim-korin. Engines use their own context instead and pass
// handles to vimkorin::vulkan::Renderer.
// Uses dynamic rendering and synchronization2; no render passes or framebuffers.
#pragma once

#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

struct SDL_Window;

namespace vimkorin::app {

struct VkContextDesc {
    bool prefer_srgb = true;   // *_SRGB swapchain: shaders get linear colors (guide 11.2)
    bool validation  = false;  // VK_LAYER_KHRONOS_validation if present
    int  gpu_index   = -1;     // -1: pick automatically
};

struct Readback {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;  // as stored on screen (sRGB-encoded bytes)
};

class VkContext {
public:
    static constexpr std::uint32_t kFramesInFlight = 2;

    VkContext(SDL_Window* window, const VkContextDesc& desc);
    ~VkContext();
    VkContext(const VkContext&) = delete;
    VkContext& operator=(const VkContext&) = delete;

    struct Frame {
        VkCommandBuffer cmd;
        VkImage         image;
        VkImageView     view;
        VkExtent2D      extent;
        std::uint32_t   image_index;
        std::uint32_t   frame_index;  // 0..kFramesInFlight-1
    };

    // Waits for the frame slot, acquires an image and starts the command buffer with
    // the image in COLOR_ATTACHMENT_OPTIMAL. Returns nullopt when nothing can be drawn
    // (e.g. a zero-sized window).
    std::optional<Frame> begin_frame(int pixel_w, int pixel_h);
    // Starts / ends dynamic rendering into the frame's swapchain image.
    void begin_rendering(const Frame& f, VkClearColorValue clear) const;
    void end_rendering(const Frame& f) const;

    // Transitions to present, submits and presents. With `readback`, also copies the
    // image to host memory before presenting and waits for it.
    void end_frame(const Frame& f, Readback* readback = nullptr);

    // Records and runs a one-off command buffer, waiting for completion.
    void immediate(const std::function<void(VkCommandBuffer)>& record);
    void wait_idle() const;

    std::uint32_t memory_type(std::uint32_t type_bits, VkMemoryPropertyFlags props) const;

    VkInstance instance() const { return instance_; }
    VkQueue queue() const { return queue_; }
    std::uint32_t queue_family() const { return queue_family_; }
    std::uint32_t image_count() const { return static_cast<std::uint32_t>(images_.size()); }
    VkPhysicalDevice physical_device() const { return phys_; }
    VkDevice device() const { return device_; }
    VkFormat swap_format() const { return swap_format_; }
    bool srgb_target() const { return srgb_target_; }
    const char* gpu_name() const { return gpu_name_.data(); }

private:
    void create_instance(const VkContextDesc& desc);
    void pick_device(int gpu_index);
    void create_device();
    void create_swapchain(int pixel_w, int pixel_h);
    void destroy_swapchain();

    SDL_Window* window_ = nullptr;
    VkInstance instance_ = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice phys_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    std::uint32_t queue_family_ = 0;
    std::array<char, VK_MAX_PHYSICAL_DEVICE_NAME_SIZE> gpu_name_{};
    bool prefer_srgb_ = true;

    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat swap_format_ = VK_FORMAT_UNDEFINED;
    VkExtent2D extent_{};
    bool srgb_target_ = false;
    bool needs_recreate_ = false;
    std::vector<VkImage> images_;
    std::vector<VkImageView> views_;
    std::vector<VkSemaphore> render_done_;  // one per swapchain image

    VkCommandPool pool_ = VK_NULL_HANDLE;
    struct Slot {
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkFence fence = VK_NULL_HANDLE;
        VkSemaphore acquired = VK_NULL_HANDLE;
    };
    std::array<Slot, kFramesInFlight> slots_{};
    std::uint32_t frame_ = 0;
};


}  // namespace vimkorin::app
