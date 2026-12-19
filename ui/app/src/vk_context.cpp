#include "korin/ui/app/vk_context.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

namespace kr::ui::app {

namespace {

void check(VkResult r, const char* what) {
    if (r != VK_SUCCESS) {
        throw std::runtime_error(std::string(what) + " failed: VkResult " + std::to_string(r));
    }
}

VKAPI_ATTR VkBool32 VKAPI_CALL debugCb(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                       VkDebugUtilsMessageTypeFlagsEXT,
                                       const VkDebugUtilsMessengerCallbackDataEXT* data,
                                       void*) {
    const char* kind = severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT ? "error" : "warning";
    std::fprintf(stderr, "vulkan %s: %s\n", kind, data->pMessage);
    return VK_FALSE;
}

bool isSrgb(VkFormat f) {
    return f == VK_FORMAT_B8G8R8A8_SRGB || f == VK_FORMAT_R8G8B8A8_SRGB;
}

} // namespace

namespace {
void transitionImage(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    b.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
}
} // namespace

VkContext::VkContext(SDL_Window* window, const VkContextDesc& desc)
    : m_window(window), m_preferSrgb(desc.preferSrgb) {
    createInstance(desc);
    if (!SDL_Vulkan_CreateSurface(m_window, m_instance, nullptr, &m_surface)) {
        throw std::runtime_error(std::string("SDL_Vulkan_CreateSurface: ") + SDL_GetError());
    }
    pickDevice(desc.gpuIndex);
    createDevice();

    VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pci.queueFamilyIndex = m_queueFamily;
    check(vkCreateCommandPool(m_device, &pci, nullptr, &m_pool), "vkCreateCommandPool");
    for (auto& s : m_slots) {
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = m_pool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = 1;
        check(vkAllocateCommandBuffers(m_device, &ai, &s.cmd), "vkAllocateCommandBuffers");
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        check(vkCreateFence(m_device, &fi, nullptr, &s.fence), "vkCreateFence");
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        check(vkCreateSemaphore(m_device, &si, nullptr, &s.acquired), "vkCreateSemaphore");
    }
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(m_window, &w, &h);
    createSwapchain(w, h);
}

VkContext::~VkContext() {
    if (m_device) {
        vkDeviceWaitIdle(m_device);
        destroySwapchain();
        for (auto& s : m_slots) {
            vkDestroyFence(m_device, s.fence, nullptr);
            vkDestroySemaphore(m_device, s.acquired, nullptr);
        }
        vkDestroyCommandPool(m_device, m_pool, nullptr);
        vkDestroyDevice(m_device, nullptr);
    }
    if (m_surface) {
        SDL_Vulkan_DestroySurface(m_instance, m_surface, nullptr);
    }
    if (m_messenger) {
        auto destroy = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(m_instance, "vkDestroyDebugUtilsMessengerEXT"));
        if (destroy) {
            destroy(m_instance, m_messenger, nullptr);
        }
    }
    if (m_instance) {
        vkDestroyInstance(m_instance, nullptr);
    }
}

void VkContext::createInstance(const VkContextDesc& desc) {
    Uint32 n = 0;
    const char* const* sdlExts = SDL_Vulkan_GetInstanceExtensions(&n);
    if (!sdlExts) {
        throw std::runtime_error("SDL_Vulkan_GetInstanceExtensions failed");
    }
    std::vector<const char*> exts(sdlExts, sdlExts + n);
    std::vector<const char*> layers;

    bool validation = false;
    if (desc.validation) {
        std::uint32_t lc = 0;
        vkEnumerateInstanceLayerProperties(&lc, nullptr);
        std::vector<VkLayerProperties> props(lc);
        vkEnumerateInstanceLayerProperties(&lc, props.data());
        for (auto& p : props) {
            if (std::strcmp(p.layerName, "VK_LAYER_KHRONOS_validation") == 0) {
                validation = true;
            }
        }
        if (validation) {
            layers.push_back("VK_LAYER_KHRONOS_validation");
            exts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        } else {
            std::fprintf(stderr, "warning: validation requested but layer not found\n");
        }
    }

    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "korin";
    app.pEngineName = "korin";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.pApplicationInfo = &app;
    ci.enabledExtensionCount = static_cast<std::uint32_t>(exts.size());
    ci.ppEnabledExtensionNames = exts.data();
    ci.enabledLayerCount = static_cast<std::uint32_t>(layers.size());
    ci.ppEnabledLayerNames = layers.data();
    check(vkCreateInstance(&ci, nullptr, &m_instance), "vkCreateInstance");

    if (validation) {
        VkDebugUtilsMessengerCreateInfoEXT mi{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        mi.messageSeverity =
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        mi.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                         VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                         VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        mi.pfnUserCallback = debugCb;
        auto create = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(m_instance, "vkCreateDebugUtilsMessengerEXT"));
        if (create) {
            create(m_instance, &mi, nullptr, &m_messenger);
        }
    }
}

