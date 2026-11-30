#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_set>
#include <utility>

#include "text.hpp"
#include "vulkan/glyph_atlas.hpp"

namespace vk_window_lib
{
static const GlyphKey kNewlineGlyph = GlyphKey::FromCodepoint('\n');

[[noreturn]] static void ThrowUncachedGlyph(GlyphKey key, int pixel_size)
{
    char message[160];

    if (!key.IsShaped())
    {
        snprintf(message, sizeof(message), "Glyph U+%04X is not pre-cached for font size %d; call CacheText first", key.GetCodepoint(), pixel_size);
    }

    else snprintf(message, sizeof(message), "Shaped glyph is not pre-cached for font size %d; call CacheText with the complete text", pixel_size);

    throw FontUsageError(message);
}

[[noreturn]] static void ThrowUnavailableGlyph(GlyphKey key, int pixel_size)
{
    char message[160];

    if (!key.IsShaped())
    {
        snprintf(message, sizeof(message), "Glyph U+%04X is unavailable in the selected font for size %d", key.GetCodepoint(), pixel_size);
    }

    else snprintf(message, sizeof(message), "Shaped glyph is unavailable in the selected font for size %d", pixel_size);

    throw FontUsageError(message);
}

static std::string_view NextTextLine(std::string_view text, std::size_t& cursor)
{
    const auto start = cursor;
    const auto newline = text.find('\n', start);
    if (newline == std::string_view::npos)
    {
        cursor = text.size();
        return text.substr(start);
    }
    cursor = newline + 1;
    return text.substr(start, newline - start);
}

static void AppendUniqueGlyph(std::vector<GlyphKey>& keys, std::unordered_set<uint64_t>& seen, GlyphKey key)
{
    if (seen.insert(key.ToPhaseIndex(0)).second) keys.push_back(key);
}

struct AtlasCapacityError : Error
{
    using Error::Error;
};

FontRenderer::FontRenderer(VulkanSharedResources& backend, std::string_view path, const FontConfig& config)
    : backend_(backend), source_(path), config_(config)
{
}

const FontRenderer::SizeCache* FontRenderer::FindSize(int pixel_size) const
{
    const auto entry = sizes_.find(pixel_size);

    if (entry == sizes_.end()) return nullptr;

    return &entry->second;
}

const FontRenderer::Glyph* FontRenderer::FindGlyph(const SizeCache* cache, GlyphKey key, int phase)
{
    if (!cache) return nullptr;

    const auto entry = cache->glyphs.find(key.ToPhaseIndex(phase));

    if (entry == cache->glyphs.end()) return nullptr;

    return &entry->second;
}

std::optional<GlyphKey> FontRenderer::FindMissingGlyph(const SizeCache* cache, std::span<const GlyphKey> keys)
{
    for (const auto key : keys)
    {
        for (int phase = 0; phase < kFontSubpixelPhases; ++phase)
        {
            if (!FindGlyph(cache, key, phase)) return key;
        }
    }
    return std::nullopt;
}

std::optional<GlyphKey> FontRenderer::FindMissingNewline(const SizeCache* cache, std::string_view text)
{
    if (text.find('\n') == std::string_view::npos) return std::nullopt;

    return FindMissingGlyph(cache, {&kNewlineGlyph, 1});
}

std::optional<GlyphKey> FontRenderer::FindMissingTextGlyph(const SizeCache* cache, std::string_view text, int pixel_size)
{
    if (const auto missing = FindMissingNewline(cache, text)) return missing;

    for (std::size_t cursor = 0; cursor < text.size();)
    {
        const auto line = NextTextLine(text, cursor);

        if (line.empty()) continue;

        const auto layout = GetLayout(line, pixel_size);
        const auto missing = FindMissingGlyph(cache, layout->GetRequiredGlyphs(line));

        if (missing) return missing;
    }
    return std::nullopt;
}

bool FontRenderer::IsFontCached(std::string_view text, int pixel_size)
{
    if (text.empty()) return true;

    const auto* cache = FindSize(pixel_size);
    return cache && !FindMissingTextGlyph(cache, text, pixel_size);
}

std::vector<std::shared_ptr<const TextLayout>> FontRenderer::GetCachedLineLayouts(std::string_view text, int pixel_size)
{
    const auto* cache = FindSize(pixel_size);

    if (const auto missing = FindMissingNewline(cache, text)) ThrowUncachedGlyph(*missing, pixel_size);

    std::vector<std::shared_ptr<const TextLayout>> lines;
    for (std::size_t cursor = 0; cursor < text.size();)
    {
        const auto line = NextTextLine(text, cursor);
        if (line.empty())
        {
            lines.emplace_back();
            continue;
        }

        auto layout = GetLayout(line, pixel_size);
        const auto missing = FindMissingGlyph(cache, layout->GetRequiredGlyphs(line));

        if (missing) ThrowUncachedGlyph(*missing, pixel_size);

        lines.push_back(std::move(layout));
    }
    return lines;
}

void FontRenderer::CacheText(std::string_view text, int pixel_size)
{
    if (text.empty()) return;

    const auto existing = sizes_.find(pixel_size);
    if (existing != sizes_.end() && !FindMissingTextGlyph(&existing->second, text, pixel_size))
    {
        existing->second.last_use = ++use_stamp_;
        return;
    }

    // A rebuild needs every key in the request, including glyphs that already hit the current atlas.
    std::vector<GlyphKey> keys;
    {
        std::unordered_set<uint64_t> seen;

        if (text.find('\n') != std::string_view::npos) AppendUniqueGlyph(keys, seen, kNewlineGlyph);

        for (std::size_t cursor = 0; cursor < text.size();)
        {
            const auto line = NextTextLine(text, cursor);

            if (line.empty()) continue;

            const auto layout = GetLayout(line, pixel_size);
            for (const auto key : layout->GetRequiredGlyphs(line))
            {
                AppendUniqueGlyph(keys, seen, key);
            }
        }
    }

    // Copies the atlas cursors and glyph indices. New writes only use unpublished regions while the original indices stay readable.
    SizeCache candidate;

    if (existing != sizes_.end()) candidate = existing->second;

    try
    {
        AppendGlyphs(candidate, pixel_size, keys);
    }
    catch (const AtlasCapacityError&)
    {
        if (existing == sizes_.end()) throw;

        // When the page limit is reached, this text is prepared from an empty atlas. In-flight frames keep the old pages alive.
        candidate = {};
        AppendGlyphs(candidate, pixel_size, keys);
    }

    // Completes the upload before replacing the queryable indices; on failure the published cache is kept.
    candidate.last_use = ++use_stamp_;
    sizes_.insert_or_assign(pixel_size, std::move(candidate));
    EvictOldSizes(pixel_size);
}

void FontRenderer::AppendGlyphs(SizeCache& cache, int pixel_size, std::span<const GlyphKey> keys)
{
    std::vector<GlyphUpload> uploads;
    for (const auto key : keys)
    {
        for (int phase = 0; phase < kFontSubpixelPhases; ++phase)
        {
            if (FindGlyph(&cache, key, phase)) continue;

            const auto glyph = PrepareGlyph(cache, pixel_size, key, phase, uploads);
            cache.glyphs.emplace(key.ToPhaseIndex(phase), glyph);
        }
    }
    SubmitGlyphUploads(backend_, uploads);
}

FontRenderer::AtlasPlacement FontRenderer::ReserveAtlasRegion(SizeCache& cache, PixelSize bitmap_size)
{
    const auto [width, height] = bitmap_size;
    const int atlas_side = config_.atlas_size;
    if (width > atlas_side - 2 * kAtlasPadding || height > atlas_side - 2 * kAtlasPadding)
    {
        throw AtlasCapacityError("A glyph bitmap exceeds the atlas page size");
    }

    const int inner_edge = atlas_side - kAtlasPadding;
    std::size_t page_index = 0;
    for (; page_index < cache.pages.size(); ++page_index)
    {
        auto& page = cache.pages[page_index];
        if (page.next_x > inner_edge - width)
        {
            page.next_x = kAtlasPadding;
            page.row_y += page.row_height + kAtlasPadding;
            page.row_height = 0;
        }

        if (page.row_y <= inner_edge - height) break;
    }
    if (page_index == cache.pages.size())
    {
        if (page_index >= static_cast<std::size_t>(config_.max_pages)) throw AtlasCapacityError("Requested glyphs exceed the atlas page budget");

        cache.pages.push_back({CreateGlyphAtlas(backend_, {atlas_side, atlas_side})});
    }

    auto& page = cache.pages[page_index];
    const PixelRegion region{page.next_x, page.row_y, width, height};
    page.next_x += width + kAtlasPadding;
    page.row_height = std::max(page.row_height, height);
    return {page_index, region};
}

static bool GlyphHasAlpha(unsigned char alpha)
{
    return alpha != 0;
}

FontRenderer::Glyph FontRenderer::PrepareGlyph(SizeCache& cache, int pixel_size, GlyphKey key, int phase, std::vector<GlyphUpload>& uploads)
{
    const float shift = static_cast<float>(phase) / kFontSubpixelPhases;
    auto bitmap = source_.Rasterize(key, pixel_size, shift);
    const int width = bitmap.width;
    const int height = bitmap.height;

    // A glyph with no visible ink may have no bitmap; only a font completely lacking the glyph is an error.
    if (!bitmap.available) ThrowUnavailableGlyph(key, pixel_size);

    if (bitmap.pixels.empty() || width <= 0 || height <= 0) return {};

    const auto [page_index, region] = ReserveAtlasRegion(cache, {width, height});
    const float atlas_side = static_cast<float>(config_.atlas_size);
    Glyph glyph{.page = page_index,
                .u0 = static_cast<float>(region.x) / atlas_side,
                .v0 = static_cast<float>(region.y) / atlas_side,
                .u1 = static_cast<float>(region.x + width) / atlas_side,
                .v1 = static_cast<float>(region.y + height) / atlas_side,
                .width = width,
                .height = height,
                .offset_x = bitmap.offset_x,
                .offset_y = bitmap.offset_y};
    // Count only rows containing nonzero coverage, converting the result into a half-open range relative to the baseline.
    const auto first = std::find_if(bitmap.pixels.begin(), bitmap.pixels.end(), GlyphHasAlpha);
    if (first != bitmap.pixels.end())
    {
        const auto last = std::find_if(bitmap.pixels.rbegin(), bitmap.pixels.rend(), GlyphHasAlpha);
        glyph.ink_top = bitmap.offset_y + static_cast<int>((first - bitmap.pixels.begin()) / width);
        glyph.ink_bottom = bitmap.offset_y + height - static_cast<int>((last - bitmap.pixels.rbegin()) / width);
    }

    uploads.push_back({cache.pages[page_index].texture, region, std::move(bitmap.pixels)});
    return glyph;
}

void FontRenderer::EvictOldSizes(int current_size)
{
    if (sizes_.size() <= static_cast<std::size_t>(config_.max_size_caches)) return;

    auto victim = sizes_.end();
    for (auto it = sizes_.begin(); it != sizes_.end(); ++it)
    {
        if (it->first == current_size) continue;

        if (victim == sizes_.end() || it->second.last_use < victim->second.last_use) victim = it;
    }
    if (victim != sizes_.end()) sizes_.erase(victim);
}

void FontRenderer::RemoveTextCache(std::string_view text, int pixel_size)
{
    const auto entry = sizes_.find(pixel_size);

    if (text.empty() || entry == sizes_.end()) return;

    for (const char *cursor = text.data(), *end = cursor + text.size(); cursor != end;)
    {
        unsigned int codepoint;
        cursor = DecodeUtf8(cursor, end, &codepoint);
        const auto key = GlyphKey::FromCodepoint(codepoint);
        for (int phase = 0; phase < kFontSubpixelPhases; ++phase)
        {
            entry->second.glyphs.erase(key.ToPhaseIndex(phase));
        }
    }
}

std::span<const GlyphKey> TextLayout::GetRequiredGlyphs(std::string_view text) const
{
    if (required_glyphs_) return *required_glyphs_;

    std::vector<GlyphKey> keys;
    std::unordered_set<uint64_t> seen;
    const char* cursor = text.data();
    const char* end = cursor + text.size();
    while (cursor != end)
    {
        unsigned int cp;
        cursor = DecodeUtf8(cursor, end, &cp);
        AppendUniqueGlyph(keys, seen, GlyphKey::FromCodepoint(cp));
    }
    for (const auto& glyph : glyphs)
    {
        AppendUniqueGlyph(keys, seen, glyph.key);
    }
    return required_glyphs_.emplace(std::move(keys));
}

struct GlyphPosition
{
    int pixel_x;
    int phase;
};

template <bool AdvancePixel> GlyphPosition QuantizeGlyphPosition(float pen_x)
{
    int pixel_x = ToPixelCoordinate(std::floor(static_cast<double>(pen_x)));
    int phase = (int)floorf((pen_x - (float)pixel_x) * (float)kFontSubpixelPhases + 0.5f);
    // When rounding up to the next integer pixel, reset the phase to zero and advance the position if needed.
    if (phase >= kFontSubpixelPhases)
    {
        phase = 0;

        if constexpr (AdvancePixel) pixel_x = ToPixelCoordinate(static_cast<double>(pixel_x) + 1.0);
    }
    return {pixel_x, phase};
}

std::vector<TextRun> FontRenderer::BuildLineRuns(int pixel_size, float subpixel_x, const TextLayout& layout)
{
    const auto* cache = FindSize(pixel_size);
    std::vector<TextRun> runs;
    for (const auto& placed : layout.glyphs)
    {
        const auto [pixel_x, phase] = QuantizeGlyphPosition<true>(subpixel_x + placed.x);
        const int pixel_y = ToPixelCoordinate(std::round(placed.y));
        const auto* glyph = FindGlyph(cache, placed.key, phase);

        if (!glyph) ThrowUncachedGlyph(placed.key, pixel_size);

        if (glyph->width <= 0 || glyph->height <= 0) continue;

        const auto& texture = cache->pages[glyph->page].texture;

        if (runs.empty() || runs.back().texture != texture) runs.push_back({texture, {}});

        const float x0 = static_cast<float>(pixel_x) + static_cast<float>(glyph->offset_x);
        const float y0 = static_cast<float>(pixel_y) + static_cast<float>(glyph->offset_y);
        const float x1 = x0 + static_cast<float>(glyph->width);
        const float y1 = y0 + static_cast<float>(glyph->height);
        const TextureVertex quad[]{{x0, y0, glyph->u0, glyph->v0}, {x1, y0, glyph->u1, glyph->v0}, {x1, y1, glyph->u1, glyph->v1},
                                   {x0, y0, glyph->u0, glyph->v0}, {x1, y1, glyph->u1, glyph->v1}, {x0, y1, glyph->u0, glyph->v1}};
        auto& vertices = runs.back().vertices;
        vertices.insert(vertices.end(), std::begin(quad), std::end(quad));
    }
    return runs;
}

std::shared_ptr<const TextLayout> FontRenderer::GetLayout(std::string_view text, int font_pixel_size)
{
    const auto key = std::hash<std::string_view>{}(text) ^ (std::hash<int>{}(font_pixel_size) + 0x9e3779b9);
    const auto hit = layouts_.find(key);
    // The same hash may correspond to different text or font sizes. A layout can only be reused when both match.
    if (hit != layouts_.end() && hit->second.font_pixel_size == font_pixel_size && hit->second.text == text)
    {
        return hit->second.layout;
    }
    auto layout = std::make_shared<const TextLayout>(source_.Shape(text, font_pixel_size));
    if (text.size() <= kMaxCachedLayoutTextBytes && layout->glyphs.size() <= kMaxCachedLayoutGlyphs)
    {
        if (hit == layouts_.end() && layouts_.size() >= kMaxCachedLayouts) layouts_.erase(layouts_.begin());

        layouts_.insert_or_assign(key, CachedLayout{font_pixel_size, std::string(text), layout});
    }
    return layout;
}

float FontRenderer::GetTextWidth(std::string_view text, int pixel_size)
{
    if (text.empty()) return 0.0f;

    return GetLayout(text, pixel_size)->width;
}

TextInkBounds FontRenderer::GetTextInkBounds(std::string_view text, int pixel_size)
{
    if (text.empty()) return {};

    const auto layout = GetLayout(text, pixel_size);
    const auto* cache = FindSize(pixel_size);
    std::optional<GlyphKey> missing;

    if (text.find('\n') == std::string_view::npos) missing = FindMissingGlyph(cache, layout->GetRequiredGlyphs(text));

    else missing = FindMissingTextGlyph(cache, text, pixel_size);

    if (missing) ThrowUncachedGlyph(*missing, pixel_size);

    TextInkBounds bounds;
    bool has_ink = false;
    for (const auto& placed : layout->glyphs)
    {
        const int phase = QuantizeGlyphPosition<false>(placed.x).phase;
        const auto* glyph = FindGlyph(cache, placed.key, phase);

        if (!glyph) ThrowUncachedGlyph(placed.key, pixel_size);

        if (glyph->ink_top >= glyph->ink_bottom) continue;

        const float top = static_cast<float>(glyph->ink_top) + std::round(placed.y);
        const float bottom = static_cast<float>(glyph->ink_bottom) + std::round(placed.y);

        if (has_ink) bounds.top = std::min(bounds.top, top);
        else bounds.top = top;

        if (has_ink) bounds.bottom = std::max(bounds.bottom, bottom);
        else bounds.bottom = bottom;

        has_ink = true;
    }
    return bounds;
}

LineMetrics FontRenderer::GetLineMetrics(int pixel_size)
{
    return source_.GetLineMetrics(pixel_size);
}

GlyphKey::GlyphKey(uint64_t value) noexcept : value_(value) {}

bool GlyphKey::IsShaped() const noexcept
{
    return (value_ & kShapedBit) != 0;
}

uint8_t GlyphKey::GetFaceIndex() const noexcept
{
    return static_cast<uint8_t>(value_ >> 32);
}

unsigned int GlyphKey::GetCodepoint() const noexcept
{
    return static_cast<unsigned int>(value_);
}

unsigned int GlyphKey::GetGlyphId() const noexcept
{
    return static_cast<unsigned int>(value_);
}

uint64_t GlyphKey::ToPhaseIndex(int phase) const noexcept
{
    return (value_ << 8) | static_cast<uint64_t>(phase);
}

GlyphKey GlyphKey::FromCodepoint(unsigned int codepoint) noexcept
{
    return GlyphKey(codepoint);
}

GlyphKey GlyphKey::FromShapedGlyph(uint8_t face_index, unsigned int glyph_id) noexcept
{
    return GlyphKey(kShapedBit | (uint64_t{face_index} << 32) | glyph_id);
}

static bool IsContinuation(unsigned char c)
{
    return (c & 0xC0) == 0x80;
}

const char* DecodeUtf8(const char* s, const char* end, unsigned int* cp)
{
    if (s == end)
    {
        *cp = 0xFFFD;
        return s;
    }

    unsigned char c = (unsigned char)*s++;
    if (c < 0x80)
    {
        *cp = c;
        return s;
    }

    int extra = 0;
    unsigned int value = 0;
    unsigned int minimum = 0;
    if ((c & 0xE0) == 0xC0)
    {
        extra = 1;
        value = c & 0x1Fu;
        minimum = 0x80u;
    }
    else if ((c & 0xF0) == 0xE0)
    {
        extra = 2;
        value = c & 0x0Fu;
        minimum = 0x800u;
    }
    else if ((c & 0xF8) == 0xF0)
    {
        extra = 3;
        value = c & 0x07u;
        minimum = 0x10000u;
    }
    else
    {
        *cp = 0xFFFD;
        return s;
    }

    for (int i = 0; i < extra; ++i)
    {
        // Replace the consumed invalid prefix, leaving the first non-continuation byte for the next call.
        if (s == end)
        {
            *cp = 0xFFFD;
            return s;
        }
        unsigned char next = (unsigned char)*s;
        if (!IsContinuation(next))
        {
            *cp = 0xFFFD;
            return s;
        }
        value = (value << 6) | (next & 0x3Fu);
        ++s;
    }

    if (value < minimum || value > 0x10FFFFu || (value >= 0xD800u && value <= 0xDFFFu))
    {
        *cp = 0xFFFD;
        return s;
    }

    *cp = value;
    return s;
}

}
