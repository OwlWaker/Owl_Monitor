// context_device.cpp - 设备侧搭建：实例、物理设备与队列、逻辑设备、命令池、渲染通道、字体描述符、
// 五条管线与每帧资源；每一步只搭起一小块状态，失败由构造函数统一回滚
#include "context_internal.hpp"

#include "visual_ui_spirv.h"

#include <cstring>
#include <memory>
#include <vector>

namespace vu
{
using namespace detail;

namespace
{

// 从内嵌 SPIR-V 建一个着色器模块
using ShaderModuleOwner = VulkanHandleOwner<
    VkShaderModule, VulkanHandleDeleter<VkShaderModule, VkDevice, vkDestroyShaderModule>>;

ShaderModuleOwner MakeShaderModule(VkDevice device, const unsigned char* code, std::size_t size)
{
    ShaderModuleOwner module(VulkanHandleDeleter<VkShaderModule, VkDevice, vkDestroyShaderModule>{
        device});
    VkShaderModuleCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    ci.codeSize = size;
    ci.pCode = reinterpret_cast<const uint32_t*>(code);
    if (vkCreateShaderModule(device, &ci, nullptr, module.Put()) != VK_SUCCESS)
        throw Error("Cannot create the shader module");
    return module;
}

// 建一条图形管线：单个顶点流、预乘 alpha 源覆混合，视口与裁剪都是动态状态
VulkanContextState::PipelineOwner MakePipeline(VkDevice device, VkRenderPass pass,
                                               VkPipelineLayout layout, VkShaderModule vertex,
                                               VkShaderModule fragment, uint32_t stride,
                                               VkFormat vertex_format)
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
    vertex_input.vertexAttributeDescriptionCount = 1;
    vertex_input.pVertexAttributeDescriptions = &attribute;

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

    VkPipelineColorBlendAttachmentState blend{};
    blend.blendEnable = VK_TRUE;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.colorBlendOp = VK_BLEND_OP_ADD;
    blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.alphaBlendOp = VK_BLEND_OP_ADD;
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                           VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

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

    VulkanContextState::PipelineOwner pipeline(
        VulkanHandleDeleter<VkPipeline, VkDevice, vkDestroyPipeline>{device});
    if (vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &ci, nullptr, pipeline.Put()) !=
        VK_SUCCESS)
        throw Error("Cannot create the graphics pipeline");
    return pipeline;
}

} // namespace

// 创建实例：只启用真正受支持的扩展，MoltenVK 经可移植性枚举暴露它的设备
void VulkanContextImpl::CreateInstance()
{
    VulkanContextState& s = *state_;

    uint32_t ext_count = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &ext_count, nullptr);
    std::vector<VkExtensionProperties> exts(ext_count);
    if (ext_count > 0)
        vkEnumerateInstanceExtensionProperties(nullptr, &ext_count, exts.data());

    const auto has_extension = [&exts](const char* name) {
        for (const VkExtensionProperties& e : exts)
            if (std::strcmp(e.extensionName, name) == 0)
                return true;
        return false;
    };

    if (!has_extension(VK_KHR_SURFACE_EXTENSION_NAME) ||
        !has_extension(VK_EXT_METAL_SURFACE_EXTENSION_NAME))
    {
        throw Error("The Vulkan implementation has no surface support (MoltenVK missing?)");
    }

    std::vector<const char*> enabled_extensions;
    enabled_extensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
    enabled_extensions.push_back(VK_EXT_METAL_SURFACE_EXTENSION_NAME);
    const bool portability = has_extension("VK_KHR_portability_enumeration");
    if (portability)
        enabled_extensions.push_back("VK_KHR_portability_enumeration");

    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "visual_ui";
    app.apiVersion = VK_API_VERSION_1_1;

    VkInstanceCreateInfo instance_ci{};
    instance_ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instance_ci.pApplicationInfo = &app;
    instance_ci.enabledExtensionCount = (uint32_t)enabled_extensions.size();
    instance_ci.ppEnabledExtensionNames = enabled_extensions.data();
    if (portability)
        instance_ci.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;

    if (vkCreateInstance(&instance_ci, nullptr, s.instance.Put()) != VK_SUCCESS)
    {
        throw Error("Cannot create the Vulkan instance");
    }
    s.BindInstanceOwners(s.instance);
}

