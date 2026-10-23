// font.cpp - 文字渲染器：字形光栅化、图集打包、缓存增删查、排版绘制与度量。
// 全部状态都在 FontRenderer::Impl 里，公开头只留声明，因此不再把 stb_truetype 传给使用方
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include "visual_ui_internal.hpp"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <array>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace vu
{
using namespace detail;

namespace
{
// 释放只读文件映射；它是 unique_ptr 的删除器，必须完整定义
struct MappedFileDeleter
{
    std::size_t size = 0;
    void operator()(unsigned char* p) const
    {
        if (p)
            munmap(p, size);
    }
};

// 图集满时没能放进任何一页、但确实有位图的字形：page_id 用这个哨兵，页淘汰时作废它们以便重试
constexpr uint32_t kPlaceholderPage = UINT32_MAX;

class ScopedFileDescriptor
{
  public:
    explicit ScopedFileDescriptor(int fd) noexcept : fd_(fd) {}
    ScopedFileDescriptor(const ScopedFileDescriptor&) = delete;
    ScopedFileDescriptor& operator=(const ScopedFileDescriptor&) = delete;
    ~ScopedFileDescriptor()
    {
        if (fd_ >= 0)
            close(fd_);
    }

    int get() const noexcept
    {
        return fd_;
    }

  private:
    int fd_;
};

// 把字体文件只读映射进内存，返回拥有该映射的指针
static std::unique_ptr<unsigned char, MappedFileDeleter> MapFileReadOnly(const char* path)
{
    ScopedFileDescriptor fd(open(path, O_RDONLY));
    if (fd.get() < 0)
        return nullptr;

    struct stat st;
    if (fstat(fd.get(), &st) != 0 || st.st_size <= 0)
        return nullptr;

    void* addr = mmap(nullptr, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd.get(), 0);
    if (addr == MAP_FAILED)
        return nullptr;

    return std::unique_ptr<unsigned char, MappedFileDeleter>((unsigned char*)addr,
                                                             MappedFileDeleter{(size_t)st.st_size});
}


} // namespace

struct FontRenderer::Impl
{
    Impl(detail::IBackend& backend, const char* font_path, const FontConfig& config)
        : backend_(backend), atlas_size_(config.atlas_size), max_pages_(config.max_pages),
          max_size_caches_(config.max_size_caches)
    {
        if (atlas_size_ < 16 || max_pages_ < 1 || max_size_caches_ < 1)
            throw UsageError(
                "FontConfig needs atlas_size >= 16, max_pages >= 1 and max_size_caches >= 1");
        Init(font_path);
    }

    // 把字体数据与字号缓存建起来；失败抛 vu::Error。只由构造函数调用
    void Init(const char* font_path);
    // 释放字体映射与全部字号缓存；析构调用它
    void Shutdown();

    // 一块图集页：一张正方形 R8 纹理与在上面做 shelf 打包的游标；共享指针持有，好让排队中的绘制仍能引用它
    struct AtlasPage
    {
        // 页号，淘汰时据此把指向本页的字形记录作废；单调递增，淘汰后不复用
        uint32_t id = 0;
        // 本页的纹理，随页一起释放
        std::unique_ptr<detail::AtlasTexture> texture;
        // 打包游标；sealed 表示这一页的 shelf 已经排到底，不再接受新位图
        int pack_x = 1, pack_y = 1, row_h = 0;
        bool sealed = false;
        // 最后一次使用的印记：需要新页而页数已到上限时，淘汰印记最小的那一页
        unsigned int use_stamp = 0;
    };

    // 单个字形的图集记录：某码点在某个亚像素相位下的位图，或一个只贡献 advance 的空白占位
    struct Glyph
    {
        float u0, v0, u1, v1;
        // 位图像素尺寸；没有位图（空白占位或该页已被淘汰）时为 0
        int w, h;
        // 相对笔位置整数部分的横向偏移，以及相对基线的行顶；都是整数，所以四边形落在整像素上
        int xoff, yoff;
        float xadvance;
        // 属于哪个码点与哪个相位：淘汰一页时据此把索引里的条目作废
        uint32_t cp;
        uint8_t phase;
        // 所在图集页号；0 表示没有位图（空白或不存在的字形），UINT32_MAX 表示有位图但图集满、暂时占位
        uint32_t page_id;
        // 已经回到 free_slots、可以复用的记录
        bool dead;
    };

    // 一行文字按图集页分组的四边形：一次绘制只能指一块纹理，而一行可能跨页
    struct QuadBucket
    {
        std::shared_ptr<AtlasPage> page;
        // 相对绘制原点的字形四边形，每顶点四个 float
        std::vector<float> verts;
    };

    // 单个字号、单个图集分辨率的字形缓存：若干页图集加上字号度量
    struct FontSizeCache
    {
        // 全部页；每页的纹理随页一起释放
        std::vector<std::shared_ptr<AtlasPage>> pages;
        // 下一个页号
        uint32_t next_page_id = 1;
        // 正方形图集页的边长：它约束打包并充当每个纹理坐标的除数
        int atlas_size = kDefaultAtlasSize;

        // 全部字形记录；被淘汰的记录槽位回到 free_slots 复用，所以这份数组不会无界增长
        std::vector<Glyph> glyphs;
        std::vector<uint32_t> free_slots;

        // 两级码点索引：顶层 256 项按码点高字节分组，第二层每块 256 码点 × kSubpixelPhases 个槽位，按需分配
        std::array<std::vector<int32_t>, 256> index_bmp;
        // BMP 之外的码点（U+10000 以上）走一张哈希表，键是码点与相位拼起来的
        std::unordered_map<uint64_t, int32_t> index_astral;

        // 字体缩放与行度量；自然行高是 ascent - descent + line_gap
        float font_scale = 0;
        int ascent = 0, descent = 0, line_gap = 0;
        // 光栅化用的像素尺寸，只用于图集装不下的告警
        int pixel_size = 0;
        // 图集装不下、又淘汰不掉任何一页时告警一次
        bool warned_full = false;
        // 最后一次使用的序号；字号缓存到上限时据此淘汰最久没用的一个
        uint64_t last_use = 0;
    };

    // 取给定有效字号的图集缓存，缺失则新建；共享指针为调用方钉住它
    std::shared_ptr<FontSizeCache> GetCache(int font_pixel_size);
    // 把一行文字排成按图集页分组的四边形追加进 buckets，返回排完后的笔位置；遇到没预缓存的码点抛 vu::UsageError
    float AppendLineQuads(const char* text, FontSizeCache& cache, float pen_x, float baseline_y,
                          std::vector<QuadBucket>& buckets, std::size_t& bucket_count);
    // 把一个码点在某个相位下的位图光栅化进图集；图集装不下时记下一个带 advance 的空白占位
    void CacheGlyph(unsigned int cp, int phase, FontSizeCache& cache);
    // 把一个码点的全部相位作废、槽位回到 free_slots；之后 DrawText 再遇到它就抛
    void UncacheGlyph(unsigned int cp, FontSizeCache& cache);
    // 在某页上为 w x h 的位图找位置，返回该页并推进它的打包游标；都放不下就新开一页
    std::shared_ptr<AtlasPage> PackIntoPages(FontSizeCache& cache, int w, int h);
    // 添一页图集；页数已到上限时先淘汰一页，淘汰不掉则返回空
    std::shared_ptr<AtlasPage> AddPage(FontSizeCache& cache);
    // 淘汰一页：作废指向它的字形记录与索引条目，页内空白占位也一并作废
    bool EvictPage(FontSizeCache& cache);
    // 这个字号缓存能否安全释放：没有别的持有者，且没有在飞帧采样它的图集
    bool CanReleaseSizeCache(const FontSizeCache& cache) const;
    // 字号缓存到上限时淘汰最久没用且能安全释放的一个；没有可淘汰的就暂时超过上限
    void EvictLeastRecentlyUsedSizeCache();
    // 取一个字形记录槽位，优先复用被淘汰腾出来的
    uint32_t AllocGlyphSlot(FontSizeCache& cache);
    // 按页号取页；该页已被淘汰时返回空
    static std::shared_ptr<AtlasPage> FindPage(FontSizeCache& cache, uint32_t id);
    // 取（或新开）指向该页的顶点桶
    static std::vector<float>& BucketFor(std::vector<QuadBucket>& buckets, std::size_t& count,
                                         const std::shared_ptr<AtlasPage>& page);
    // 读取某码点某相位的字形索引，从未缓存过则为 -1
    static int GlyphIndexOf(const FontSizeCache& cache, unsigned int cp, int phase);
    // 记录某码点某相位的字形索引
    static void SetGlyphIndex(FontSizeCache& cache, unsigned int cp, int phase, int32_t index);
    // BMP 之外码点的索引键
    static uint64_t AstralKey(unsigned int cp, int phase);

    // 公开接口的实现：FontRenderer 的每个入口都转发到这里
    void DrawTextImpl(float x, float y, const char* text, Color c, float font_size);
    void CacheText(const char* text, float font_size);
    void RemoveText(const char* text, float font_size);
    bool IsCached(const char* text, float font_size);
    bool ReleaseSize(float font_size);
    float GetTextWidth(const char* text, float font_size);
    void GetLineMetrics(float font_size, float& ascent, float& descent);
    float GetLineHeight(float font_size);
    const char* GetFontPath() const
    {
        return font_path_.c_str();
    }

    // 后端接口：建纹理、提交文字都经它，不依赖 Renderer 或 VulkanContext
    detail::IBackend& backend_;

    // 字体文件（只读映射）、建立在它之上的 stb_truetype 信息与实际打开的路径
    std::unique_ptr<unsigned char, MappedFileDeleter> font_data_;
    stbtt_fontinfo font_info_{};
    std::string font_path_;
    // 按有效字号索引的图集缓存，用共享指针持有
    using CacheMap = std::unordered_map<int, std::shared_ptr<FontSizeCache>>;
    CacheMap size_caches_;
    // 使用计数器，图集页淘汰时据此挑最久没用过的一页
    unsigned int use_counter_ = 0;
    // 字号缓存的使用序号
    uint64_t size_use_counter_ = 0;
    // 一次文字绘制的按页暂存：前 bucket_count_ 个桶有效，各桶的顶点内存跨帧复用
    std::vector<QuadBucket> buckets_;
    std::size_t bucket_count_ = 0;
    // 构造时给的配置
    int atlas_size_ = kDefaultAtlasSize;
    int max_pages_ = 4;
    int max_size_caches_ = 8;
};


// 加载字体文件并初始化 stb_truetype
void FontRenderer::Impl::Init(const char* font_path)
{
    Shutdown();

#if defined(__APPLE__)
    const char* kFontPaths[] = {
        "/System/Library/Fonts/PingFang.ttc",
        "/System/Library/Fonts/Hiragino Sans GB.ttc",
        "/System/Library/Fonts/STHeiti Light.ttc",
    };
#else
    const char* kFontPaths[] = {
        "C:/Windows/Fonts/msyh.ttc",
    };
#endif
    const char* path = font_path;
    if (path) font_data_ = MapFileReadOnly(path);
    else
    {
        for (int i = 0; i < (int)(sizeof(kFontPaths) / sizeof(kFontPaths[0])); ++i)
        {
            path = kFontPaths[i];
            font_data_ = MapFileReadOnly(path);
            if (font_data_)
                break;
        }
    }
    if (!font_data_)
    {
        font_path_.clear();
        throw Error(std::string("Cannot open the font file: ") +
                    (path ? path : "(no candidate found)"));
    }

    if (!stbtt_InitFont(&font_info_, font_data_.get(),
                        stbtt_GetFontOffsetForIndex(font_data_.get(), 0)))
    {
        font_data_.reset();
        font_path_.clear();
        throw Error(std::string("Cannot init font: ") + path);
    }

    font_path_ = path;
}


// 释放图集纹理、字体映射与字号缓存
void FontRenderer::Impl::Shutdown()
{
    for (CacheMap::iterator it = size_caches_.begin(); it != size_caches_.end(); ++it)
        for (const std::shared_ptr<AtlasPage>& page : it->second->pages)
            page->texture.reset();
    size_caches_.clear();

    font_data_.reset();
    font_info_ = stbtt_fontinfo{};
    font_path_.clear();
}


// 取某字号的图集缓存，缺失则新建；到上限时先淘汰最久没用且可安全释放的一个
auto FontRenderer::Impl::GetCache(int font_pixel_size) -> std::shared_ptr<FontSizeCache>
{
    CacheMap::iterator it = size_caches_.find(font_pixel_size);
    if (it != size_caches_.end())
    {
        it->second->last_use = ++size_use_counter_;
        return it->second;
    }

    if (size_caches_.size() >= (std::size_t)max_size_caches_)
        EvictLeastRecentlyUsedSizeCache();

    std::shared_ptr<FontSizeCache> cache(new FontSizeCache());

    stbtt_fontinfo* fi = &font_info_;
    cache->font_scale = stbtt_ScaleForPixelHeight(fi, (float)font_pixel_size);
    cache->pixel_size = font_pixel_size;
    cache->atlas_size = atlas_size_;
    stbtt_GetFontVMetrics(fi, &cache->ascent, &cache->descent, &cache->line_gap);
    cache->last_use = ++size_use_counter_;

    size_caches_.emplace(font_pixel_size, cache);
    return cache;
}


// 平面外码点的索引键
uint64_t FontRenderer::Impl::AstralKey(unsigned int cp, int phase)
{
    return ((uint64_t)cp << 8) | (uint64_t)phase;
}


// 读某码点某相位的字形索引，未缓存返回 -1
int FontRenderer::Impl::GlyphIndexOf(const FontSizeCache& cache, unsigned int cp, int phase)
{
    if (cp >= 0x10000u)
    {
        std::unordered_map<uint64_t, int32_t>::const_iterator it =
            cache.index_astral.find(AstralKey(cp, phase));
        return it == cache.index_astral.end() ? -1 : (int)it->second;
    }

    const std::vector<int32_t>& block = cache.index_bmp[cp >> 8];
    if (block.empty())
        return -1;
    return (int)block[((cp & 0xFFu) * (uint32_t)kSubpixelPhases) + (uint32_t)phase];
}


// 记录某码点某相位的字形索引
void FontRenderer::Impl::SetGlyphIndex(FontSizeCache& cache, unsigned int cp, int phase,
                                        int32_t index)
{
    if (cp >= 0x10000u)
    {
        cache.index_astral[AstralKey(cp, phase)] = index;
        return;
    }

    std::vector<int32_t>& block = cache.index_bmp[cp >> 8];
    if (block.empty())
        block.assign(256 * (std::size_t)kSubpixelPhases, -1);
    block[((cp & 0xFFu) * (uint32_t)kSubpixelPhases) + (uint32_t)phase] = index;
}


// 把某码点某相位的位图光栅化进图集
void FontRenderer::Impl::CacheGlyph(unsigned int cp, int phase, FontSizeCache& cache)
{
    if (GlyphIndexOf(cache, cp, phase) >= 0)
        return;

    const float shift_x = (float)phase / (float)kSubpixelPhases;

    int advance = 0, lsb = 0;
    stbtt_GetCodepointHMetrics(&font_info_, (int)cp, &advance, &lsb);

    int w = 0, h = 0, xoff = 0, yoff = 0;
    unsigned char* bitmap =
        stbtt_GetCodepointBitmapSubpixel(&font_info_, cache.font_scale, cache.font_scale, shift_x,
                                         0.0f, (int)cp, &w, &h, &xoff, &yoff);
    const bool has_bitmap = bitmap && w > 0 && h > 0;

    std::shared_ptr<AtlasPage> page = has_bitmap ? PackIntoPages(cache, w, h) : nullptr;

    const uint32_t slot = AllocGlyphSlot(cache);
    Glyph& g = cache.glyphs[slot];
    g = Glyph{};
    g.xadvance = (float)advance * cache.font_scale;
    g.cp = cp;
    g.phase = (uint8_t)phase;
    SetGlyphIndex(cache, cp, phase, (int32_t)slot);

    if (page)
    {
        const int AS = cache.atlas_size;
        backend_.QueueTextureRegion(page->texture.get(), page->pack_x,
                                                         page->pack_y, w, h, bitmap);
        g.u0 = (float)page->pack_x / (float)AS;
        g.v0 = (float)page->pack_y / (float)AS;
        g.u1 = (float)(page->pack_x + w) / (float)AS;
        g.v1 = (float)(page->pack_y + h) / (float)AS;
        g.w = w;
        g.h = h;
        g.xoff = xoff;
        g.yoff = yoff;
        g.page_id = page->id;
        page->pack_x += w + 1;
        if (h > page->row_h)
            page->row_h = h;
    }
    else if (has_bitmap)
    {
        // 有位图却没页可放：记成占位，页淘汰时作废它，下一次 CacheText 会重新尝试光栅化
        g.page_id = kPlaceholderPage;
        if (!cache.warned_full)
        {
            fprintf(stderr,
                    "Font atlas full at pixel size %d (%d pages) and no page can be evicted; "
                    "glyphs from now on stay blank until a page frees up\n",
                    cache.pixel_size, (int)max_pages_);
            cache.warned_full = true;
        }
    }

    stbtt_FreeBitmap(bitmap, NULL);
}


// 这个字号缓存能否安全释放：没有别的持有者，且没有在飞帧采样它的图集
bool FontRenderer::Impl::CanReleaseSizeCache(const FontSizeCache& cache) const
{
    for (const std::shared_ptr<AtlasPage>& page : cache.pages)
    {
        if (page.use_count() > 1)
            return false;
        if (page->texture && backend_.TextureInFlight(page->texture.get()))
            return false;
    }
    return true;
}


// 字号缓存到上限时淘汰最久没用且能安全释放的一个；没有可淘汰的就暂时超过上限
void FontRenderer::Impl::EvictLeastRecentlyUsedSizeCache()
{
    CacheMap::iterator victim = size_caches_.end();
    for (CacheMap::iterator it = size_caches_.begin(); it != size_caches_.end(); ++it)
    {
        if (!CanReleaseSizeCache(*it->second))
            continue;
        if (victim == size_caches_.end() || it->second->last_use < victim->second->last_use)
            victim = it;
    }
    if (victim != size_caches_.end())
        size_caches_.erase(victim);
}


// 取一个字形记录槽位，优先复用空闲槽
uint32_t FontRenderer::Impl::AllocGlyphSlot(FontSizeCache& cache)
{
    if (!cache.free_slots.empty())
    {
        const uint32_t slot = cache.free_slots.back();
        cache.free_slots.pop_back();
        cache.glyphs[slot].dead = false;
        return slot;
    }

    cache.glyphs.emplace_back();
    return (uint32_t)(cache.glyphs.size() - 1);
}


// 在页上为位图找位置，放不下就新开一页
auto FontRenderer::Impl::PackIntoPages(FontSizeCache& cache, int w, int h) -> std::shared_ptr<AtlasPage>
{
    const int AS = cache.atlas_size;

    if (w + 2 >= AS || h + 2 >= AS)
        return nullptr;

    for (const std::shared_ptr<AtlasPage>& page : cache.pages)
    {
        if (page->sealed || !page->texture)
            continue;
        if (page->pack_x + w + 1 >= AS)
        {
            page->pack_x = 1;
            page->pack_y += page->row_h + 1;
            page->row_h = 0;
        }
        if (page->pack_y + h + 1 >= AS)
        {
            page->sealed = true;
            continue;
        }
        page->use_stamp = ++use_counter_;
        return page;
    }

    std::shared_ptr<AtlasPage> page = AddPage(cache);
    if (!page)
        return nullptr;
    page->use_stamp = ++use_counter_;
    return page;
}


// 添一页图集，页满时先淘汰一页
auto FontRenderer::Impl::AddPage(FontSizeCache& cache) -> std::shared_ptr<AtlasPage>
{
    if (cache.pages.size() >= (std::size_t)max_pages_)
    {
        // 淘汰会销毁整页纹理。正在批量上传的那一批里可能还排着指向它的拷贝，
        // 所以先把已录制的拷贝提交并等完，再淘汰；之后重新开一批
        const bool batching = backend_.AtlasUploadsActive();
        if (batching)
            backend_.EndAtlasUploads();
        const bool evicted = EvictPage(cache);
        if (batching)
            backend_.BeginAtlasUploads();
        if (!evicted)
            return nullptr;
    }

    std::shared_ptr<AtlasPage> page(new AtlasPage());
    page->id = cache.next_page_id++;
    page->texture =
        backend_.CreateTextureR8(cache.atlas_size, cache.atlas_size);

    cache.pages.push_back(page);
    return page;
}


// 淘汰一页并作废其上的字形记录；没有页归属的空白字形（空格、缺字）不随任何一页淘汰，
// 因图集满而只有占位的字形则一并作废，好让它们重新光栅化
bool FontRenderer::Impl::EvictPage(FontSizeCache& cache)
{
    std::size_t victim = cache.pages.size();
    for (std::size_t i = 0; i < cache.pages.size(); ++i)
    {
        const std::shared_ptr<AtlasPage>& page = cache.pages[i];
        if (page.use_count() > 1 || !page->texture)
            continue;
        if (backend_.TextureInFlight(page->texture.get()))
            continue;
        if (victim == cache.pages.size() || page->use_stamp < cache.pages[victim]->use_stamp)
            victim = i;
    }
    if (victim == cache.pages.size())
        return false;

    const uint32_t id = cache.pages[victim]->id;
    for (std::size_t i = 0; i < cache.glyphs.size(); ++i)
    {
        Glyph& g = cache.glyphs[i];
        if (g.dead)
            continue;
        if (g.page_id != id && g.page_id != kPlaceholderPage)
            continue;
        SetGlyphIndex(cache, g.cp, g.phase, -1);
        g.dead = true;
        cache.free_slots.push_back((uint32_t)i);
    }

    cache.pages.erase(cache.pages.begin() + (std::ptrdiff_t)victim);
    return true;
}


// 按页号取页
auto FontRenderer::Impl::FindPage(FontSizeCache& cache, uint32_t id) -> std::shared_ptr<AtlasPage>
{
    for (const std::shared_ptr<AtlasPage>& page : cache.pages)
        if (page->id == id)
            return page;
    return nullptr;
}


// 取（或新开）指向该页的顶点桶
auto FontRenderer::Impl::BucketFor(std::vector<QuadBucket>& buckets, std::size_t& count,
                                   const std::shared_ptr<AtlasPage>& page) -> std::vector<float>&
{
    for (std::size_t i = 0; i < count; ++i)
        if (buckets[i].page == page)
            return buckets[i].verts;

    if (count == buckets.size())
        buckets.emplace_back();
    QuadBucket& bucket = buckets[count++];
    bucket.page = page;
    bucket.verts.clear();
    return bucket.verts;
}


// 作废一个码点的全部相位
void FontRenderer::Impl::UncacheGlyph(unsigned int cp, FontSizeCache& cache)
{
    for (int phase = 0; phase < kSubpixelPhases; ++phase)
    {
        const int idx = GlyphIndexOf(cache, cp, phase);
        if (idx < 0)
            continue;
        Glyph& g = cache.glyphs[(std::size_t)idx];
        if (!g.dead)
        {
            SetGlyphIndex(cache, cp, phase, -1);
            g.dead = true;
            cache.free_slots.push_back((uint32_t)idx);
        }
    }
}


// 把一行文字排成按页分组的四边形
float FontRenderer::Impl::AppendLineQuads(const char* text, FontSizeCache& cache, float pen_x,
                                           float baseline_y, std::vector<QuadBucket>& buckets,
                                           std::size_t& bucket_count)
{
    const int baseline = (int)floorf(baseline_y + 0.5f);

    unsigned int prev_cp = 0;
    const char* p = text;
    while (*p)
    {
        unsigned int cp;
        p = Utf8Decode(p, &cp);

        if (prev_cp != 0)
            pen_x += (float)stbtt_GetCodepointKernAdvance(&font_info_, (int)prev_cp, (int)cp) *
                     cache.font_scale;

        int px = (int)floorf(pen_x);
        int phase = (int)floorf((pen_x - (float)px) * (float)kSubpixelPhases + 0.5f);
        if (phase >= kSubpixelPhases)
        {
            phase = 0;
            ++px;
        }

        const int idx = GlyphIndexOf(cache, cp, phase);
        if (idx < 0)
        {
            char msg[96];
            snprintf(msg, sizeof(msg),
                     "Glyph U+%04X is not pre-cached for font size %d; call CacheText first",
                     (unsigned)cp, cache.pixel_size);
            throw UsageError(msg);
        }
        {
            const Glyph& gl = cache.glyphs[(std::size_t)idx];

            pen_x += gl.xadvance;
            if (gl.w > 0 && gl.h > 0 && gl.page_id != 0 && gl.page_id != kPlaceholderPage)
            {
                std::shared_ptr<AtlasPage> page = FindPage(cache, gl.page_id);
                if (page && page->texture)
                {
                    std::vector<float>& verts = BucketFor(buckets, bucket_count, page);
                    const float x0 = (float)(px + gl.xoff);
                    const float y0 = (float)(baseline + gl.yoff);
                    const float x1 = x0 + (float)gl.w;
                    const float y1 = y0 + (float)gl.h;
                    const float quad[24] = {x0, y0, gl.u0, gl.v0, x1, y0, gl.u1, gl.v0,
                                            x1, y1, gl.u1, gl.v1, x0, y0, gl.u0, gl.v0,
                                            x1, y1, gl.u1, gl.v1, x0, y1, gl.u0, gl.v1};
                    verts.insert(verts.end(), quad, quad + 24);
                }
            }
        }
        prev_cp = cp;
    }
    return pen_x;
}


// 释放一个字号的全部图集缓存；该字号不存在或仍有在飞帧采样它时返回 false
bool FontRenderer::Impl::ReleaseSize(float font_size)
{
    const int size = (int)(font_size + 0.5f);
    CacheMap::iterator it = size_caches_.find(size);
    if (it == size_caches_.end() || !CanReleaseSizeCache(*it->second))
        return false;
    size_caches_.erase(it);
    return true;
}


// 缓存一句话里的每个字
void FontRenderer::Impl::CacheText(const char* text, float font_size)
{
    if (!text || !*text)
        return;

    std::shared_ptr<FontSizeCache> font_cache = GetCache((int)(font_size + 0.5f));

    // 整句话只提交一次拷贝：CacheText 期间不画任何东西，所以可以攒完再传
    backend_.BeginAtlasUploads();
    try
    {
        const char* p = text;
        unsigned int cp = 0;
        while (*p)
        {
            p = Utf8Decode(p, &cp);
            for (int phase = 0; phase < kSubpixelPhases; ++phase)
                CacheGlyph(cp, phase, *font_cache);
        }
    }
    catch (...)
    {
        backend_.AbortAtlasUploads();
        throw;
    }
    backend_.EndAtlasUploads();
}


// 移除一句话里的每个字
void FontRenderer::Impl::RemoveText(const char* text, float font_size)
{
    if (!text || !*text)
        return;

    CacheMap::const_iterator it = size_caches_.find((int)(font_size + 0.5f));
    if (it == size_caches_.end())
        return;

    FontSizeCache& cache = *it->second;
    const char* p = text;
    unsigned int cp = 0;
    while (*p)
    {
        p = Utf8Decode(p, &cp);
        UncacheGlyph(cp, cache);
    }
}


// 判断一句话的每个字是否都已缓存
bool FontRenderer::Impl::IsCached(const char* text, float font_size)
{
    if (!text || !*text)
        return true;

    CacheMap::const_iterator it = size_caches_.find((int)(font_size + 0.5f));
    if (it == size_caches_.end())
        return false;

    const FontSizeCache& cache = *it->second;
    const char* p = text;
    unsigned int cp = 0;
    while (*p)
    {
        p = Utf8Decode(p, &cp);
        for (int phase = 0; phase < kSubpixelPhases; ++phase)
            if (GlyphIndexOf(cache, cp, phase) < 0)
                return false;
    }
    return true;
}


// 在给定位置绘制一行文字
void FontRenderer::Impl::DrawTextImpl(float x, float y, const char* text, Color c, float font_size)
{
    if (!text || !*text)
        return;

    std::shared_ptr<FontSizeCache> cache = GetCache((int)(font_size + 0.5f));

    bucket_count_ = 0;
    AppendLineQuads(text, *cache, x, y + (float)cache->ascent * cache->font_scale, buckets_,
                    bucket_count_);
    if (bucket_count_ == 0)
        return;

    UiText u;
    u.text_color = FromColor(c);

    for (std::size_t i = 0; i < bucket_count_; ++i)
    {
        const QuadBucket& bucket = buckets_[i];
        if (bucket.verts.empty() || !bucket.page || !bucket.page->texture)
            continue;
        try
        {
            backend_.DrawFont(bucket.verts.data(), (int)(bucket.verts.size() / 4),
                              bucket.page->texture.get(), u);
        }
        catch (...)
        {
            backend_.AbortFrame();
            throw;
        }
    }

    for (QuadBucket& bucket : buckets_)
        bucket.page.reset();
}


// 计算文字的渲染宽度
float FontRenderer::Impl::GetTextWidth(const char* text, float font_size)
{
    if (!text)
        return 0.0f;

    const float scale =
        stbtt_ScaleForPixelHeight(&font_info_, (float)(int)(font_size + 0.5f));

    float w = 0.0f;
    unsigned int prev_cp = 0;
    const char* p = text;
    while (*p)
    {
        unsigned int cp;
        p = Utf8Decode(p, &cp);

        int advance = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&font_info_, (int)cp, &advance, &lsb);
        if (prev_cp != 0)
            w += (float)stbtt_GetCodepointKernAdvance(&font_info_, (int)prev_cp, (int)cp) * scale;
        w += (float)advance * scale;
        prev_cp = cp;
    }
    return w;
}


