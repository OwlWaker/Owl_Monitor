// Text pixels: draw real glyphs offscreen and check what lands in the image, plus the two contract fixes
// around text. Text was previously only tested by "does DrawText throw", never by pixels.
#include "renderer_internal.hpp"

#include "test_support.hpp"

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace vu::detail;

namespace
{
constexpr int kSize = 128;

struct Ink
{
    int min_x = kSize, max_x = -1, min_y = kSize, max_y = -1, count = 0;
};

Ink Measure(const std::vector<unsigned char>& pixels, int threshold)
{
    Ink ink;
    for (int y = 0; y < kSize; ++y)
    {
        for (int x = 0; x < kSize; ++x)
        {
            const std::size_t offset = ((std::size_t)y * kSize + (std::size_t)x) * 4;
            if (pixels[offset + 3] <= (unsigned char)threshold)
                continue;
            ++ink.count;
            if (x < ink.min_x)
                ink.min_x = x;
            if (x > ink.max_x)
                ink.max_x = x;
            if (y < ink.min_y)
                ink.min_y = y;
            if (y > ink.max_y)
                ink.max_y = y;
        }
    }
    return ink;
}

// 统计有几段互不相连的有墨行的行数（用来区分两行文字）
int InkRowGroups(const std::vector<unsigned char>& pixels, int threshold)
{
    int groups = 0;
    bool inside = false;
    for (int y = 0; y < kSize; ++y)
    {
        bool row_has_ink = false;
        for (int x = 0; x < kSize; ++x)
        {
            const std::size_t offset = ((std::size_t)y * kSize + (std::size_t)x) * 4;
            if (pixels[offset + 3] > (unsigned char)threshold)
            {
                row_has_ink = true;
                break;
            }
        }
        if (row_has_ink && !inside)
            ++groups;
        inside = row_has_ink;
    }
    return groups;
}

// Renderer 持有后端的所有权：context 先析构时字体与图集仍然可用
void RendererOutlivesContext()
{
    std::unique_ptr<vu::Renderer> renderer;
    {
        auto context = std::make_unique<vu::VulkanContext>();
        renderer = std::make_unique<vu::Renderer>(*context);
        context.reset();
    }

    renderer->CacheText("A", 16.0f);
    CHECK(renderer->IsCached("A", 16.0f));

    // renderer 析构时图集还在，后端也必须还活着
    renderer.reset();
}

// 缺字形抛 UsageError，并且帧已经被放弃：捕获后可以直接 BeginFrame
void MissingGlyphAbandonsFrame(VulkanContextImpl& ctx, vu::Renderer& renderer)
{
    CHECK(renderer.BeginFrame());

    bool threw = false;
    try
    {
        renderer.DrawText(vu::Rect{0.0f, 0.0f, (float)kSize, 0.0f}, "M", vu::color_white, 32.0f);
    }
    catch (const vu::UsageError&)
    {
        threw = true;
    }
    CHECK(threw);

    // 帧已被 DrawText 放弃，这里不能再抛 "a frame is active"
    CHECK(renderer.BeginFrame());
    renderer.CacheText("M", 32.0f);
    renderer.DrawText(vu::Rect{0.0f, 0.0f, (float)kSize, 0.0f}, "M", vu::color_white, 32.0f,
                      vu::TextAlign::Center);
    const std::vector<unsigned char> pixels = ctx.EndFrameAndReadPixels();
    CHECK(pixels.size() == (std::size_t)kSize * kSize * 4);
    CHECK(Measure(pixels, 32).count > 0);
}

// 居中与右对齐真的改变了落点；预乘白色在存储上是 RGBA 同值
void AlignmentMovesInk(VulkanContextImpl& ctx, vu::Renderer& renderer)
{
    renderer.CacheText("HH", 32.0f);

    CHECK(renderer.BeginFrame());
    renderer.DrawText(vu::Rect{0.0f, 0.0f, (float)kSize, 0.0f}, "HH", vu::color_white, 32.0f,
                      vu::TextAlign::Center);
    const std::vector<unsigned char> centered = ctx.EndFrameAndReadPixels();
    const Ink centered_ink = Measure(centered, 32);
    CHECK(centered_ink.count > 0);
    CHECK_NEAR((centered_ink.min_x + centered_ink.max_x + 1) * 0.5, kSize * 0.5, 3.0);

    bool opaque_white = false;
    for (std::size_t i = 0; i + 3 < centered.size(); i += 4)
    {
        if (centered[i + 3] > 240 && Near(centered[i + 0], centered[i + 3]) &&
            Near(centered[i + 1], centered[i + 3]) && Near(centered[i + 2], centered[i + 3]))
        {
            opaque_white = true;
            break;
        }
    }
    CHECK(opaque_white);

    CHECK(renderer.BeginFrame());
    renderer.DrawText(vu::Rect{0.0f, 0.0f, (float)kSize, 0.0f}, "HH", vu::color_white, 32.0f,
                      vu::TextAlign::Right);
    const std::vector<unsigned char> right = ctx.EndFrameAndReadPixels();
    const Ink right_ink = Measure(right, 32);
    CHECK(right_ink.count > 0);
    CHECK(right_ink.max_x >= kSize - 4);
    CHECK(right_ink.min_x > centered_ink.min_x);
}

// 两行文字按 line_spacing 分开成两段有墨的行
void LineSpacingSeparatesLines(VulkanContextImpl& ctx, vu::Renderer& renderer)
{
    renderer.CacheText("H\nH", 24.0f);

    CHECK(renderer.BeginFrame());
    renderer.DrawText(vu::Rect{0.0f, 0.0f, (float)kSize, 0.0f}, "H\nH", vu::color_white, 24.0f);
    const std::vector<unsigned char> pixels = ctx.EndFrameAndReadPixels();
    const Ink ink = Measure(pixels, 32);
    CHECK(ink.count > 0);
    CHECK(InkRowGroups(pixels, 32) == 2);
    CHECK(ink.max_y > ink.min_y + 10);
}

// 一句话在小图集里就会跨多页，中途不断淘汰整页：批量上传必须先落地再淘汰，之后仍能画
void EvictionDuringBatch(const std::shared_ptr<VulkanContextImpl>& ctx)
{
    vu::FontConfig config;
    config.atlas_size = 64;
    config.max_pages = 1;
    config.max_size_caches = 2;

    std::unique_ptr<vu::Renderer> renderer = RendererFactory::Make(ctx, nullptr, config);

    std::string many;
    unsigned int cp = 0x4E00;
    for (int i = 0; i < 40; ++i, ++cp)
    {
        many.push_back((char)(0xE0 | (cp >> 12)));
        many.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        many.push_back((char)(0x80 | (cp & 0x3F)));
    }
    renderer->CacheText(many.c_str(), 20.0f);

    renderer->CacheText("中", 20.0f);
    CHECK(renderer->BeginFrame());
    renderer->DrawText(vu::Rect{0.0f, 0.0f, (float)kSize, 0.0f}, "中", vu::color_white, 20.0f,
                       vu::TextAlign::Center);
    const std::vector<unsigned char> pixels = ctx->EndFrameAndReadPixels();
    CHECK(Measure(pixels, 32).count > 0);
}

// 裁剪：红色整屏矩形只落在裁剪区内；清掉裁剪后绿色小矩形照常画在区外
void ScissorClipsDraws(VulkanContextImpl& ctx, vu::Renderer& renderer)
{
    CHECK(renderer.BeginFrame());
    renderer.SetScissor(vu::Rect{32.0f, 32.0f, 64.0f, 64.0f});
    renderer.DrawRect(vu::Rect{0.0f, 0.0f, (float)kSize, (float)kSize}, vu::color_red);
    renderer.ClearScissor();
    renderer.DrawRect(vu::Rect{0.0f, 0.0f, 16.0f, 16.0f}, vu::color_green);

    const std::vector<unsigned char> pixels = ctx.EndFrameAndReadPixels();
    CHECK(CheckPixel(pixels, kSize, 64, 64, 0, 0, 255, 255));   // 裁剪区内：红
    CHECK(CheckPixel(pixels, kSize, 4, 4, 0, 255, 0, 255));     // 清掉裁剪后：绿
    CHECK(CheckPixel(pixels, kSize, 100, 100, 0, 0, 0, 0));     // 裁剪区外且没被绿矩形盖住：透明

    // 下一帧从整张图像开始：不显式设置裁剪也能画到角落
    CHECK(renderer.BeginFrame());
    renderer.DrawRect(vu::Rect{0.0f, 0.0f, 16.0f, 16.0f}, vu::color_blue);
    const std::vector<unsigned char> next = ctx.EndFrameAndReadPixels();
    CHECK(CheckPixel(next, kSize, 4, 4, 255, 0, 0, 255));  // BGRA：蓝
}

// RGBA 图像：上传品红图，画成四边形，并确认裁剪同样作用于图像
void ImageDraws(VulkanContextImpl& ctx, vu::Renderer& renderer)
{
    const uint32_t magenta = (255u << 24) | (255u << 16) | (0u << 8) | 255u;
    const uint32_t pixels[4] = {magenta, magenta, magenta, magenta};

    vu::Image image = renderer.CreateImage(2, 2);
    CHECK(image.IsValid());
    CHECK(image.GetWidth() == 2);
    CHECK(image.GetHeight() == 2);
    renderer.UpdateImage(image, pixels);

    bool threw = false;
    try
    {
        renderer.UpdateImage(image, 1, 1, 2, 2, pixels);
    }
    catch (const vu::UsageError&)
    {
        threw = true;
    }
    CHECK(threw);

    threw = false;
    try
    {
        renderer.CreateImage(0, 0);
    }
    catch (const vu::UsageError&)
    {
        threw = true;
    }
    CHECK(threw);

    CHECK(renderer.BeginFrame());
    renderer.SetScissor(vu::Rect{40.0f, 40.0f, 48.0f, 48.0f});
    renderer.DrawImage(vu::Rect{32.0f, 32.0f, 64.0f, 64.0f}, image);
    const std::vector<unsigned char> out = ctx.EndFrameAndReadPixels();

    CHECK(CheckPixel(out, kSize, 64, 64, 255, 0, 255, 255));  // BGRA：品红
    CHECK(CheckPixel(out, kSize, 36, 36, 0, 0, 0, 0));        // 图像内、裁剪区外：透明
}

// 圆角填充、描边与圆角外的透明各自落在正确的位置
void RoundedFillAndOutline(VulkanContextImpl& ctx, vu::Renderer& renderer)
{
    CHECK(renderer.BeginFrame());
    renderer.DrawRoundedRect(vu::Rect{16.0f, 16.0f, 96.0f, 96.0f}, 24.0f, vu::color_red);
    renderer.DrawRoundedOutline(vu::Rect{16.0f, 16.0f, 96.0f, 96.0f}, 24.0f, vu::color_green,
                                3.0f);
    const std::vector<unsigned char> pixels = ctx.EndFrameAndReadPixels();

    CHECK(CheckPixel(pixels, kSize, 64, 64, 0, 0, 255, 255));  // 填充中心：红
    CHECK(CheckPixel(pixels, kSize, 64, 17, 0, 255, 0, 255));  // 上边内 1px：绿描边
    CHECK(CheckPixel(pixels, kSize, 17, 17, 0, 0, 0, 0));      // 圆角外：透明
}
} // namespace

