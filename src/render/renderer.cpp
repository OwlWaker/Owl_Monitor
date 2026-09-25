#include "render/renderer.hpp"
#include "render/font_renderer.hpp"
#include "platform/platform.hpp"
#include <algorithm>
#include <cmath>

namespace {
// 把透明度钳制到 [0,1]，供全局 alpha 与描边等使用
// Clamp a value to [0,1], used for global alpha and borders
float clamp01(float value) { return std::max(0.0f, std::min(1.0f, value)); }
}

Renderer::Renderer() = default;
Renderer::~Renderer() { shutdown(); }

// 初始化渲染器：先创建字体渲染器，再初始化 Metal 后端
// Initialize: create the font renderer, then bring up the Metal backend
bool Renderer::init() {
    font_ = std::make_unique<FontRenderer>(*this);
    return backend_.init();
}

// 释放 GPU 资源：等待在飞帧完成后释放管线、缓冲区与图层
// Release GPU resources after waiting for the in-flight frame
void Renderer::shutdown() { backend_.shutdown(); }

// 开始一帧：以窗口点尺寸设置坐标系，清空上一帧收集的图元与位图。
// 注意坐标系是点（布局）空间；drawable 按物理像素，Retina 下 GPU 通过 NDC
// （screen_size = 点）自动 2x 放大。
// Begin a frame: set the coordinate space from the window point size and clear data.
void Renderer::begin_frame(int width, int height) {
    screen_w_ = (float)width; screen_h_ = (float)height;
    clip_ = {0, 0, screen_w_, screen_h_}; primitives_.clear(); bitmap_data_.clear();
}

// 提交并呈现当前帧：把本帧收集的图元与位图整块交给 Metal 后端
// （等待上一帧 → 取 drawable → 上传 → 清屏 + 实例化绘制 → 提交并呈现）。
// 超限时截断，避免写入超出后端缓冲区。
// Submit and present the current frame by handing the collected primitives and bitmap
// data to the Metal backend (which waits, acquires, uploads, draws and presents).
void Renderer::present() {
    if (!backend_.valid()) return;
    const size_t primitive_count = std::min(primitives_.size(), kMaxPrimitives);
    const size_t bitmap_words = std::min(bitmap_data_.size(), kMaxBitmapWords);
    backend_.present(primitives_.data(), primitive_count, sizeof(Primitive),
                     bitmap_data_.data(), bitmap_words, screen_w_, screen_h_);
}

// 窗口尺寸变化：同步 drawable 尺寸（图元按点绘制，GPU 负责放大）
// On resize just sync the drawable size; primitives stay in point space
bool Renderer::handle_resize() { return backend_.handle_resize(); }