void VkContext::pickDevice(int gpuIndex) {
    std::uint32_t n = 0;
    vkEnumeratePhysicalDevices(m_instance, &n, nullptr);
    std::vector<VkPhysicalDevice> devs(n);
    vkEnumeratePhysicalDevices(m_instance, &n, devs.data());

    struct Candidate {
        VkPhysicalDevice dev;
        std::uint32_t family;
        int score;
    };

    std::vector<Candidate> ok;
    for (std::uint32_t i = 0; i < n; ++i) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(devs[i], &p);
        if (p.apiVersion < VK_API_VERSION_1_3) {
            continue;
        }
        std::uint32_t qn = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(devs[i], &qn, nullptr);
        std::vector<VkQueueFamilyProperties> qs(qn);
        vkGetPhysicalDeviceQueueFamilyProperties(devs[i], &qn, qs.data());
        for (std::uint32_t q = 0; q < qn; ++q) {
            VkBool32 present = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(devs[i], q, m_surface, &present);
            if ((qs[q].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) {
                // An editor UI is light work: prefer the integrated GPU that drives the
                // display, so no cross-GPU copy happens on hybrid laptops.
                int score = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2
                            : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 1
                                                                                   : 0;
                if (gpuIndex >= 0) {
                    score = static_cast<int>(i) == gpuIndex ? 100 : -1;
                }
                ok.push_back({devs[i], q, score});
                break;
            }
        }
    }
    if (ok.empty()) {
        throw std::runtime_error("no Vulkan 1.3 GPU can present to this window");
    }
    const auto best =
        std::max_element(ok.begin(), ok.end(), [](auto& a, auto& b) { return a.score < b.score; });
    m_phys = best->dev;
    m_queueFamily = best->family;
    VkPhysicalDeviceProperties p;
    vkGetPhysicalDeviceProperties(m_phys, &p);
    std::memcpy(m_gpuName.data(), p.deviceName, m_gpuName.size());
}

void VkContext::createDevice() {
    const float prio = 1.0f;
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qi.queueFamilyIndex = m_queueFamily;
    qi.queueCount = 1;
    qi.pQueuePriorities = &prio;

    VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    f13.dynamicRendering = VK_TRUE;
    f13.synchronization2 = VK_TRUE;
    const char* exts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};

    VkDeviceCreateInfo ci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    ci.pNext = &f13;
    ci.queueCreateInfoCount = 1;
    ci.pQueueCreateInfos = &qi;
    ci.enabledExtensionCount = 1;
    ci.ppEnabledExtensionNames = exts;
    check(vkCreateDevice(m_phys, &ci, nullptr, &m_device), "vkCreateDevice");
    vkGetDeviceQueue(m_device, m_queueFamily, 0, &m_queue);
}

