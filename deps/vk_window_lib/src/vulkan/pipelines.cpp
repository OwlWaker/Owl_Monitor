#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

#include "draw_list.hpp"
#include "vk_window_lib_spirv.h"
#include "vulkan/pipelines.hpp"

namespace vk_window_lib
{
enum class SpirvOpcode : uint16_t
{
    MemberName = 6,
    TypePointer = 32,
    Variable = 59,
    MemberDecorate = 72,
};

struct ShaderMember
{
    std::string_view name;
    std::size_t offset;
};

static constexpr std::size_t kSpirvHeaderWords = 5;
static constexpr uint32_t kSpirvPushConstantStorage = 9;
static constexpr uint32_t kSpirvOffsetDecoration = 35;

static consteval uint32_t ReadSpirvWord(std::span<const unsigned char> bytes, std::size_t word)
{
    const auto byte = word * 4;
    return uint32_t(bytes[byte]) | (uint32_t(bytes[byte + 1]) << 8) | (uint32_t(bytes[byte + 2]) << 16) | (uint32_t(bytes[byte + 3]) << 24);
}

static consteval std::size_t FindSpirvInstruction(std::span<const unsigned char> bytes, SpirvOpcode opcode, std::size_t operand, uint32_t value)
{
    for (std::size_t word = kSpirvHeaderWords; word < bytes.size() / 4;)
    {
        const auto instruction = ReadSpirvWord(bytes, word);
        if ((instruction & 0xffff) == uint16_t(opcode) && ReadSpirvWord(bytes, word + operand) == value) return word;

        word += instruction >> 16;
    }
    return 0;
}

/** @brief Compares SPIR-V push constant member names and byte offsets against the expected C++ layout at compile time. */
static consteval bool MatchesShaderLayout(std::span<const unsigned char> bytes, std::span<const ShaderMember> members)
{
    const auto variable = FindSpirvInstruction(bytes, SpirvOpcode::Variable, 3, kSpirvPushConstantStorage);
    if (!variable) return members.empty();

    const auto pointer = FindSpirvInstruction(bytes, SpirvOpcode::TypePointer, 1, ReadSpirvWord(bytes, variable + 1));
    if (!pointer) return false;

    const auto structure = ReadSpirvWord(bytes, pointer + 3);
    std::size_t names = 0;
    std::size_t offsets = 0;
    for (std::size_t word = kSpirvHeaderWords; word < bytes.size() / 4;)
    {
        const auto instruction = ReadSpirvWord(bytes, word);
        const auto opcode = SpirvOpcode(instruction & 0xffff);
        const auto word_count = instruction >> 16;
        if ((opcode == SpirvOpcode::MemberName || opcode == SpirvOpcode::MemberDecorate) && ReadSpirvWord(bytes, word + 1) == structure)
        {
            const auto index = ReadSpirvWord(bytes, word + 2);
            if (index >= members.size()) return false;

            const auto& member = members[index];
            if (opcode == SpirvOpcode::MemberName)
            {
                const auto name = bytes.subspan((word + 3) * 4, static_cast<std::size_t>(word_count - 3) * 4);
                if (member.name.size() >= name.size() || name[member.name.size()] != 0) return false;

                if (!std::ranges::equal(member.name, name.first(member.name.size()))) return false;

                ++names;
            }
            else if (ReadSpirvWord(bytes, word + 3) == kSpirvOffsetDecoration)
            {
                if (ReadSpirvWord(bytes, word + 4) != member.offset) return false;

                ++offsets;
            }
        }
        word += word_count;
    }
    return names == members.size() && offsets == members.size();
}

static constexpr ShaderMember kShapeFragmentPush[]{{"resolution", offsetof(ShapeUniform, resolution)},
                                                   {"rect_pos", offsetof(ShapeUniform, rect_pos)},
                                                   {"rect_size", offsetof(ShapeUniform, rect_size)},
                                                   {"radius", offsetof(ShapeUniform, radius)},
                                                   {"color", offsetof(ShapeUniform, color)},
                                                   {"border_color", offsetof(ShapeUniform, border_color)},
                                                   {"border_width", offsetof(ShapeUniform, border_width)},
                                                   {"shadow_spread", offsetof(ShapeUniform, shadow_spread)},
                                                   {"line_p0", offsetof(ShapeUniform, line_p0)},
                                                   {"line_p1", offsetof(ShapeUniform, line_p1)},
                                                   {"thickness", offsetof(ShapeUniform, thickness)},
                                                   {"mode", offsetof(ShapeUniform, mode)}};
static constexpr ShaderMember kShapeVertexPush[]{{"resolution", offsetof(ShapeUniform, resolution)}};
static constexpr ShaderMember kCoverageVertexPush[]{{"resolution", offsetof(CoverageUniform, resolution)}};
static constexpr ShaderMember kCoverageFragmentPush[]{{"color", offsetof(CoverageUniform, color)}};
static constexpr ShaderMember kTextVertexPush[]{{"resolution", offsetof(TextUniform, resolution)}};
static constexpr ShaderMember kTextFragmentPush[]{{"resolution", offsetof(TextUniform, resolution)},
                                                  {"text_color", offsetof(TextUniform, text_color)}};
static constexpr ShaderMember kTextureFragmentPush[]{{"resolution", offsetof(TextUniform, resolution)},
                                                     {"use_nearest", offsetof(TextUniform, use_nearest)},
                                                     {"tint", offsetof(TextUniform, text_color)}};

static_assert(offsetof(CoverageUniform, resolution) == 0 && offsetof(ShapeUniform, resolution) == 0 && offsetof(TextUniform, resolution) == 0);
static_assert(MatchesShaderLayout(kShapeVertSpv, kShapeVertexPush), "shape.vert push constant layout differs from C++");
static_assert(MatchesShaderLayout(kCoverageVertSpv, kCoverageVertexPush), "coverage.vert push constant layout differs from C++");
static_assert(MatchesShaderLayout(kCoverageFragSpv, kCoverageFragmentPush), "coverage.frag push constant layout differs from C++");
static_assert(MatchesShaderLayout(kShapeFragSpv, kShapeFragmentPush), "shape.frag push constant layout differs from C++");
static_assert(MatchesShaderLayout(kFontVertSpv, kTextVertexPush), "text.vert push constant layout differs from C++");
static_assert(MatchesShaderLayout(kFontFragSpv, kTextFragmentPush), "text.frag push constant layout differs from C++");
static_assert(MatchesShaderLayout(kTextureFragSpv, kTextureFragmentPush), "texture.frag push constant layout differs from C++");

using ShaderModuleOwner = VulkanHandleOwner<VkShaderModule, VulkanHandleDeleter<VkShaderModule, VkDevice, vkDestroyShaderModule>>;

static ShaderModuleOwner MakeShaderModule(VkDevice device, const unsigned char* code, std::size_t size)
{
    ShaderModuleOwner module(VulkanHandleDeleter<VkShaderModule, VkDevice, vkDestroyShaderModule>{device});
    VkShaderModuleCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    ci.codeSize = size;
    ci.pCode = reinterpret_cast<const uint32_t*>(code);
    Check(vkCreateShaderModule(device, &ci, nullptr, module.Put()), "Cannot create the shader module");
    return module;
}

static VkPipelineColorBlendAttachmentState PremultipliedBlendAttachment()
{
    VkPipelineColorBlendAttachmentState blend{};
    blend.blendEnable = VK_TRUE;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.colorBlendOp = VK_BLEND_OP_ADD;
    // The fragment shader premultiplies the source color, so the blend stage still accumulates source alpha separately.
    blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.dstAlphaBlendFactor = blend.dstColorBlendFactor;
    blend.alphaBlendOp = VK_BLEND_OP_ADD;
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

    return blend;
}

/** @brief Creates a graphics pipeline with the shared premultiplied blending and dynamic viewport and clip configuration. */
static PipelineOwner MakePipeline(VkDevice device, VkRenderPass pass, VkPipelineLayout layout, VkShaderModule vertex, VkShaderModule fragment,
                                  uint32_t stride, VkFormat vertex_format, const VkVertexInputAttributeDescription* custom_attributes = nullptr,
                                  uint32_t custom_attribute_count = 0)
{
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertex;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragment;
    stages[1].pName = "main";

    VkVertexInputBindingDescription binding{};
    binding.binding = 0;
    binding.stride = stride;
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    VkVertexInputAttributeDescription attribute{};
    attribute.location = 0;
    attribute.binding = 0;
    attribute.format = vertex_format;
    attribute.offset = 0;

    VkPipelineVertexInputStateCreateInfo vertex_input{};
    vertex_input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertex_input.vertexBindingDescriptionCount = 1;
    vertex_input.pVertexBindingDescriptions = &binding;

    vertex_input.vertexAttributeDescriptionCount = custom_attribute_count;

    if (!vertex_input.vertexAttributeDescriptionCount) vertex_input.vertexAttributeDescriptionCount = 1;

    vertex_input.pVertexAttributeDescriptions = &attribute;

    if (custom_attribute_count) vertex_input.pVertexAttributeDescriptions = custom_attributes;

    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo viewport{};
    viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport.viewportCount = 1;
    viewport.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo raster{};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisample{};
    multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    const auto blend = PremultipliedBlendAttachment();

    VkPipelineColorBlendStateCreateInfo color{};
    color.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    color.attachmentCount = 1;
    color.pAttachments = &blend;

    VkDynamicState dynamic_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamic_states;

    VkGraphicsPipelineCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    ci.stageCount = 2;
    ci.pStages = stages;
    ci.pVertexInputState = &vertex_input;
    ci.pInputAssemblyState = &assembly;
    ci.pViewportState = &viewport;
    ci.pRasterizationState = &raster;
    ci.pMultisampleState = &multisample;
    ci.pColorBlendState = &color;
    ci.pDynamicState = &dynamic;
    ci.layout = layout;
    ci.renderPass = pass;
    ci.subpass = 0;

    PipelineOwner pipeline(VulkanHandleDeleter<VkPipeline, VkDevice, vkDestroyPipeline>{device});
    Check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &ci, nullptr, pipeline.Put()), "Cannot create the graphics pipeline");
    return pipeline;
}

