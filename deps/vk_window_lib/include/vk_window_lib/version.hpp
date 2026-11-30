#pragma once

#include <cstdint>
#include <string_view>

/** @brief Current public API major version. */
#define VK_WINDOW_LIB_VERSION_MAJOR 1
/** @brief Current public API minor version. */
#define VK_WINDOW_LIB_VERSION_MINOR 0
/** @brief Current public API patch version. */
#define VK_WINDOW_LIB_VERSION_PATCH 4
/** @brief Marks a public interface scheduled for removal in the next major or minor version. */
#define VK_WINDOW_LIB_DEPRECATED(message) [[deprecated(message)]]

#define VK_WINDOW_LIB_VERSION_STRINGIFY_IMPL(value) #value
#define VK_WINDOW_LIB_VERSION_STRINGIFY(value) VK_WINDOW_LIB_VERSION_STRINGIFY_IMPL(value)

namespace vk_window_lib
{
/** @brief Compile-time version number encoded as major * 10000 + minor * 100 + patch. */
inline constexpr std::uint32_t kVersion = VK_WINDOW_LIB_VERSION_MAJOR * 10000 + VK_WINDOW_LIB_VERSION_MINOR * 100 + VK_WINDOW_LIB_VERSION_PATCH;
/** @brief Human-readable version string derived from the version macros above. */
inline constexpr std::string_view kVersionString = VK_WINDOW_LIB_VERSION_STRINGIFY(VK_WINDOW_LIB_VERSION_MAJOR) "." VK_WINDOW_LIB_VERSION_STRINGIFY(
    VK_WINDOW_LIB_VERSION_MINOR) "." VK_WINDOW_LIB_VERSION_STRINGIFY(VK_WINDOW_LIB_VERSION_PATCH);
}

#undef VK_WINDOW_LIB_VERSION_STRINGIFY
#undef VK_WINDOW_LIB_VERSION_STRINGIFY_IMPL