// 读取某字号的上下度量
void FontRenderer::Impl::GetLineMetrics(float font_size, float& ascent, float& descent)
{
    const float scale =
        stbtt_ScaleForPixelHeight(&font_info_, (float)(int)(font_size + 0.5f));

    int raw_ascent = 0, raw_descent = 0;
    stbtt_GetFontVMetrics(&font_info_, &raw_ascent, &raw_descent, NULL);

    ascent = (float)raw_ascent * scale;
    descent = -(float)raw_descent * scale;
}


// 读取某字号的自然行高
float FontRenderer::Impl::GetLineHeight(float font_size)
{
    const float scale =
        stbtt_ScaleForPixelHeight(&font_info_, (float)(int)(font_size + 0.5f));

    int raw_ascent = 0, raw_descent = 0, raw_gap = 0;
    stbtt_GetFontVMetrics(&font_info_, &raw_ascent, &raw_descent, &raw_gap);

    return (float)(raw_ascent - raw_descent + raw_gap) * scale;
}

// 构造与析构：Impl 建好字体，析构释放图集与映射
FontRenderer::FontRenderer(Renderer& renderer, const char* font_path, const FontConfig& config)
    : impl_(std::make_unique<Impl>(renderer.GetBackend(), font_path, config))
{
}

FontRenderer::~FontRenderer() = default;

const char* FontRenderer::GetFontPath() const
{
    return impl_->GetFontPath();
}

void FontRenderer::DrawText(float x, float y, const char* text, Color c, float font_size)
{
    impl_->DrawTextImpl(x, y, text, c, font_size);
}

void FontRenderer::CacheText(const char* text, float font_size)
{
    impl_->CacheText(text, font_size);
}

void FontRenderer::RemoveText(const char* text, float font_size)
{
    impl_->RemoveText(text, font_size);
}

bool FontRenderer::IsCached(const char* text, float font_size)
{
    return impl_->IsCached(text, font_size);
}

bool FontRenderer::ReleaseSize(float font_size)
{
    return impl_->ReleaseSize(font_size);
}

float FontRenderer::GetTextWidth(const char* text, float font_size)
{
    return impl_->GetTextWidth(text, font_size);
}

void FontRenderer::GetLineMetrics(float font_size, float& ascent, float& descent)
{
    impl_->GetLineMetrics(font_size, ascent, descent);
}

float FontRenderer::GetLineHeight(float font_size)
{
    return impl_->GetLineHeight(font_size);
}

} // namespace vu
