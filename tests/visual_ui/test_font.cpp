// Font self check: a real device and real glyph atlases, no window and no CAMetalLayer, so it never
// touches the desktop. It asserts the warm-then-draw contract: DrawText throws on a character that
// was never pre-cached, and stops throwing once the string is warmed; caching is per font size; the
// per-character cache supports add/remove/query over whole strings; multi-line DrawText, astral
// codepoints and glyphs missing from the font all follow the same rule; the measurement helpers read
// font tables without touching the atlas.
#include "visual_ui.hpp"

#include "test_support.hpp"

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

// 一段互不相同的 CJK 字符串：每个码点都不同，用来把图集推到多开页
static std::string DistinctCjk(int count)
{
    std::string s;
    unsigned int cp = 0x4E00;
    for (int i = 0; i < count; ++i, ++cp)
    {
        s.push_back((char)(0xE0 | (cp >> 12)));
        s.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        s.push_back((char)(0x80 | (cp & 0x3F)));
    }
    return s;
}

// DrawText 必须先 CacheText：没预缓存的字抛 vu::Error，预缓存过的不抛
static void DrawRequiresWarm(vu::Renderer& renderer)
{
    const float size = 18.0f;
    const char* text = "Hello";

    bool threw = false;
    try
    {
        renderer.GetFont().DrawText(0.0f, 0.0f, text, vu::color_white, size);
    }
    catch (const vu::Error&)
    {
        threw = true;
    }
    CHECK(threw);

    renderer.CacheText(text, size);
    CHECK(renderer.IsCached(text, size));

    threw = false;
    try
    {
        renderer.GetFont().DrawText(0.0f, 0.0f, text, vu::color_white, size);
    }
    catch (const vu::Error&)
    {
        threw = true;
    }
    CHECK(!threw);
}

// 不同字号独立缓存：缓存了 18px 不意味着 24px 也能画
static void CacheIsPerSize(vu::Renderer& renderer)
{
    const char* text = "Hi";
    renderer.CacheText(text, 18.0f);

    CHECK(renderer.IsCached(text, 18.0f));
    CHECK(!renderer.IsCached(text, 24.0f));

    bool threw = false;
    try
    {
        renderer.GetFont().DrawText(0.0f, 0.0f, text, vu::color_white, 24.0f);
    }
    catch (const vu::Error&)
    {
        threw = true;
    }
    CHECK(threw);

    renderer.CacheText(text, 24.0f);
    CHECK(renderer.IsCached(text, 24.0f));

    threw = false;
    try
    {
        renderer.GetFont().DrawText(0.0f, 0.0f, text, vu::color_white, 24.0f);
    }
    catch (const vu::Error&)
    {
        threw = true;
    }
    CHECK(!threw);
}

// 增删查：删掉一部分字后，IsCached 反映缺失，重新加回来又能画。
// 注意删是按码点删的：两句话共用的字会一起被删，所以这里选字符集不相交的两段
static void RemoveAndQuery(vu::Renderer& renderer)
{
    const float size = 18.0f;
    renderer.CacheText("Hello cat", size);
    CHECK(renderer.IsCached("Hello cat", size));

    // "Hello" 与 "cat" 的字符集不相交：删掉 "Hello" 后 "cat" 仍在缓存里
    renderer.RemoveText("Hello", size);
    CHECK(!renderer.IsCached("Hello", size));
    CHECK(!renderer.IsCached("Hello cat", size));
    CHECK(renderer.IsCached("cat", size));

    // 重新加回来，整句又能画
    renderer.CacheText("Hello", size);
    CHECK(renderer.IsCached("Hello cat", size));

    bool threw = false;
    try
    {
        renderer.GetFont().DrawText(0.0f, 0.0f, "Hello cat", vu::color_white, size);
    }
    catch (const vu::Error&)
    {
        threw = true;
    }
    CHECK(!threw);
}

