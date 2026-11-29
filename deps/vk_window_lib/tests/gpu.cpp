#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <exception>
#include <stdexcept>
#include <vector>

#include <vk_window_lib/application.hpp>
#include <vk_window_lib/color_palette.hpp>

#include "vulkan_test_hooks.hpp"
#include "vulkan_validation.hpp"

namespace
{
using namespace vk_window_lib;

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

std::uint8_t ChannelAt(const std::vector<std::uint8_t>& pixels, int width, int x, int y, int channel)
{
    return pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4 +
                  static_cast<std::size_t>(channel)];
}

std::array<std::uint8_t, 4> Sample(const std::vector<std::uint8_t>& pixels, int width, float logical_x, float logical_y, float scale)
{
    const int x = static_cast<int>(logical_x * scale);
    const int y = static_cast<int>(logical_y * scale);
    return {ChannelAt(pixels, width, x, y, 0), ChannelAt(pixels, width, x, y, 1), ChannelAt(pixels, width, x, y, 2),
            ChannelAt(pixels, width, x, y, 3)};
}

void RequireColor(const std::array<std::uint8_t, 4>& color, int red, int green, int blue, const char* message)
{
    Require(std::abs(int(color[0]) - red) < 30 && std::abs(int(color[1]) - green) < 30 && std::abs(int(color[2]) - blue) < 30, message);
}

void PumpAndDraw(Window& window, const Texture& texture, Rect destination, bool nearest = false, Color tint = {1, 1, 1, 1})
{
    WindowEvent event;
    while (window.PollEvent(event))
    {
    }
    Require(window.Redraw(color_white), "The test window should be presentable");
    window.DrawTexture(destination, texture, 0.0f, nearest, tint);
    window.Present();
}
}

