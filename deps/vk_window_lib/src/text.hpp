#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <vk_window_lib/drawing.hpp>

#include "draw_list.hpp"

namespace vk_window_lib
{
struct GlyphUpload;
struct VulkanSharedResources;

/** @brief Number of horizontal subpixel positions rasterized and cached per glyph. */
inline constexpr int kFontSubpixelPhases = 4;

/** @brief Distinguishes Unicode codepoints from shaped glyphs that carry a face index. */
class GlyphKey
{
  public:
    /** @brief Distinguishes Unicode codepoints from shaped glyphs that carry a face index. */
    GlyphKey() = default;

    /** @brief Returns whether the key comes from a shaped font glyph. */
    bool IsShaped() const noexcept;

    /** @brief Returns the face index of the shaped glyph. */
    uint8_t GetFaceIndex() const noexcept;
    /** @brief Returns the Unicode scalar of a codepoint key. */
    unsigned int GetCodepoint() const noexcept;
    /** @brief Returns the font glyph ID of a shaped key. */
    unsigned int GetGlyphId() const noexcept;
    /** @brief Builds the atlas index; the lowest byte distinguishes horizontal subpixel phases. */
    uint64_t ToPhaseIndex(int phase) const noexcept;

    /** @brief Builds a cache key for a standalone Unicode codepoint. */
    static GlyphKey FromCodepoint(unsigned int codepoint) noexcept;
    /** @brief Builds a cache key for a shaped glyph of the given face. */
    static GlyphKey FromShapedGlyph(uint8_t face_index, unsigned int glyph_id) noexcept;

  private:
    static constexpr uint64_t kShapedBit = uint64_t{1} << 40;

    /** @brief Distinguishes Unicode codepoints from shaped glyphs that carry a face index. */
    explicit GlyphKey(uint64_t value) noexcept;

    uint64_t value_ = 0;
};

/** @brief Rasterization result and pixel offsets relative to the shaping pen position. */
struct RasterGlyph
{
    int width = 0;
    int height = 0;
    /** @brief Pixel offset of the bitmap's left edge from the horizontal pen position. */
    int offset_x = 0;
    /** @brief Pixel offset of the bitmap's top edge from the baseline, positive downward. */
    int offset_y = 0;
    /** @brief Single-channel coverage bytes packed tightly by row. */
    std::vector<unsigned char> pixels;
    /** @brief Whether the font contains a usable glyph. A blank glyph without ink can still be valid. */
    bool available = true;
};

/** @brief A shaped glyph and its pixel position relative to the line origin and baseline. */
struct ShapedGlyph
{
    GlyphKey key;
    float x = 0;
    float y = 0;
};

/** @brief Glyph draw order, positions and advance width for one line. */
struct TextLayout
{
    std::vector<ShapedGlyph> glyphs;
    float width = 0.0f;

    /** @brief Collects the distinct codepoint and shaped glyph keys on first use. Pass the source text of this layout. */
    std::span<const GlyphKey> GetRequiredGlyphs(std::string_view text) const;

  private:
    mutable std::optional<std::vector<GlyphKey>> required_glyphs_;
};

/** @brief Handles fonts, shaping and bitmaps using CoreText and CoreGraphics. */
class CoreTextFontSource
{
  public:
    /** @brief Handles fonts, shaping and bitmaps using CoreText and CoreGraphics. */
    explicit CoreTextFontSource(std::string_view path);
    ~CoreTextFontSource();

    /** @brief Reads the ascent, descent and additional line gap for the given pixel size. */
    LineMetrics GetLineMetrics(int size) const;
    /** @brief Rasterizes a single-channel coverage bitmap for one glyph at a pixel size and horizontal fractional offset. */
    RasterGlyph Rasterize(GlyphKey key, int size, float shift) const;
    /** @brief Shapes one line of UTF-8 at a pixel size, preserving fallback fonts and glyph positions. */
    TextLayout Shape(std::string_view text, int size) const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/**
 * @brief Decodes one codepoint from a bounded byte range.
 * @param s Starting byte.
 * @param end Exclusive end of the byte range.
 * @param[out] cp Decoded scalar; U+FFFD when the input is invalid.
 * @return Position where the next decode should start.
 */
const char* DecodeUtf8(const char* s, const char* end, unsigned int* cp);

/** @brief Groups consecutive text vertices that reference one atlas page while preserving glyph draw order. */
struct TextRun
{
    std::shared_ptr<VulkanTexture> texture;
    std::vector<TextureVertex> vertices;
};

/** @brief Organizes shaping and the explicit glyph cache by integer pixel size. */
class FontRenderer
{
  public:
    /** @brief Organizes shaping and the explicit glyph cache by integer pixel size. */
    FontRenderer(VulkanSharedResources& backend, std::string_view path, const FontConfig& config);
    FontRenderer(const FontRenderer&) = delete;
    FontRenderer& operator=(const FontRenderer&) = delete;

    /** @brief Prepares all requested codepoints, shaped glyphs and phases, then publishes atlas indices after a successful upload. */
    void CacheText(std::string_view text, int font_pixel_size);
    /** @brief Removes the per-phase indices for these codepoints at the given size. */
    void RemoveTextCache(std::string_view text, int font_pixel_size);

