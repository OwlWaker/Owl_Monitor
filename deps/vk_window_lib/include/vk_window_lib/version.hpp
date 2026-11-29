#pragma once

#include <cstdint>
#include <string_view>

/** @brief Current public API major version. */
#define VK_WINDOW_LIB_VERSION_MAJOR 1
/** @brief Current public API minor version. */
#define VK_WINDOW_LIB_VERSION_MINOR 0
/** @brief Current public API patch version. */
#define VK_WINDOW_LIB_VERSION_PATCH 0
/** @brief Marks a public interface scheduled for removal in the next major or minor version. */
#define VK_WINDOW_LIB_DEPRECATED(message) [[deprecated(message)]]

namespace vk_window_lib
{
/** @brief Compile-time version number encoded as major * 10000 + minor * 100 + patch. */
inline constexpr std::uint32_t kVersion = VK_WINDOW_LIB_VERSION_MAJOR * 10000 + VK_WINDOW_LIB_VERSION_MINOR * 100 + VK_WINDOW_LIB_VERSION_PATCH;
/** @brief Human-readable version string. */
inline constexpr std::string_view kVersionString = "1.0.0";
}
