// App helper: Vulkan 1.3 instance, surface, device, swapchain and frame pacing, so a
// standalone tool can host Korin UI. Engines use their own context instead and pass
// handles to kr::ui::vulkan::Renderer.
// Uses dynamic rendering and synchronization2; no render passes or framebuffers.
#pragma once

#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

struct SDL_Window;

namespace kr::ui::app {

struct VkContextDesc {
    bool preferSrgb = true;  // *_SRGB swapchain: shaders get linear colors (guide 11.2)
    bool validation = false; // VK_LAYER_KHRONOS_validation if present
    int gpuIndex = -1;       // -1: pick automatically
};

struct Readback {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba; // as stored on screen (sRGB-encoded bytes)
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
        VkImage image;
        VkImageView view;
        VkExtent2D extent;
        std::uint32_t imageIndex;
        std::uint32_t frameIndex; // 0..kFramesInFlight-1
    };

    // Waits for the frame slot, acquires an image and starts the command buffer with
    // the image in COLOR_ATTACHMENT_OPTIMAL. Returns nullopt when nothing can be drawn
    // (e.g. a zero-sized window).
    std::optional<Frame> beginFrame(int pixelW, int pixelH);
    // Starts / ends dynamic rendering into the frame's swapchain image.
    void beginRendering(const Frame& f, VkClearColorValue clear) const;
    void endRendering(const Frame& f) const;

    // Transitions to present, submits and presents. With `readback`, also copies the
    // image to host memory before presenting and waits for it.
    void endFrame(const Frame& f, Readback* readback = nullptr);

    // Records and runs a one-off command buffer, waiting for completion.
    void immediate(const std::function<void(VkCommandBuffer)>& record);
    void waitIdle() const;

    std::uint32_t memoryType(std::uint32_t typeBits, VkMemoryPropertyFlags props) const;

    VkInstance instance() const { return m_instance; }

    VkQueue queue() const { return m_queue; }

    std::uint32_t queueFamily() const { return m_queueFamily; }

    std::uint32_t imageCount() const { return static_cast<std::uint32_t>(m_images.size()); }

    VkPhysicalDevice physicalDevice() const { return m_phys; }

    VkDevice device() const { return m_device; }

    VkFormat swapFormat() const { return m_swapFormat; }

    bool srgbTarget() const { return m_srgbTarget; }

    const char* gpuName() const { return m_gpuName.data(); }

  private:
    void createInstance(const VkContextDesc& desc);
    void pickDevice(int gpuIndex);
    void createDevice();
    void createSwapchain(int pixelW, int pixelH);
    void destroySwapchain();

    SDL_Window* m_window = nullptr;
    VkInstance m_instance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT m_messenger = VK_NULL_HANDLE;
    VkSurfaceKHR m_surface = VK_NULL_HANDLE;
    VkPhysicalDevice m_phys = VK_NULL_HANDLE;
    VkDevice m_device = VK_NULL_HANDLE;
    VkQueue m_queue = VK_NULL_HANDLE;
    std::uint32_t m_queueFamily = 0;
    std::array<char, VK_MAX_PHYSICAL_DEVICE_NAME_SIZE> m_gpuName{};
    bool m_preferSrgb = true;

    VkSwapchainKHR m_swapchain = VK_NULL_HANDLE;
    VkFormat m_swapFormat = VK_FORMAT_UNDEFINED;
    VkExtent2D m_extent{};
    bool m_srgbTarget = false;
    bool m_needsRecreate = false;
    std::vector<VkImage> m_images;
    std::vector<VkImageView> m_views;
    std::vector<VkSemaphore> m_renderDone; // one per swapchain image

    VkCommandPool m_pool = VK_NULL_HANDLE;

    struct Slot {
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkFence fence = VK_NULL_HANDLE;
        VkSemaphore acquired = VK_NULL_HANDLE;
    };

    std::array<Slot, kFramesInFlight> m_slots{};
    std::uint32_t m_frame = 0;
};

} // namespace kr::ui::app
