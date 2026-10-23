#pragma once

#include "core.hpp"

#include <cstdint>
#include <memory>

namespace vu
{
class VulkanContext;
}

// 基于 visual_ui 的 UI 渲染前端。
//
// visual_ui 是即时绘制层：每笔画到当前帧的画布上，没有图元收集与批量提交；坐标是帧缓冲的
// 物理像素。本项目仍以「点」为单位做布局（与 macOS 的窗口坐标一致），所以这一层负责
// 点 → 物理像素的换算，并为 UI 提供文字、裁剪与应用图标这三种 UI 语义。
//
// 文字：visual_ui 要求先 CacheText 再 DrawText；DrawText 内部逐句预缓存，调用方不必关心。
// 裁剪：SetScissor 直接下发 visual_ui 的动态 scissor，图元、文字与图像都由 GPU 精确裁剪。
// 图标：每个源位图上传成一块 RGBA8 纹理，之后每帧画一个纹理四边形。
//
// UI render front end over visual_ui. visual_ui draws immediately in physical pixels, while
// this project lays out in points, so this layer converts and adds text, scissor and images.
class Renderer
{
  public:
    // 构造即绑定上下文并建好字体；失败时 visual_ui 抛 vu::Error，此时本对象不存在。
    // 渲染器必须比 context 先析构（字体图集与图标纹理依赖 context 的 Vulkan 对象）。
    // Builds the font as part of construction; must be destroyed before the context.
    explicit Renderer(vu::VulkanContext& context);
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // 开始一帧：width/height 为窗口点尺寸，scale 为点 → 物理像素的倍率。
    // 返回 false 表示这一帧画不了，调用方跳过。
    // Begin a frame; width/height are window points and scale converts points to pixels
    bool BeginFrame(int width, int height, float scale);
    // 提交并呈现当前帧
    // Submit and present the current frame
    void EndFrame();
    // 放弃当前帧（不提交），异常之后用它收尾
    // Abandon the current frame without presenting it
    void AbortFrame();
    // 当前是否处在一帧之内
    // Whether a frame is active
    bool IsFrameActive() const;

    // —— 图元 ——
    // Draw primitives
    void DrawRect(Rect rect, Color c);
    void DrawRoundedRect(Rect rect, float radius, Color c);
    void DrawRoundedOutline(Rect rect, float radius, Color c, float thickness);
    void DrawRoundedRectEx(Rect rect, float rad_tl, float rad_tr, float rad_br, float rad_bl, Color c);
    void DrawRoundedOutlineEx(Rect rect, float rad_tl, float rad_tr, float rad_br, float rad_bl, Color c,
                              float thickness);
    void DrawShadow(Rect rect, float radius, Color color, float spread);
    void DrawShadowEx(Rect rect, float rad_tl, float rad_tr, float rad_br, float rad_bl, Color color,
                      float spread);
    void DrawLine(Point from, Point to, Color c, float thickness);

    // 裁剪区域（点坐标）：转成物理像素后交给 visual_ui 的动态 scissor，图元、文字与图像都由 GPU 裁剪
    // Clip region in points, forwarded to visual_ui's dynamic scissor in pixels
    void SetScissor(Rect rect);
    void ClearScissor();

    // 窗口尺寸（点）
    // Window size in points
    float GetScreenWidth() const;
    float GetScreenHeight() const;
    // 点 → 物理像素倍率
    // Points to physical pixels scale
    float GetScale() const;

    // —— 文字 ——
    // Text
    // 文字宽度（点）；与 DrawText 使用同一个字号取整规则
    // Text width in points, using the same size rounding as DrawText
    float GetTextWidth(const char* text, float size);
    // 某字号的上下度量（点），供垂直居中
    // Ascent and descent of a size in points, for vertical centering
    void GetTextMetrics(float size, float& ascent, float& descent);
    // 自然行高（点）
    // Natural line height in points
    float GetLineHeight(float size);
    // 以 (x, y) 为行顶左绘制一行文字；文字先自动预缓存
    // Draw one line of text with (x, y) at the top left; glyphs are pre-cached here
    void DrawText(float x, float y, const char* text, Color c, float size);

    // —— 应用图标 ——
    // App icon
    // 把 RGBA8 打包位图（R=低 8 位 … A=高 8 位）画进 box；首次使用上传成纹理，之后按四边形绘制
    // Draw a packed RGBA8 bitmap into box; uploaded once as a texture, then drawn as a quad
    void DrawIcon(Rect box, const uint32_t* rgba, int width, int height);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
