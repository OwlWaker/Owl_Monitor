#pragma once

#include <cstddef>
#include <deque>

#include <vk_window_lib/application.hpp>

namespace vk_window_lib
{
/** @brief Stores window events in native notification order and coalesces consecutive high-frequency state events. */
class EventQueue
{
  public:
    /** @brief Constructs a queue of the given capacity; the capacity must be positive. */
    explicit EventQueue(std::size_t capacity = 4096);

    /** @brief Appends an event, or replaces the tail with the latest value when the tail is already the same high-frequency state. */
    void Push(const WindowEvent& event);
    /** @brief Removes the front event; returns false when the queue is empty. */
    bool Pop(WindowEvent& event);
    /** @brief Returns whether the queue is empty. */
    bool Empty() const noexcept;
    /** @brief Returns the number of events currently queued. */
    std::size_t Size() const noexcept;
    /** @brief Returns the queue capacity. */
    std::size_t Capacity() const noexcept;
    /** @brief Returns the number of events dropped because of the capacity limit. */
    std::size_t DroppedCount() const noexcept;

  private:
    std::deque<WindowEvent> events_;
    std::size_t capacity_;
    std::size_t dropped_ = 0;
};
}
