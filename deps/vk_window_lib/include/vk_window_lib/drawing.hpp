#pragma once
#include <cstdint>
#include <string>
#include <vk_window_lib/types.hpp>

namespace vk_window_lib
{
/** @brief Cumulative drawing and presentation statistics for the window, and upload statistics for its shared device.
 * Use the difference between two readings to measure work over an interval. */
struct RenderStats
{
    /** @brief Number of draws actually recorded into the Vulkan command buffer after batching. */
    uint64_t recorded_draws = 0;
    /** @brief Bytes written to the shared device's upload staging area, including alignment padding. */
    uint64_t texture_upload_bytes = 0;
    /** @brief Number of upload batches submitted by the shared device. */
    uint64_t upload_submissions = 0;
    /** @brief Cumulative milliseconds spent waiting on the shared device's upload fences. */
    double upload_wait_ms = 0;
    /** @brief Total pixels covered by recorded canvas-to-swapchain conversions. */
    uint64_t presentation_copy_pixels = 0;
};

/** @brief Vertical extent of visible ink relative to the baseline, positive downward. Both bounds are zero for a blank line. */
struct TextInkBounds
{
    /** @brief Offset of the topmost ink bound relative to the baseline. */
    float top = 0.0f;
    /** @brief Offset of the bottommost ink bound relative to the baseline. */
    float bottom = 0.0f;
};

/** @brief Baseline position and line spacing metrics provided by the font. */
struct LineMetrics
{
    /** @brief Ascent height measured upward from the baseline. */
    float ascent = 0.0f;
    /** @brief Descent distance measured downward from the baseline. */
    float descent = 0.0f;
    /** @brief Additional spacing between adjacent lines beyond ascent and descent. */
    float line_gap = 0.0f;
};

/** @brief Controls how each line's layout width is placed within the horizontal region. */
enum class TextAlign
{
    /** @brief Aligns the left side of each line with the region's left boundary. */
    Left,
    /** @brief Centers each line horizontally within the region. */
    Center,
    /** @brief Aligns the right side of each line with the region's right boundary. */
    Right,
};

/** @brief Controls the budget for the glyph atlas and integer pixel font size caches. */
struct FontConfig
{
    /** @brief Edge length of the single-channel square atlas in pixels, at least 16. */
    int atlas_size = 1024;
    /** @brief Maximum number of atlas pages a single pixel font size may publish, at least one. */
    int max_pages = 4;
    /** @brief Maximum number of pixel font sizes kept at once. When the budget is exceeded, the least recently prepared other size is evicted. */
    int max_size_caches = 8;
};

/** @brief Selects when the font is first loaded from the system or a file. */
enum class FontInitialization
{
    /** @brief Load while initializing the window's drawing resources. */
    Eager,
    /** @brief Load on the first operation that needs font content. */
    Lazy
};

/** @brief Selects the window's font, loading stage, and atlas budget. */
struct FontOptions
{
    /** @brief Font file path. An empty path lets the platform choose by its default candidate order. */
    std::string font_path;
    /** @brief Atlas and font size cache limits applied to this window. */
    FontConfig font_config{};
    /** @brief Chooses loading while constructing drawing resources or on first font access. */
    FontInitialization font_initialization = FontInitialization::Lazy;
};

}
