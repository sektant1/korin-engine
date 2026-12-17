#include "vimkorin/vulkan/renderer.hpp"

#include <cstring>
#include <algorithm>
#include <stdexcept>
#include <string>
#include <variant>

namespace vimkorin::vulkan {

namespace {

const std::uint32_t kVertSpv[] =
#include "cell.vert.inc"
    ;
const std::uint32_t kFragSpv[] =
#include "cell.frag.inc"
    ;

void check(VkResult r, const char* what) {
    if (r != VK_SUCCESS)
        throw std::runtime_error(std::string(what) + " failed: VkResult " + std::to_string(r));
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
    b.srcStageMask  = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    b.dstStageMask  = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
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

void to_target(const Theme& theme, Token t, bool linear, float out[3]) {
    const Rgb8 c = theme[t];
    if (linear) {
        const LinearRgb l = to_linear(c);
        out[0] = l.r; out[1] = l.g; out[2] = l.b;
    } else {
        out[0] = c.r / 255.0f; out[1] = c.g / 255.0f; out[2] = c.b / 255.0f;
    }
}

}  // namespace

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
    to_target(theme, token, is_srgb_format(format), c);
    VkClearColorValue v{};
    v.float32[0] = c[0]; v.float32[1] = c[1]; v.float32[2] = c[2]; v.float32[3] = 1.0f;
    return v;
}

Renderer::Renderer(const InitInfo& info, FontAtlas& atlas)
    : info_(info), atlas_(atlas), linear_(is_srgb_format(info.color_format)),
      frames_(info.frames_in_flight) {
    create_atlas();
    create_pipeline();
}

Renderer::~Renderer() {
    VkDevice d = info_.device;
    vkDeviceWaitIdle(d);
    for (auto& f : frames_) {
        if (f.buffer) vkDestroyBuffer(d, f.buffer, nullptr);
        if (f.memory) vkFreeMemory(d, f.memory, nullptr);
    }
    vkDestroyBuffer(d, staging_, nullptr);
    vkFreeMemory(d, staging_memory_, nullptr);
    vkDestroySampler(d, sampler_, nullptr);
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
    for (std::uint32_t i = 0; i < mp.memoryTypeCount; ++i)
        if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & props) == props) return i;
    throw std::runtime_error("vimkorin: no suitable Vulkan memory type");
}

void Renderer::make_buffer(VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer& buf,
                           VkDeviceMemory& mem, void** mapped) {
    VkDevice d = info_.device;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = size;
    bi.usage = usage;
    check(vkCreateBuffer(d, &bi, nullptr, &buf), "vkCreateBuffer");
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(d, buf, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = memory_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                             VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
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
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    check(vkCreateImageView(d, &vi, nullptr, &atlas_view_), "vkCreateImageView(atlas)");

    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    check(vkCreateSampler(d, &si, nullptr, &sampler_), "vkCreateSampler");

    make_buffer(VkDeviceSize{FontAtlas::kSize} * FontAtlas::kSize,
                VK_BUFFER_USAGE_TRANSFER_SRC_BIT, staging_, staging_memory_, &staging_mapped_);
}

void Renderer::create_pipeline() {
    VkDevice d = info_.device;

    VkDescriptorSetLayoutBinding b{};
    b.binding = 0;
    b.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    b.descriptorCount = 1;
    b.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo sl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    sl.bindingCount = 1;
    sl.pBindings = &b;
    check(vkCreateDescriptorSetLayout(d, &sl, nullptr, &set_layout_), "set layout");

    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
    VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dp.maxSets = 1;
    dp.poolSizeCount = 1;
    dp.pPoolSizes = &ps;
    check(vkCreateDescriptorPool(d, &dp, nullptr, &desc_pool_), "descriptor pool");
    VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    da.descriptorPool = desc_pool_;
    da.descriptorSetCount = 1;
    da.pSetLayouts = &set_layout_;
    check(vkAllocateDescriptorSets(d, &da, &set_), "descriptor set");
    VkDescriptorImageInfo img{sampler_, atlas_view_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = set_;
    w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &img;
    vkUpdateDescriptorSets(d, 1, &w, 0, nullptr);

    VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(float) * 2};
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

    VkVertexInputBindingDescription bind{0, sizeof(Instance), VK_VERTEX_INPUT_RATE_INSTANCE};
    VkVertexInputAttributeDescription attrs[3] = {
        {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Instance, rect)},
        {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Instance, uv)},
        {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Instance, color)},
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
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                           VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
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

