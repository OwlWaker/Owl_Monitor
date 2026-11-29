#include <cstdio>
#include <exception>
#include <stdexcept>

#include "event_queue.hpp"

namespace
{
using namespace vk_window_lib;

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void TestOrderAndMoveCoalescing()
{
    EventQueue queue;
    queue.Push({.type = WindowEventType::KeyPress, .key = Key::A});
    queue.Push({.type = WindowEventType::PointerMove, .position = {1, 2}});
    queue.Push({.type = WindowEventType::PointerMove, .position = {3, 4}});
    Require(queue.Size() == 2, "Consecutive moves should coalesce");

    WindowEvent event;
    Require(queue.Pop(event), "The key press should be available");
    Require(event.type == WindowEventType::KeyPress && event.key == Key::A, "The first event should be the key press");
    Require(queue.Pop(event), "The move should be available");
    Require(event.type == WindowEventType::PointerMove && event.position.x == 3 && event.position.y == 4, "The latest move should win");
    Require(!queue.Pop(event), "The queue should be empty");
    Require(queue.Empty(), "Empty should match Pop");
}

void TestRefreshAndCloseCoalescing()
{
    EventQueue queue;
    queue.Push({.type = WindowEventType::Refresh});
    queue.Push({.type = WindowEventType::Refresh});
    Require(queue.Size() == 1, "Consecutive refresh events should coalesce");

    queue.Push({.type = WindowEventType::CloseRequested});
    queue.Push({.type = WindowEventType::CloseRequested});
    Require(queue.Size() == 2, "Consecutive close requests should coalesce");
}

void TestStateCoalescing()
{
    EventQueue queue;
    queue.Push({.type = WindowEventType::Resized, .size = {100, 50}});
    queue.Push({.type = WindowEventType::Resized, .size = {200, 80}});
    Require(queue.Size() == 1, "Resize events should coalesce");

    queue.Push({.type = WindowEventType::FramebufferResized, .pixel_size = {400, 160}});
    queue.Push({.type = WindowEventType::FramebufferResized, .pixel_size = {800, 320}});
    queue.Push({.type = WindowEventType::Moved, .window_position = {1, 2}});
    queue.Push({.type = WindowEventType::Moved, .window_position = {3, 4}});
    queue.Push({.type = WindowEventType::ContentScaleChanged, .content_scale = {1, 1}});
    queue.Push({.type = WindowEventType::ContentScaleChanged, .content_scale = {2, 2}});
    Require(queue.Size() == 4, "Each state event type should coalesce independently");

    WindowEvent event;
    Require(queue.Pop(event) && event.type == WindowEventType::Resized && event.size.width == 200, "The latest resize should win");
    Require(queue.Pop(event) && event.type == WindowEventType::FramebufferResized && event.pixel_size.width == 800,
            "The latest framebuffer size should win");
    Require(queue.Pop(event) && event.type == WindowEventType::Moved && event.window_position.x == 3, "The latest move should win");
    Require(queue.Pop(event) && event.type == WindowEventType::ContentScaleChanged && event.content_scale.x == 2,
            "The latest content scale should win");
}

void TestCapacityDropsOldest()
{
    EventQueue queue(2);
    Require(queue.Capacity() == 2, "The configured capacity should be retained");
    queue.Push({.type = WindowEventType::KeyPress, .key = Key::A});
    queue.Push({.type = WindowEventType::KeyPress, .key = Key::B});
    queue.Push({.type = WindowEventType::KeyPress, .key = Key::C});
    Require(queue.Size() == 2, "The queue should stay within its capacity");
    Require(queue.DroppedCount() == 1, "One oldest event should be dropped");

    WindowEvent event;
    Require(queue.Pop(event) && event.key == Key::B, "The oldest retained event should be B");
    Require(queue.Pop(event) && event.key == Key::C, "The newest event should be retained");

    bool threw = false;
    try
    {
        EventQueue invalid(0);
    }
    catch (const UsageError&)
    {
        threw = true;
    }
    Require(threw, "A zero-capacity queue should be rejected");
}

void TestInterleavedEventsRemainOrdered()
{
    EventQueue queue;
    queue.Push({.type = WindowEventType::Resized, .size = {100, 50}});
    queue.Push({.type = WindowEventType::KeyPress, .key = Key::B});
    queue.Push({.type = WindowEventType::Resized, .size = {200, 80}});
    queue.Push({.type = WindowEventType::Scroll, .scroll = {1, 2}});
    queue.Push({.type = WindowEventType::Scroll, .scroll = {3, 4}});
    Require(queue.Size() == 5, "Non-adjacent state events should not be merged");

    WindowEvent event;
    Require(queue.Pop(event) && event.type == WindowEventType::Resized && event.size.width == 100, "Order should be preserved");
    Require(queue.Pop(event) && event.type == WindowEventType::KeyPress, "Order should be preserved");
    Require(queue.Pop(event) && event.type == WindowEventType::Resized && event.size.width == 200, "Order should be preserved");
    Require(queue.Pop(event) && event.scroll.x == 1, "Scroll events should not coalesce");
    Require(queue.Pop(event) && event.scroll.x == 3, "Scroll events should not coalesce");
}
}

int main()
{
    try
    {
        TestOrderAndMoveCoalescing();
        TestRefreshAndCloseCoalescing();
        TestStateCoalescing();
        TestCapacityDropsOldest();
        TestInterleavedEventsRemainOrdered();
        std::printf("event queue tests passed\n");
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "event queue test failed: %s\n", error.what());
        return 1;
    }
}
