#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "owl_monitor.hpp"

namespace
{
int Fail(const char* message)
{
    std::fprintf(stderr, "FAIL: %s\n", message);
    return 1;
}

void Capture(vk_window_lib::Window& window, const std::string& path)
{
    const vk_window_lib::PixelSize size = window.GetPixelSize();
    if (size.width <= 0 || size.height <= 0) return;
    const std::vector<std::uint8_t> pixels = window.ReadPixels(vk_window_lib::PixelRegion{0, 0, size.width, size.height});
    std::FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) return;
    std::fprintf(file, "P6\n%d %d\n255\n", size.width, size.height);
    for (std::size_t i = 0; i + 3 < pixels.size(); i += 4)
    {
        std::fwrite(&pixels[i], 1, 3, file);
    }
    std::fclose(file);
}
}

int main()
{
    try
    {
        vk_window_lib::Application application;
        auto options = CreateWindowOptions();
        options.title = "Owl Monitor Render Test";
        vk_window_lib::Window window(options);
        if (window.GetBackdrop().material != vk_window_lib::BackdropMaterial::Glass) return Fail("Liquid Glass was not enabled");
        TaskManager task_manager(window);

        const auto size = window.GetSize();
        task_manager.Resize(size);
        if (window.GetTitlebarRegion().w <= 0.0f) return Fail("the titlebar drag region was not configured");

        const input::KeyEvents no_keys;
        task_manager.Update(0.0, no_keys, 1.1f);

        window.Show();
        application.PollEvents();
        application.WaitEvents(0.05);
        application.PollEvents();

        auto draw = [&](UiFrame ui) { return task_manager.DrawFrame(ui) && !window.NeedsPresentationRetry(); };

        const char* capture_prefix = std::getenv("OWL_RENDER_CAPTURE");
        auto capture = [&](int page) {
            if (capture_prefix) Capture(window, std::string(capture_prefix) + "-" + std::to_string(page) + ".ppm");
        };

        const UiFrame idle{-1000.0f, -1000.0f, false};
        if (!draw(idle)) return Fail("the overview frame did not submit");
        capture(0);

        UiLayout layout;
        layout.Compute(size.width, size.height);
        if (!layout.compact_nav && !window.IsFontCached(sys::Tr("性能", "Performance"), 14)) return Fail("sidebar text was not cached");

        for (int page = 1; page < kNavCount; ++page)
        {
            const RectF& nav = layout.nav[page];
            const UiFrame click{nav.GetCenterX(), nav.GetCenterY(), true};
            if (!draw(click)) return Fail("a sidebar click frame did not submit");

            task_manager.Update(0.0, no_keys, 1.0f);
            if (!draw(idle)) return Fail("a page frame did not submit");
            capture(page);
        }
        if (!window.IsFontCached(sys::Tr("总计", "Total"), 14)) return Fail("the processes page text was not cached");
        if (!window.IsFontCached(sys::Tr("设置", "Settings"), kPageTitleSize)) return Fail("the settings page title was not cached");
        if (!window.IsFontCached(sys::Tr("关于", "About"), kPageTitleSize)) return Fail("the about page title was not cached");
        if (window.GetRenderStats().recorded_draws == 0) return Fail("the backend recorded no draws");

        window.Resize(800, 600);
        application.PollEvents();
        while (window.PollEvent())
        {
        }
        const auto resized = window.GetSize();
        if (resized.width <= 0 || resized.height <= 0) return Fail("the window has no size after resizing");

        task_manager.Resize(resized);
        if (!draw(idle)) return Fail("the frame after resizing did not submit");

        const std::vector<std::uint8_t> pixels = window.ReadPixels(vk_window_lib::PixelRegion{0, 0, 8, 8});
        if (pixels.size() != 8u * 8u * 4u) return Fail("ReadPixels returned an unexpected byte count");

        for (std::size_t i = 0; i < pixels.size(); i += 4)
        {
            if (pixels[i + 3] == 0 || pixels[i + 3] == 255) return Fail("the title bar tint does not reveal the glass backdrop");
        }

        std::printf("OK (%.0fx%.0f window, title bar tint alpha %d)\n", resized.width, resized.height, pixels[3]);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "FAIL: %s\n", error.what());
        return 1;
    }
}