    /** @brief Checks whether the codepoints, shaped glyphs and phases required by the text are prepared. */
    bool IsFontCached(std::string_view text, int font_pixel_size);

    /** @brief Returns the advance width of a single-line layout in physical pixels. */
    float GetTextWidth(std::string_view text, int font_pixel_size);

    /** @brief Reads the ascent, descent and additional line gap for the given pixel size. */
    LineMetrics GetLineMetrics(int font_pixel_size);
    /** @brief Measures the vertical pixel range of visible ink for one line using cached glyphs. */
    TextInkBounds GetTextInkBounds(std::string_view text, int font_pixel_size);

    /** @brief Validates glyph caches for all non-empty lines and returns their layouts, with null pointers for empty lines.
     * @exception FontUsageError Any required glyph is missing. */
    std::vector<std::shared_ptr<const TextLayout>> GetCachedLineLayouts(std::string_view text, int pixel_size);
    /** @brief Positions cached glyphs and generates vertices, merging consecutive glyphs from the same page into one run. */
    std::vector<TextRun> BuildLineRuns(int pixel_size, float subpixel_x, const TextLayout& layout);

  private:
    static constexpr int kAtlasPadding = 1;

    /** @brief One atlas page and the current row allocation. Glyphs are appended by row with a pixel gap between them. */
    struct AtlasPage
    {
        std::shared_ptr<VulkanTexture> texture;
        int next_x = kAtlasPadding;
        int row_y = kAtlasPadding;
        int row_height = 0;
    };

    struct AtlasPlacement
    {
        std::size_t page_index;
        PixelRegion region;
    };

    /** @brief Cached glyph atlas placement, pixel offsets and actual ink extent. */
    struct Glyph
    {
        std::size_t page = 0;
        float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
        int width = 0, height = 0;
        /** @brief Pixel offset of the bitmap's left edge from the horizontal pen position. */
        int offset_x = 0, offset_y = 0;
        int ink_top = 0, ink_bottom = 0;
    };

    /** @brief Atlas pages and glyph indices already published for one pixel size. */
    struct SizeCache
    {
        std::vector<AtlasPage> pages;
        std::unordered_map<uint64_t, Glyph> glyphs;
        uint64_t last_use = 0;
    };

    /** @brief Holds the source text, size and layout to verify hash candidates on a hit. */
    struct CachedLayout
    {
        int font_pixel_size;
        std::string text;
        std::shared_ptr<const TextLayout> layout;
    };
    /** @brief Upper bound on reusable layouts. Layouts exceeding the per-entry cost limits are still produced but not cached. */
    static constexpr std::size_t kMaxCachedLayouts = 128;
    static constexpr std::size_t kMaxCachedLayoutTextBytes = 4096;
    static constexpr std::size_t kMaxCachedLayoutGlyphs = 1024;

    /** @brief Fills the candidate atlas indices and, after all bitmaps are prepared, uploads them in one batch. */
    void AppendGlyphs(SizeCache& cache, int pixel_size, std::span<const GlyphKey> keys);
    /** @brief Evicts the other size that has gone longest without preparation when over budget. */
    void EvictOldSizes(int current_size);
    /** @brief Finds the first requested key missing any subpixel phase. */
    static std::optional<GlyphKey> FindMissingGlyph(const SizeCache* cache, std::span<const GlyphKey> keys);
    /** @brief Checks the cached newline marker when the text contains a line break. */
    static std::optional<GlyphKey> FindMissingNewline(const SizeCache* cache, std::string_view text);
    /** @brief Checks each line and the newline codepoint against the current atlas. */
    std::optional<GlyphKey> FindMissingTextGlyph(const SizeCache* cache, std::string_view text, int pixel_size);
    /** @brief Reserves atlas space for a bitmap in the candidate cache, adding a page within budget when existing pages cannot fit. */
    AtlasPlacement ReserveAtlasRegion(SizeCache& cache, PixelSize bitmap_size);
    /** @brief Places one new glyph phase in a candidate atlas page and appends an upload for that region. */
    Glyph PrepareGlyph(SizeCache& cache, int pixel_size, GlyphKey key, int phase, std::vector<GlyphUpload>& uploads);
    /** @brief Finds the currently published cache for a pixel size, or returns null if absent. */
    const SizeCache* FindSize(int pixel_size) const;
    /** @brief Finds the given glyph key and phase, or returns null if absent. */
    static const Glyph* FindGlyph(const SizeCache* cache, GlyphKey key, int phase);
    /** @brief Returns a single-line layout, reusing a cached layout when its text and size match. */
    std::shared_ptr<const TextLayout> GetLayout(std::string_view text, int font_pixel_size);

    VulkanSharedResources& backend_;
    CoreTextFontSource source_;
    FontConfig config_;
    std::unordered_map<int, SizeCache> sizes_;
    std::unordered_map<std::size_t, CachedLayout> layouts_;
    uint64_t use_stamp_ = 0;
};

}
