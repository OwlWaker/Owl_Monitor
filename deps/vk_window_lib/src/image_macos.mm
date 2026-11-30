#include <algorithm>
#include <climits>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>

#include "image.hpp"

namespace vk_window_lib
{
static void Unpremultiply(std::uint8_t* pixels, std::size_t count)
{
    for (std::size_t i = 0; i < count; i += 4)
    {
        const std::uint32_t alpha = pixels[i + 3];

        if (alpha == 0)
        {
            pixels[i] = 0;
            pixels[i + 1] = 0;
            pixels[i + 2] = 0;
            continue;
        }
        if (alpha == 255) continue;

        for (std::size_t channel = 0; channel < 3; ++channel)
        {
            const std::uint32_t premultiplied = pixels[i + channel];
            std::uint32_t straight = (premultiplied * 255 + alpha / 2) / alpha;

            if (straight > 255) straight = 255;

            pixels[i + channel] = static_cast<std::uint8_t>(straight);
        }
    }
}

static void ApplyOrientation(std::vector<std::uint8_t>& pixels, std::size_t& width, std::size_t& height, int orientation)
{
    if (orientation < 2 || orientation > 8) return;

    const bool swaps_axes = orientation >= 5;
    std::size_t destination_width = width;
    std::size_t destination_height = height;

    if (swaps_axes)
    {
        destination_width = height;
        destination_height = width;
    }
    std::vector<std::uint8_t> rotated(pixels.size());

    for (std::size_t y = 0; y < destination_height; ++y)
    {
        for (std::size_t x = 0; x < destination_width; ++x)
        {
            std::size_t source_x = x;
            std::size_t source_y = y;

            switch (orientation)
            {
            case 2: source_x = width - 1 - x; break;
            case 3:
                source_x = width - 1 - x;
                source_y = height - 1 - y;
                break;
            case 4: source_y = height - 1 - y; break;
            case 5:
                source_x = y;
                source_y = x;
                break;
            case 6:
                source_x = y;
                source_y = height - 1 - x;
                break;
            case 7:
                source_x = width - 1 - y;
                source_y = height - 1 - x;
                break;
            case 8:
                source_x = width - 1 - y;
                source_y = x;
                break;
            default: break;
            }

            const std::size_t destination_index = (y * destination_width + x) * 4;
            const std::size_t source_index = (source_y * width + source_x) * 4;

            std::copy_n(pixels.begin() + static_cast<std::ptrdiff_t>(source_index), 4,
                        rotated.begin() + static_cast<std::ptrdiff_t>(destination_index));
        }
    }
    pixels = std::move(rotated);
    width = destination_width;
    height = destination_height;
}

DecodedImage LoadImageFile(std::string_view path)
{
    if (path.empty() || path.find('\0') != std::string_view::npos) throw Error("Image path must not be empty or contain NUL");

    @autoreleasepool
    {
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, reinterpret_cast<const UInt8*>(path.data()),
                                                               static_cast<CFIndex>(path.size()), false);

        if (!url) throw Error("Cannot create an image URL");

        CGImageSourceRef source = CGImageSourceCreateWithURL(url, nullptr);
        CFRelease(url);

        if (!source) throw Error("Cannot open the image file: " + std::string(path));

        std::unique_ptr<CGImage, decltype(&CGImageRelease)> image(CGImageSourceCreateImageAtIndex(source, 0, nullptr), CGImageRelease);
        int orientation = 1;
        CFDictionaryRef properties = CGImageSourceCopyPropertiesAtIndex(source, 0, nullptr);

        if (properties)
        {
            CFNumberRef number = static_cast<CFNumberRef>(CFDictionaryGetValue(properties, kCGImagePropertyOrientation));

            if (number) CFNumberGetValue(number, kCFNumberIntType, &orientation);

            CFRelease(properties);
        }
        CFRelease(source);

        if (!image) throw Error("Cannot decode the image file: " + std::string(path));

        std::size_t width = CGImageGetWidth(image.get());
        std::size_t height = CGImageGetHeight(image.get());

        if (width == 0 || height == 0 || width > static_cast<std::size_t>(INT_MAX) || height > static_cast<std::size_t>(INT_MAX) ||
            width > static_cast<std::size_t>(INT_MAX) / 4 / height)
        {
            throw Error("Image dimensions are not supported");
        }

        std::vector<std::uint8_t> pixels(width * height * 4);
        CGColorSpaceRef color_space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        const CGBitmapInfo bitmap_info = static_cast<CGBitmapInfo>(static_cast<std::uint32_t>(kCGImageAlphaPremultipliedLast) |
                                                                   static_cast<std::uint32_t>(kCGBitmapByteOrder32Big));
        CGContextRef context = CGBitmapContextCreate(pixels.data(), width, height, 8, width * 4, color_space, bitmap_info);
        CGColorSpaceRelease(color_space);

        if (!context) throw Error("Cannot allocate the image bitmap");

        CGContextSetBlendMode(context, kCGBlendModeCopy);
        CGContextDrawImage(context, CGRectMake(0, 0, static_cast<CGFloat>(width), static_cast<CGFloat>(height)), image.get());
        CGContextRelease(context);
        image.reset();
        Unpremultiply(pixels.data(), pixels.size());
        ApplyOrientation(pixels, width, height, orientation);

        return {PixelSize{static_cast<int>(width), static_cast<int>(height)}, std::move(pixels)};
    }
}
}
