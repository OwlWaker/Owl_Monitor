#pragma once

#include "vulkan/common.hpp"

namespace vk_window_lib
{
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

    VkRenderPass GetRenderPass() const noexcept
    {
        return render_pass_.Get();
    }
    VkPipelineLayout GetShapeLayout() const noexcept
    {
        return shape_layout_.Get();
    }
    VkPipelineLayout GetFontLayout() const noexcept
    {
        return font_layout_.Get();
    }
    VkPipeline GetCoveragePipeline() const noexcept
    {
        return coverage_pipeline_.Get();
    }
    VkPipeline GetShapePipeline() const noexcept
    {
        return shape_pipeline_.Get();
    }
    VkPipeline GetFontPipeline() const noexcept
    {
        return font_pipeline_.Get();
    }
    VkPipeline GetTexturePipeline() const noexcept
    {
        return texture_pipeline_.Get();
    }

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
