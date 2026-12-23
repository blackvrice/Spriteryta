#include <algorithm>
#include <numeric>
#include <unordered_set>

#include <spriteryta/sheet/SpriteSheet.hpp>
#include <spriteryta/sprite/Trim.hpp>

#include "core/Internal.hpp"

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {
namespace {

std::string numberedName(const std::string& prefix, usize i) {
    std::string n = std::to_string(i);
    if (n.size() < 4) {
        n.insert(0, 4 - n.size(), '0');
    }
    return prefix + n;
}

SpriteFrame makeSheetFrame(std::string name, const RectU& rect, const SpritePivot& pivot, u32 durationMs) {
    SpriteFrame f;
    f.id = SpriteId::fromName(name);
    f.name = std::move(name);
    f.originalSize = rect.size();
    f.sourceRect = {0, 0, rect.width, rect.height};
    f.region = {0, rect, false};
    f.pivot = pivot;
    f.durationMs = durationMs;
    return f;
}

Result<SpriteSheet> framesFromRects(SizeU imageSize, std::span<const RectU> rects, const SheetFrameOptions& options) {
    std::vector<SpriteFrame> frames;
    frames.reserve(rects.size());
    for (const RectU& r : rects) {
        frames.push_back(makeSheetFrame(numberedName(options.namePrefix, frames.size()), r, options.pivot, options.durationMs));
    }
    return SpriteSheet::create({}, imageSize, std::move(frames));
}

// 한 축에 들어가는 칸 수와 남는 픽셀. extent = 여백을 뺀 길이
struct AxisFit {
    u32 count = 0;
    u32 leftover = 0;
};
AxisFit fitAxis(u32 extent, u32 cell, u32 spacing) noexcept {
    const u64 step = u64{cell} + spacing;
    const u64 count = (u64{extent} + spacing) / step;
    const u64 used = count == 0 ? 0 : count * step - spacing;
    return {static_cast<u32>(count), static_cast<u32>(extent - used)};
}

Result<SizeU> usableArea(SizeU image, const SpritePadding& margin) {
    if (!detail::dimensionsValid(image)) {
        return makeError(image.empty() ? ErrorCode::InvalidArgument : ErrorCode::OutOfRange,
                         "sheet image size " + detail::sizeText(image) + " is invalid");
    }
    if (u64{margin.left} + margin.right >= image.width || u64{margin.top} + margin.bottom >= image.height) {
        return makeError(ErrorCode::ValidationFailed, "margins leave no usable area in the image " + detail::sizeText(image));
    }
    return SizeU{image.width - margin.left - margin.right, image.height - margin.top - margin.bottom};
}

Result<SpriteSheet> splitGridImpl(SizeU image, const PixelView* pixels, const GridSplitOptions& o) {
    if (o.frameSize.empty()) {
        return makeError(ErrorCode::InvalidArgument, "frame size is zero");
    }
    if (o.emptyFrames == EmptyFramePolicy::Remove && pixels == nullptr) {
        return makeError(ErrorCode::InvalidArgument, "removing empty frames needs the image pixels");
    }
    const auto area = usableArea(image, o.margin);
    if (!area) {
        return area.failure();
    }
    const AxisFit cols = fitAxis(area->width, o.frameSize.width, o.spacingX);
    const AxisFit rows = fitAxis(area->height, o.frameSize.height, o.spacingY);
    if (cols.count == 0 || rows.count == 0) {
        return makeError(ErrorCode::OutOfRange, "frame " + detail::sizeText(o.frameSize) + " does not fit in the usable area " +
                                                    detail::sizeText(*area));
    }
    if (o.requireExactFit && (cols.leftover != 0 || rows.leftover != 0)) {
        return makeError(ErrorCode::ValidationFailed, "image is not an exact multiple of the frame size (" +
                                                          std::to_string(cols.leftover) + ", " +
                                                          std::to_string(rows.leftover) + " pixels left)");
    }
    const u64 cells = u64{cols.count} * rows.count;
    const auto cellRect = [&](u64 i) {
        const u64 c = o.order == SheetOrder::RowMajor ? i % cols.count : i / rows.count;
        const u64 r = o.order == SheetOrder::RowMajor ? i / cols.count : i % rows.count;
        return RectU{static_cast<u32>(o.margin.left + c * (u64{o.frameSize.width} + o.spacingX)),
                     static_cast<u32>(o.margin.top + r * (u64{o.frameSize.height} + o.spacingY)), o.frameSize.width,
                     o.frameSize.height};
    };
    std::vector<RectU> rects;
    const u64 total = o.frameOrder.empty() ? cells : o.frameOrder.size();
    for (u64 i = 0; i < total; ++i) {
        if (o.maxFrames != 0 && rects.size() >= o.maxFrames) {
            break;
        }
        const u64 cell = o.frameOrder.empty() ? i : o.frameOrder[static_cast<usize>(i)];
        if (cell >= cells) {
            return makeError(ErrorCode::OutOfRange, "frame order refers to cell " + std::to_string(cell) + " but the grid has " +
                                                        std::to_string(cells) + " cells");
        }
        const RectU rect = cellRect(cell);
        if (o.emptyFrames == EmptyFramePolicy::Remove) {
            const auto sub = pixels->subView(rect);
            if (!sub) {
                return sub.failure();
            }
            if (!visibleBounds(*sub, o.alphaThreshold)) {
                continue;
            }
        }
        rects.push_back(rect);
    }
    if (rects.empty()) {
        return makeError(ErrorCode::ValidationFailed, "every frame is fully transparent");
    }
    return framesFromRects(image, rects, o.frame);
}

Result<SpriteSheet> splitCountImpl(SizeU image, const PixelView* pixels, u32 columns, u32 rows, const GridSplitOptions& o) {
    if (columns == 0 || rows == 0) {
        return makeError(ErrorCode::InvalidArgument, "column and row counts must be at least 1");
    }
    const auto area = usableArea(image, o.margin);
    if (!area) {
        return area.failure();
    }
    const u64 gapX = u64{columns - 1} * o.spacingX;
    const u64 gapY = u64{rows - 1} * o.spacingY;
    if (gapX >= area->width || gapY >= area->height) {
        return makeError(ErrorCode::ValidationFailed, "spacing leaves no room for the frames");
    }
    const u64 w = area->width - gapX;
    const u64 h = area->height - gapY;
    if (w % columns != 0 || h % rows != 0) {
        return makeError(ErrorCode::ValidationFailed, "usable area " + detail::sizeText(*area) + " does not divide into " +
                                                          std::to_string(columns) + "x" + std::to_string(rows) + " frames");
    }
    GridSplitOptions g = o;
    g.frameSize = {static_cast<u32>(w / columns), static_cast<u32>(h / rows)};
    return splitGridImpl(image, pixels, g);
}

// 가로로 이어진 보이는 픽셀 구간 [x0, x1)
struct Run {
    u32 x0;
    u32 x1;
    u32 y;
};

u32 findRoot(std::vector<u32>& parent, u32 i) noexcept {
    while (parent[i] != i) {
        parent[i] = parent[parent[i]];
        i = parent[i];
    }
    return i;
}
void unite(std::vector<u32>& parent, u32 a, u32 b) noexcept {
    a = findRoot(parent, a);
    b = findRoot(parent, b);
    if (a != b) {
        parent[std::max(a, b)] = std::min(a, b);
    }
}

RectU unionRect(const RectU& a, const RectU& b) noexcept {
    const u32 x = std::min(a.x, b.x);
    const u32 y = std::min(a.y, b.y);
    return {x, y, static_cast<u32>(std::max(a.right(), b.right()) - x), static_cast<u32>(std::max(a.bottom(), b.bottom()) - y)};
}

// 경계 상자가 distance 이하로 떨어져 있으면 합친다 (더 합칠 것이 없을 때까지)
void mergeClose(std::vector<RectU>& boxes, u32 distance) {
    bool changed = true;
    while (changed) {
        changed = false;
        std::sort(boxes.begin(), boxes.end(), [](const RectU& a, const RectU& b) {
            return std::tie(a.x, a.y, a.width, a.height) < std::tie(b.x, b.y, b.width, b.height);
        });
        std::vector<RectU> out;
        std::vector<bool> used(boxes.size(), false);
        for (usize i = 0; i < boxes.size(); ++i) {
            if (used[i]) {
                continue;
            }
            RectU acc = boxes[i];
            for (usize j = i + 1; j < boxes.size() && boxes[j].x <= acc.right() + distance; ++j) {
                if (used[j]) {
                    continue;
                }
                const RectU& b = boxes[j];
                if (b.y <= acc.bottom() + distance && acc.y <= b.bottom() + distance) {
                    acc = unionRect(acc, b);
                    used[j] = true;
                    changed = true;
                }
            }
            out.push_back(acc);
        }
        boxes = std::move(out);
    }
}

// 줄 단위로 묶어 정렬한다: 앞 상자의 세로 중심보다 위에서 시작하는 상자는 같은 줄이다
void sortBanded(std::vector<RectU>& boxes, SheetOrder order) {
    const auto major = [&](const RectU& r) { return order == SheetOrder::RowMajor ? r.y : r.x; };
    const auto minor = [&](const RectU& r) { return order == SheetOrder::RowMajor ? r.x : r.y; };
    const auto extent = [&](const RectU& r) { return order == SheetOrder::RowMajor ? r.height : r.width; };
    std::sort(boxes.begin(), boxes.end(), [&](const RectU& a, const RectU& b) {
        return std::pair(major(a), minor(a)) < std::pair(major(b), minor(b));
    });
    for (usize start = 0; start < boxes.size();) {
        const u64 limit = u64{major(boxes[start])} + (extent(boxes[start]) + 1) / 2;
        usize end = start + 1;
        while (end < boxes.size() && major(boxes[end]) < limit) {
            ++end;
        }
        std::sort(boxes.begin() + static_cast<std::ptrdiff_t>(start), boxes.begin() + static_cast<std::ptrdiff_t>(end),
                  [&](const RectU& a, const RectU& b) { return std::pair(minor(a), major(a)) < std::pair(minor(b), major(b)); });
        start = end;
    }
}

} // namespace

Result<SpriteSheet> SpriteSheet::create(std::string imageName, SizeU imageSize, std::vector<SpriteFrame> frames) {
    if (!detail::dimensionsValid(imageSize)) {
        return makeError(imageSize.empty() ? ErrorCode::InvalidArgument : ErrorCode::OutOfRange,
                         "sheet image size " + detail::sizeText(imageSize) + " is invalid");
    }
    return detail::guarded([&]() -> Result<SpriteSheet> {
        std::unordered_set<std::string_view> names;
        std::unordered_set<u64> ids;
        for (SpriteFrame& f : frames) {
            if (!f.id.valid()) {
                f.id = SpriteId::fromName(f.name);
            }
            if (auto ok = validateFrame(f, imageSize); !ok) {
                return ok.failure();
            }
            if (f.region.page != 0) {
                return makeError(ErrorCode::ValidationFailed, "a sprite sheet has only page 0", f.name);
            }
            if (!names.insert(f.name).second) {
                return makeError(ErrorCode::AlreadyExists, "duplicate frame name", f.name);
            }
            if (!ids.insert(f.id.value).second) {
                return makeError(ErrorCode::AlreadyExists, "duplicate frame id", f.name);
            }
            f.uv = computeUv(f.region.rect, imageSize);
        }
        SpriteSheet s;
        s.m_imageName = std::move(imageName);
        s.m_imageSize = imageSize;
        s.m_frames = std::move(frames);
        return s;
    });
}

const SpriteFrame* SpriteSheet::find(std::string_view name) const noexcept {
    const auto it = std::find_if(m_frames.begin(), m_frames.end(), [&](const SpriteFrame& f) { return f.name == name; });
    return it == m_frames.end() ? nullptr : &*it;
}

Result<SpriteSheet> splitGrid(SizeU imageSize, const GridSplitOptions& options) {
    return detail::guarded([&] { return splitGridImpl(imageSize, nullptr, options); });
}
Result<SpriteSheet> splitGrid(PixelView image, const GridSplitOptions& options) {
    return detail::guarded([&] { return splitGridImpl(image.size(), &image, options); });
}
Result<SpriteSheet> splitGridByCount(SizeU imageSize, u32 columns, u32 rows, const GridSplitOptions& options) {
    return detail::guarded([&] { return splitCountImpl(imageSize, nullptr, columns, rows, options); });
}
Result<SpriteSheet> splitGridByCount(PixelView image, u32 columns, u32 rows, const GridSplitOptions& options) {
    return detail::guarded([&] { return splitCountImpl(image.size(), &image, columns, rows, options); });
}

Result<SpriteSheet> splitRects(SizeU imageSize, std::span<const SheetRect> rects) {
    return detail::guarded([&]() -> Result<SpriteSheet> {
        if (rects.empty()) {
            return makeError(ErrorCode::InvalidArgument, "no rectangles given");
        }
        std::vector<SpriteFrame> frames;
        frames.reserve(rects.size());
        for (const SheetRect& r : rects) {
            if (r.rect.empty()) {
                return makeError(ErrorCode::InvalidArgument, "frame size is zero", r.name);
            }
            if (!r.rect.fitsIn(imageSize)) {
                return makeError(ErrorCode::OutOfRange,
                                 "frame " + detail::rectText(r.rect) + " is outside the image " + detail::sizeText(imageSize),
                                 r.name);
            }
            frames.push_back(makeSheetFrame(r.name, r.rect, r.pivot, r.durationMs));
        }
        return SpriteSheet::create({}, imageSize, std::move(frames));
    });
}

Result<SpriteSheet> splitByTransparency(PixelView image, const AutoSplitOptions& o) {
    if (image.empty()) {
        return makeError(ErrorCode::InvalidArgument, "image is empty");
    }
    return detail::guarded([&]() -> Result<SpriteSheet> {
        std::vector<Run> runs;
        std::vector<u32> parent;
        usize prevBegin = 0;
        usize prevEnd = 0;
        for (u32 y = 0; y < image.height(); ++y) {
            const usize rowBegin = runs.size();
            usize p = prevBegin;
            for (u32 x = 0; x < image.width();) {
                if (image.pixel(x, y)[3] <= o.alphaThreshold) {
                    ++x;
                    continue;
                }
                const u32 x0 = x;
                while (x < image.width() && image.pixel(x, y)[3] > o.alphaThreshold) {
                    ++x;
                }
                const u32 self = static_cast<u32>(runs.size());
                runs.push_back({x0, x, y});
                parent.push_back(self);
                // 윗줄의 구간과 대각선까지 이어지는가 (8방향)
                while (p < prevEnd && runs[p].x1 < x0) {
                    ++p;
                }
                for (usize q = p; q < prevEnd && runs[q].x0 <= x; ++q) {
                    unite(parent, self, static_cast<u32>(q));
                }
            }
            prevBegin = rowBegin;
            prevEnd = runs.size();
        }
        if (runs.empty()) {
            return makeError(ErrorCode::ValidationFailed, "image is fully transparent");
        }
        std::vector<u32> boxOf(runs.size(), 0xFFFF'FFFFu);
        std::vector<RectU> boxes;
        for (u32 i = 0; i < runs.size(); ++i) {
            const RectU r{runs[i].x0, runs[i].y, runs[i].x1 - runs[i].x0, 1};
            const u32 root = findRoot(parent, i);
            if (boxOf[root] == 0xFFFF'FFFFu) {
                if (boxes.size() >= o.maxFrames) {
                    return makeError(ErrorCode::OutOfRange,
                                     "more than " + std::to_string(o.maxFrames) + " separate pieces (raise alphaThreshold?)");
                }
                boxOf[root] = static_cast<u32>(boxes.size());
                boxes.push_back(r);
            } else {
                boxes[boxOf[root]] = unionRect(boxes[boxOf[root]], r);
            }
        }
        if (o.mergeDistance > 0) {
            mergeClose(boxes, o.mergeDistance);
        }
        std::erase_if(boxes, [&](const RectU& r) { return r.width < o.minFrameWidth || r.height < o.minFrameHeight; });
        if (boxes.empty()) {
            return makeError(ErrorCode::ValidationFailed, "every piece is smaller than the minimum frame size");
        }
        sortBanded(boxes, o.order);
        return framesFromRects(image.size(), boxes, o.frame);
    });
}

} // namespace spriteryta