// 挑选物理设备与队列族；有 surface 时要求该队列族支持 present，并校验格式与呈现模式
void VulkanContextImpl::PickPhysicalDevice()
{
    VulkanContextState& s = *state_;

    uint32_t device_count = 0;
    Check(vkEnumeratePhysicalDevices(s.instance, &device_count, nullptr),
          "Cannot enumerate physical devices");
    if (device_count == 0)
        throw Error("No Vulkan physical device available");
    std::vector<VkPhysicalDevice> devices(device_count);
    Check(vkEnumeratePhysicalDevices(s.instance, &device_count, devices.data()),
          "Cannot enumerate physical devices");
    devices.resize(device_count);

    for (VkPhysicalDevice device : devices)
    {
        uint32_t family_count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(device, &family_count, nullptr);
        if (family_count == 0)
            continue;
        std::vector<VkQueueFamilyProperties> families(family_count);
        vkGetPhysicalDeviceQueueFamilyProperties(device, &family_count, families.data());

        for (uint32_t i = 0; i < family_count; ++i)
        {
            if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0)
                continue;

            if (s.surface != VK_NULL_HANDLE)
            {
                VkBool32 present = VK_FALSE;
                const VkResult support =
                    vkGetPhysicalDeviceSurfaceSupportKHR(device, i, s.surface, &present);
                if (support != VK_SUCCESS || present != VK_TRUE)
                    continue;
            }

            s.physical = device;
            s.queue_family = i;
            if (s.surface != VK_NULL_HANDLE)
            {
                try
                {
                    ValidateSurfaceFormat(s);
                }
                catch (const Error&)
                {
                    s.physical = VK_NULL_HANDLE;
                    continue;
                }
            }
            return;
        }
    }

    if (s.surface == VK_NULL_HANDLE)
        throw Error("No Vulkan device with a graphics queue");
    throw Error("No Vulkan device with a graphics queue that can present to the surface");
}

// 创建逻辑设备并取其队列；交换链扩展是必需的，可移植性子集在被告知时则必须启用
void VulkanContextImpl::CreateDevice()
{
    VulkanContextState& s = *state_;

    uint32_t dev_ext_count = 0;
    vkEnumerateDeviceExtensionProperties(s.physical, nullptr, &dev_ext_count, nullptr);
    std::vector<VkExtensionProperties> dev_exts(dev_ext_count);
    if (dev_ext_count > 0)
        vkEnumerateDeviceExtensionProperties(s.physical, nullptr, &dev_ext_count, dev_exts.data());
    const auto device_has = [&dev_exts](const char* name) {
        for (const VkExtensionProperties& e : dev_exts)
            if (std::strcmp(e.extensionName, name) == 0)
                return true;
        return false;
    };

    std::vector<const char*> device_extensions;
    if (!device_has(VK_KHR_SWAPCHAIN_EXTENSION_NAME))
    {
        throw Error("The Vulkan device has no swapchain support");
    }
    device_extensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    if (device_has("VK_KHR_portability_subset"))
        device_extensions.push_back("VK_KHR_portability_subset");

    VkDeviceQueueCreateInfo queue_ci{};
    queue_ci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue_ci.queueFamilyIndex = s.queue_family;
    queue_ci.queueCount = 1;
    const float priority = 1.0f;
    queue_ci.pQueuePriorities = &priority;

    VkPhysicalDeviceFeatures features{};
    VkDeviceCreateInfo device_ci{};
    device_ci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    device_ci.queueCreateInfoCount = 1;
    device_ci.pQueueCreateInfos = &queue_ci;
    device_ci.enabledExtensionCount = (uint32_t)device_extensions.size();
    device_ci.ppEnabledExtensionNames = device_extensions.data();
    device_ci.pEnabledFeatures = &features;

    if (vkCreateDevice(s.physical, &device_ci, nullptr, s.device.Put()) != VK_SUCCESS)
    {
        throw Error("Cannot create the Vulkan device");
    }
    s.BindDeviceOwners(s.device);
    vkGetDeviceQueue(s.device, s.queue_family, 0, &s.queue);
}

