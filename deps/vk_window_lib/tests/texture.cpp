#include <cstdio>
#include <exception>
#include <stdexcept>
#include <utility>

#include <vk_window_lib/texture.hpp>

namespace
{
using namespace vk_window_lib;

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void TestEmptyTexture()
{
    Texture texture;
    Require(!texture.IsValid(), "A default texture should be invalid");
    Require(!texture, "A default texture should be falsy");
    Require(texture.GetSize().width == 0 && texture.GetSize().height == 0, "An empty texture should report zero size");
    Require(!texture.GetDevice().IsValid(), "An empty texture should not expose a device");

    bool threw = false;
    try
    {
        texture.Update({0, 0, 1, 1}, {});
    }
    catch (const UsageError&)
    {
        threw = true;
    }
    Require(threw, "Updating an empty texture should throw UsageError");
}

void TestEmptyDevice()
{
    GraphicsDevice device;
    Require(!device.IsValid(), "A default device should be invalid");
    Require(!device.IsUsable(), "A default device should not be usable");
    Require(device.GetGeneration() == 0, "A default device should report generation zero");
    Require(device.GetStatus() == GraphicsDeviceStatus::Unavailable, "A default device should be unavailable");
    Require(!device.IsSameDevice(GraphicsDevice{}), "Two empty devices should not be the same device");
    Require(!device.CanUse(Texture{}), "An empty device should not accept a texture");
}

void TestEmptyLoadTask()
{
    TextureLoadTask task;
    Require(!task.IsValid(), "A default load task should be invalid");
    Require(!task.IsReady(), "A default load task should not be ready");
    Require(!task.TryTake(GraphicsDevice{}), "An empty load task should not produce a texture");

    bool threw = false;
    try
    {
        task.Wait(GraphicsDevice{});
    }
    catch (const UsageError&)
    {
        threw = true;
    }
    Require(threw, "Waiting on an empty load task should throw UsageError");

    TextureLoadTask moved = std::move(task);
    Require(!moved.IsValid(), "Moving an empty task should preserve its empty state");
}
}

int main()
{
    try
    {
        TestEmptyTexture();
        TestEmptyDevice();
        TestEmptyLoadTask();
        std::printf("texture tests passed\n");
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "texture test failed: %s\n", error.what());
        return 1;
    }
}