void Renderer::ensure_capacity(FrameBuffer& fb, std::size_t count) {
    if (count <= fb.capacity) return;
    // Safe: the host waited for this frame slot before calling prepare().
    if (fb.buffer) {
        vkDestroyBuffer(info_.device, fb.buffer, nullptr);
        vkFreeMemory(info_.device, fb.memory, nullptr);
    }
    std::size_t cap = 1024;
    while (cap < count) cap *= 2;
    make_buffer(cap * sizeof(Instance), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, fb.buffer, fb.memory,
                &fb.mapped);
    fb.capacity = cap;
}

void Renderer::upload_atlas(VkCommandBuffer cmd) {
    // New glyphs are rare (first use of a character or a new scale); waiting for the
    // GPU keeps the shared staging buffer simple.
    vkDeviceWaitIdle(info_.device);
    std::memcpy(staging_mapped_, atlas_.pixels().data(), atlas_.pixels().size());
    transition(cmd, atlas_image_,
                     atlas_initialized_ ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                                        : VK_IMAGE_LAYOUT_UNDEFINED,
                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {FontAtlas::kSize, FontAtlas::kSize, 1};
    vkCmdCopyBufferToImage(cmd, staging_, atlas_image_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                           &region);
    transition(cmd, atlas_image_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    atlas_initialized_ = true;
    atlas_.clear_dirty();
}

void Renderer::prepare(VkCommandBuffer cmd, std::uint32_t frame_index, const Theme& theme,
                       const CellMetrics& metrics, const DrawList& list) {
    scratch_.clear();
    for (const auto& c : list.cmds) {
        if (const auto* f = std::get_if<FillCmd>(&c)) {
            Instance in{};
            in.rect[0] = float(f->rect.x); in.rect[1] = float(f->rect.y);
            in.rect[2] = float(f->rect.w); in.rect[3] = float(f->rect.h);
            to_target(theme, f->color, linear_, in.color);
            in.color[3] = 0.0f;
            scratch_.push_back(in);
        } else if (const auto* t = std::get_if<TextCmd>(&c)) {
            const FontMetrics& fm = metrics.font(t->role);
            const int baseline = t->y + fm.baseline_in(t->box_h);
            float color[3];
            to_target(theme, t->color, linear_, color);
            int pen = t->x;
            for (std::size_t i = 0; i < t->utf8.size(); pen += t->cluster ? 0 : fm.advance) {
                const char32_t cp = next_codepoint(t->utf8, i);
                const AtlasGlyph* g = atlas_.glyph(fm.px_size, t->bold, cp);
                if (!g) continue;
                Instance in{};
                in.rect[0] = float(pen + g->bearing_x);
                in.rect[1] = float(baseline - g->bearing_y);
                in.rect[2] = float(g->w);
                in.rect[3] = float(g->h);
                in.uv[0] = float(g->u); in.uv[1] = float(g->v);
                in.uv[2] = float(g->w); in.uv[3] = float(g->h);
                if (t->clip) {
                    const float x = std::max(in.rect[0], float(t->clip->x));
                    const float y = std::max(in.rect[1], float(t->clip->y));
                    const float right = std::min(in.rect[0] + in.rect[2], float(t->clip->right()));
                    const float bottom = std::min(in.rect[1] + in.rect[3], float(t->clip->bottom()));
                    if (right <= x || bottom <= y) continue;
                    in.uv[0] += x - in.rect[0];
                    in.uv[1] += y - in.rect[1];
                    in.rect[0] = x; in.rect[1] = y;
                    in.rect[2] = in.uv[2] = right - x;
                    in.rect[3] = in.uv[3] = bottom - y;
                }
                std::memcpy(in.color, color, sizeof color);
                in.color[3] = 1.0f;
                scratch_.push_back(in);
            }
        }
    }

    if (atlas_.dirty()) upload_atlas(cmd);

    FrameBuffer& fb = frames_.at(frame_index);
    ensure_capacity(fb, scratch_.size());
    if (!scratch_.empty())
        std::memcpy(fb.mapped, scratch_.data(), scratch_.size() * sizeof(Instance));
    fb.count = static_cast<std::uint32_t>(scratch_.size());
}

void Renderer::draw(VkCommandBuffer cmd, std::uint32_t frame_index, VkExtent2D target) {
    FrameBuffer& fb = frames_.at(frame_index);
    if (fb.count == 0 || !atlas_initialized_) return;
    VkViewport viewport{0, 0, float(target.width), float(target.height), 0, 1};
    VkRect2D scissor{{0, 0}, target};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &set_, 0,
                            nullptr);
    const float vp[2] = {float(target.width), float(target.height)};
    vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof vp, vp);
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &fb.buffer, &offset);
    vkCmdDraw(cmd, 6, fb.count, 0, 0);
}

}  // namespace vimkorin::vulkan