// 创建命令池，其命令缓冲可以逐个重置
void VulkanContextImpl::CreateCommandPool()
{
    VulkanContextState& s = *state_;

    VkCommandPoolCreateInfo pool_ci{};
    pool_ci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_ci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_ci.queueFamilyIndex = s.queue_family;
    if (vkCreateCommandPool(s.device, &pool_ci, nullptr, s.command_pool.Put()) != VK_SUCCESS)
    {
        throw Error("Cannot create the command pool");
    }
}

// 创建渲染通道：一个颜色附件在进入时清成全透明（底色由调用方自己铺满整块），退出时直接切到可呈现布局
void VulkanContextImpl::CreateRenderPass()
{
    VulkanContextState& s = *state_;

    VkAttachmentDescription color{};
    color.format = s.swapchain_format;
    color.samples = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    color.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentReference color_ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color_ref;

    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.srcAccessMask = 0;
    dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo pass_ci{};
    pass_ci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    pass_ci.attachmentCount = 1;
    pass_ci.pAttachments = &color;
    pass_ci.subpassCount = 1;
    pass_ci.pSubpasses = &subpass;
    pass_ci.dependencyCount = 1;
    pass_ci.pDependencies = &dependency;

    if (vkCreateRenderPass(s.device, &pass_ci, nullptr, s.render_pass.Put()) != VK_SUCCESS)
    {
        throw Error("Cannot create the render pass");
    }
}

// 创建字体管线需要的描述符：一个含单个组合采样器的集布局、这些集来自的池，以及图集采样器本身
void VulkanContextImpl::CreateFontDescriptors()
{
    VulkanContextState& s = *state_;

    VkDescriptorSetLayoutBinding atlas_binding{};
    atlas_binding.binding = 0;
    atlas_binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    atlas_binding.descriptorCount = 1;
    atlas_binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo set_ci{};
    set_ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    set_ci.bindingCount = 1;
    set_ci.pBindings = &atlas_binding;
    if (vkCreateDescriptorSetLayout(s.device, &set_ci, nullptr, s.font_set_layout.Put()) !=
        VK_SUCCESS)
    {
        throw Error("Cannot create the descriptor set layout");
    }

    // 每一页字形图集要一个描述符集；这是初始池，池满时 CreateTextureR8 会再建一个
    s.descriptor_pool = MakeDescriptorPool(s.device);

    // 图集采样器：线性过滤 + 边缘钳制，与 Metal 侧的默认一致
    VkSamplerCreateInfo sampler_ci{};
    sampler_ci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler_ci.magFilter = VK_FILTER_LINEAR;
    sampler_ci.minFilter = VK_FILTER_LINEAR;
    sampler_ci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sampler_ci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_ci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_ci.maxAnisotropy = 1.0f;
    sampler_ci.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK;
    if (vkCreateSampler(s.device, &sampler_ci, nullptr, s.atlas_sampler.Put()) != VK_SUCCESS)
    {
        throw Error("Cannot create the atlas sampler");
    }
}