void VkContext::createSwapchain(int pixelW, int pixelH) {
    VkSurfaceCapabilitiesKHR caps;
    check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_phys, m_surface, &caps), "surface caps");

    std::uint32_t fn = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(m_phys, m_surface, &fn, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(fn);
    vkGetPhysicalDeviceSurfaceFormatsKHR(m_phys, m_surface, &fn, formats.data());
    auto find = [&](VkFormat f) {
        return std::find_if(formats.begin(), formats.end(), [&](auto& s) {
            return s.format == f && s.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        });
    };
    auto chosen = formats.end();
    if (m_preferSrgb) {
        chosen = find(VK_FORMAT_B8G8R8A8_SRGB);
        if (chosen == formats.end()) {
            chosen = find(VK_FORMAT_R8G8B8A8_SRGB);
        }
    }
    if (chosen == formats.end()) {
        chosen = find(VK_FORMAT_B8G8R8A8_UNORM);
    }
    if (chosen == formats.end()) {
        chosen = find(VK_FORMAT_R8G8B8A8_UNORM);
    }
    if (chosen == formats.end()) {
        throw std::runtime_error("no 8-bit BGRA/RGBA surface format");
    }
    m_swapFormat = chosen->format;
    m_srgbTarget = isSrgb(m_swapFormat);

    if (caps.currentExtent.width != 0xFFFFFFFFu) {
        m_extent = caps.currentExtent;
    } else {
        m_extent.width = std::clamp(
            static_cast<std::uint32_t>(pixelW), caps.minImageExtent.width, caps.maxImageExtent.width);
        m_extent.height = std::clamp(
            static_cast<std::uint32_t>(pixelH), caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (m_extent.width == 0 || m_extent.height == 0) {
        return;
    }

    std::uint32_t count = caps.minImageCount + 1;
    if (caps.maxImageCount) {
        count = std::min(count, caps.maxImageCount);
    }

    VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    ci.surface = m_surface;
    ci.minImageCount = count;
    ci.imageFormat = m_swapFormat;
    ci.imageColorSpace = chosen->colorSpace;
    ci.imageExtent = m_extent;
    ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) {
        ci.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT; // screenshots
    }
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.preTransform = caps.currentTransform;
    ci.compositeAlpha = (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)
                            ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
                            : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    ci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    ci.clipped = VK_TRUE;
    check(vkCreateSwapchainKHR(m_device, &ci, nullptr, &m_swapchain), "vkCreateSwapchainKHR");

    std::uint32_t n = 0;
    vkGetSwapchainImagesKHR(m_device, m_swapchain, &n, nullptr);
    m_images.resize(n);
    vkGetSwapchainImagesKHR(m_device, m_swapchain, &n, m_images.data());
    m_views.resize(n);
    m_renderDone.resize(n);
    for (std::uint32_t i = 0; i < n; ++i) {
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = m_images[i];
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = m_swapFormat;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        check(vkCreateImageView(m_device, &vi, nullptr, &m_views[i]), "vkCreateImageView");
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        check(vkCreateSemaphore(m_device, &si, nullptr, &m_renderDone[i]), "vkCreateSemaphore");
    }
    m_needsRecreate = false;
}

void VkContext::destroySwapchain() {
    for (auto v : m_views) {
        vkDestroyImageView(m_device, v, nullptr);
    }
    for (auto s : m_renderDone) {
        vkDestroySemaphore(m_device, s, nullptr);
    }
    m_views.clear();
    m_renderDone.clear();
    m_images.clear();
    if (m_swapchain) {
        vkDestroySwapchainKHR(m_device, m_swapchain, nullptr);
    }
    m_swapchain = VK_NULL_HANDLE;
}

std::optional<VkContext::Frame> VkContext::beginFrame(int pixelW, int pixelH) {
    if (pixelW <= 0 || pixelH <= 0) {
        return std::nullopt;
    }
    if (m_needsRecreate || !m_swapchain || m_extent.width != static_cast<std::uint32_t>(pixelW) ||
        m_extent.height != static_cast<std::uint32_t>(pixelH)) {
        vkDeviceWaitIdle(m_device);
        destroySwapchain();
        createSwapchain(pixelW, pixelH);
        if (!m_swapchain) {
            return std::nullopt;
        }
    }

    Slot& s = m_slots[m_frame];
    vkWaitForFences(m_device, 1, &s.fence, VK_TRUE, UINT64_MAX);

    std::uint32_t index = 0;
    VkResult r = vkAcquireNextImageKHR(m_device, m_swapchain, UINT64_MAX, s.acquired, VK_NULL_HANDLE, &index);
    if (r == VK_ERROR_OUT_OF_DATE_KHR) {
        m_needsRecreate = true;
        return std::nullopt;
    }
    if (r != VK_SUBOPTIMAL_KHR) {
        check(r, "vkAcquireNextImageKHR");
    }

    vkResetFences(m_device, 1, &s.fence);
    vkResetCommandBuffer(s.cmd, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(s.cmd, &bi);
    transitionImage(
        s.cmd, m_images[index], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    return Frame{s.cmd, m_images[index], m_views[index], m_extent, index, m_frame};
}

void VkContext::beginRendering(const Frame& f, VkClearColorValue clear) const {
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = f.view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue.color = clear;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, f.extent};
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &color;
    vkCmdBeginRendering(f.cmd, &ri);
}

void VkContext::endRendering(const Frame& f) const {
    vkCmdEndRendering(f.cmd);
}

void VkContext::endFrame(const Frame& f, Readback* readback) {
    VkBuffer buf = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    const VkDeviceSize size = VkDeviceSize{f.extent.width} * f.extent.height * 4;

    if (readback) {
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = size;
        bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        check(vkCreateBuffer(m_device, &bi, nullptr, &buf), "vkCreateBuffer(readback)");
        VkMemoryRequirements req;
        vkGetBufferMemoryRequirements(m_device, buf, &req);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = memoryType(
            req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        check(vkAllocateMemory(m_device, &ai, nullptr, &mem), "vkAllocateMemory(readback)");
        vkBindBufferMemory(m_device, buf, mem, 0);

        transitionImage(
            f.cmd, f.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {f.extent.width, f.extent.height, 1};
        vkCmdCopyImageToBuffer(f.cmd, f.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buf, 1, &region);
        transitionImage(
            f.cmd, f.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    } else {
        transitionImage(
            f.cmd, f.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    }
    vkEndCommandBuffer(f.cmd);

    Slot& s = m_slots[f.frameIndex];
    VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    wait.semaphore = s.acquired;
    wait.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSemaphoreSubmitInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    signal.semaphore = m_renderDone[f.imageIndex];
    signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkCommandBufferSubmitInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
    cbi.commandBuffer = f.cmd;
    VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    si.waitSemaphoreInfoCount = 1;
    si.pWaitSemaphoreInfos = &wait;
    si.commandBufferInfoCount = 1;
    si.pCommandBufferInfos = &cbi;
    si.signalSemaphoreInfoCount = 1;
    si.pSignalSemaphoreInfos = &signal;
    check(vkQueueSubmit2(m_queue, 1, &si, s.fence), "vkQueueSubmit2");

    if (readback) {
        vkWaitForFences(m_device, 1, &s.fence, VK_TRUE, UINT64_MAX);
        void* p = nullptr;
        vkMapMemory(m_device, mem, 0, size, 0, &p);
        readback->width = static_cast<int>(f.extent.width);
        readback->height = static_cast<int>(f.extent.height);
        readback->rgba.assign(static_cast<const std::uint8_t*>(p),
                              static_cast<const std::uint8_t*>(p) + size);
        vkUnmapMemory(m_device, mem);
        const bool bgra = m_swapFormat == VK_FORMAT_B8G8R8A8_SRGB || m_swapFormat == VK_FORMAT_B8G8R8A8_UNORM;
        for (std::size_t i = 0; i < readback->rgba.size(); i += 4) {
            if (bgra) {
                std::swap(readback->rgba[i], readback->rgba[i + 2]);
            }
            readback->rgba[i + 3] = 255;
        }
        vkDestroyBuffer(m_device, buf, nullptr);
        vkFreeMemory(m_device, mem, nullptr);
    }

    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &m_renderDone[f.imageIndex];
    pi.swapchainCount = 1;
    pi.pSwapchains = &m_swapchain;
    pi.pImageIndices = &f.imageIndex;
    const VkResult r = vkQueuePresentKHR(m_queue, &pi);
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) {
        m_needsRecreate = true;
    } else {
        check(r, "vkQueuePresentKHR");
    }

    m_frame = (m_frame + 1) % kFramesInFlight;
}

void VkContext::immediate(const std::function<void(VkCommandBuffer)>& record) {
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = m_pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cmd;
    check(vkAllocateCommandBuffers(m_device, &ai, &cmd), "vkAllocateCommandBuffers");
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &bi);
    record(cmd);
    vkEndCommandBuffer(cmd);
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    check(vkQueueSubmit(m_queue, 1, &si, VK_NULL_HANDLE), "vkQueueSubmit");
    vkQueueWaitIdle(m_queue);
    vkFreeCommandBuffers(m_device, m_pool, 1, &cmd);
}

void VkContext::waitIdle() const {
    vkDeviceWaitIdle(m_device);
}

std::uint32_t VkContext::memoryType(std::uint32_t bits, VkMemoryPropertyFlags props) const {
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(m_phys, &mp);
    for (std::uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
        if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & props) == props) {
            return i;
        }
    }
    throw std::runtime_error("no suitable Vulkan memory type");
}

} // namespace kr::ui::app