// 矩形绘制核心实现：平移偏移、钳制圆角、按是否阴影设置参数并提交一个图元。
// 阴影时 params = {spread, 1, 0, 0}，片元着色器按 spread 向外渐变淡化。
// Core rect drawing: translate by offset, clamp radii, pack params and push a primitive.
void Renderer::draw_rect_impl(Rect rect, float tl, float tr, float br, float bl, Color fill, Color border, float border_w, bool shadow) {
    rect = rect.translated(off_.x, off_.y);
    const float max_radius = std::max(0.0f, std::min(rect.w, rect.h) * 0.5f);
    const float p1 = shadow ? 1.0f : 0.0f;
    primitives_.push_back({{rect.x, rect.y, rect.w, rect.h},
        {std::min(tl, max_radius), std::min(tr, max_radius), std::min(br, max_radius), std::min(bl, max_radius)},
        {fill.r, fill.g, fill.b, fill.a * global_alpha_},
        {border.r, border.g, border.b, border.a * global_alpha_},
        {border_w, p1, 0, 0}, {clip_.x, clip_.y, clip_.w, clip_.h}});
}
void Renderer::draw_rect(Rect r, Color c) { draw_rounded_rect_ex(r, 0, 0, 0, 0, c); }
void Renderer::draw_rounded_rect(Rect r, float radius, Color c) { draw_rounded_rect_ex(r, radius, radius, radius, radius, c); }
void Renderer::draw_rounded_outline(Rect r, float radius, Color c, float t) { draw_rounded_outline_ex(r, radius, radius, radius, radius, c, t); }
void Renderer::draw_rounded_rect_ex(Rect r, float tl, float tr, float br, float bl, Color c) { draw_rect_impl(r, tl, tr, br, bl, c, {0,0,0,0}, 0); }
void Renderer::draw_rounded_outline_ex(Rect r, float tl, float tr, float br, float bl, Color c, float t) { draw_rect_impl(r, tl, tr, br, bl, {0,0,0,0}, c, t); }
void Renderer::draw_shadow(Rect r, float radius, Color c, float spread) { draw_shadow_ex(r, radius, radius, radius, radius, c, spread); }
void Renderer::draw_shadow_ex(Rect r, float tl, float tr, float br, float bl, Color c, float spread) { Rect shadow = r.translated(-spread, -spread); shadow.w += spread * 2; shadow.h += spread * 2; draw_rect_impl(shadow, tl + spread, tr + spread, br + spread, bl + spread, c, {0,0,0,0}, spread, /*shadow=*/true); }
void Renderer::set_scissor(Rect r) { clip_ = r.translated(off_.x, off_.y); }
void Renderer::clear_scissor() { clip_ = {0,0,screen_w_,screen_h_}; }
void Renderer::set_alpha(float a) { global_alpha_ = clamp01(a); }
float Renderer::alpha() const { return global_alpha_; }
float Renderer::screen_w() const { return screen_w_; }
float Renderer::screen_h() const { return screen_h_; }
Point Renderer::off() const { return off_; }
FontRenderer& Renderer::font() { return *font_; }
void Renderer::push_offset(Point p) { offset_stack_.push_back(off_); off_.x += p.x; off_.y += p.y; }
void Renderer::pop_offset() { if (!offset_stack_.empty()) { off_ = offset_stack_.back(); offset_stack_.pop_back(); } }
void Renderer::draw_bitmap(int x, int y, int width, int height, const unsigned char* alpha, Color color) {
    if (!alpha || width <= 0 || height <= 0 || bitmap_data_.size() + (size_t)width * height > kMaxBitmapWords || primitives_.size() >= kMaxPrimitives) return;
    // x,y,width,height 为物理像素（oversample 采样分辨率）；显示位置与尺寸统一除以
    // bitmap_scale_ 转回点空间。保留 .5 步进的浮点坐标（不取整），使位图 1 像素精确
    // 对应 1 物理像素（Retina 2x 下 GPU 放大后逐像素对齐，避免字符上下左右错位）。
    // x,y,width,height are physical pixels; position/size divide by bitmap_scale_ to
    // points, keeping .5-step floats so each bitmap pixel lands on a physical pixel.
    const float dw = (float)width / bitmap_scale_;
    const float dh = (float)height / bitmap_scale_;
    const uint32_t offset = (uint32_t)bitmap_data_.size();
    const size_t n = (size_t)width * height;
    bitmap_data_.reserve(bitmap_data_.size() + n);
    bitmap_data_.insert(bitmap_data_.end(), alpha, alpha + n);  // 批量拷贝，替代逐像素 push_back
    const Rect rect = Rect{(float)x / bitmap_scale_ + off_.x, (float)y / bitmap_scale_ + off_.y, dw, dh};
    primitives_.push_back({{rect.x, rect.y, rect.w, rect.h}, {0, 0, 0, 0},
        {color.r, color.g, color.b, color.a * global_alpha_}, {0, 0, 0, 0},
        {0, (float)offset, (float)width, (float)height}, {clip_.x, clip_.y, clip_.w, clip_.h}});
}

void Renderer::draw_bitmap_rgba(float x, float y, const uint32_t* rgba, int pw, int ph) {
    if (!rgba || pw <= 0 || ph <= 0 || bitmap_data_.size() + (size_t)pw * ph > kMaxBitmapWords || primitives_.size() >= kMaxPrimitives) return;
    const float dw = (float)pw / bitmap_scale_;
    const float dh = (float)ph / bitmap_scale_;
    const uint32_t offset = (uint32_t)bitmap_data_.size();
    const size_t n = (size_t)pw * ph;
    bitmap_data_.reserve(bitmap_data_.size() + n);
    bitmap_data_.insert(bitmap_data_.end(), rgba, rgba + n);  // 批量拷贝，替代逐像素 push_back
    const Rect rect{x + off_.x, y + off_.y, dw, dh};
    primitives_.push_back({{rect.x, rect.y, rect.w, rect.h}, {0, 0, 0, 0},
        {1, 1, 1, global_alpha_}, {0, 0, 0, 0},
        {2.0f, (float)offset, (float)pw, (float)ph}, {clip_.x, clip_.y, clip_.w, clip_.h}});
}

void Renderer::set_bitmap_scale(float scale) { bitmap_scale_ = scale > 0.0f ? scale : 1.0f; }