// 创建两个管线布局与五条管线：三条形状管线共用一个 push constant 范围，字体与图像那两条额外加一个描述符集；着色器来自内嵌 SPIR-V
void VulkanContextImpl::CreatePipelines()
{
    VulkanContextState& s = *state_;

    VkPushConstantRange shape_range{};
    shape_range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    shape_range.offset = 0;
    shape_range.size = kShapePushRange;

    VkPipelineLayoutCreateInfo shape_layout_ci{};
    shape_layout_ci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    shape_layout_ci.pushConstantRangeCount = 1;
    shape_layout_ci.pPushConstantRanges = &shape_range;
    if (vkCreatePipelineLayout(s.device, &shape_layout_ci, nullptr, s.shape_layout.Put()) !=
        VK_SUCCESS)
    {
        throw Error("Cannot create the shape pipeline layout");
    }

    VkPushConstantRange font_range{};
    font_range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    font_range.offset = 0;
    font_range.size = kFontPushRange;

    VkPipelineLayoutCreateInfo font_layout_ci{};
    font_layout_ci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    font_layout_ci.setLayoutCount = 1;
    const VkDescriptorSetLayout font_set_layout = s.font_set_layout.Get();
    font_layout_ci.pSetLayouts = &font_set_layout;
    font_layout_ci.pushConstantRangeCount = 1;
    font_layout_ci.pPushConstantRanges = &font_range;
    if (vkCreatePipelineLayout(s.device, &font_layout_ci, nullptr, s.font_layout.Put()) !=
        VK_SUCCESS)
    {
        throw Error("Cannot create the font pipeline layout");
    }

    // 着色器模块来自内嵌 SPIR-V，没有运行期编译步骤
    ShaderModuleOwner shape_vs = MakeShaderModule(s.device, kShapeVertSpv, kShapeVertSpv_size);
    ShaderModuleOwner rect_fs = MakeShaderModule(s.device, kRectFragSpv, kRectFragSpv_size);
    ShaderModuleOwner shadow_fs = MakeShaderModule(s.device, kShadowFragSpv, kShadowFragSpv_size);
    ShaderModuleOwner line_fs = MakeShaderModule(s.device, kLineFragSpv, kLineFragSpv_size);
    ShaderModuleOwner font_vs = MakeShaderModule(s.device, kFontVertSpv, kFontVertSpv_size);
    ShaderModuleOwner font_fs = MakeShaderModule(s.device, kFontFragSpv, kFontFragSpv_size);
    ShaderModuleOwner image_fs = MakeShaderModule(s.device, kImageFragSpv, kImageFragSpv_size);

    s.rect_pipeline = MakePipeline(s.device, s.render_pass, s.shape_layout, shape_vs, rect_fs,
                                   2 * sizeof(float), VK_FORMAT_R32G32_SFLOAT);
    s.shadow_pipeline =
        MakePipeline(s.device, s.render_pass, s.shape_layout, shape_vs, shadow_fs,
                     2 * sizeof(float), VK_FORMAT_R32G32_SFLOAT);
    s.line_pipeline = MakePipeline(s.device, s.render_pass, s.shape_layout, shape_vs, line_fs,
                                   2 * sizeof(float), VK_FORMAT_R32G32_SFLOAT);
    s.font_pipeline = MakePipeline(s.device, s.render_pass, s.font_layout, font_vs, font_fs,
                                   4 * sizeof(float), VK_FORMAT_R32G32B32A32_SFLOAT);
    // 图像复用文字那一套顶点布局、描述符集与 push constant 排布，只有片元着色器不同
    s.image_pipeline = MakePipeline(s.device, s.render_pass, s.font_layout, font_vs, image_fs,
                                    4 * sizeof(float), VK_FORMAT_R32G32B32A32_SFLOAT);
}

// 创建每帧的命令缓冲、fence、信号量与常驻顶点缓冲
void VulkanContextImpl::CreatePerFrameResources()
{
    VulkanContextState& s = *state_;

    VkCommandBufferAllocateInfo cb_ci{};
    cb_ci.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cb_ci.commandPool = s.command_pool;
    cb_ci.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cb_ci.commandBufferCount = 1;
    for (int i = 0; i < kFramesInFlight; ++i)
    {
        s.command_buffers[i].SetDeleter({s.device, s.command_pool});
        if (vkAllocateCommandBuffers(s.device, &cb_ci, s.command_buffers[i].Put()) != VK_SUCCESS)
            throw Error("Cannot allocate the command buffers");
    }

    // 纹理上传专用的第二条命令缓冲，与帧命令缓冲同一个池
    s.upload_command.SetDeleter({s.device, s.command_pool});
    if (vkAllocateCommandBuffers(s.device, &cb_ci, s.upload_command.Put()) != VK_SUCCESS)
        throw Error("Cannot allocate the upload command buffer");

    VkFenceCreateInfo fence_ci{};
    fence_ci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence_ci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    VkSemaphoreCreateInfo sem_ci{};
    sem_ci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    for (int i = 0; i < kFramesInFlight; ++i)
    {
        if (vkCreateFence(s.device, &fence_ci, nullptr, s.frame_fences[i].Put()) != VK_SUCCESS ||
            vkCreateSemaphore(s.device, &sem_ci, nullptr, s.image_available[i].Put()) != VK_SUCCESS)
        {
            throw Error("Cannot create the frame synchronisation objects");
        }
        ReplaceVertexBuffer(s, (uint32_t)i, 64 * 1024);
    }

    // 纹理上传专用的一块 fence；创建时就是已点亮状态，第一次等它不会挂住
    if (vkCreateFence(s.device, &fence_ci, nullptr, s.upload_fence.Put()) != VK_SUCCESS)
    {
        throw Error("Cannot create the texture upload fence");
    }

}

} // namespace vu
