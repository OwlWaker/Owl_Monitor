#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include <vk_window_lib/types.hpp>

struct CGImage;

namespace vk_window_lib
{
/** @brief Decoded CPU image with tightly packed RGBA8 pixels. */
struct DecodedImage
{
    /** @brief Pixel dimensions of the image. */
    PixelSize size;
    /** @brief Straight-alpha RGBA8 pixels with the origin at the top-left. */
    std::vector<std::uint8_t> rgba8;
};

/** @brief Decodes an image file with the system ImageIO. @exception Error The file cannot be read or decoded. */
DecodedImage LoadImageFile(std::string_view path);

/** @brief Resizes a borrowed Core Graphics image and converts it to straight sRGB RGBA8. */
std::vector<std::uint8_t> DecodeNativeImage(CGImage* image, PixelSize size);
}
