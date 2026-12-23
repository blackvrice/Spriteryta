#include <algorithm>
#include <cmath>
#include <tuple>

#include <spriteryta/runtime/DrawData.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {
namespace {

// 내용의 네 모서리 (왼쪽 위 · 오른쪽 위 · 오른쪽 아래 · 왼쪽 아래) 의 텍스처 좌표
std::array<Vec2, 4> cornerUvs(const UvRect& r, bool rotated) noexcept {
    if (rotated) {
        // 시계 방향 90도: 내용의 왼쪽 위 모서리가 텍스처 영역의 오른쪽 위에 있다
        return {Vec2{r.u1, r.v0}, Vec2{r.u1, r.v1}, Vec2{r.u0, r.v1}, Vec2{r.u0, r.v0}};
    }
    return {Vec2{r.u0, r.v0}, Vec2{r.u1, r.v0}, Vec2{r.u1, r.v1}, Vec2{r.u0, r.v1}};
}

struct Span1 {
    f64 s0; // 원본
    f64 s1;
    f64 t0; // 화면
    f64 t1;
};

// 한 축을 앞 경계 · 가운데 · 뒤 경계로 나눈다
std::array<Span1, 3> splitAxis(u32 length, u32 before, u32 after, f64 target, f64 targetLength) noexcept {
    f64 a = before;
    f64 b = after;
    if (a + b > targetLength && a + b > 0.0) {
        const f64 k = targetLength / (a + b);
        a *= k;
        b *= k;
    }
    const f64 end = target + targetLength;
    const f64 l = length;
    return {Span1{0.0, static_cast<f64>(before), target, target + a},
            Span1{static_cast<f64>(before), l - after, target + a, end - b}, Span1{l - after, l, end - b, end}};
}

// 원본 구간을 [lo, hi) 로 자르고 화면 구간도 같은 비율로 자른다. 남는 것이 없으면 false
bool clip(Span1& s, f64 lo, f64 hi) noexcept {
    const f64 length = s.s1 - s.s0;
    const f64 c0 = std::max(s.s0, lo);
    const f64 c1 = std::min(s.s1, hi);
    if (length <= 0.0 || c1 <= c0 || s.t1 <= s.t0) {
        return false;
    }
    const f64 k = (s.t1 - s.t0) / length;
    const f64 t0 = s.t0 + (c0 - s.s0) * k;
    const f64 t1 = c1 == s.s1 ? s.t1 : s.t0 + (c1 - s.s0) * k;
    s = {c0, c1, t0, t1};
    return true;
}

} // namespace

SpriteDrawData makeDrawData(const SpriteFrame& frame, const Sprite& sprite, u32 order) noexcept {
    SpriteDrawData d;
    d.page = frame.region.page;
    d.uv = frame.uv;
    d.uvRotated = frame.region.rotated;
    d.position = sprite.transform.position;
    d.offset = frame.trimOffset() - (frame.pivotPixels() + sprite.pivotOffset);
    d.size = {static_cast<f32>(frame.sourceRect.width), static_cast<f32>(frame.sourceRect.height)};
    d.rotation = sprite.transform.rotation;
    d.scale = sprite.transform.scale;
    d.color = sprite.color;
    d.flipX = sprite.transform.flipX;
    d.flipY = sprite.transform.flipY;
    d.layer = sprite.layer;
    d.sortKey = sprite.sortKey;
    d.order = order;
    return d;
}

SpriteQuad makeQuad(const SpriteDrawData& d) noexcept {
    f32 x0 = d.offset.x;
    f32 x1 = d.offset.x + d.size.x;
    f32 y0 = d.offset.y;
    f32 y1 = d.offset.y + d.size.y;
    auto uv = cornerUvs(d.uv, d.uvRotated);
    // 기준점을 축으로 뒤집는다. 정점은 왼쪽 → 오른쪽 순서를 지키고 UV 를 맞바꾼다
    if (d.flipX) {
        std::tie(x0, x1) = std::pair(-x1, -x0);
        std::swap(uv[0], uv[1]);
        std::swap(uv[3], uv[2]);
    }
    if (d.flipY) {
        std::tie(y0, y1) = std::pair(-y1, -y0);
        std::swap(uv[0], uv[3]);
        std::swap(uv[1], uv[2]);
    }
    const std::array<Vec2, 4> corners{Vec2{x0 * d.scale.x, y0 * d.scale.y}, Vec2{x1 * d.scale.x, y0 * d.scale.y},
                                      Vec2{x1 * d.scale.x, y1 * d.scale.y}, Vec2{x0 * d.scale.x, y1 * d.scale.y}};
    SpriteQuad q;
    f32 c = 1.0f;
    f32 s = 0.0f;
    if (d.rotation != 0.0f) {
        c = std::cos(d.rotation);
        s = std::sin(d.rotation);
    }
    for (usize i = 0; i < 4; ++i) {
        const Vec2 p = corners[i];
        const Vec2 r = d.rotation == 0.0f ? p : Vec2{p.x * c - p.y * s, p.x * s + p.y * c};
        q.vertices[i] = {d.position.x + r.x, d.position.y + r.y, uv[i].x, uv[i].y, d.color};
    }
    return q;
}

BuildDrawDataResult buildDrawData(const TextureAtlas& atlas, std::span<const Sprite> sprites,
                                  std::span<SpriteDrawData> out) noexcept {
    BuildDrawDataResult r;
    for (const Sprite& s : sprites) {
        const SpriteFrame* f = atlas.find(s.frame);
        if (f == nullptr) {
            ++r.missing;
        } else if (r.written == out.size()) {
            break;
        } else {
            out[r.written++] = makeDrawData(*f, s, static_cast<u32>(r.consumed));
        }
        ++r.consumed;
    }
    return r;
}