bool PipelineResources::IsReady() const noexcept
{
    return bool(texture_pipeline_);
}

PipelineSet PipelineResources::GetPipelines() const noexcept
{
    return {render_pass_.Get(),    shape_layout_.Get(),  font_layout_.Get(),     coverage_pipeline_.Get(),
            shape_pipeline_.Get(), font_pipeline_.Get(), texture_pipeline_.Get()};
}

void PipelineResources::BindDevice(VkDevice parent)
{
    render_pass_.SetDeleter({parent});
    shape_layout_.SetDeleter({parent});
    font_layout_.SetDeleter({parent});
    coverage_pipeline_.SetDeleter({parent});
    shape_pipeline_.SetDeleter({parent});
    font_pipeline_.SetDeleter({parent});
    texture_pipeline_.SetDeleter({parent});
}

void PipelineResources::Initialize(VkDevice device, VkFormat format, VkDescriptorSetLayout font_set_layout)
{
    if (IsReady()) throw UsageError("Pipeline resources are already initialized");

    PipelineResources next;
    next.BindDevice(device);
    next.CreateRenderPass(device, format);
    next.CreatePipelines(device, font_set_layout);
    *this = std::move(next);
}

void PipelineResources::CreateRenderPass(VkDevice device, VkFormat format)
{

    VkAttachmentDescription color{};
    color.format = format;
    color.samples = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    // Canvas layout transitions happen outside the pass, so partial frames can use the same pass to clear only the render area.
    color.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkAttachmentReference color_ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color_ref;

    VkRenderPassCreateInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    pass.attachmentCount = 1;
    pass.pAttachments = &color;
    pass.subpassCount = 1;
    pass.pSubpasses = &subpass;
    Check(vkCreateRenderPass(device, &pass, nullptr, render_pass_.Put()), "Cannot create the render pass");
}

