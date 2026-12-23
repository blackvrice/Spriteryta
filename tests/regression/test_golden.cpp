// 플랫폼 · 컴파일러 · 최적화가 달라도 같은 바이트가 나와야 한다. 값이 바뀌면 출력 형식이나 배치가 바뀐 것이다 —
// 의도한 변경이면 CHANGELOG 에 적고 값을 갱신한다.
#include "TestUtil.hpp"
using namespace testutil;

namespace {
u64 hashOf(std::span<const u8> bytes, u64 h = 14695981039346656037ull) {
    for (const u8 b : bytes) {
        h = (h ^ b) * 1099511628211ull;
    }
    return h;
}
} // namespace

TEST_CASE("golden: 같은 입력은 어디서나 같은 아틀라스 바이트를 만든다") {
    Rng rng(123);
    AtlasBuilder b;
    for (u32 i = 0; i < 200; ++i) {
        REQUIRE(b.addSprite(named("g" + std::to_string(i), SpritePivot::normalized(0.3f, 0.9f)), randomSprite(rng, 48)));
    }
    AtlasBuildOptions o;
    o.maxWidth = o.maxHeight = 256;
    o.allowRotation = true;
    o.extrusion = 1;
    const u64 expected[4]{905731042158314803ull, 1115010568120150186ull, 12897223120307593831ull, 12231416440733364102ull};
    for (u32 k = 0; k < 4; ++k) {
        CAPTURE(k);
        o.algorithm = k == 0 ? PackAlgorithm::Shelf : PackAlgorithm::MaxRects;
        o.heuristic = static_cast<MaxRectsHeuristic>(k == 0 ? 0 : k - 1);
        const auto r = b.build(o);
        REQUIRE(r);
        u64 h = hashOf(*encodeAtlas(r->atlas));
        for (const PixelBuffer& p : r->images) {
            h = hashOf(p.bytes(), h);
        }
        CHECK(h == expected[k]);
    }
}

TEST_CASE("golden: 방향 판정은 어디서나 같다") {
    Rng rng(321);
    std::vector<u8> picks;
    for (const u32 n : {8u, 16u, 7u}) {
        const auto r = DirectionResolver::create(n);
        for (int i = 0; i < 20000; ++i) {
            const Vec2 v{static_cast<f32>(rng.range(0, 40)) - 20.0f, static_cast<f32>(rng.range(0, 40)) - 20.0f};
            picks.push_back(static_cast<u8>(r->fromVector(v, 99)));
        }
    }
    CHECK(hashOf(picks) == 17127171054584951052ull);
}
