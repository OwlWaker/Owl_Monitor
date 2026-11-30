#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <cmath>
#include <deque>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "text.hpp"

namespace vk_window_lib
{
/** @brief Releases an owning reference created or explicitly retained by Core Foundation. */
template <typename T> struct CFReleaseObject
{
    void operator()(const T* object) const noexcept
    {
        if (object) CFRelease(object);
    }
};
template <typename T> using CFHandle = std::unique_ptr<const T, CFReleaseObject<T>>;
using FontHandle = CFHandle<__CTFont>;

static bool IsVariationSelector(unsigned int cp)
{
    return (cp >= 0x180b && cp <= 0x180d) || cp == 0x180f || (cp >= 0xfe00 && cp <= 0xfe0f) || (cp >= 0xe0100 && cp <= 0xe01ef);
}

static CFIndex Encode(unsigned int cp, UniChar* text)
{
    if (cp <= 0xffff)
    {
        text[0] = static_cast<UniChar>(cp);
        return 1;
    }
    cp -= 0x10000;
    text[0] = static_cast<UniChar>(0xd800 + (cp >> 10));
    text[1] = static_cast<UniChar>(0xdc00 + (cp & 0x3ff));
    return 2;
}

static CGGlyph Glyph(CTFontRef font, unsigned int cp)
{
    UniChar text[2]{};
    CGGlyph glyphs[2]{};
    const CFIndex length = Encode(cp, text);
    CTFontGetGlyphsForCharacters(font, text, glyphs, length);
    return glyphs[0];
}

static FontHandle LoadFont(std::string_view path)
{
    if (path.empty() || path.find('\0') != std::string_view::npos) return {};

    CFHandle<__CFURL> url(
        CFURLCreateFromFileSystemRepresentation(nullptr, reinterpret_cast<const UInt8*>(path.data()), static_cast<CFIndex>(path.size()), false));

    if (!url) return {};

    CFHandle<__CFArray> descriptors(CTFontManagerCreateFontDescriptorsFromURL(url.get()));

    if (!descriptors || CFArrayGetCount(descriptors.get()) == 0) return {};

    const auto descriptor = static_cast<CTFontDescriptorRef>(CFArrayGetValueAtIndex(descriptors.get(), 0));
    FontHandle probe(CTFontCreateWithFontDescriptor(descriptor, 1000, nullptr));

    if (!probe) return {};

    // Sets the reference size to the em's design units so metrics and shaping share the same scale.
    return FontHandle(CTFontCreateCopyWithAttributes(probe.get(), CTFontGetUnitsPerEm(probe.get()), nullptr, nullptr));
}

struct CoreTextFontSource::Impl
{
    explicit Impl(std::string_view path) : faces_(1)
    {
        if (!path.empty())
        {
            faces_[0].font = LoadFont(path);
        }
        else
        {
            for (const auto candidate :
                 {"/System/Library/Fonts/PingFang.ttc", "/System/Library/Fonts/Hiragino Sans GB.ttc", "/System/Library/Fonts/STHeiti Light.ttc"})
            {
                faces_[0].font = LoadFont(candidate);
                if (faces_[0].font) break;
            }
        }
        if (!faces_[0].font) throw Error("Cannot load font: " + std::string(path));

        faces_[0].height = CTFontGetAscent(faces_[0].font.get()) + CTFontGetDescent(faces_[0].font.get());

        if (!(faces_[0].height > 0)) throw Error("Font has invalid vertical metrics");
    }
    uint8_t FaceForCodepoint(unsigned int cp) const
    {
        if (const auto it = codepoint_faces_.find(cp); it != codepoint_faces_.end()) return it->second;

        uint8_t face = 0;
        if (!Glyph(faces_[0].font.get(), cp))
        {
            UniChar characters[2]{};
            const CFIndex length = Encode(cp, characters);
            CFHandle<__CFString> string(CFStringCreateWithCharacters(nullptr, characters, length));
            FontHandle fallback(CTFontCreateForString(faces_[0].font.get(), string.get(), CFRangeMake(0, length)));

            if (fallback && Glyph(fallback.get(), cp)) face = RegisterFont(fallback.get());
        }
        if (codepoint_faces_.size() >= 8192) codepoint_faces_.erase(codepoint_faces_.begin());

        codepoint_faces_.emplace(cp, face);
        return face;
    }
    LineMetrics GetLineMetrics(int size) const
    {
        const auto& [font, height] = faces_[0];
        const float scale = static_cast<float>(size / height);
        return {static_cast<float>(std::lround(CTFontGetAscent(font.get()))) * scale,
                static_cast<float>(std::lround(CTFontGetDescent(font.get()))) * scale,
                static_cast<float>(std::lround(CTFontGetLeading(font.get()))) * scale};
    }
    TextLayout Shape(std::string_view text, int size) const
    {
        TextLayout result;

        if (text.empty()) return result;

        std::vector<UniChar> characters;
        std::vector<unsigned int> codepoints;
        const char* cursor = text.data();
        const char* end = cursor + text.size();
        while (cursor != end)
        {
            unsigned int cp;
            cursor = DecodeUtf8(cursor, end, &cp);
            UniChar encoded[2]{};
            const auto count = Encode(cp, encoded);
            for (CFIndex i = 0; i < count; ++i)
            {
                characters.push_back(encoded[i]);
                // Maps back to codepoints using the UTF-16 lead unit's position; the second unit of a surrogate pair stays as a sentinel.
                unsigned int codepoint = 0;

                if (i == 0) codepoint = cp;

                codepoints.push_back(codepoint);
            }
        }
        CFHandle<__CFString> string(CFStringCreateWithCharacters(nullptr, characters.data(), static_cast<CFIndex>(characters.size())));
        const void* keys[]{kCTFontAttributeName};
        const void* values[]{faces_[0].font.get()};
        CFHandle<__CFDictionary> attributes(
            CFDictionaryCreate(nullptr, keys, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
        CFHandle<__CFAttributedString> attributed(CFAttributedStringCreate(nullptr, string.get(), attributes.get()));
        CFHandle<__CTLine> line(CTLineCreateWithAttributedString(attributed.get()));

        if (!line) throw Error("Cannot shape text");

        // The whole line uses the primary font's scale so fallback glyphs and spacing keep CoreText's relative layout.
        const float scale = static_cast<float>(size / faces_[0].height);
        result.width = static_cast<float>(CTLineGetTypographicBounds(line.get(), nullptr, nullptr, nullptr)) * scale;
        const auto runs = CTLineGetGlyphRuns(line.get());
        for (CFIndex i = 0; i < CFArrayGetCount(runs); ++i)
        {
            const auto run = static_cast<CTRunRef>(CFArrayGetValueAtIndex(runs, i));
            const auto run_font = static_cast<CTFontRef>(CFDictionaryGetValue(CTRunGetAttributes(run), kCTFontAttributeName));
            const auto face = RegisterFont(run_font);
            const auto count = CTRunGetGlyphCount(run);
            std::vector<CGGlyph> glyphs(count);
            std::vector<CGPoint> positions(count);
            std::vector<CFIndex> indices(count);
            CTRunGetGlyphs(run, CFRangeMake(0, 0), glyphs.data());
            CTRunGetPositions(run, CFRangeMake(0, 0), positions.data());
            CTRunGetStringIndices(run, CFRangeMake(0, 0), indices.data());
            for (CFIndex j = 0; j < count; ++j)
            {
                auto key = GlyphKey::FromShapedGlyph(face, glyphs[j]);
                // Results from the primary font that match the codepoint's original glyph can reuse existing atlas entries.
                if (face == 0 && indices[j] >= 0 && static_cast<std::size_t>(indices[j]) < codepoints.size())
                {
                    const auto cp = codepoints[indices[j]];

                    if (cp != 0 && !IsVariationSelector(cp) && Glyph(faces_[0].font.get(), cp) == glyphs[j]) key = GlyphKey::FromCodepoint(cp);
                }
                result.glyphs.push_back({key, static_cast<float>(positions[j].x) * scale, -static_cast<float>(positions[j].y) * scale});
            }
        }
        return result;
    }
    RasterGlyph Rasterize(GlyphKey key, int size, float shift) const
    {
        const bool shaped = key.IsShaped();

        // Variation selectors only affect shaping, so codepoint-only caches need no bitmap. Glyphs chosen by shaping are rasterized by glyph ID.
        if (!shaped && IsVariationSelector(key.GetCodepoint())) return {};

        uint8_t face = 0;

        if (shaped) face = key.GetFaceIndex();
        else face = FaceForCodepoint(key.GetCodepoint());

        const auto base = faces_[face].font.get();
        // Shaped items scale with the primary font and standalone codepoints with their actual font; the size cache distinguishes both cases.
        const uint64_t size_key = (uint64_t(face) << 33) | (uint64_t(shaped) << 32) | uint32_t(size);
        auto it = sized_fonts_.find(size_key);
        if (it == sized_fonts_.end())
        {
            uint8_t font_slot = face;

            if (shaped) font_slot = 0;

            const float scale = static_cast<float>(size / faces_[font_slot].height);
            FontHandle sized(CTFontCreateCopyWithAttributes(base, CTFontGetSize(base) * scale, nullptr, nullptr));

            if (!sized) throw Error("Cannot size font");

            if (sized_fonts_.size() >= 32)
            {
                sized_fonts_.erase(size_order_.front());
                size_order_.pop_front();
            }
            it = sized_fonts_.emplace(size_key, std::move(sized)).first;
            size_order_.push_back(size_key);
        }
        const auto& font = it->second;

        if (!font) throw Error("Cannot size font");

        CGGlyph glyph = Glyph(font.get(), key.GetCodepoint());

        if (shaped) glyph = static_cast<CGGlyph>(key.GetGlyphId());

        if (!glyph)
        {
            RasterGlyph missing;
            missing.available = false;
            return missing;
        }

        const CGRect bounds = CTFontGetBoundingRectsForGlyphs(font.get(), kCTFontOrientationHorizontal, &glyph, nullptr, 1);

        if (CGRectIsEmpty(bounds)) return {};

        const double x0 = std::floor(CGRectGetMinX(bounds) + shift);
        const double x1 = std::ceil(CGRectGetMaxX(bounds) + shift);
        const double y0 = std::floor(CGRectGetMinY(bounds));
        const double y1 = std::ceil(CGRectGetMaxY(bounds));
        if (!std::isfinite(x0) || !std::isfinite(x1) || !std::isfinite(y0) || !std::isfinite(y1) || x0 < std::numeric_limits<int>::min() ||
            x1 > std::numeric_limits<int>::max() || y0 < -double(std::numeric_limits<int>::max()) || y1 > std::numeric_limits<int>::max() ||
            x1 - x0 > 16384 || y1 - y0 > 16384)
        {
            throw FontUsageError("Glyph bitmap exceeds supported dimensions");
        }
        RasterGlyph result;
        result.offset_x = static_cast<int>(x0);
        // Atlas space starts at the top and counts downward from the baseline, so the negated glyph top bound is used.
        result.offset_y = -static_cast<int>(y1);
        result.width = static_cast<int>(x1 - x0);
        result.height = static_cast<int>(y1 - y0);
        result.pixels.resize(static_cast<std::size_t>(result.width) * result.height);
        // Uses a one-byte-per-pixel alpha image that uploads directly into the R8 glyph atlas.
        std::unique_ptr<CGContext, decltype(&CGContextRelease)> context(
            CGBitmapContextCreate(result.pixels.data(), result.width, result.height, 8, result.width, nullptr, kCGImageAlphaOnly), CGContextRelease);

        if (!context) throw Error("Cannot allocate glyph bitmap context");

        CGContextSetShouldAntialias(context.get(), true);
        CGContextSetShouldSmoothFonts(context.get(), false);
        CGContextSetGrayFillColor(context.get(), 1, 1);
        const CGPoint position{shift - x0, -y0};
        CTFontDrawGlyphs(font.get(), &glyph, &position, 1, context.get());
        return result;
    }

  private:
    uint8_t RegisterFont(CTFontRef font) const
    {
        for (std::size_t i = 0; i < faces_.size(); ++i)
        {
            if (CFEqual(faces_[i].font.get(), font)) return static_cast<uint8_t>(i);
        }
        if (faces_.size() >= 256) throw Error("Too many fallback fonts in one font source");

        FontHandle retained(static_cast<CTFontRef>(CFRetain(font)));
        const double height = CTFontGetAscent(font) + CTFontGetDescent(font);
        faces_.push_back({std::move(retained), height});
        return static_cast<uint8_t>(faces_.size() - 1);
    }
    struct Face
    {
        FontHandle font;
        double height = 0;
    };

    mutable std::vector<Face> faces_;
    mutable std::unordered_map<unsigned int, uint8_t> codepoint_faces_;
    mutable std::unordered_map<uint64_t, FontHandle> sized_fonts_;
    mutable std::deque<uint64_t> size_order_;
};

CoreTextFontSource::CoreTextFontSource(std::string_view path) : impl_(std::make_unique<Impl>(path)) {}

CoreTextFontSource::~CoreTextFontSource() = default;

LineMetrics CoreTextFontSource::GetLineMetrics(int size) const
{
    return impl_->GetLineMetrics(size);
}

RasterGlyph CoreTextFontSource::Rasterize(GlyphKey key, int size, float shift) const
{
    return impl_->Rasterize(key, size, shift);
}

TextLayout CoreTextFontSource::Shape(std::string_view text, int size) const
{
    return impl_->Shape(text, size);
}

}