int main()
{
    try
    {
        Application application;
        auto first = std::make_unique<Window>(WindowOptions{.width = 96, .height = 96, .title = "gpu-tests"});
        Window& window = *first;
        WindowEvent event;
        while (window.PollEvent(event))
        {
        }
        Require(window.Redraw(color_white), "The test window should be presentable");
        window.DrawRect({8, 8, 20, 20}, color_red);
        window.Present();

        const float scale = window.GetDisplayScale();
        const auto size = window.GetPixelSize();
        const auto frame = window.ReadPixels({0, 0, size.width, size.height});
        Require(frame.size() == static_cast<std::size_t>(size.width) * static_cast<std::size_t>(size.height) * 4,
                "ReadPixels should return RGBA8 pixels");
        RequireColor(Sample(frame, size.width, 20, 20, scale), 255, 0, 0, "A red rectangle should be visible");
        RequireColor(Sample(frame, size.width, 60, 60, scale), 255, 255, 255, "The background should be white");

        const std::vector<std::uint8_t> quadrants{255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255};
        Texture quadrants_texture = window.CreateTexture({2, 2}, quadrants);
        PumpAndDraw(window, quadrants_texture, {10, 40, 40, 40}, true);
        const auto nearest_frame = window.ReadPixels({0, 0, size.width, size.height});
        RequireColor(Sample(nearest_frame, size.width, 20, 50, scale), 255, 0, 0, "Nearest sampling should keep the top-left texel");
        RequireColor(Sample(nearest_frame, size.width, 40, 50, scale), 0, 255, 0, "Nearest sampling should keep the top-right texel");
        RequireColor(Sample(nearest_frame, size.width, 20, 70, scale), 0, 0, 255, "Nearest sampling should keep the bottom-left texel");
        RequireColor(Sample(nearest_frame, size.width, 40, 70, scale), 255, 255, 255, "Nearest sampling should keep the bottom-right texel");

        Texture tint_texture = window.CreateTexture({1, 1}, std::vector<std::uint8_t>{255, 255, 255, 255});
        PumpAndDraw(window, tint_texture, {60, 10, 20, 20}, false, MakeColor(0.0f, 1.0f, 0.0f, 1.0f));
        const auto tint_frame = window.ReadPixels({0, 0, size.width, size.height});
        RequireColor(Sample(tint_frame, size.width, 70, 20, scale), 0, 255, 0, "Tint should multiply the texture color");

        Texture update_texture = window.CreateTexture({4, 4}, std::vector<std::uint8_t>(64, 255));
        PumpAndDraw(window, update_texture, {60, 10, 20, 20});
        std::vector<std::uint8_t> black_update(16, 0);
        for (std::size_t index = 3; index < black_update.size(); index += 4)
            black_update[index] = 255;
        update_texture.Update({1, 1, 2, 2}, black_update);
        PumpAndDraw(window, update_texture, {60, 10, 20, 20});
        const auto update_frame = window.ReadPixels({0, 0, size.width, size.height});
        RequireColor(Sample(update_frame, size.width, 70, 20, scale), 0, 0, 0, "Texture::Update should replace the selected region");

        std::vector<std::uint8_t> checker(64 * 64 * 4);
        for (int y = 0; y < 64; ++y)
        {
            for (int x = 0; x < 64; ++x)
            {
                const auto index = static_cast<std::size_t>(y * 64 + x) * 4;
                const bool light = ((x + y) & 1) == 0;
                checker[index + 0] = 0;
                checker[index + 1] = 0;
                checker[index + 2] = 0;

                if (light)
                {
                    checker[index + 0] = 255;
                    checker[index + 1] = 255;
                    checker[index + 2] = 255;
                }
                checker[index + 3] = 255;
            }
        }
        Texture mip_texture = window.CreateTexture({64, 64}, checker, TextureOptions{.generate_mipmaps = true});
        PumpAndDraw(window, mip_texture, {70, 70, 16, 16});
        const auto mip_frame = window.ReadPixels({0, 0, size.width, size.height});
        RequireColor(Sample(mip_frame, size.width, 78, 78, scale), 188, 188, 188, "Mipmapped minification should produce an intermediate tone");

        const GraphicsDevice device = window.GetGraphicsDevice();
        Window second(WindowOptions{.width = 96, .height = 96, .title = "gpu-tests-2", .device = device});
        PumpAndDraw(second, quadrants_texture, {10, 40, 40, 40}, true);
        RequireColor(Sample(second.ReadPixels({0, 0, second.GetPixelSize().width, second.GetPixelSize().height}), second.GetPixelSize().width, 20, 50,
                            second.GetDisplayScale()),
                     255, 0, 0, "Shared textures should draw in a second window");

        first.reset();
        Require(device.IsUsable(), "The shared device should remain usable after one window is destroyed");
        Window third(WindowOptions{.width = 96, .height = 96, .title = "gpu-tests-3", .device = device});
        Require(third.GetGraphicsDevice().GetGeneration() == device.GetGeneration(), "A late window should reuse the same device generation");
        PumpAndDraw(third, quadrants_texture, {10, 40, 40, 40}, true);
        RequireColor(Sample(third.ReadPixels({0, 0, third.GetPixelSize().width, third.GetPixelSize().height}), third.GetPixelSize().width, 20, 50,
                            third.GetDisplayScale()),
                     255, 0, 0, "Late windows should still use shared textures");

        const std::uint64_t previous_generation = device.GetGeneration();
        DebugMarkDeviceLost(device);
        Require(device.GetStatus() == GraphicsDeviceStatus::Lost, "A lost device should report Lost");
        Require(!device.IsUsable(), "A lost device should not be usable");
        Window recovered(WindowOptions{.width = 96, .height = 96, .title = "gpu-tests-recovered"});
        Require(recovered.GetGraphicsDevice().GetStatus() == GraphicsDeviceStatus::Ready, "A new window should create a healthy replacement device");
        Require(recovered.GetGraphicsDevice().GetGeneration() > previous_generation, "Recovery should create a new device generation");
        WindowEvent recovered_event;
        while (recovered.PollEvent(recovered_event))
        {
        }
        Require(recovered.Redraw(color_white), "The replacement window should be presentable");
        recovered.Present();
        RequireColor(Sample(recovered.ReadPixels({0, 0, recovered.GetPixelSize().width, recovered.GetPixelSize().height}),
                            recovered.GetPixelSize().width, 20, 20, recovered.GetDisplayScale()),
                     255, 255, 255, "The replacement device should be able to draw");

        Require(GetValidationErrorCount() == 0, "The validation layer reported an error");
        std::printf("gpu tests passed\n");
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "gpu test failed: %s\n", error.what());
        return 1;
    }
}