// 删掉的字再画就抛
static void RemoveMakesDrawThrow(vu::Renderer& renderer)
{
    const float size = 18.0f;
    renderer.CacheText("Hello", size);
    renderer.RemoveText("H", size);

    bool threw = false;
    try
    {
        renderer.GetFont().DrawText(0.0f, 0.0f, "Hello", vu::color_white, size);
    }
    catch (const vu::Error&)
    {
        threw = true;
    }
    CHECK(threw);
}

// 多行入口：换行符由入口自行切开，每行里的字都预缓存过就不抛
static void MultilineDrawRequiresWarm(vu::Renderer& renderer)
{
    const float size = 18.0f;
    const char* text = "Hello\nWorld";

    bool threw = false;
    try
    {
        renderer.DrawText(vu::Rect{0.0f, 0.0f, 200.0f, 0.0f}, text, vu::color_white, size);
    }
    catch (const vu::Error&)
    {
        threw = true;
    }
    CHECK(threw);

    renderer.CacheText(text, size);
    threw = false;
    try
    {
        renderer.DrawText(vu::Rect{0.0f, 0.0f, 200.0f, 0.0f}, text, vu::color_white, size);
    }
    catch (const vu::Error&)
    {
        threw = true;
    }
    CHECK(!threw);
}

// 平面外码点与字体里没有字形的码点：预缓存后都排得过去（缺字形成空白占位，不抛）
static void WarmAstralAndMissingGlyph(vu::Renderer& renderer)
{
    const float size = 18.0f;
    const std::string text =
        "\xF0\x9F\x98\x80"  // U+1F600 平面外
        "\xE0\xB8\x81";     // U+0E01 泰文，字体里没有这个字形
    renderer.CacheText(text.c_str(), size);
    CHECK(renderer.IsCached(text.c_str(), size));

    bool threw = false;
    try
    {
        renderer.GetFont().DrawText(0.0f, 0.0f, text.c_str(), vu::color_white, size);
    }
    catch (const vu::Error&)
    {
        threw = true;
    }
    CHECK(!threw);
}

// 量出来的宽度为正，并且上下度量与自然行高自洽：行高含 lineGap，严格大于 ascent+descent
static void Metrics(vu::Renderer& renderer)
{
    const std::string cases[] = {
        "Hello, World",
        "AVATAR",
        "中文字符测试",
        "abc中文def 123",
        "\xF0\x9F\x98\x80", // U+1F600，平面外
        "   ",              // 只有空白
        DistinctCjk(400),   // 一段互相不同的 CJK
    };
    const float sizes[] = {12.0f, 18.0f, 36.0f};

    for (const std::string& text : cases)
        for (float size : sizes)
            CHECK(renderer.GetFont().GetTextWidth(text.c_str(), size) > 0.0f);

    const float size = 18.0f;
    float ascent = 0.0f;
    float descent = 0.0f;
    renderer.GetFont().GetLineMetrics(size, ascent, descent);
    CHECK(ascent > 0.0f);
    CHECK(descent > 0.0f);

    const float line_height = renderer.GetFont().GetLineHeight(size);
    CHECK(line_height >= ascent + descent);
    // 内置候选字体都有正的 lineGap，所以自然行高严格大于 ascent+descent
    CHECK(line_height > ascent + descent);
}

// 带 legacy kern 表的字体上，AV 要比 A 加 V 窄
static void Kerning(vu::VulkanContext& ctx)
{
    const char* kArial = "/System/Library/Fonts/Supplemental/Arial.ttf";
    FILE* probe = fopen(kArial, "rb");
    if (!probe)
    {
        printf("skip kerning check: %s is not installed\n", kArial);
        return;
    }
    fclose(probe);

    std::unique_ptr<vu::Renderer> kerned;
    try
    {
        kerned = std::make_unique<vu::Renderer>(ctx, kArial);
    }
    catch (const std::exception&)
    {
        printf("skip kerning check: cannot load %s\n", kArial);
        return;
    }

    const float pair = kerned->GetFont().GetTextWidth("AV", 18.0f);
    const float apart =
        kerned->GetFont().GetTextWidth("A", 18.0f) + kerned->GetFont().GetTextWidth("V", 18.0f);
    CHECK(pair < apart);

    // 排版也要吃同一份字距：预缓存后整串能画
    kerned->CacheText("AV", 18.0f);
    bool threw = false;
    try
    {
        kerned->GetFont().DrawText(0.0f, 0.0f, "AV", vu::color_white, 18.0f);
    }
    catch (const vu::Error&)
    {
        threw = true;
    }
    CHECK(!threw);
}

