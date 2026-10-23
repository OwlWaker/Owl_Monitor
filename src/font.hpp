// font.hpp - 公开头：FontRenderer 的声明。字形缓存、图集打包与 stb_truetype 都藏在实现里，
// 使用方不再需要 stb_truetype.h、sys/mman.h 或任何内部图集结构
#pragma once

#include <memory>

#include "visual_ui.hpp"

namespace vu
{

// 基于 stb_truetype 的文字渲染器，按字号缓存字形图集；具体缓存结构只存在于实现里
class FontRenderer
{
  public:
    // 构造即映射字体文件并建好 stb_truetype 信息，不预缓存任何字号；font_path 为空时按平台候选表取，
    // 打不开或建不出来就抛 vu::Error
    explicit FontRenderer(Renderer& renderer, const char* font_path = nullptr,
                          const FontConfig& config = {});
    ~FontRenderer();

    FontRenderer(const FontRenderer&) = delete;
    FontRenderer& operator=(const FontRenderer&) = delete;

    // 实际打开的字体文件路径
    const char* GetFontPath() const;

    // 在给定位置绘制文字；每个字都必须先经 CacheText 预缓存过，否则抛 vu::UsageError
    void DrawText(float x, float y, const char* text, Color c, float font_size);
    // 缓存一句话里的每个字（逐码点预光栅化全部亚像素相位，一次提交批量上传）；不同字号各自独立缓存
    void CacheText(const char* text, float font_size);
    // 把一句话里的每个字从缓存移除；之后 DrawText 遇到它们抛 vu::UsageError
    void RemoveText(const char* text, float font_size);
    // 这句话的每个字是否都已缓存（空串返回 true）
    bool IsCached(const char* text, float font_size);
    // 释放一个字号的全部图集缓存；该字号不存在或仍有在飞帧采样它时返回 false
    bool ReleaseSize(float font_size);
    // 计算渲染出来的文字宽度，含字距
    float GetTextWidth(const char* text, float font_size);
    // 读取一个字号的上、下度量，都以相对绘制位置 y 的像素计
    void GetLineMetrics(float font_size, float& ascent, float& descent);
    // 一个字号的自然行高：ascent + descent + lineGap
    float GetLineHeight(float font_size);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace vu