void PipelineResources::CreatePipelines(VkDevice device, VkDescriptorSetLayout font_set_layout)
{

    VkPushConstantRange shape_range{};
    shape_range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    shape_range.offset = 0;
    shape_range.size = sizeof(ShapeUniform);

    VkPipelineLayoutCreateInfo shape_layout_ci{};
    shape_layout_ci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    shape_layout_ci.pushConstantRangeCount = 1;
    shape_layout_ci.pPushConstantRanges = &shape_range;
    Check(vkCreatePipelineLayout(device, &shape_layout_ci, nullptr, shape_layout_.Put()), "Cannot create the shape pipeline layout");

    VkPushConstantRange font_range{};
    font_range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    font_range.offset = 0;
    font_range.size = sizeof(TextUniform);

    VkPipelineLayoutCreateInfo font_layout_ci{};
    font_layout_ci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    font_layout_ci.setLayoutCount = 1;
    font_layout_ci.pSetLayouts = &font_set_layout;
    font_layout_ci.pushConstantRangeCount = 1;
    font_layout_ci.pPushConstantRanges = &font_range;
    Check(vkCreatePipelineLayout(device, &font_layout_ci, nullptr, font_layout_.Put()), "Cannot create the font pipeline layout");

    ShaderModuleOwner shape_vs = MakeShaderModule(device, kShapeVertSpv, kShapeVertSpv_size);
    ShaderModuleOwner coverage_vs = MakeShaderModule(device, kCoverageVertSpv, kCoverageVertSpv_size);
    ShaderModuleOwner coverage_fs = MakeShaderModule(device, kCoverageFragSpv, kCoverageFragSpv_size);
    ShaderModuleOwner shape_fs = MakeShaderModule(device, kShapeFragSpv, kShapeFragSpv_size);
    ShaderModuleOwner font_vs = MakeShaderModule(device, kFontVertSpv, kFontVertSpv_size);
    ShaderModuleOwner font_fs = MakeShaderModule(device, kFontFragSpv, kFontFragSpv_size);
    ShaderModuleOwner texture_fs = MakeShaderModule(device, kTextureFragSpv, kTextureFragSpv_size);

    const VkVertexInputAttributeDescription shape_attributes[] = {
        {0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(ShapeVertex, local_x)},
        {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(ShapeVertex, screen_x)},
    };
    shape_pipeline_ = MakePipeline(device, render_pass_, shape_layout_, shape_vs, shape_fs, sizeof(ShapeVertex), VK_FORMAT_R32G32B32A32_SFLOAT,
                                   shape_attributes, 2);
    const VkVertexInputAttributeDescription coverage_attributes[] = {
        {0, 0, VK_FORMAT_R32G32_SFLOAT, 0},
        {1, 0, VK_FORMAT_R32_SFLOAT, offsetof(CoverageVertex, coverage)},
    };
    coverage_pipeline_ = MakePipeline(device, render_pass_, shape_layout_, coverage_vs, coverage_fs, sizeof(CoverageVertex), VK_FORMAT_R32G32_SFLOAT,
                                      coverage_attributes, 2);
    font_pipeline_ = MakePipeline(device, render_pass_, font_layout_, font_vs, font_fs, 4 * sizeof(float), VK_FORMAT_R32G32B32A32_SFLOAT);
    texture_pipeline_ = MakePipeline(device, render_pass_, font_layout_, font_vs, texture_fs, 4 * sizeof(float), VK_FORMAT_R32G32B32A32_SFLOAT);
}
}