// 字号缓存可以显式释放；释放后这个字号需要重新 CacheText
static void ReleaseSizeCache(vu::Renderer& renderer)
{
    const float size = 31.0f;
    renderer.CacheText("release", size);
    CHECK(renderer.IsCached("release", size));

    CHECK(renderer.ReleaseSize(size));
    CHECK(!renderer.IsCached("release", size));
    CHECK(!renderer.ReleaseSize(size));

    renderer.CacheText("release", size);
    CHECK(renderer.IsCached("release", size));
}

// 字号缓存有上限：连续画很多字号后，最久没用过的那个被淘汰
static void SizeCacheIsBounded(vu::Renderer& renderer)
{
    for (int i = 0; i < 10; ++i)
        renderer.CacheText("A", 40.0f + (float)i);

    CHECK(renderer.IsCached("A", 49.0f));
    CHECK(!renderer.IsCached("A", 40.0f));
}

// 图集淘汰不应波及没有页归属的空白字形（空格、缺字、占位）
static void EvictionKeepsBlankGlyphs(vu::Renderer& renderer)
{
    const float size = 300.0f;
    const char* glyphs = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";

    renderer.CacheText(" ", size);
    CHECK(renderer.IsCached(" ", size));

    // 300px 下每个字号只能放下约几十个位图，这段 ASCII 的 4 个相位足以填满 4 页并触发淘汰
    renderer.CacheText(glyphs, size);

    // 确认测试真的走到了淘汰路径，否则后面的空白断言只是空跑
    int uncached = 0;
    for (const char* p = glyphs; *p; ++p)
    {
        const std::string one(1, *p);
        if (!renderer.IsCached(one.c_str(), size))
            ++uncached;
    }
    CHECK(uncached > 0);

    CHECK(renderer.IsCached(" ", size));

    bool threw = false;
    try
    {
        renderer.DrawText(vu::Rect{0.0f, 0.0f, 400.0f, 0.0f}, " ", vu::color_white, size);
    }
    catch (const vu::Error&)
    {
        threw = true;
    }
    CHECK(!threw);
}

// 可以指定字体文件；给了打不开的路径要明确失败，而不是回退到别的字体
static void GetFontPathApi(vu::Renderer& renderer)
{
    CHECK(renderer.GetFont().GetFontPath()[0] != '\0');

    bool threw = false;
    try
    {
        vu::FontRenderer missing(renderer, "/nonexistent/none/font.ttf");
    }
    catch (const vu::Error&)
    {
        threw = true;
    }
    CHECK(threw);

    vu::FontRenderer font(renderer);
    CHECK(font.GetFontPath()[0] != '\0');
    printf("default font: %s\n", font.GetFontPath());
}

static int Run()
{
    setvbuf(stdout, nullptr, _IONBF, 0);

    vu::VulkanContext ctx;
    vu::Renderer renderer(ctx);

    DrawRequiresWarm(renderer);
    CacheIsPerSize(renderer);
    RemoveAndQuery(renderer);
    RemoveMakesDrawThrow(renderer);
    MultilineDrawRequiresWarm(renderer);
    WarmAstralAndMissingGlyph(renderer);
    Metrics(renderer);
    Kerning(ctx);
    ReleaseSizeCache(renderer);
    SizeCacheIsBounded(renderer);
    EvictionKeepsBlankGlyphs(renderer);
    GetFontPathApi(renderer);

    if (g_failures != 0)
    {
        fprintf(stderr, "%d font check(s) failed\n", g_failures);
        return 1;
    }

    printf("font checks passed\n");
    return 0;
}

int main()
{
    try
    {
        return Run();
    }
    catch (const std::exception& e)
    {
        fprintf(stderr, "font check aborted: %s\n", e.what());
        return 1;
    }
}