void sortDrawData(std::span<SpriteDrawData> data) noexcept {
    std::sort(data.begin(), data.end(), [](const SpriteDrawData& a, const SpriteDrawData& b) {
        return std::tie(a.layer, a.sortKey, a.page, a.order) < std::tie(b.layer, b.sortKey, b.page, b.order);
    });
}

usize writeVertices(std::span<const SpriteDrawData> data, std::span<SpriteVertex> out) noexcept {
    const usize count = std::min(data.size(), out.size() / 4);
    for (usize i = 0; i < count; ++i) {
        const SpriteQuad q = makeQuad(data[i]);
        std::copy(q.vertices.begin(), q.vertices.end(), out.begin() + static_cast<std::ptrdiff_t>(i * 4));
    }
    return count * 4;
}

usize writeIndices(usize quadCount, std::span<u32> out, u32 firstVertex) noexcept {
    const usize count = std::min(quadCount, out.size() / 6);
    for (usize i = 0; i < count; ++i) {
        for (usize k = 0; k < 6; ++k) {
            out[i * 6 + k] = firstVertex + static_cast<u32>(i * 4) + kQuadIndices[k];
        }
    }
    return count * 6;
}

usize buildBatches(std::span<const SpriteDrawData> data, std::span<DrawBatch> out) noexcept {
    usize n = 0;
    for (usize i = 0; i < data.size(); ++i) {
        if (n > 0 && out[n - 1].page == data[i].page) {
            ++out[n - 1].spriteCount;
            continue;
        }
        if (n == out.size()) {
            break;
        }
        out[n++] = {data[i].page, static_cast<u32>(i), 1};
    }
    return n;
}

void convertVertices(std::span<SpriteVertex> vertices, const RenderConvention& c) noexcept {
    for (SpriteVertex& v : vertices) {
        if (c.yUp) {
            v.y = c.viewHeight - v.y;
        }
        if (c.uvBottomLeft) {
            v.v = 1.0f - v.v;
        }
    }
}

NineSlice computeNineSlice(const SpriteFrame& frame, const RectF& target) noexcept {
    return computeNineSlice(frame, frame.border, target);
}

NineSlice computeNineSlice(const SpriteFrame& f, const SpriteBorder& border, const RectF& target) noexcept {
    NineSlice out;
    out.page = f.region.page;
    out.uvRotated = f.region.rotated;
    if (f.originalSize.empty() || f.sourceRect.empty() || !(target.width > 0.0f) || !(target.height > 0.0f) ||
        u64{border.left} + border.right > f.originalSize.width || u64{border.top} + border.bottom > f.originalSize.height) {
        return out;
    }
    auto columns = splitAxis(f.originalSize.width, border.left, border.right, target.x, target.width);
    auto rows = splitAxis(f.originalSize.height, border.top, border.bottom, target.y, target.height);
    const RectU c = f.sourceRect;
    const f64 du = static_cast<f64>(f.uv.u1) - f.uv.u0;
    const f64 dv = static_cast<f64>(f.uv.v1) - f.uv.v0;
    for (Span1 row : rows) {
        if (!clip(row, c.y, static_cast<f64>(c.bottom()))) {
            continue;
        }
        for (Span1 col : columns) {
            if (!clip(col, c.x, static_cast<f64>(c.right()))) {
                continue;
            }
            NineSlicePatch& p = out.patches[out.count++];
            p.source = {static_cast<f32>(col.s0), static_cast<f32>(row.s0), static_cast<f32>(col.s1 - col.s0),
                        static_cast<f32>(row.s1 - row.s0)};
            p.target = {static_cast<f32>(col.t0), static_cast<f32>(row.t0), static_cast<f32>(col.t1 - col.t0),
                        static_cast<f32>(row.t1 - row.t0)};
            // 내용 안의 비율 [0, 1]
            const f64 x0 = (col.s0 - c.x) / c.width;
            const f64 x1 = (col.s1 - c.x) / c.width;
            const f64 y0 = (row.s0 - c.y) / c.height;
            const f64 y1 = (row.s1 - c.y) / c.height;
            if (f.region.rotated) {
                // 내용의 x → 텍스처 v, 내용의 y → 텍스처 u 를 거꾸로
                p.uv = {static_cast<f32>(f.uv.u1 - y1 * du), static_cast<f32>(f.uv.v0 + x0 * dv),
                        static_cast<f32>(f.uv.u1 - y0 * du), static_cast<f32>(f.uv.v0 + x1 * dv)};
            } else {
                p.uv = {static_cast<f32>(f.uv.u0 + x0 * du), static_cast<f32>(f.uv.v0 + y0 * dv),
                        static_cast<f32>(f.uv.u0 + x1 * du), static_cast<f32>(f.uv.v0 + y1 * dv)};
            }
        }
    }
    return out;
}

usize writeVertices(const NineSlice& slice, Color color, std::span<SpriteVertex> out) noexcept {
    const usize count = std::min<usize>(slice.count, out.size() / 4);
    for (usize i = 0; i < count; ++i) {
        const RectF& t = slice.patches[i].target;
        const auto uv = cornerUvs(slice.patches[i].uv, slice.uvRotated);
        out[i * 4] = {t.x, t.y, uv[0].x, uv[0].y, color};
        out[i * 4 + 1] = {t.x + t.width, t.y, uv[1].x, uv[1].y, color};
        out[i * 4 + 2] = {t.x + t.width, t.y + t.height, uv[2].x, uv[2].y, color};
        out[i * 4 + 3] = {t.x, t.y + t.height, uv[3].x, uv[3].y, color};
    }
    return count * 4;
}

} // namespace spriteryta
