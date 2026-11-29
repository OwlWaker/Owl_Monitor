#include "event_queue.hpp"

namespace vk_window_lib
{
static bool CanReplaceBack(WindowEventType type, const WindowEvent& back)
{
    if (back.type != type) return false;

    switch (type)
    {
    case WindowEventType::PointerMove:
    case WindowEventType::Resized:
    case WindowEventType::FramebufferResized:
    case WindowEventType::Moved:
    case WindowEventType::ContentScaleChanged: return true;
    default: return false;
    }
}

EventQueue::EventQueue(std::size_t capacity) : capacity_(capacity)
{
    if (capacity_ == 0) throw UsageError("EventQueue capacity must be positive");
}

void EventQueue::Push(const WindowEvent& event)
{
    if (event.type == WindowEventType::Refresh && !events_.empty() && events_.back().type == WindowEventType::Refresh) return;

    if (event.type == WindowEventType::CloseRequested && !events_.empty() && events_.back().type == WindowEventType::CloseRequested) return;

    if (!events_.empty() && CanReplaceBack(event.type, events_.back()))
    {
        events_.back() = event;
        return;
    }
    if (events_.size() >= capacity_)
    {
        events_.pop_front();
        ++dropped_;
    }
    events_.push_back(event);
}

bool EventQueue::Pop(WindowEvent& event)
{
    if (events_.empty()) return false;

    event = events_.front();
    events_.pop_front();
    return true;
}

bool EventQueue::Empty() const noexcept
{
    return events_.empty();
}

std::size_t EventQueue::Size() const noexcept
{
    return events_.size();
}

std::size_t EventQueue::Capacity() const noexcept
{
    return capacity_;
}

std::size_t EventQueue::DroppedCount() const noexcept
{
    return dropped_;
}
}
