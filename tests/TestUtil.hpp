#pragma once
#include <doctest/doctest.h>

#include <spriteryta/Spriteryta.hpp>

namespace testutil {
using namespace spriteryta;

// 재현 가능한 난수 (xorshift64*)
class Rng {
public:
    explicit Rng(u64 seed) : m_s(seed * 0x9E37'79B9'7F4A'7C15ull + 1) {}
    u64 next() {
        m_s ^= m_s >> 12;
        m_s ^= m_s << 25;
        m_s ^= m_s >> 27;
        return m_s * 0x2545'F491'4F6C'DD1Dull;
    }
    // [lo, hi]
    u32 range(u32 lo, u32 hi) { return lo + static_cast<u32>(next() % (u64{hi} - lo + 1)); }
    bool chance(u32 percent) { return range(0, 99) < percent; }

private:
    u64 m_s;
};

inline PixelBuffer image(u32 w, u32 h, Color fill = {0, 0, 0, 0}) {
    auto b = PixelBuffer::create({w, h});
    REQUIRE(b);
    for (u32 y = 0; y < h; ++y) {
        for (u32 x = 0; x < w; ++x) {
            b->set(x, y, fill);
        }
    }
    return std::move(*b);
}
inline void fillRect(PixelBuffer& b, RectU r, Color c) {
    for (u32 y = r.y; y < r.bottom(); ++y) {
        for (u32 x = r.x; x < r.right(); ++x) {
            b.set(x, y, c);
        }
    }
}
// 투명한 여백 안에 픽셀마다 다른 색의 불투명한 덩어리
inline PixelBuffer randomSprite(Rng& rng, u32 maxSide, bool allowTransparent = true) {
    const u32 w = rng.range(1, maxSide);
    const u32 h = rng.range(1, maxSide);
    PixelBuffer b = image(w, h);
    if (allowTransparent && rng.chance(5)) {
        return b;
    }
    const u32 x0 = rng.range(0, w - 1);
    const u32 y0 = rng.range(0, h - 1);
    const u32 x1 = rng.range(x0, w - 1);
    const u32 y1 = rng.range(y0, h - 1);
    for (u32 y = y0; y <= y1; ++y) {
        for (u32 x = x0; x <= x1; ++x) {
            const u64 v = rng.next();
            b.set(x, y, {static_cast<u8>(v), static_cast<u8>(v >> 8), static_cast<u8>(v >> 16),
                         static_cast<u8>(rng.chance(10) ? 0 : 1 + (v >> 24) % 255)});
        }
    }
    return b;
}
inline SpriteDescriptor named(std::string name, SpritePivot pivot = SpritePivot::center()) {
    SpriteDescriptor d;
    d.name = std::move(name);
    d.pivot = pivot;
    return d;
}
inline SpriteFrame simpleFrame(std::string name, RectU rect = {0, 0, 8, 8}) {
    SpriteFrame f;
    f.id = SpriteId::fromName(name);
    f.name = std::move(name);
    f.originalSize = rect.size();
    f.sourceRect = {0, 0, rect.width, rect.height};
    f.region = {0, rect, false};
    return f;
}
inline std::vector<SpriteId> ids(u32 n, const std::string& prefix = "s") {
    std::vector<SpriteId> v;
    for (u32 i = 0; i < n; ++i) {
        v.push_back(SpriteId::fromName(prefix + std::to_string(i)));
    }
    return v;
}
} // namespace testutil
