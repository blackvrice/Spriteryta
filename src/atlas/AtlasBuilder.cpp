#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <memory>
#include <numeric>
#include <unordered_map>

#include <spriteryta/atlas/AtlasBuilder.hpp>

#include "core/Internal.hpp"

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {
namespace {

// 저장할 이미지 하나 (중복을 합친 뒤)
struct Unique {
    PixelView pixels; // Trim 된 내용
    SpriteRegion region{};
};


struct Layout {
    std::vector<PackPlacement> placements;
    std::vector<SizeU> pages;
};

// 페이지 크기 규칙 (2의 거듭제곱 · 정사각형 · 최대 크기) 과 여백 계산
class Sizing {
public:
    Sizing(const AtlasBuildOptions& o) : m_options(o), m_max{o.maxWidth, o.maxHeight} { // NOLINT(google-explicit-constructor)
        if (o.powerOfTwo) {
            m_max = {std::bit_floor(m_max.width), std::bit_floor(m_max.height)};
        }
        if (o.square) {
            m_max.width = m_max.height = std::min(m_max.width, m_max.height);
        }
    }
    [[nodiscard]] SizeU maxPage() const noexcept { return m_max; }
    // 항목이 차지하는 칸: 내용 + 양쪽 extrusion + 한쪽 padding
    [[nodiscard]] SizeU cell(SizeU content) const noexcept {
        const u32 extra = 2 * m_options.extrusion + m_options.padding;
        return {content.width + extra, content.height + extra};
    }
    // 페이지 크기 → 칸을 채울 수 있는 크기 (마지막 칸의 padding 은 가장자리에 필요 없으므로 더한다). 자리가 없으면 0
    [[nodiscard]] SizeU bin(SizeU page) const noexcept {
        const u32 edge = 2 * m_options.border;
        if (page.width <= edge || page.height <= edge) {
            return {};
        }
        return {page.width - edge + m_options.padding, page.height - edge + m_options.padding};
    }
    // 채운 범위 (칸 좌표) → 규칙에 맞는 가장 작은 페이지
    [[nodiscard]] SizeU pageFor(SizeU usedCells) const noexcept {
        const u32 edge = 2 * m_options.border;
        SizeU p{usedCells.width - m_options.padding + edge, usedCells.height - m_options.padding + edge};
        if (m_options.powerOfTwo) {
            p = {std::bit_ceil(p.width), std::bit_ceil(p.height)};
        }
        if (m_options.square) {
            p.width = p.height = std::max(p.width, p.height);
        }
        return p;
    }

private:
    const AtlasBuildOptions& m_options;
    SizeU m_max;
};

SizeU placedSize(SizeU cell, bool rotated) noexcept { return rotated ? SizeU{cell.height, cell.width} : cell; }

std::vector<SizeU> usedExtents(std::span<const SizeU> cells, const PackResult& r) {
    std::vector<SizeU> used(r.pageCount);
    for (usize i = 0; i < cells.size(); ++i) {
        const PackPlacement& p = r.placements[i];
        if (p.placed) {
            const SizeU s = placedSize(cells[i], p.rotated);
            used[p.page].width = std::max(used[p.page].width, p.x + s.width);
            used[p.page].height = std::max(used[p.page].height, p.y + s.height);
        }
    }
    return used;
}

Result<PackResult> runPacker(const IPacker& packer, const PackRequest& request, bool check) {
    auto r = packer.pack(request);
    if (r && check) {
        if (auto ok = validatePacking(request, *r); !ok) {
            return makeError(ErrorCode::ValidationFailed, "custom packer returned an invalid layout: " + ok.error().message,
                             std::string(packer.name()));
        }
    }
    return r;
}

// 한 페이지에 모두 들어가는 작은 크기를 찾는다. 최대 크기로도 안 되면 빈 pages
Result<Layout> fitSinglePage(const IPacker& packer, bool check, const Sizing& sizing, std::span<const SizeU> cells,
                             const AtlasBuildOptions& o) {
    const bool allowRotation = o.allowRotation;
    const SizeU max = sizing.maxPage();
    u64 area = 0;
    u32 widest = 0;
    u32 tallest = 0;
    for (const SizeU c : cells) {
        area += c.area();
        widest = std::max(widest, allowRotation ? std::min(c.width, c.height) : c.width);
        tallest = std::max(tallest, allowRotation ? std::min(c.width, c.height) : c.height);
    }
    u32 side = 1;
    while (side < kMaxImageDimension && u64{side} * side < area) {
        side *= 2;
    }
    SizeU page{std::min(max.width, std::max(side, std::bit_ceil(widest))),
               std::min(max.height, std::max(side, std::bit_ceil(tallest)))};
    // 넓이만으로는 절반 크기도 될 수 있다: 가로가 긴 후보부터 본다
    if (o.square) {
        page.width = page.height = std::max(page.width, page.height);
    } else if (u64{page.width} * (page.height / 2) >= area && page.height / 2 >= tallest) {
        page.height /= 2;
    }
    while (true) {
        const SizeU bin = sizing.bin(page);
        if (!bin.empty() && bin.area() >= area) {
            auto r = runPacker(packer, {cells, bin, 1, allowRotation, true}, check);
            if (!r) {
                return r.failure();
            }
            if (r->unplaced == 0) {
                const SizeU fitted = sizing.pageFor(usedExtents(cells, *r)[0]);
                // 2의 거듭제곱 · 정사각형으로 키운 크기가 최대를 넘지 않는 것은 maxPage 가 같은 규칙을 따르므로 보장된다
                return Layout{std::move(r->placements), {fitted}};
            }
        }
        if (page == max) {
            return Layout{};
        }
        if (o.square) {
            page.width = page.height = static_cast<u32>(std::min<u64>(max.width, u64{page.width} * 2));
        } else if ((page.width <= page.height || page.height == max.height) && page.width < max.width) {
            page.width = static_cast<u32>(std::min<u64>(max.width, u64{page.width} * 2));
        } else {
            page.height = static_cast<u32>(std::min<u64>(max.height, u64{page.height} * 2));
        }
    }
}

Result<Layout> layoutPages(const IPacker& packer, bool check, const AtlasBuildOptions& o, const Sizing& sizing,
                           std::span<const SizeU> cells) {
    const bool fit = o.sizeMode == AtlasSizeMode::Fit;
    if (fit) {
        auto single = fitSinglePage(packer, check, sizing, cells, o);
        if (!single || !single->pages.empty()) {
            return single;
        }
    }
    auto r = runPacker(packer, {cells, sizing.bin(sizing.maxPage()), o.maxPages, o.allowRotation, false}, check);
    if (!r) {
        return r.failure();
    }
    if (r->unplaced != 0) {
        return makeError(ErrorCode::OutOfRange, std::to_string(r->unplaced) + " sprites do not fit in " +
                                                    std::to_string(o.maxPages) + " pages of " +
                                                    detail::sizeText(sizing.maxPage()));
    }
    Layout layout{std::move(r->placements), {}};
    const u32 pageCount = r->pageCount;
    if (!fit) {
        layout.pages.assign(pageCount, sizing.maxPage());
        return layout;
    }
    // 마지막 페이지는 대개 덜 찬다 — 그 페이지의 항목만 작은 크기로 다시 놓는다
    std::vector<u32> lastItems;
    std::vector<SizeU> lastCells;
    for (u32 i = 0; i < cells.size(); ++i) {
        if (layout.placements[i].page == pageCount - 1) {
            lastItems.push_back(i);
            lastCells.push_back(cells[i]);
        }
    }
    auto last = fitSinglePage(packer, check, sizing, lastCells, o);
    if (!last) {
        return last.failure();
    }
    for (const SizeU used : usedExtents(cells, PackResult{layout.placements, pageCount, 0})) {
        layout.pages.push_back(sizing.pageFor(used));
    }
    if (!last->pages.empty() && last->pages[0].area() < layout.pages.back().area()) {
        layout.pages.back() = last->pages[0];
        for (usize k = 0; k < lastItems.size(); ++k) {
            layout.placements[lastItems[k]] = last->placements[k];
            layout.placements[lastItems[k]].page = pageCount - 1;
        }
    }
    return layout;
}

// 내용을 페이지에 쓴다. 바깥 extrusion 픽셀은 가장 가까운 가장자리 픽셀로 채운다
void blit(PixelBuffer& page, const Unique& u, u32 extrusion) noexcept {
    const RectU r = u.region.rect;
    const u32 e = extrusion;
    if (!u.region.rotated) {
        const usize rowBytes = usize{r.width} * kBytesPerPixel;
        for (u32 y = 0; y < r.height; ++y) {
            std::memcpy(page.pixel(r.x, r.y + y), u.pixels.pixel(0, y), rowBytes);
        }
    } else {
        for (u32 y = 0; y < r.height; ++y) {
            for (u32 x = 0; x < r.width; ++x) {
                // 시계 방향 90도: 원본 (sx, sy) → (높이 - 1 - sy, sx)
                std::memcpy(page.pixel(r.x + x, r.y + y), u.pixels.pixel(y, r.width - 1 - x), kBytesPerPixel);
            }
        }
    }
    if (e == 0) {
        return;
    }
    for (u32 y = r.y; y < r.y + r.height; ++y) {
        for (u32 k = 1; k <= e; ++k) {
            std::memcpy(page.pixel(r.x - k, y), page.pixel(r.x, y), kBytesPerPixel);
            std::memcpy(page.pixel(r.x + r.width - 1 + k, y), page.pixel(r.x + r.width - 1, y), kBytesPerPixel);
        }
    }
    const usize wide = (usize{r.width} + 2 * usize{e}) * kBytesPerPixel;
    for (u32 k = 1; k <= e; ++k) {
        std::memcpy(page.pixel(r.x - e, r.y - k), page.pixel(r.x - e, r.y), wide);
        std::memcpy(page.pixel(r.x - e, r.y + r.height - 1 + k), page.pixel(r.x - e, r.y + r.height - 1), wide);
    }
}

u64 hashPixels(PixelView v) noexcept {
    const u32 dims[2] = {v.width(), v.height()};
    u64 h = (detail::kFnvOffset ^ dims[0]) * detail::kFnvPrime;
    h = (h ^ dims[1]) * detail::kFnvPrime;
    for (u32 y = 0; y < v.height(); ++y) {
        // 픽셀 단위 FNV — 후보를 고르는 용도일 뿐이고, 같은지는 항상 픽셀을 비교해 정한다
        const u8* p = v.pixel(0, y);
        for (u32 x = 0; x < v.width(); ++x, p += kBytesPerPixel) {
            u32 px = 0;
            std::memcpy(&px, p, sizeof(px));
            h = (h ^ px) * detail::kFnvPrime;
        }
    }
    return h;
}

Result<void> checkOptions(const AtlasBuildOptions& o) {
    if (o.maxWidth == 0 || o.maxHeight == 0) {
        return makeError(ErrorCode::InvalidArgument, "maximum atlas size is zero");
    }
    if (o.maxWidth > kMaxImageDimension || o.maxHeight > kMaxImageDimension) {
        return makeError(ErrorCode::OutOfRange,
                         "maximum atlas size exceeds " + std::to_string(kMaxImageDimension) + " pixels");
    }
    if (o.padding > 4096 || o.border > 4096 || o.extrusion > 4096) {
        return makeError(ErrorCode::OutOfRange, "padding, border and extrusion must be at most 4096");
    }
    return {};
}

} // namespace

Result<SpriteId> AtlasBuilder::addSprite(SpriteDescriptor descriptor, PixelView pixels) {
    auto copy = PixelBuffer::copyOf(pixels);
    if (!copy) {
        return makeError(copy.error().code, copy.error().message, descriptor.name);
    }
    return addSprite(std::move(descriptor), std::move(*copy));
}

Result<SpriteId> AtlasBuilder::addSprite(SpriteDescriptor d, PixelBuffer pixels) {
    if (d.name.empty()) {
        return makeError(ErrorCode::InvalidArgument, "sprite name is empty");
    }
    if (pixels.empty()) {
        return makeError(ErrorCode::InvalidArgument, "sprite image is empty", d.name);
    }
    if (!std::isfinite(d.pivot.x) || !std::isfinite(d.pivot.y)) {
        return makeError(ErrorCode::InvalidArgument, "pivot is not finite", d.name);
    }
    if (u64{d.border.left} + d.border.right > pixels.width() || u64{d.border.top} + d.border.bottom > pixels.height()) {
        return makeError(ErrorCode::InvalidArgument, "nine-slice border exceeds the image", d.name);
    }
    if (!d.id.valid()) {
        d.id = SpriteId::fromName(d.name);
    }
    return detail::guarded([&]() -> Result<SpriteId> {
        const SpriteId id = d.id;
        m_sprites.reserve(m_sprites.size() == m_sprites.capacity() ? m_sprites.size() * 2 + 16 : 0);
        if (!m_names.insert(d.name).second) {
            return makeError(ErrorCode::AlreadyExists, "duplicate sprite name", d.name);
        }
        m_sprites.push_back(Entry{std::move(d), std::move(pixels)});
        return id;
    });
}

Result<void> AtlasBuilder::addSheet(const SpriteSheet& sheet, PixelView image, std::string_view namePrefix) {
    if (image.size() != sheet.imageSize()) {
        return makeError(ErrorCode::InvalidArgument, "image is " + detail::sizeText(image.size()) + " but the sheet expects " +
                                                         detail::sizeText(sheet.imageSize()));
    }
    return detail::guarded([&]() -> Result<void> {
        std::vector<Entry> added;
        for (const SpriteFrame& f : sheet.frames()) {
            auto pixels = extractSprite(f, image);
            if (!pixels) {
                return pixels.failure();
            }
            SpriteDescriptor d{std::string(namePrefix) + f.name, namePrefix.empty() ? f.id : SpriteId{}, f.pivot, f.border,
                               f.durationMs, f.metadata};
            added.push_back({std::move(d), std::move(*pixels)});
        }
        const usize before = m_sprites.size();
        for (Entry& e : added) {
            if (auto id = addSprite(std::move(e.descriptor), std::move(e.pixels)); !id) {
                while (m_sprites.size() > before) {
                    m_names.erase(m_sprites.back().descriptor.name);
                    m_sprites.pop_back();
                }
                return id.failure();
            }
        }
        return {};
    });
}

Result<AtlasBuildResult> AtlasBuilder::build(const AtlasBuildOptions& o) const {
    if (auto ok = checkOptions(o); !ok) {
        return ok.failure();
    }
    if (m_sprites.empty()) {
        return makeError(ErrorCode::InvalidArgument, "no sprites to pack");
    }
    return detail::guarded([&]() -> Result<AtlasBuildResult> {
        const Sizing sizing(o);
        const SizeU bin = sizing.bin(sizing.maxPage());
        AtlasStatistics stats;
        std::vector<SpriteFrame> frames;
        std::vector<Unique> uniques;
        std::vector<SizeU> cells;
        std::vector<u32> uniqueOf;
        std::unordered_multimap<u64, u32> byHash; // 순회하지 않는다 — 후보 중 번호가 가장 작은 것을 고른다
        frames.reserve(m_sprites.size());
        uniqueOf.reserve(m_sprites.size());

        std::vector<u32> order(m_sprites.size());
        std::iota(order.begin(), order.end(), 0u);
        std::sort(order.begin(), order.end(),
                  [&](u32 a, u32 b) { return m_sprites[a].descriptor.name < m_sprites[b].descriptor.name; });
        for (const u32 spriteIndex : order) {
            const Entry& e = m_sprites[spriteIndex];
            const PixelView image = e.pixels.view();
            RectU source{0, 0, image.width(), image.height()};
            stats.sourceArea += image.size().area();
            if (!visibleBounds(image, o.alphaThreshold)) {
                ++stats.transparentCount;
            }
            if (o.trim) {
                auto t = trimRect(image, o.alphaThreshold, o.transparentPolicy);
                if (!t) {
                    return makeError(t.error().code, t.error().message, e.descriptor.name);
                }
                if (*t != source) {
                    ++stats.trimmedCount;
                }
                source = *t;
            }
            const auto content = image.subView(source);
            if (!content) {
                return content.failure();
            }
            const SizeU cell = sizing.cell(source.size());
            const bool ok = (cell.width <= bin.width && cell.height <= bin.height) ||
                            (o.allowRotation && cell.height <= bin.width && cell.width <= bin.height);
            if (!ok) {
                return makeError(ErrorCode::OutOfRange,
                                 "sprite " + detail::sizeText(source.size()) + " does not fit in a " +
                                     detail::sizeText(sizing.maxPage()) + " page with the current margins",
                                 e.descriptor.name);
            }
            u32 unique = static_cast<u32>(uniques.size());
            if (o.detectDuplicates) {
                const u64 h = hashPixels(*content);
                const auto [first, last] = byHash.equal_range(h);
                for (auto it = first; it != last; ++it) {
                    if (it->second < unique && pixelsEqual(uniques[it->second].pixels, *content)) {
                        unique = it->second;
                    }
                }
                if (unique == uniques.size()) {
                    byHash.emplace(h, unique);
                }
            }
            if (unique == uniques.size()) {
                uniques.push_back({*content, {}});
                cells.push_back(cell);
                stats.contentArea += source.size().area();
            } else {
                ++stats.duplicateCount;
            }
            uniqueOf.push_back(unique);

            SpriteFrame f;
            f.id = e.descriptor.id;
            f.name = e.descriptor.name;
            f.originalSize = image.size();
            f.sourceRect = source;
            f.pivot = e.descriptor.pivot;
            f.border = e.descriptor.border;
            f.durationMs = e.descriptor.durationMs;
            f.metadata = e.descriptor.metadata;
            frames.push_back(std::move(f));
        }

        std::unique_ptr<IPacker> builtin;
        if (o.customPacker == nullptr) {
            if (o.algorithm == PackAlgorithm::Shelf) {
                builtin = std::make_unique<ShelfPacker>();
            } else {
                builtin = std::make_unique<MaxRectsPacker>(o.heuristic);
            }
        }
        const IPacker& packer = o.customPacker != nullptr ? *o.customPacker : *builtin;
        auto layout = layoutPages(packer, o.customPacker != nullptr, o, sizing, cells);
        if (!layout) {
            return layout.failure();
        }

        AtlasBuildResult result;
        std::vector<AtlasPage> pages;
        for (const SizeU size : layout->pages) {
            auto image = PixelBuffer::create(size);
            if (!image) {
                return image.failure();
            }
            result.images.push_back(std::move(*image));
            pages.push_back({size, {}});
            stats.pageArea += size.area();
        }
        for (u32 i = 0; i < uniques.size(); ++i) {
            const PackPlacement& p = layout->placements[i];
            const SizeU s = placedSize(uniques[i].pixels.size(), p.rotated);
            const u32 offset = o.border + o.extrusion;
            uniques[i].region = {p.page, {p.x + offset, p.y + offset, s.width, s.height}, p.rotated};
            stats.rotatedCount += p.rotated ? 1u : 0u;
            blit(result.images[p.page], uniques[i], o.extrusion);
        }
        for (usize i = 0; i < frames.size(); ++i) {
            frames[i].region = uniques[uniqueOf[i]].region;
        }
        stats.spriteCount = static_cast<u32>(frames.size());
        stats.uniqueCount = static_cast<u32>(uniques.size());
        stats.pageCount = static_cast<u32>(pages.size());
        auto atlas = TextureAtlas::create(std::move(pages), std::move(frames));
        if (!atlas) {
            return atlas.failure();
        }
        result.atlas = std::move(*atlas);
        result.statistics = stats;
        return result;
    });
}

Result<PixelBuffer> extractSprite(const SpriteFrame& f, PixelView page) {
    if (auto ok = validateFrame(f, page.size()); !ok) {
        return ok.failure();
    }
    auto out = PixelBuffer::create(f.originalSize);
    if (!out) {
        return out;
    }
    const RectU r = f.region.rect;
    for (u32 y = 0; y < f.sourceRect.height; ++y) {
        for (u32 x = 0; x < f.sourceRect.width; ++x) {
            const u8* src = f.region.rotated ? page.pixel(r.x + r.width - 1 - y, r.y + x) : page.pixel(r.x + x, r.y + y);
            std::memcpy(out->pixel(f.sourceRect.x + x, f.sourceRect.y + y), src, kBytesPerPixel);
        }
    }
    return out;
}

} // namespace spriteryta