int main()
{
    setvbuf(stdout, nullptr, _IONBF, 0);

    try
    {
        RendererOutlivesContext();

        std::shared_ptr<VulkanContextImpl> ctx = std::make_shared<VulkanContextImpl>();
        id layer = MakeMetalLayer();
        if (layer == nil)
        {
            fprintf(stderr, "cannot create the layer\n");
            return 1;
        }
        ctx->AttachLayer((void*)layer, false);
        ctx->SetDrawableSize(kSize, kSize);

        std::unique_ptr<vu::Renderer> renderer = RendererFactory::Make(ctx);

        MissingGlyphAbandonsFrame(*ctx, *renderer);
        AlignmentMovesInk(*ctx, *renderer);
        LineSpacingSeparatesLines(*ctx, *renderer);
        EvictionDuringBatch(ctx);
        RoundedFillAndOutline(*ctx, *renderer);
        ScissorClipsDraws(*ctx, *renderer);
        ImageDraws(*ctx, *renderer);

        ReleaseObject(layer);
    }
    catch (const std::exception& e)
    {
        fprintf(stderr, "text pixel check aborted: %s\n", e.what());
        return 1;
    }

    if (g_failures != 0)
    {
        fprintf(stderr, "%d text check(s) failed\n", g_failures);
        return 1;
    }
    printf("text checks passed\n");
    return 0;
}
