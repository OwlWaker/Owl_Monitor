// Run several frames offscreen: no window and no application, the context is just handed a bare
// CAMetalLayer That is what really exercises the multi buffer path: acquiring a swapchain image per
// frame, committing without waiting for the GPU, waiting for older frames before rewriting atlas
// texels, and rotating the resident and overflow vertex buffers
#include "visual_ui_internal.hpp"

#include "test_support.hpp"

#include <cstdio>
#include <memory>
#include <vector>

using namespace vu::detail;

static int Run()
{
    // Make progress land immediately, so a timeout still shows how far it got
    setvbuf(stdout, nullptr, _IONBF, 0);

    VulkanContextImpl ctx;

    // A bare CAMetalLayer stands in for the window: AttachLayer builds the surface and owns it
    id layer = MakeMetalLayer();
    if (layer == nil)
    {
        fprintf(stderr, "cannot create the layer\n");
        return 1;
    }
    ctx.AttachLayer((void*)layer);

    ctx.SetDrawableSize(256, 256);
    ctx.SetResolution(256.0f, 256.0f);

    // A texture rewritten every frame, standing in for the glyph atlas, forcing the "wait for the
    // committed frames before the texels are rewritten" path; it owns the Vulkan objects and
    // releases them when it goes out of scope
    std::unique_ptr<AtlasTexture> texture = ctx.CreateTextureR8(64, 64);
    std::vector<unsigned char> texels(64 * 64, 128);

    // An upload rectangle outside the atlas must fail instead of overrunning the staging buffer
    bool bounds_threw = false;
    try
    {
        ctx.UpdateTextureR8(texture.get(), 60, 60, 8, 8, texels.data());
    }
    catch (const vu::Error&)
    {
        bounds_threw = true;
    }
    if (!bounds_threw)
    {
        fprintf(stderr, "out-of-bounds texture upload was accepted\n");
        return 1;
    }

    // A vertex stream larger than the 64 KiB initial buffer, forcing growth and the retired-buffer path
    std::vector<float> verts(6000 * 4, 0.0f);
    for (int i = 0; i < 6000; ++i)
    {
        verts[i * 4 + 0] = (float)(i % 20) * 10.0f;
        verts[i * 4 + 1] = (float)(i / 20) * 10.0f;
    }

    UiText text{};
    text.text_color = MakeVec4(1.0f, 1.0f, 1.0f, 1.0f);

    const int kFrames = 12;
    int drawn = 0;
    for (int f = 0; f < kFrames; ++f)
    {
        if (f == 3)
        {
            // Force a swapchain recreation on the next BeginFrame
            ctx.SetDrawableSize(320, 240);
            ctx.SetResolution(320.0f, 240.0f);
        }

        if (!ctx.BeginFrame())
        {
            fprintf(stderr, "frame %d could not begin\n", f);
            return 1;
        }

        if (f == 0)
        {
            // A second BeginFrame while the first is still active must be rejected
            bool reentry_threw = false;
            try
            {
                ctx.BeginFrame();
            }
            catch (const vu::Error&)
            {
                reentry_threw = true;
            }
            if (!reentry_threw)
            {
                fprintf(stderr, "nested BeginFrame was accepted\n");
                return 1;
            }

            // AbortFrame must leave the context able to start a fresh frame
            ctx.AbortFrame();
            if (!ctx.BeginFrame())
            {
                fprintf(stderr, "frame 0 could not begin after AbortFrame\n");
                return 1;
            }
        }

        ctx.UpdateTextureR8(texture.get(), 0, 0, 64, 64, texels.data());

        float quad[12] = {8.0f, 8.0f, 248.0f, 8.0f,   248.0f, 248.0f,
                          8.0f, 8.0f, 248.0f, 248.0f, 8.0f,   248.0f};
        UiRect rect{};
        rect.rect_pos = MakeVec2(8.0f, 8.0f);
        rect.rect_size = MakeVec2(240.0f, 240.0f);
        rect.radius = MakeVec4(12.0f, 12.0f, 12.0f, 12.0f);
        rect.color = MakeVec4(0.3f, 0.6f, 1.0f, 1.0f);
        ctx.DrawShape(quad, rect);

        ctx.DrawFont(verts.data(), (int)(verts.size() / 4), texture.get(), text);
        ctx.EndFrame();
        ++drawn;
        printf("frame %d done\n", f);
    }

    printf("%d frames submitted offscreen\n", drawn);

    // More atlases than one descriptor pool holds: the pool has to grow instead of failing
    {
        std::vector<std::unique_ptr<AtlasTexture>> atlases;
        for (int i = 0; i < 300; ++i)
            atlases.push_back(ctx.CreateTextureR8(8, 8));
        printf("descriptor pool growth: %zu textures\n", atlases.size());
    }

    // The texture goes out of scope here and releases its Vulkan objects on its own
    texture.reset();
    ReleaseObject(layer);
    printf("clean shutdown after %d frames\n", drawn);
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
        fprintf(stderr, "offscreen frames aborted: %s\n", e.what());
        return 1;
    }
}
