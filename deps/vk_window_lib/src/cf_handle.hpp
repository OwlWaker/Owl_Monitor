#pragma once

#include <memory>

#include <CoreFoundation/CoreFoundation.h>

namespace vk_window_lib
{
template <typename T> struct CFReleaseObject
{
    void operator()(const T* object) const noexcept
    {
        CFRelease(object);
    }
};

template <typename T> using CFHandle = std::unique_ptr<const T, CFReleaseObject<T>>;
}
