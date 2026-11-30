#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include <vk_window_lib/drawing.hpp>
#include <vk_window_lib/graphics_device.hpp>

#include "draw_list.hpp"
#include "vulkan/context.hpp"
#include "vulkan/device.hpp"
#include "vulkan/frame.hpp"
#include "vulkan/image.hpp"
#include "vulkan/resources.hpp"
#include "vulkan/swapchain.hpp"

namespace vk_window_lib
{
/** @brief Owns shared backend resources plus the window-specific swapchain and frame slots in dependency order. */
struct VulkanContextState
{

    /** @brief Retains the shared resources and initializes the window's swapchain state. */
    explicit VulkanContextState(std::shared_ptr<VulkanSharedResources> resources, bool transparent);
    /** @brief Waits for the device to stop, then destroys resources in reverse member order. */
    ~VulkanContextState();

    /** @brief Refuses further recording on a failed device, frame, or upload state. */
    void RequireUsable() const;

    /** @brief Checks whether the device and both command recording states can still be reused. */
    bool IsUsable() const noexcept;
    /** @brief Records the queue acquired during window initialization. */
    void InitializeQueue(QueueLease lease) noexcept;
    /** @brief Borrows the queue used for submission and presentation. */
    VkQueue GetQueue() const noexcept
    {
        return queue_.queue;
    }
    /** @brief Borrows the family index of the submission queue. */
    uint32_t GetQueueFamily() const noexcept
    {
        return queue_.family;
    }
    /** @brief Owns the shared backend resources; destroyed last. */
    const std::shared_ptr<VulkanSharedResources> shared;
    /** @brief Surface, presentable images, and linear canvas. Frame slots are destroyed before them. */
    SwapchainResources swapchain_resources;
    /** @brief Window frame slots using the shared upload context. */
    FrameScheduler frames;

