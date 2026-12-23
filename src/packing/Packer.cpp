#include <algorithm>
#include <limits>
#include <numeric>
#include <tuple>

#include <spriteryta/packing/Packer.hpp>

#include "core/Internal.hpp"
#include "packing/Overlap.hpp"

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {
namespace {

Result<void> checkRequest(const PackRequest& r) {
    if (r.bin.empty()) {
        return makeError(ErrorCode::InvalidArgument, "page size is zero");
    }
    if (r.items.size() >= std::numeric_limits<u32>::max()) {
        return makeError(ErrorCode::OutOfRange, "too many items");
    }
    for (usize i = 0; i < r.items.size(); ++i) {
        if (r.items[i].empty()) {
            return makeError(ErrorCode::InvalidArgument, "item size is zero", "item " + std::to_string(i));
        }
    }
    return {};
}

bool fits(SizeU s, SizeU bin) noexcept { return s.width <= bin.width && s.height <= bin.height; }

std::vector<u32> sortedOrder(const PackRequest& r, bool byHeight) {
    std::vector<u32> order(r.items.size());
    std::iota(order.begin(), order.end(), 0u);
    std::sort(order.begin(), order.end(), [&](u32 a, u32 b) {
        const SizeU sa = r.items[a];
        const SizeU sb = r.items[b];
        if (byHeight) {
            const u32 ha = r.allowRotation ? std::min(sa.width, sa.height) : sa.height;
            const u32 hb = r.allowRotation ? std::min(sb.width, sb.height) : sb.height;
            const u32 wa = r.allowRotation ? std::max(sa.width, sa.height) : sa.width;
            const u32 wb = r.allowRotation ? std::max(sb.width, sb.height) : sb.width;
            return std::tuple(hb, wb, a) < std::tuple(ha, wa, b);
        }
        const auto key = [](SizeU s) { return std::tuple(std::max(s.width, s.height), std::min(s.width, s.height)); };
        return key(sa) != key(sb) ? key(sa) > key(sb) : a < b;
    });
    return order;
}

struct Shelf {
    u32 page;
    u32 y;
    u32 height;
    u32 used; // 채운 폭
};

struct FreeList {
    std::vector<RectU> rects;
};

struct Candidate {
    u64 primary = std::numeric_limits<u64>::max();
    u64 secondary = std::numeric_limits<u64>::max();
    u32 x = 0;
    u32 y = 0;
    bool rotated = false;
    bool found = false;
};

void scoreInto(Candidate& best, const std::vector<RectU>& free, SizeU s, bool rotated, MaxRectsHeuristic h) noexcept {
    for (const RectU& f : free) {
        if (s.width > f.width || s.height > f.height) {
            continue;
        }
        const u64 dx = f.width - s.width;
        const u64 dy = f.height - s.height;
        const u64 shortSide = std::min(dx, dy);
        const u64 longSide = std::max(dx, dy);
        u64 p = shortSide;
        u64 q = longSide;
        if (h == MaxRectsHeuristic::BestAreaFit) {
            p = f.size().area() - s.area();
            q = shortSide;
        } else if (h == MaxRectsHeuristic::BestLongSideFit) {
            p = longSide;
            q = shortSide;
        }
        // 동점이면 위 → 왼쪽 → 회전 안 함 순서로 정해 결과가 목록 순서에 기대지 않게 한다
        if (!best.found || std::tie(p, q, f.y, f.x, rotated) <
                               std::tie(best.primary, best.secondary, best.y, best.x, best.rotated)) {
            best = {p, q, f.x, f.y, rotated, true};
        }
    }
}

bool contains(const RectU& outer, const RectU& inner) noexcept {
    return outer.x <= inner.x && outer.y <= inner.y && inner.right() <= outer.right() && inner.bottom() <= outer.bottom();
}

// used 를 놓은 뒤 남은 최대 직사각형 목록을 다시 만든다. fresh 는 재사용하는 작업 공간
void splitFree(std::vector<RectU>& free, const RectU& used, std::vector<RectU>& fresh) {
    fresh.clear();
    usize kept = 0;
    for (usize i = 0; i < free.size(); ++i) {
        const RectU f = free[i];
        if (!f.intersects(used)) {
            free[kept++] = f;
            continue;
        }
        const u32 right = static_cast<u32>(used.right());
        const u32 bottom = static_cast<u32>(used.bottom());
        if (used.x > f.x) {
            fresh.push_back({f.x, f.y, used.x - f.x, f.height});
        }
        if (right < f.right()) {
            fresh.push_back({right, f.y, static_cast<u32>(f.right() - right), f.height});
        }
        if (used.y > f.y) {
            fresh.push_back({f.x, f.y, f.width, used.y - f.y});
        }
        if (bottom < f.bottom()) {
            fresh.push_back({f.x, bottom, f.width, static_cast<u32>(f.bottom() - bottom)});
        }
    }
    free.resize(kept);
    // 새 조각만 검사하면 된다: 남은 조각은 잘린 조각에 들어 있지 않았으므로 그 부분인 새 조각에도 들어가지 않는다
    for (usize i = 0; i < fresh.size(); ++i) {
        bool redundant = false;
        for (usize k = 0; k < kept && !redundant; ++k) {
            redundant = contains(free[k], fresh[i]);
        }
        for (usize j = 0; j < fresh.size() && !redundant; ++j) {
            redundant = j != i && contains(fresh[j], fresh[i]) && (fresh[j] != fresh[i] || j < i);
        }
        if (!redundant) {
            free.push_back(fresh[i]);
        }
    }
}

} // namespace

Result<PackResult> ShelfPacker::pack(const PackRequest& r) const {
    if (auto ok = checkRequest(r); !ok) {
        return ok.failure();
    }
    return detail::guarded([&]() -> Result<PackResult> {
        PackResult out;
        out.placements.resize(r.items.size());
        std::vector<Shelf> shelves;
        std::vector<u32> pageBottom; // 페이지마다 마지막 선반의 아래쪽
        for (const u32 i : sortedOrder(r, true)) {
            SizeU s = r.items[i];
            bool rotated = false;
            // 눕히면 선반이 낮아질 때, 또는 돌려야만 들어갈 때 돌린다
            if (r.allowRotation && (s.height > s.width || !fits(s, r.bin)) && fits({s.height, s.width}, r.bin)) {
                s = {s.height, s.width};
                rotated = true;
            }
            PackPlacement& p = out.placements[i];
            if (fits(s, r.bin)) {
                // 높이 낭비가 가장 적은 선반 (같으면 먼저 만든 선반)
                Shelf* best = nullptr;
                for (Shelf& shelf : shelves) {
                    if (shelf.height >= s.height && r.bin.width - shelf.used >= s.width &&
                        (best == nullptr || shelf.height < best->height)) {
                        best = &shelf;
                    }
                }
                if (best == nullptr) {
                    u32 page = 0;
                    while (page < pageBottom.size() && r.bin.height - pageBottom[page] < s.height) {
                        ++page;
                    }
                    if (page == pageBottom.size() && (r.maxPages == 0 || page < r.maxPages)) {
                        pageBottom.push_back(0);
                    }
                    if (page < pageBottom.size()) {
                        shelves.push_back({page, pageBottom[page], s.height, 0});
                        pageBottom[page] += s.height;
                        best = &shelves.back();
                    }
                }
                if (best != nullptr) {
                    p = {true, rotated, best->page, best->used, best->y};
                    best->used += s.width;
                }
            }
            if (!p.placed) {
                ++out.unplaced;
                if (r.stopAtFirstFailure) {
                    break;
                }
            }
        }
        out.pageCount = static_cast<u32>(pageBottom.size());
        return out;
    });
}

std::string_view MaxRectsPacker::name() const noexcept {
    switch (m_heuristic) {
    case MaxRectsHeuristic::BestAreaFit: return "maxrects-baf";
    case MaxRectsHeuristic::BestLongSideFit: return "maxrects-blsf";
    case MaxRectsHeuristic::BestShortSideFit: break;
    }
    return "maxrects-bssf";
}

Result<PackResult> MaxRectsPacker::pack(const PackRequest& r) const {
    if (auto ok = checkRequest(r); !ok) {
        return ok.failure();
    }
    return detail::guarded([&]() -> Result<PackResult> {
        PackResult out;
        out.placements.resize(r.items.size());
        std::vector<FreeList> pages;
        std::vector<RectU> scratch;
        for (const u32 i : sortedOrder(r, false)) {
            const SizeU s = r.items[i];
            const SizeU t{s.height, s.width};
            const bool canRotate = r.allowRotation && s.width != s.height && fits(t, r.bin);
            PackPlacement& p = out.placements[i];
            if (fits(s, r.bin) || canRotate) {
                for (u32 page = 0; !p.placed; ++page) {
                    if (page == pages.size()) {
                        if (r.maxPages != 0 && page >= r.maxPages) {
                            break;
                        }
                        pages.push_back({{RectU{0, 0, r.bin.width, r.bin.height}}});
                    }
                    Candidate best;
                    scoreInto(best, pages[page].rects, s, false, m_heuristic);
                    if (canRotate) {
                        scoreInto(best, pages[page].rects, t, true, m_heuristic);
                    }
                    if (best.found) {
                        const SizeU used = best.rotated ? t : s;
                        p = {true, best.rotated, page, best.x, best.y};
                        splitFree(pages[page].rects, {best.x, best.y, used.width, used.height}, scratch);
                    }
                }
            }
            if (!p.placed) {
                ++out.unplaced;
                if (r.stopAtFirstFailure) {
                    break;
                }
            }
        }
        out.pageCount = static_cast<u32>(pages.size());
        return out;
    });
}

Result<void> validatePacking(const PackRequest& r, const PackResult& result) {
    return detail::guarded([&]() -> Result<void> {
        if (result.placements.size() != r.items.size()) {
            return makeError(ErrorCode::ValidationFailed, "placement count does not match the item count");
        }
        if (r.maxPages != 0 && result.pageCount > r.maxPages) {
            return makeError(ErrorCode::ValidationFailed, "page count exceeds the limit");
        }
        std::vector<detail::PagedRect> rects;
        u32 unplaced = 0;
        for (u32 i = 0; i < result.placements.size(); ++i) {
            const PackPlacement& p = result.placements[i];
            const std::string where = "item " + std::to_string(i);
            if (!p.placed) {
                ++unplaced;
                continue;
            }
            if (p.rotated && !r.allowRotation) {
                return makeError(ErrorCode::ValidationFailed, "item was rotated although rotation is disabled", where);
            }
            const SizeU s = r.items[i];
            const RectU rect{p.x, p.y, p.rotated ? s.height : s.width, p.rotated ? s.width : s.height};
            if (p.page >= result.pageCount || !rect.fitsIn(r.bin)) {
                return makeError(ErrorCode::ValidationFailed, "item is outside its page", where);
            }
            rects.push_back({p.page, rect, i});
        }
        if (unplaced > result.unplaced || (!r.stopAtFirstFailure && unplaced != result.unplaced)) {
            if (!r.stopAtFirstFailure || result.unplaced == 0) {
                return makeError(ErrorCode::ValidationFailed, "unplaced count is wrong");
            }
        }
        std::string overlap;
        detail::forEachOverlap(rects, [&](u32 a, u32 b) {
            overlap = "items " + std::to_string(std::min(a, b)) + " and " + std::to_string(std::max(a, b));
            return false;
        });
        if (!overlap.empty()) {
            return makeError(ErrorCode::ValidationFailed, "placements overlap", overlap);
        }
        return {};
    });
}

} // namespace spriteryta
