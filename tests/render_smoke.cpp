#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "owl_monitor.hpp"

static int Fail(const char* message)
{
    std::fprintf(stderr, "FAIL: %s\n", message);
    return 1;
}

static void Capture(vk_window_lib::Window& window, const std::string& path)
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

        const double start = vk_window_lib::Application::Now();
        task_manager.Update(start + 1.1);

        window.Show();
        application.PollEvents();
        application.WaitEvents(0.05);
        application.PollEvents();

        using vk_window_lib::Key;
        using vk_window_lib::Point;
        using vk_window_lib::WindowEventType;
        auto draw = [&] { return task_manager.DrawFrame() && !window.NeedsPresentationRetry(); };
        auto click = [&](Point position) { task_manager.HandleEvent({.type = WindowEventType::MousePress, .position = position}); };
        auto read_canvas = [&] {
            const auto pixels = window.GetPixelSize();
            return window.ReadPixels(vk_window_lib::PixelRegion{0, 0, pixels.width, pixels.height});
        };

        const char* capture_prefix = std::getenv("OWL_RENDER_CAPTURE");
        auto capture = [&](int page) {
            if (capture_prefix) Capture(window, std::string(capture_prefix) + "-" + std::to_string(page) + ".ppm");
        };

        task_manager.HandleEvent({.type = WindowEventType::PointerLeave});
        if (!draw()) return Fail("the overview frame did not submit");
        capture(0);

        const auto stats = window.GetRenderStats();
        if (!draw() || window.GetRenderStats().presentation_copy_pixels != stats.presentation_copy_pixels)
        {
            return Fail("an unchanged scene was presented again");
        }

        UiLayout layout;
        layout.Compute(size.width, size.height);
        if (!layout.compact_nav && !window.IsFontCached(Tr("性能", "Performance"), 14)) return Fail("sidebar text was not cached");

        const RectF& item = layout.nav[1];
        task_manager.HandleEvent({.type = WindowEventType::PointerMove, .position = {item.GetCenterX(), item.GetCenterY()}});
        if (!draw() || window.GetRenderStats().presentation_copy_pixels == stats.presentation_copy_pixels)
        {
            return Fail("the sidebar hover did not present");
        }
        const auto partial = read_canvas();
        task_manager.RequestFullRedraw();
        if (!draw() || read_canvas() != partial) return Fail("the hover differs between partial and full rendering");

        for (int page = 1; page < kNavCount; ++page)
        {
            const RectF& nav = layout.nav[page];
            click({nav.GetCenterX(), nav.GetCenterY()});
            task_manager.HandleEvent({.type = WindowEventType::PointerLeave});
            task_manager.Update(start + 1.1 + page);
            if (!draw()) return Fail("a page frame did not submit");
            capture(page);

            if (page == 1)
            {
                const Point search{layout.top_search.GetCenterX(), layout.top_search.GetCenterY()};
                const auto empty = read_canvas();
                click(search);
                task_manager.HandleEvent({.type = WindowEventType::KeyPress, .key = Key::Enter});
                if (!draw() || read_canvas() != empty) return Fail("focus and Enter changed the empty search");

                click(search);
                task_manager.HandleEvent({.type = WindowEventType::TextInput, .codepoint = U'Z'});
                task_manager.HandleEvent({.type = WindowEventType::KeyPress, .key = Key::Enter});
                if (!draw() || read_canvas() == empty) return Fail("text was lost after focusing search in the same event round");

                const auto filtered = read_canvas();
                task_manager.RequestFullRedraw();
                if (!draw() || read_canvas() != filtered) return Fail("the filtered process list differs between partial and full rendering");

                click(search);
                task_manager.HandleEvent({.type = WindowEventType::KeyPress, .key = Key::Escape});
                if (!draw() || read_canvas() != empty) return Fail("Escape did not restore the unfiltered process list");
            }
            else if (page == 2)
            {
                constexpr float row_height = 42.0f;
                const float card_height = kCardTitleH + 2.0f * (kCardPadY + row_height);
                const float cards_top = layout.content.y + kPagePadY + kPageTitleH;
                const float card_left = layout.content.x + kPagePadX;
                const float card_width = std::min(layout.content.w - 2.0f * kPagePadX, kMaxCardW);
                const float glass_y = cards_top + 2.0f * (card_height + kCardGap) + kCardPadY + kCardTitleH + 1.5f * row_height;
                click({card_left + card_width - kCardPadX - 20.0f, glass_y});
                if (window.GetBackdrop().material != vk_window_lib::BackdropMaterial::None || !draw())
                {
                    return Fail("the Liquid Glass control did not disable the backdrop");
                }

                click({card_left + card_width * 0.5f, cards_top + 3.0f * (card_height + kCardGap) + 16.0f});
                if (window.GetBackdrop().material != vk_window_lib::BackdropMaterial::Glass || !draw())
                {
                    return Fail("reset did not restore the backdrop");
                }
                task_manager.HandleEvent({.type = WindowEventType::PointerLeave});
                if (!draw()) return Fail("the settings hover did not clear");
            }
        }
        if (!window.IsFontCached(Tr("总计", "Total"), 14)) return Fail("the processes page text was not cached");
        if (!window.IsFontCached(Tr("设置", "Settings"), kPageTitleSize)) return Fail("the settings page title was not cached");
        if (!window.IsFontCached(Tr("关于", "About"), kPageTitleSize)) return Fail("the about page title was not cached");
        if (window.GetRenderStats().recorded_draws == 0) return Fail("the backend recorded no draws");

        window.Resize(800, 600);
        application.PollEvents();
        vk_window_lib::WindowEvent event;
        while (window.PollEvent(event))
        {
            task_manager.HandleEvent(event);
        }
        const auto resized = window.GetSize();
        if (resized.width <= 0 || resized.height <= 0) return Fail("the window has no size after resizing");

        if (!draw()) return Fail("the frame after resizing did not submit");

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
