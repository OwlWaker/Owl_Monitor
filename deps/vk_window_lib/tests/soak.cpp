#include <cstdio>
#include <exception>
#include <stdexcept>
#include <vector>

#include <vk_window_lib/application.hpp>
#include <vk_window_lib/color_palette.hpp>

#include "event_queue.hpp"
#include "vulkan/validation.hpp"

namespace
{
using namespace vk_window_lib;

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void TestEventQueueSoak()
{
    EventQueue queue(64);

    for (int index = 0; index < 500000; ++index)
    {
        queue.Push({.type = WindowEventType::KeyPress, .key = Key::A});
        Require(queue.Size() <= queue.Capacity(), "The event queue exceeded its capacity");
        WindowEvent event;
        queue.Pop(event);
    }
    Require(queue.Empty(), "The event queue should drain after the soak loop");
}

void TestWindowSoak()
{
    Application application;
    Window window(WindowOptions{.width = 160, .height = 120, .title = "soak"});
    std::vector<std::uint8_t> pixels(8 * 8 * 4);
    for (std::size_t index = 0; index < pixels.size(); index += 4)
    {
        pixels[index + 0] = static_cast<std::uint8_t>(index % 255);
        pixels[index + 1] = static_cast<std::uint8_t>((index * 3) % 255);
        pixels[index + 2] = static_cast<std::uint8_t>((index * 7) % 255);
        pixels[index + 3] = 255;
    }
    Texture texture = window.CreateTexture({8, 8}, pixels, TextureOptions{.generate_mipmaps = true});

    constexpr int kFrameCount = 180;
    int completed_frames = 0;
    for (int attempt = 0; attempt < kFrameCount * 2 && completed_frames < kFrameCount; ++attempt)
    {
        application.WaitEvents(0.001);
        Require(application.PollEvents(), "The application quit during the window soak");
        WindowEvent event;
        while (window.PollEvent(event))
        {
        }
        if (!window.Redraw(color_white)) continue;

        window.DrawTexture({20, 20, 80, 80}, texture);
        window.Present();

        if (window.NeedsPresentationRetry()) continue;

        if (completed_frames % 20 == 0)
        {
            std::vector<std::uint8_t> update(16, 0);
            for (std::size_t index = 3; index < update.size(); index += 4)
            {
                update[index] = 255;
            }
            texture.Update({1, 1, 2, 2}, update);
        }
        ++completed_frames;
    }

    Require(completed_frames == kFrameCount, "The window soak did not present the required number of frames");
    Require(window.GetDroppedEventCount() == 0, "A drained window should not report dropped events");
}
}

int main()
{
    try
    {
        TestEventQueueSoak();
        TestWindowSoak();
        Require(GetValidationErrorCount() == 0, "The validation layer reported an error");
        std::printf("soak tests passed\n");
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "soak test failed: %s\n", error.what());
        return 1;
    }
}
