#include "korin/ui/vulkan/renderer.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

#include "texture_usage.h"

namespace kr::ui::vulkan {

namespace {

const std::uint32_t kVertSpv[] =
#include "cell.vert.inc"
    ;
const std::uint32_t kFragSpv[] =
#include "cell.frag.inc"
    ;

// Matches the shaders' push constant block.
struct Push {
    float viewport[2];
    std::uint32_t opaque;
};

void check(VkResult r, const char* what) {
    if (r != VK_SUCCESS) {
        throw std::runtime_error(std::string(what) + " failed: VkResult " + std::to_string(r));
    }
}

VkShaderModule make_module(VkDevice dev, const std::uint32_t* code, std::size_t bytes) {
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes;
    ci.pCode = code;
    VkShaderModule m;
    check(vkCreateShaderModule(dev, &ci, nullptr, &m), "vkCreateShaderModule");
    return m;
}

void transition(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to) {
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

bool is_srgb_format(VkFormat f) {
    switch (f) {
    case VK_FORMAT_B8G8R8A8_SRGB:
    case VK_FORMAT_R8G8B8A8_SRGB:
    case VK_FORMAT_A8B8G8R8_SRGB_PACK32:
        return true;
    default:
        return false;
    }
}

VkClearColorValue clear_color(const Theme& theme, Token token, VkFormat format) {
    float c[3];
    token_color(theme, token, is_srgb_format(format) ? ColorSpace::linear : ColorSpace::srgb, c);
    VkClearColorValue v{};
    v.float32[0] = c[0];
    v.float32[1] = c[1];
    v.float32[2] = c[2];
    v.float32[3] = 1.0f;
    return v;
}

Renderer::Renderer(const InitInfo& info, FontAtlas& atlas)
    : info_(info), atlas_(atlas), linear_(is_srgb_format(info.color_format)),
      usage_(std::make_unique<TextureUsage>(info.frames_in_flight)), frames_(info.frames_in_flight) {
    if (info.frames_in_flight == 0) {
        throw std::invalid_argument("korin ui: frames_in_flight is 0");
    }
    create_atlas();
    create_pipeline();
}

Renderer::~Renderer() {
    VkDevice d = info_.device;
    vkDeviceWaitIdle(d);
    usage_->drain();
    for (auto& f : frames_) {
        if (f.buffer) {
            vkDestroyBuffer(d, f.buffer, nullptr);
        }
        if (f.memory) {
            vkFreeMemory(d, f.memory, nullptr);
        }
    }
    for (auto& st : staging_) {
        vkDestroyBuffer(d, st.buffer, nullptr);
        vkFreeMemory(d, st.memory, nullptr);
    }
    vkDestroySampler(d, sampler_, nullptr);
    vkDestroySampler(d, image_sampler_, nullptr);
    vkDestroyImageView(d, atlas_view_, nullptr);
    vkDestroyImage(d, atlas_image_, nullptr);
    vkFreeMemory(d, atlas_memory_, nullptr);
    vkDestroyPipeline(d, pipeline_, nullptr);
    vkDestroyPipelineLayout(d, layout_, nullptr);
    vkDestroyDescriptorPool(d, desc_pool_, nullptr);
    vkDestroyDescriptorSetLayout(d, set_layout_, nullptr);
}

std::uint32_t Renderer::memory_type(std::uint32_t bits, VkMemoryPropertyFlags props) const {
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(info_.physical_device, &mp);
    for (std::uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
        if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & props) == props) {
            return i;
        }
    }
    throw std::runtime_error("korin ui: no suitable Vulkan memory type");
}

void Renderer::make_buffer(
    VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer& buf, VkDeviceMemory& mem, void** mapped) {
    VkDevice d = info_.device;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = size;
    bi.usage = usage;
    check(vkCreateBuffer(d, &bi, nullptr, &buf), "vkCreateBuffer");
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(d, buf, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = memory_type(
        req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    check(vkAllocateMemory(d, &ai, nullptr, &mem), "vkAllocateMemory");
    vkBindBufferMemory(d, buf, mem, 0);
    vkMapMemory(d, mem, 0, size, 0, mapped);
}

void Renderer::create_atlas() {
    VkDevice d = info_.device;
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = VK_FORMAT_R8_UNORM;
    ii.extent = {FontAtlas::kSize, FontAtlas::kSize, 1};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    check(vkCreateImage(d, &ii, nullptr, &atlas_image_), "vkCreateImage(atlas)");
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(d, atlas_image_, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = memory_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    check(vkAllocateMemory(d, &ai, nullptr, &atlas_memory_), "vkAllocateMemory(atlas)");
    vkBindImageMemory(d, atlas_image_, atlas_memory_, 0);

    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = atlas_image_;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VK_FORMAT_R8_UNORM;
    // Coverage in alpha, white in color: the DrawData shader is color * texture.
    vi.components = {
        VK_COMPONENT_SWIZZLE_ONE, VK_COMPONENT_SWIZZLE_ONE, VK_COMPONENT_SWIZZLE_ONE, VK_COMPONENT_SWIZZLE_R};
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    check(vkCreateImageView(d, &vi, nullptr, &atlas_view_), "vkCreateImageView(atlas)");

    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    check(vkCreateSampler(d, &si, nullptr, &sampler_), "vkCreateSampler");
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    check(vkCreateSampler(d, &si, nullptr, &image_sampler_), "vkCreateSampler(image)");

    staging_.resize(info_.frames_in_flight);
    for (auto& st : staging_) {
        make_buffer(VkDeviceSize{FontAtlas::kSize} * FontAtlas::kSize,
                    VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                    st.buffer,
                    st.memory,
                    &st.mapped);
    }
}

void Renderer::create_pipeline() {
    VkDevice d = info_.device;

    // binding 0: the batch's texture (the glyph atlas or a host image).
    VkDescriptorSetLayoutBinding b{};
    b.binding = 0;
    b.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    b.descriptorCount = 1;
    b.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo sl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    sl.bindingCount = 1;
    sl.pBindings = &b;
    check(vkCreateDescriptorSetLayout(d, &sl, nullptr, &set_layout_), "set layout");

    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kMaxTextures + 1};
    VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dp.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    dp.maxSets = kMaxTextures + 1;
    dp.poolSizeCount = 1;
    dp.pPoolSizes = &ps;
    check(vkCreateDescriptorPool(d, &dp, nullptr, &desc_pool_), "descriptor pool");
    set_ = make_set(atlas_view_, sampler_);

    VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push)};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &set_layout_;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &pr;
    check(vkCreatePipelineLayout(d, &pl, nullptr, &layout_), "pipeline layout");

    VkShaderModule vs = make_module(d, kVertSpv, sizeof(kVertSpv));
    VkShaderModule fs = make_module(d, kFragSpv, sizeof(kFragSpv));
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vs;
    stages[0].pName = "main";
    stages[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fs;
    stages[1].pName = "main";

    VkVertexInputBindingDescription bind{0, sizeof(DrawVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attrs[3] = {
        {0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(DrawVertex, pos)},
        {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(DrawVertex, uv)},
        {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(DrawVertex, color)},
    };
    VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vin.vertexBindingDescriptionCount = 1;
    vin.pVertexBindingDescriptions = &bind;
    vin.vertexAttributeDescriptionCount = 3;
    vin.pVertexAttributeDescriptions = attrs;

    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    // Blending is used only for text antialiasing (guide 11.2); fills write alpha 1.
    VkPipelineColorBlendAttachmentState blend{};
    blend.blendEnable = VK_TRUE;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.colorBlendOp = VK_BLEND_OP_ADD;
    blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    blend.alphaBlendOp = VK_BLEND_OP_ADD;
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                           VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &blend;

    VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    ds.dynamicStateCount = 2;
    ds.pDynamicStates = dyn;

    const VkFormat fmt = info_.color_format;
    VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ri.colorAttachmentCount = 1;
    ri.pColorAttachmentFormats = &fmt;

    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &ri;
    gp.stageCount = 2;
    gp.pStages = stages;
    gp.pVertexInputState = &vin;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &rs;
    gp.pMultisampleState = &ms;
    gp.pColorBlendState = &cb;
    gp.pDynamicState = &ds;
    gp.layout = layout_;
    check(vkCreateGraphicsPipelines(d, VK_NULL_HANDLE, 1, &gp, nullptr, &pipeline_),
          "vkCreateGraphicsPipelines");
    vkDestroyShaderModule(d, vs, nullptr);
    vkDestroyShaderModule(d, fs, nullptr);
}

VkDescriptorSet Renderer::make_set(VkImageView image, VkSampler sampler) {
    VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    da.descriptorPool = desc_pool_;
    da.descriptorSetCount = 1;
    da.pSetLayouts = &set_layout_;
    VkDescriptorSet set;
    check(vkAllocateDescriptorSets(info_.device, &da, &set), "descriptor set");
    const VkDescriptorImageInfo img{sampler, image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = set;
    w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &img;
    vkUpdateDescriptorSets(info_.device, 1, &w, 0, nullptr);
    return set;
}

TextureId Renderer::add_texture(VkImageView view, VkSampler sampler) {
    if (!view) {
        throw std::invalid_argument("korin ui: add_texture needs an image view");
    }
    if (textures_.size() >= kMaxTextures) {
        throw std::runtime_error("korin ui: too many textures");
    }
    const TextureId id = next_texture_++;
    textures_[id] = make_set(view, sampler ? sampler : image_sampler_);
    return id;
}

TextureRegistration::~TextureRegistration() {
    reset();
}

TextureRegistration::TextureRegistration(TextureRegistration&& other) noexcept
    : renderer_(std::exchange(other.renderer_, nullptr)), id_(std::exchange(other.id_, kNoTexture)) {
}

TextureRegistration& TextureRegistration::operator=(TextureRegistration&& other) noexcept {
    if (this != &other) {
        reset();
        renderer_ = std::exchange(other.renderer_, nullptr);
        id_ = std::exchange(other.id_, kNoTexture);
    }
    return *this;
}

void TextureRegistration::replace(VkImageView view, VkSampler sampler, std::function<void()> released) {
    if (!renderer_) {
        throw std::logic_error("korin ui: empty texture registration");
    }
    *this = renderer_->register_texture(view, sampler, std::move(released));
}

void TextureRegistration::reset() noexcept {
    auto* owner = std::exchange(renderer_, nullptr);
    if (owner) {
        owner->usage_->retire(std::exchange(id_, kNoTexture));
    }
}

TextureRegistration
Renderer::register_texture(VkImageView view, VkSampler sampler, std::function<void()> released) {
    const auto id = add_texture(view, sampler);
    try {
        usage_->track(id, [this, id, released = std::move(released)] {
            remove_texture(id);
            if (released) {
                released();
            }
        });
    } catch (...) {
        remove_texture(id);
        throw;
    }
    return TextureRegistration(*this, id);
}

void Renderer::complete_frame(std::uint32_t index) {
    if (index >= info_.frames_in_flight) {
        throw std::out_of_range("korin ui: invalid frame slot");
    }
    usage_->complete(index);
}

void Renderer::remove_texture(TextureId id) {
    if (usage_->managed(id)) {
        return;
    }
    const auto it = textures_.find(id);
    if (it == textures_.end()) {
        return;
    }
    vkFreeDescriptorSets(info_.device, desc_pool_, 1, &it->second);
    textures_.erase(it);
}

void Renderer::ensure_capacity(FrameBuffer& fb, std::size_t bytes) {
    if (bytes <= fb.capacity) {
        return;
    }
    // Safe: the host waited for this frame slot before calling prepare().
    if (fb.buffer) {
        vkDestroyBuffer(info_.device, fb.buffer, nullptr);
        vkFreeMemory(info_.device, fb.memory, nullptr);
    }
    std::size_t cap = std::size_t{64} * 1024;
    while (cap < bytes) {
        cap *= 2;
    }
    make_buffer(cap,
                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                fb.buffer,
                fb.memory,
                &fb.mapped);
    fb.capacity = cap;
}

Renderer::FrameBuffer& Renderer::slot(std::uint32_t frame_index, std::uint32_t target) {
    if (frame_index >= info_.frames_in_flight) {
        throw std::out_of_range("korin ui: frame_index >= frames_in_flight");
    }
    const std::size_t i = std::size_t(target) * info_.frames_in_flight + frame_index;
    if (i >= frames_.size()) {
        frames_.resize(i + 1);
    }
    return frames_[i];
}

// Copies the atlas' dirty rect into this frame slot's staging buffer (at the same
// texels) and records the copy. The barrier before it waits, on the GPU, for earlier
// frames still sampling the atlas; nothing waits on the CPU.
void Renderer::upload_atlas(VkCommandBuffer cmd, std::uint32_t frame_index) {
    // Until the first upload the image holds nothing worth keeping: send it all.
    const Rect r = atlas_initialized_ ? atlas_.dirty_rect() : Rect{0, 0, FontAtlas::kSize, FontAtlas::kSize};
    Staging& st = staging_.at(frame_index);
    const auto* src = atlas_.pixels().data();
    auto* dst = static_cast<std::uint8_t*>(st.mapped);
    for (int y = r.y; y < r.bottom(); ++y) {
        const std::size_t at = std::size_t(y) * FontAtlas::kSize + std::size_t(r.x);
        std::memcpy(dst + at, src + at, std::size_t(r.w));
    }
    transition(cmd,
               atlas_image_,
               atlas_initialized_ ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy region{};
    region.bufferOffset = VkDeviceSize(r.y) * FontAtlas::kSize + VkDeviceSize(r.x);
    region.bufferRowLength = FontAtlas::kSize;
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageOffset = {r.x, r.y, 0};
    region.imageExtent = {std::uint32_t(r.w), std::uint32_t(r.h), 1};
    vkCmdCopyBufferToImage(cmd, st.buffer, atlas_image_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    transition(
        cmd, atlas_image_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    atlas_initialized_ = true;
    atlas_.clear_dirty();
}

void Renderer::prepare(VkCommandBuffer cmd,
                       std::uint32_t frame_index,
                       const Theme& theme,
                       const CellMetrics& metrics,
                       const DrawList& list,
                       std::uint32_t target) {
    FrameBuffer& fb = slot(frame_index, target);
    fb.batches.clear();
    data_.clear();
    TessellateOptions options;
    options.color_space = linear_ ? ColorSpace::linear : ColorSpace::srgb;
    options.accept_image = [&](TextureId id) {
        return textures_.contains(id) && usage_->use(id, frame_index);
    };
    tessellate(list, theme, metrics, atlas_, options, data_);
    for (const DrawBatch& b : data_.batches) {
        fb.batches.push_back({b.index_offset,
                              b.index_count,
                              b.texture == kFontAtlasTexture ? set_ : textures_.at(b.texture),
                              b.opaque});
    }

    if (atlas_.dirty() || !atlas_initialized_) {
        upload_atlas(cmd, frame_index);
    }

    const std::size_t vbytes = data_.vertices.size() * sizeof(DrawVertex);
    const std::size_t ibytes = data_.indices.size() * sizeof(DrawIndex);
    ensure_capacity(fb, vbytes + ibytes);
    fb.index_offset = vbytes; // DrawVertex is 32 bytes: indices stay 4-byte aligned
    auto* dst = static_cast<std::uint8_t*>(fb.mapped);
    if (vbytes) {
        std::memcpy(dst, data_.vertices.data(), vbytes);
    }
    if (ibytes) {
        std::memcpy(dst + vbytes, data_.indices.data(), ibytes);
    }
}

void Renderer::draw(VkCommandBuffer cmd, std::uint32_t frame_index, VkExtent2D extent, std::uint32_t target) {
    FrameBuffer& fb = slot(frame_index, target);
    if (fb.batches.empty() || !atlas_initialized_) {
        return;
    }
    VkViewport viewport{0, 0, float(extent.width), float(extent.height), 0, 1};
    VkRect2D scissor{{0, 0}, extent};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &fb.buffer, &offset);
    vkCmdBindIndexBuffer(cmd, fb.buffer, fb.index_offset, VK_INDEX_TYPE_UINT32);
    Push push{{float(extent.width), float(extent.height)}, 0};
    VkDescriptorSet bound = VK_NULL_HANDLE;
    bool pushed = false;
    for (const Batch& b : fb.batches) {
        if (b.set != bound) {
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &b.set, 0, nullptr);
            bound = b.set;
        }
        const std::uint32_t opaque = b.opaque ? 1u : 0u;
        if (!pushed || push.opaque != opaque) {
            push.opaque = opaque;
            vkCmdPushConstants(cmd,
                               layout_,
                               VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0,
                               sizeof push,
                               &push);
            pushed = true;
        }
        vkCmdDrawIndexed(cmd, b.index_count, 1, b.index_offset, 0, 0);
    }
}

} // namespace kr::ui::vulkan
