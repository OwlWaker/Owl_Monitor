#pragma once

#include <cstdint>

#include "draw_list.hpp"
#include "vulkan_common.hpp"

namespace vk_window_lib
{
/** @brief Non-owning Vulkan render pass, layout, and pipeline handles. */
struct PipelineSet
{
    /** @brief Render pass shared by the linear canvas framebuffers. */
    VkRenderPass render_pass = VK_NULL_HANDLE;
    /** @brief Layout shared by the distance-field shape and triangle coverage pipelines. */
    VkPipelineLayout shape_layout = VK_NULL_HANDLE;
    /** @brief Layout containing the glyph atlas descriptor and text push constants. */
    VkPipelineLayout font_layout = VK_NULL_HANDLE;
    /** @brief Pipeline that draws triangles using per-pixel coverage. */
    VkPipeline coverage_pipeline = VK_NULL_HANDLE;
    /** @brief Distance-field pipeline used for rectangles, shadows, and round-capped segments. */
    VkPipeline shape_pipeline = VK_NULL_HANDLE;
    /** @brief Text pipeline that samples the single-channel glyph atlas. */
    VkPipeline font_pipeline = VK_NULL_HANDLE;
    /** @brief Draw pipeline that samples RGBA shared textures. */
    VkPipeline texture_pipeline = VK_NULL_HANDLE;
};

/** @brief Owns the render pass, layouts, and graphics pipelines. Destruction releases layout-dependent pipelines first. */
class PipelineResources
{
  public:
    /** @brief Owns the render pass, layouts, and graphics pipelines. Destruction releases layout-dependent pipelines first. */
    PipelineResources() = default;
    PipelineResources(const PipelineResources&) = delete;
    PipelineResources& operator=(const PipelineResources&) = delete;

    /** @brief Creates the linear canvas render pass and all draw pipelines, publishing them at once on success. */
    void Initialize(VkDevice device, VkFormat format, VkDescriptorSetLayout font_set_layout);

    /** @brief Checks whether the render pass required for drawing has been created. */
    bool IsReady() const noexcept;

    /** @brief Borrows a non-owning snapshot of handles from this resource set. */
    PipelineSet GetPipelines() const noexcept;

  private:
    PipelineResources& operator=(PipelineResources&&) = default;

    /** @brief Creates a render pass that clears the linear canvas and preserves its contents for later image transitions. */
    void CreateRenderPass(VkDevice device, VkFormat format);
    /** @brief Creates the shared layouts and draw pipelines from the embedded SPIR-V. */
    void CreatePipelines(VkDevice device, VkDescriptorSetLayout font_set_layout);
    /** @brief Stores the creating device for the Vulkan resource deleters. */
    void BindDevice(VkDevice parent);

    RenderPassOwner render_pass_;
    PipelineLayoutOwner shape_layout_;
    PipelineLayoutOwner font_layout_;
    PipelineOwner coverage_pipeline_;
    PipelineOwner shape_pipeline_;
    PipelineOwner font_pipeline_;
    PipelineOwner texture_pipeline_;
};
}
