// renderer_internal.hpp - 内部头：从一个已有的后端直接建 Renderer，绕过 VulkanContext 的窗口路径。
// 只供 tests/ 与实现单元使用，不随安装外传
#pragma once

#include "visual_ui_internal.hpp"

namespace vu
{
namespace detail
{

struct RendererFactory
{
    static std::unique_ptr<Renderer> Make(std::shared_ptr<IBackend> backend,
                                          const char* font_path = nullptr,
                                          const FontConfig& config = {});
};

} // namespace detail
} // namespace vu