  private:
    QueueLease queue_{};
};

namespace
{
/** @brief Vulkan resources shared on the main thread; recreated by the next window after the last one releases them. */
std::weak_ptr<VulkanSharedResources> shared_vulkan_resources;
uint64_t next_device_generation = 1;
}

std::shared_ptr<VulkanSharedResources> VulkanContext::ResolveSharedResources(const GraphicsDevice& requested)
{
    if (requested.IsValid())
    {
        if (!requested.IsUsable()) throw Error("The requested graphics device is not usable");

        return requested.shared_;
    }

    auto resources = shared_vulkan_resources.lock();

    if (resources && resources->GetStatus() == GraphicsDeviceStatus::Ready) return resources;

    auto created = std::make_shared<VulkanSharedResources>();
    created->generation = next_device_generation++;
    return created;
}

// The first window creates the instance, device, pipelines, and descriptors; later windows reuse the same backend resources.
VulkanContext::VulkanContext(void* native_window, bool transparent, bool vsync, const GraphicsDevice& requested)
    : state_(std::make_unique<VulkanContextState>(ResolveSharedResources(requested), transparent))
{
    auto& state = *state_;
    auto& shared = *state.shared;
    auto& device = *shared.device_resources;
    const bool create_device = device.GetDevice() == VK_NULL_HANDLE;

    if (create_device) device.CreateInstance();

    // Each window still needs its own Metal surface.
    auto& swapchain = state.swapchain_resources;
    const VkInstance instance = device.GetHandles().instance;
    swapchain.AttachWindow(instance, native_window);
    const VkSurfaceKHR surface = swapchain.GetSurface();

    if (create_device)
    {
        const auto [physical, queue_family, mode] = SelectPresentationDevice(instance, surface, vsync);
        swapchain.SetPresentMode(mode);
        device.CreateDevice(physical, queue_family);
        device.CreateFontDescriptors();
        shared.InitializeUploads();
        shared.pipelines.Initialize(device.GetDevice(), kCanvasFormat, device.GetHandles().font_set_layout);
    }
    else
    {
        // A reused device must also support presentation to the new window's surface.
        swapchain.SetPresentMode(ChoosePresentMode(device.GetPhysicalDevice(), device.GetHandles().queue_family, surface, vsync));
    }
    state.InitializeQueue(device.AcquireQueue(surface));
    state.frames.Initialize(device, state.GetQueueFamily());
    shared_vulkan_resources = state.shared;
}

VulkanContextState::VulkanContextState(std::shared_ptr<VulkanSharedResources> resources, bool transparent)
    : shared(std::move(resources)), swapchain_resources(transparent)
{
}

VulkanContextState::~VulkanContextState()
{
    if (queue_)
    {
        auto& device = *shared->device_resources;
        device.ObserveResult(vkQueueWaitIdle(queue_.queue));
        device.ReleaseQueue(queue_);
    }
}

void VulkanContextState::InitializeQueue(QueueLease lease) noexcept
{
    queue_ = lease;
}

bool VulkanContextState::IsUsable() const noexcept
{
    return queue_ && shared->GetStatus() == GraphicsDeviceStatus::Ready && !frames.IsInvalid();
}

void VulkanContextState::RequireUsable() const
{
    frames.GetCleanup().RequireUsable("Frame");
    shared->uploads.RequireUsable();

    if (!queue_) throw Error("The window has no usable Vulkan queue");

    if (shared->GetStatus() != GraphicsDeviceStatus::Ready) throw Error("Vulkan device is unusable; recreate the context");
}

VulkanContext::~VulkanContext() = default;

GraphicsDevice VulkanContext::GetGraphicsDevice() const
{
    return GraphicsDevice(state_->shared);
}

FontRenderer& VulkanContext::AcquireFont(std::string_view path, const FontConfig& config)
{
    state_->RequireUsable();
    return state_->shared->AcquireFont(path, config);
}

FontRenderer* VulkanContext::FindFont(std::string_view path, const FontConfig& config) const
{
    return state_->shared->FindFont(path, config);
}

void VulkanContext::SetDrawableSize(PixelSize size)
{
    state_->swapchain_resources.SetDrawableSize(size);
}

void VulkanContext::InvalidateCanvas() noexcept
{
    state_->swapchain_resources.InvalidateCanvas();
}

bool VulkanContext::IsUsable() const noexcept
{
    return state_->IsUsable();
}

PixelSize VulkanContext::GetPixelSize() const
{
    const auto extent = state_->swapchain_resources.GetExtent();
    return {static_cast<int>(extent.width), static_cast<int>(extent.height)};
}

bool VulkanContext::NeedsPresentationRetry() const
{
    return state_->swapchain_resources.NeedsRetry();
}

RenderStats VulkanContext::GetRenderStats() const
{
    const auto frame_stats = state_->frames.GetStats();
    const auto upload_stats = state_->shared->uploads.GetStats();
    RenderStats stats;
    stats.recorded_draws = frame_stats.recorded_draws;
    stats.texture_upload_bytes = upload_stats.uploaded_bytes;
    stats.upload_submissions = upload_stats.submissions;
    stats.upload_wait_ms = upload_stats.wait_ms;
    stats.presentation_copy_pixels = frame_stats.presentation_copy_pixels;
    return stats;
}

/** @brief Handles retryable acquisition results and propagates other errors. */
static bool HasAcquiredSwapchainImage(VkResult result)
{
    if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR) return true;

    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_TIMEOUT || result == VK_NOT_READY) return false;

    Check(result, "Cannot acquire the swapchain image");
    return false;
}

std::optional<PixelRegion> VulkanContext::BeginFrame(std::optional<FramebufferRect> requested)
try
{
    VulkanContextState& s = *state_;
    s.RequireUsable();

    if (s.frames.IsActive()) throw UsageError("BeginFrame called while a frame is active");

    const PipelineSet pipelines = s.shared->pipelines.GetPipelines();
    auto& swapchain = s.swapchain_resources;
    auto& device = *s.shared->device_resources;

    if (requested && !swapchain.CanRedrawRegion()) return std::nullopt;

    if (!swapchain.PrepareForAcquire(device, s.GetQueue(), pipelines.render_pass)) return std::nullopt;

    const PixelSize size = GetPixelSize();
    PixelRegion region{0, 0, size.width, size.height};
    VkImageLayout previous_layout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (requested)
    {
        if (!swapchain.CanRedrawRegion()) return std::nullopt;

        region = ToClippedPixelRegion(*requested, size);

        if (region.width == 0 || region.height == 0) return std::nullopt;

        previous_layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    }
    const uint32_t frame_slot = s.frames.GetCurrentSlot();
    s.frames.PrepareSlot(device.GetDevice());

    const VkResult acquire_result = swapchain.Acquire(device.GetDevice(), s.frames.GetImageAvailable(frame_slot));

    if (!HasAcquiredSwapchainImage(acquire_result)) return std::nullopt;

    // Register the recovery requirement immediately after acquisition; the swapchain and semaphore still need handling if recording cannot begin.
    s.frames.MarkSlotForSyncRecovery();
    swapchain.RequestRebuild();
    s.frames.BeginRecording();

    const auto& canvas = swapchain.GetCanvas();
    // Wait for the previous frame to finish its color writes and presentation-copy reads before this frame writes the shared canvas.
    TransitionImage(s.frames.GetCommandBuffer(frame_slot), canvas.image, previous_layout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);

    const VkClearValue clear{};
    VkRenderPassBeginInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    pass.renderPass = pipelines.render_pass;
    pass.framebuffer = canvas.framebuffer;
    pass.renderArea = ToVulkanRect(region);
    pass.clearValueCount = 1;
    pass.pClearValues = &clear;
    s.frames.BeginPass(pass, size);

    swapchain.MarkFrameRecordingStarted(acquire_result);
    return region;
}
catch (const VulkanError& error)
{
    state_->shared->device_resources->ObserveResult(static_cast<VkResult>(error.GetResult()));
    throw;
}

