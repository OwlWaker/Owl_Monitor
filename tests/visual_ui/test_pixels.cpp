// Pixel readback: draw one known rectangle offscreen, read the presented image back and assert the
// centre is opaque red while a corner stays transparent. This is the only test that checks what the
// shaders actually write, not just that a frame was submitted.
#include "visual_ui_internal.hpp"

#include "test_support.hpp"

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

using namespace vu::detail;

static int Run()
{
    setvbuf(stdout, nullptr, _IONBF, 0);

    VulkanContextImpl ctx;
    id layer = MakeMetalLayer();
    if (layer == nil)
    {
        fprintf(stderr, "cannot create the layer\n");
        return 1;
    }

    // Readback needs the drawable to allow a transfer source usage
    ctx.AttachLayer((void*)layer, false);
    ctx.SetDrawableSize(128, 128);
    ctx.SetResolution(128.0f, 128.0f);

    if (!ctx.BeginFrame())
    {
        fprintf(stderr, "frame could not begin\n");
        ReleaseObject(layer);
        return 1;
    }

    const float quad[12] = {32.0f, 32.0f, 96.0f, 32.0f, 96.0f, 96.0f,
                            32.0f, 32.0f, 96.0f, 96.0f, 32.0f, 96.0f};
    UiRect rect{};
    rect.rect_pos = MakeVec2(32.0f, 32.0f);
    rect.rect_size = MakeVec2(64.0f, 64.0f);
    rect.radius = Vec4{};
    rect.color = MakeVec4(1.0f, 0.0f, 0.0f, 1.0f);
    ctx.DrawShape(quad, rect);

    const std::vector<unsigned char> pixels = ctx.EndFrameAndReadPixels();
    ReleaseObject(layer);

    const std::size_t expected_size = 128u * 128u * 4u;
    if (pixels.size() != expected_size)
    {
        fprintf(stderr, "readback size %zu, expected %zu\n", pixels.size(), expected_size);
        return 1;
    }

    bool ok = true;
    // The centre of the red rectangle: opaque red in BGRA order
    ok = CheckPixel(pixels, 128, 64, 64, 0, 0, 255, 255) && ok;
    // A corner the render pass cleared: fully transparent
    ok = CheckPixel(pixels, 128, 4, 4, 0, 0, 0, 0) && ok;

    if (!ok)
    {
        fprintf(stderr, "pixel readback check(s) failed\n");
        return 1;
    }

    printf("pixel checks passed\n");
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
        fprintf(stderr, "pixel check aborted: %s\n", e.what());
        return 1;
    }
}
