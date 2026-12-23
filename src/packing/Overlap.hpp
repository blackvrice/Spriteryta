#pragma once
// 페이지별로 겹치는 사각형 쌍을 찾는다 (x 축 훑기).

#include <algorithm>
#include <vector>

#include <spriteryta/core/Base.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE::detail {

struct PagedRect {
    u32 page;
    RectU rect;
    u32 index;
};

// report(a.index, b.index) → false 면 그만둔다
template <class Report>
void forEachOverlap(std::vector<PagedRect>& rects, Report&& report) {
    std::sort(rects.begin(), rects.end(), [](const PagedRect& a, const PagedRect& b) {
        return std::tie(a.page, a.rect.x, a.rect.y, a.index) < std::tie(b.page, b.rect.x, b.rect.y, b.index);
    });
    std::vector<usize> active;
    for (usize i = 0; i < rects.size(); ++i) {
        const PagedRect& r = rects[i];
        std::erase_if(active, [&](usize a) { return rects[a].page != r.page || rects[a].rect.right() <= r.rect.x; });
        for (const usize a : active) {
            if (rects[a].rect.intersects(r.rect) && !report(rects[a].index, r.index)) {
                return;
            }
        }
        active.push_back(i);
    }
}

} // namespace spriteryta::detail