void VulkanContext::SubmitFrame(const DrawList& list)
{
    if (!state_->frames.IsActive()) throw UsageError("Drawing requires an active frame");

    try
    {
        SubmitActiveFrame(list);
    }
    catch (...)
    {
        state_->shared->device_resources->ObserveException(std::current_exception());
        AbortFrame();
        state_->frames.GetCleanup().Rethrow("Frame");
    }
}

static void RecordPresentationBlit(VkCommandBuffer cmd, const SwapchainResources& swapchain, FrameScheduler& frames)
{
    // Wait for the color writes and transition the linear canvas to transfer source for the full-frame presentation copy.
    const VkImage source = swapchain.GetCanvas().image;
    TransitionImage(cmd, source, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

    const VkImage target = swapchain.GetCurrentImage();
    TransitionImage(cmd, target, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

    const auto extent = swapchain.GetExtent();
    VkImageBlit blit{};
    blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.dstSubresource = blit.srcSubresource;
    blit.srcOffsets[1] = {static_cast<int32_t>(extent.width), static_cast<int32_t>(extent.height), 1};
    blit.dstOffsets[1] = blit.srcOffsets[1];
    frames.RecordPresentationCopy(uint64_t(extent.width) * extent.height);
    // The same-size copy is encoded directly into the swapchain's sRGB format without interpolated scaling.
    vkCmdBlitImage(cmd, source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_NEAREST);

    TransitionImage(cmd, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
}

void VulkanContext::SubmitActiveFrame(const DrawList& list)
{
    VulkanContextState& state = *state_;
    state.RequireUsable();

    auto& frames = state.frames;
    auto& swapchain = state.swapchain_resources;
    const uint32_t frame_slot = frames.GetCurrentSlot();
    const VkCommandBuffer cmd = frames.GetCommandBuffer(frame_slot);
    ExecuteDrawList(list);
    frames.FlushGeometry();
    frames.EndPass();
    RecordPresentationBlit(cmd, swapchain, frames);

    const VkResult end_result = frames.EndRecording();
    if (end_result != VK_SUCCESS)
    {
        swapchain.RequestRebuild();
        Check(end_result, "Cannot end the command buffer");
    }

    const VkSemaphore image_available = frames.GetImageAvailable(frame_slot);
    const VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
    const VkSemaphore render_finished = swapchain.GetRenderFinished();

    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &image_available;
    submit.pWaitDstStageMask = &wait_stage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &render_finished;

    const auto& device = *state.shared->device_resources;
    const VkQueue queue = state.GetQueue();
    try
    {
        frames.Submit(device.GetDevice(), queue, submit);
    }
    catch (...)
    {
        swapchain.RequestRebuild();
        throw;
    }

    swapchain.Present(queue);
}

void VulkanContext::AbortFrame() noexcept
{
    VulkanContextState& s = *state_;
    const bool aborted = s.frames.AbortRecording(*s.shared->device_resources);

    if (aborted && s.IsUsable()) s.swapchain_resources.RequestRebuild();
}

static Vec4 ToVulkanColor(LinearColor color)
{
    return {color.r, color.g, color.b, color.a};
}

static Vec4 ToVulkanRadii(CornerRadii radii)
{
    // Converts the public clockwise order into the quadrant order expected by the shader.
    return {radii.bottom_right, radii.top_right, radii.bottom_left, radii.top_left};
}

static void DrawGeometry(VulkanContextState& s, VkPipeline pipeline, VkPipelineLayout layout, VkDescriptorSet descriptor, const void* vertices,
                         std::size_t vertex_bytes, int vertex_count, const void* push, uint32_t push_size)
{
    s.RequireUsable();

    if (!s.frames.IsActive()) throw UsageError("Drawing requires an active frame");

    if (vertex_count <= 0 || !vertices) return;

    const auto allocation = s.frames.AllocateVertices(*s.shared->device_resources, vertices, vertex_bytes);

    s.frames.QueueGeometry(pipeline, layout, descriptor, allocation.buffer, allocation.offset, vertex_bytes, static_cast<uint32_t>(vertex_count),
                           push, push_size);
}

static void DrawShapeGeometry(VulkanContextState& s, const ShapeVertex* vertices, std::size_t vertex_bytes, int vertex_count,
                              const ShapeUniform& uniform)
{
    const PipelineSet pipelines = s.shared->pipelines.GetPipelines();
    DrawGeometry(s, pipelines.shape_pipeline, pipelines.shape_layout, VK_NULL_HANDLE, vertices, vertex_bytes, vertex_count, &uniform,
                 sizeof(uniform));
}

static ShapeVertex MakeShapeVertex(const Transform2D& transform, Point local)
{
    const auto screen = transform.ToTransformed(local);
    return {local.x, local.y, screen.x, screen.y};
}

static void FillShapeVertices(ShapeVertex (&vertices)[6], const Transform2D& transform, Rect coverage)
{
    const auto corners = GetRectCorners(coverage);
    vertices[0] = MakeShapeVertex(transform, corners[0]);
    vertices[1] = MakeShapeVertex(transform, corners[1]);
    vertices[2] = MakeShapeVertex(transform, corners[2]);
    vertices[3] = vertices[0];
    vertices[4] = vertices[2];
    vertices[5] = MakeShapeVertex(transform, corners[3]);
}

static void DrawRectCommand(VulkanContextState& s, const DrawCommand& command)
{
    const Rect rect = command.rect;

    if (rect.w <= 0.0f || rect.h <= 0.0f) return;

    ShapeUniform uniform{};
    uniform.resolution = s.frames.GetResolution();
    uniform.rect_pos = {rect.x, rect.y};
    uniform.rect_size = {rect.w, rect.h};
    uniform.radius = ToVulkanRadii(command.radii);
    uniform.color = ToVulkanColor(command.color);
    uniform.border_color = ToVulkanColor(command.border);
    uniform.border_width = command.border_width;
    uniform.mode = ShapeMode::Rect;

    ShapeVertex vertices[6];
    FillShapeVertices(vertices, command.transform, command.coverage_bounds);
    DrawShapeGeometry(s, vertices, sizeof(vertices), 6, uniform);
}

static void DrawShadowCommand(VulkanContextState& s, const DrawCommand& command)
{
    const Rect rect = command.rect;

    if (command.spread <= 0.0f) return;

    ShapeUniform uniform{};
    uniform.resolution = s.frames.GetResolution();
    uniform.rect_pos = {rect.x, rect.y};
    uniform.rect_size = {rect.w, rect.h};
    uniform.radius = ToVulkanRadii(command.radii);
    uniform.color = ToVulkanColor(command.color);
    uniform.shadow_spread = command.spread;
    uniform.mode = ShapeMode::Shadow;

    ShapeVertex vertices[6];
    FillShapeVertices(vertices, command.transform, command.coverage_bounds);
    DrawShapeGeometry(s, vertices, sizeof(vertices), 6, uniform);
}

static void DrawLineCommand(VulkanContextState& s, const DrawCommand& command)
{
    if (command.thickness <= 0.0f) return;

    ShapeUniform uniform{};
    uniform.resolution = s.frames.GetResolution();
    uniform.color = ToVulkanColor(command.color);
    uniform.line_p0 = {command.from.x, command.from.y};
    uniform.line_p1 = {command.to.x, command.to.y};
    uniform.thickness = command.thickness;
    uniform.mode = ShapeMode::Line;

    ShapeVertex vertices[6];
    FillShapeVertices(vertices, command.transform, command.coverage_bounds);
    DrawShapeGeometry(s, vertices, sizeof(vertices), 6, uniform);
}

static void DrawTextCommand(VulkanContextState& s, const DrawCommand& command)
{
    if (!command.texture || command.text_vertices.empty()) return;

    if (command.texture->device_owner != s.shared->device_resources) throw UsageError("Texture belongs to a different Vulkan device");

    if (command.text_vertices.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        throw UsageError("Too many vertices in a single draw");
    }

    TextUniform uniform{};
    uniform.resolution = s.frames.GetResolution();
    uniform.text_color = ToVulkanColor(command.color);
    const PipelineSet pipelines = s.shared->pipelines.GetPipelines();
    s.frames.RetainTexture(command.texture);
    DrawGeometry(s, pipelines.font_pipeline, pipelines.font_layout, command.texture->set.Get(), command.text_vertices.data(),
                 command.text_vertices.size() * sizeof(TextureVertex), static_cast<int>(command.text_vertices.size()), &uniform, sizeof(uniform));
}

static void DrawTextureCommand(VulkanContextState& s, const DrawCommand& command)
{
    if (!command.texture) return;

    if (command.texture->device_owner != s.shared->device_resources) throw UsageError("Texture belongs to a different Vulkan device");

    if (command.texture->set.Get() == VK_NULL_HANDLE) throw UsageError("Texture has no sampler descriptor");

    TextUniform uniform{};
    uniform.resolution = s.frames.GetResolution();
    uniform.text_color = ToVulkanColor(command.tint);

    if (command.nearest) uniform.use_nearest = 1.0f;

    const PipelineSet pipelines = s.shared->pipelines.GetPipelines();
    s.frames.RetainTexture(command.texture);
    DrawGeometry(s, pipelines.texture_pipeline, pipelines.font_layout, command.texture->set.Get(), command.texture_quad.data(),
                 sizeof(command.texture_quad), 6, &uniform, sizeof(uniform));
}

static void DrawMeshCommand(VulkanContextState& s, const DrawCommand& command)
{
    if (command.mesh.empty()) return;

    if (command.mesh.size() % 3 != 0 || command.mesh.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        throw UsageError("Invalid triangle mesh size");
    }
    CoverageUniform uniform{};
    uniform.resolution = s.frames.GetResolution();
    uniform.color = ToVulkanColor(command.color);
    const PipelineSet pipelines = s.shared->pipelines.GetPipelines();
    DrawGeometry(s, pipelines.coverage_pipeline, pipelines.shape_layout, VK_NULL_HANDLE, command.mesh.data(),
                 command.mesh.size() * sizeof(CoverageVertex), static_cast<int>(command.mesh.size()), &uniform, sizeof(uniform));
}

static void ClearCommand(VulkanContextState& s, PixelRegion region)
{
    VkClearRect clear_rect{};
    clear_rect.rect = ToVulkanRect(region);
    clear_rect.baseArrayLayer = 0;
    clear_rect.layerCount = 1;
    VkClearAttachment attachment{};
    attachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    attachment.colorAttachment = 0;
    attachment.clearValue.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
    // Emit the pending batched draws first, then clear the pixels to preserve call order.
    s.frames.FlushGeometry();
    vkCmdClearAttachments(s.frames.GetCommandBuffer(s.frames.GetCurrentSlot()), 1, &attachment, 1, &clear_rect);
}

void VulkanContext::ExecuteDrawList(const DrawList& list)
{
    VulkanContextState& s = *state_;
    s.RequireUsable();
    for (const auto& command : list.GetCommands())
    {
        if (command.op == DrawOp::Clear)
        {
            ClearCommand(s, command.clear_region);
            continue;
        }
        if (command.scissor.width <= 0 || command.scissor.height <= 0) continue;

        s.frames.SetScissor(ToVulkanRect(command.scissor));
        switch (command.op)
        {
        case DrawOp::Clear: break;
        case DrawOp::Rect: DrawRectCommand(s, command); break;
        case DrawOp::Shadow: DrawShadowCommand(s, command); break;
        case DrawOp::Line: DrawLineCommand(s, command); break;
        case DrawOp::Text: DrawTextCommand(s, command); break;
        case DrawOp::Mesh: DrawMeshCommand(s, command); break;
        case DrawOp::Texture: DrawTextureCommand(s, command); break;
        }
    }
}

static std::uint8_t LinearToSrgb(float value)
{
    value = std::clamp(value, 0.0f, 1.0f);
    if (value <= 0.0031308f) return static_cast<std::uint8_t>(value * 12.92f * 255.0f + 0.5f);

    return static_cast<std::uint8_t>((1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f) * 255.0f + 0.5f);
}

std::vector<std::uint8_t> VulkanContext::ReadPixels(PixelRegion region) const
try
{
    VulkanContextState& s = *state_;
    s.RequireUsable();

    if (s.frames.IsActive()) throw UsageError("ReadPixels requires an idle window");

    auto& swapchain = s.swapchain_resources;

    if (!swapchain.CanRedrawRegion()) throw UsageError("ReadPixels requires a presented frame");

    if (!PixelRegionFits(region, GetPixelSize())) throw UsageError("ReadPixels region exceeds the canvas");

    auto& device_resources = *s.shared->device_resources;
    const VkDevice device = device_resources.GetDevice();
    const VkQueue queue = s.GetQueue();
    Check(vkQueueWaitIdle(queue), "Cannot wait for the window queue before reading pixels");

    const VkDeviceSize bytes = VkDeviceSize(region.width) * VkDeviceSize(region.height) * 8;
    BufferAllocation buffer = CreateBuffer(device_resources.GetPhysicalDevice(), device, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    CommandPoolOwner pool({device});
    VkCommandPoolCreateInfo pool_ci{};
    pool_ci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_ci.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool_ci.queueFamilyIndex = s.GetQueueFamily();
    Check(vkCreateCommandPool(device, &pool_ci, nullptr, pool.Put()), "Cannot create the readback command pool");

    CommandBufferOwner command({device, pool.Get()});
    VkCommandBufferAllocateInfo command_ci{};
    command_ci.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    command_ci.commandPool = pool.Get();
    command_ci.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    command_ci.commandBufferCount = 1;
    Check(vkAllocateCommandBuffers(device, &command_ci, command.Put()), "Cannot allocate the readback command buffer");

    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    Check(vkBeginCommandBuffer(command, &begin), "Cannot begin the readback command buffer");

    // A presented canvas stays in transfer-source layout after the presentation blit.
    const auto& canvas = swapchain.GetCanvas();
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageOffset = {region.x, region.y, 0};
    copy.imageExtent = {static_cast<uint32_t>(region.width), static_cast<uint32_t>(region.height), 1};
    vkCmdCopyImageToBuffer(command, canvas.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer.buffer, 1, &copy);
    Check(vkEndCommandBuffer(command), "Cannot end the readback command buffer");

    VkFenceCreateInfo fence_ci{};
    fence_ci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    FenceOwner fence({device});
    Check(vkCreateFence(device, &fence_ci, nullptr, fence.Put()), "Cannot create the readback fence");
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    const VkCommandBuffer command_buffer = command;
    submit.pCommandBuffers = &command_buffer;
    const VkFence readback_fence = fence;
    Check(vkQueueSubmit(queue, 1, &submit, readback_fence), "Cannot submit the readback command");
    Check(vkWaitForFences(device, 1, &readback_fence, VK_TRUE, UINT64_MAX), "Cannot wait for the readback fence");

    const auto* source = static_cast<const std::uint16_t*>(buffer.mapped);
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(region.width) * static_cast<std::size_t>(region.height) * 4);

    for (std::size_t index = 0; index < pixels.size(); index += 4)
    {
        const float alpha = float(source[index + 3]) / 65535.0f;
        float red = float(source[index + 0]) / 65535.0f;
        float green = float(source[index + 1]) / 65535.0f;
        float blue = float(source[index + 2]) / 65535.0f;

        if (alpha > 0.0f)
        {
            red /= alpha;
            green /= alpha;
            blue /= alpha;
        }
        pixels[index + 0] = LinearToSrgb(red);
        pixels[index + 1] = LinearToSrgb(green);
        pixels[index + 2] = LinearToSrgb(blue);
        pixels[index + 3] = static_cast<std::uint8_t>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f);
    }
    return pixels;
}
catch (const VulkanError& error)
{
    state_->shared->device_resources->ObserveResult(static_cast<VkResult>(error.GetResult()));
    throw;
}
}
