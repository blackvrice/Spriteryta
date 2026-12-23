// 핵심 회귀 시험: 아틀라스에서 꺼낸 스프라이트 = 원본. 정점 데이터로 직접 그려도 같은 화면이 나와야 한다.
#include <algorithm>
#include <cmath>
#include <map>

#include "TestUtil.hpp"
using namespace testutil;

namespace {
// 정점 데이터만 보고 그리는 아주 작은 소프트웨어 래스터라이저 (최근접 샘플링, 축에 나란한 사각형)
void drawQuad(PixelBuffer& screen, const SpriteQuad& q, PixelView page) {
    const auto& v = q.vertices;
    const f32 w = v[1].x - v[0].x;
    const f32 h = v[3].y - v[0].y;
    for (u32 y = 0; y < screen.height(); ++y) {
        for (u32 x = 0; x < screen.width(); ++x) {
            const f32 a = (static_cast<f32>(x) + 0.5f - v[0].x) / w;
            const f32 b = (static_cast<f32>(y) + 0.5f - v[0].y) / h;
            if (a < 0 || a >= 1 || b < 0 || b >= 1) {
                continue;
            }
            const f32 u = v[0].u + (v[1].u - v[0].u) * a + (v[3].u - v[0].u) * b;
            const f32 t = v[0].v + (v[1].v - v[0].v) * a + (v[3].v - v[0].v) * b;
            const u32 px = std::min(static_cast<u32>(u * static_cast<f32>(page.width())), page.width() - 1);
            const u32 py = std::min(static_cast<u32>(t * static_cast<f32>(page.height())), page.height() - 1);
            const u8* s = page.pixel(px, py);
            if (s[3] != 0) {
                screen.set(x, y, {s[0], s[1], s[2], s[3]});
            }
        }
    }
}
struct Source {
    PixelBuffer pixels;
    SpritePivot pivot;
};
} // namespace

TEST_CASE("restore: 무작위 옵션의 아틀라스에서 모든 스프라이트를 원본으로 복원한다") {
    for (u64 seed = 1; seed <= 60; ++seed) {
        CAPTURE(seed);
        Rng rng(seed);
        AtlasBuilder builder;
        std::map<std::string, Source> sources;
        const u32 count = rng.range(1, 60);
        for (u32 i = 0; i < count; ++i) {
            const std::string name = "s" + std::to_string(i);
            PixelBuffer p = i > 0 && rng.chance(15) ? sources.at("s0").pixels : randomSprite(rng, 40);
            const SpritePivot pivot = rng.chance(50) ? SpritePivot::bottomCenter()
                                                     : SpritePivot::pixel(static_cast<f32>(rng.range(0, 50)), static_cast<f32>(rng.range(0, 50)));
            REQUIRE(builder.addSprite(named(name, pivot), p.view()));
            sources.emplace(name, Source{std::move(p), pivot});
        }
        AtlasBuildOptions o;
        o.maxWidth = rng.range(60, 256);
        o.maxHeight = rng.range(60, 256);
        o.padding = rng.range(0, 4);
        o.border = rng.range(0, 3);
        o.extrusion = rng.range(0, 3);
        o.trim = rng.chance(75);
        o.allowRotation = rng.chance(60);
        o.powerOfTwo = rng.chance(30);
        o.square = rng.chance(30);
        o.detectDuplicates = rng.chance(70);
        o.sizeMode = rng.chance(20) ? AtlasSizeMode::Fixed : AtlasSizeMode::Fit;
        o.algorithm = rng.chance(30) ? PackAlgorithm::Shelf : PackAlgorithm::MaxRects;
        o.heuristic = static_cast<MaxRectsHeuristic>(rng.range(0, 2));
        const auto r = builder.build(o);
        if (!r) { // 2의 거듭제곱으로 내린 크기에 여백이 안 들어갈 때만 실패할 수 있다
            REQUIRE(o.powerOfTwo);
            REQUIRE(r.error().code == ErrorCode::OutOfRange);
            continue;
        }
        std::vector<SpriteId> expected;
        for (const auto& [name, s] : sources) {
            expected.push_back(SpriteId::fromName(name));
        }
        std::vector<PixelView> views;
        for (const PixelBuffer& b : r->images) {
            views.push_back(b.view());
        }
        AtlasValidateOptions v;
        v.padding = o.padding;
        v.border = o.border;
        v.extrusion = o.extrusion;
        v.maxWidth = o.maxWidth;
        v.maxHeight = o.maxHeight;
        v.expected = expected;
        v.images = views;
        const auto issues = validateAtlas(r->atlas, v);
        REQUIRE(issues);
        CHECK_MESSAGE(issues->empty(), (issues->empty() ? "" : issues->front().message));

        const auto reloaded = decodeAtlas(*encodeAtlas(r->atlas)); // 직렬화를 거쳐도 같다
        REQUIRE(reloaded);
        CHECK(*reloaded == r->atlas);
        for (const auto& [name, source] : sources) {
            CAPTURE(name);
            const SpriteFrame* f = reloaded->find(name);
            REQUIRE(f != nullptr);
            CHECK(f->originalSize == source.pixels.size());
            CHECK(f->pivotPixels() == source.pivot.toPixels(source.pixels.size()));
            const auto back = extractSprite(*f, r->images[f->region.page].view());
            REQUIRE(back);
            CHECK(pixelsEqual(back->view(), source.pixels.view(), true));

            // 정점으로 그린 화면: 기준점을 기준점의 원본 픽셀 위치에 두면 원본이 그대로 나온다
            for (const bool flip : {false, true}) {
                Sprite sprite;
                sprite.transform.flipX = flip;
                const Vec2 pivot = f->pivotPixels();
                const f32 width = static_cast<f32>(f->originalSize.width);
                sprite.transform.position = {flip ? width - pivot.x : pivot.x, pivot.y};
                PixelBuffer screen = image(f->originalSize.width, f->originalSize.height);
                drawQuad(screen, makeQuad(makeDrawData(*f, sprite)), r->images[f->region.page].view());
                bool same = true;
                for (u32 y = 0; y < screen.height(); ++y) {
                    for (u32 x = 0; x < screen.width(); ++x) {
                        const Color c = source.pixels.get(flip ? screen.width() - 1 - x : x, y);
                        const Color d = screen.get(x, y);
                        same = same && (c == d || (c.a == 0 && d.a == 0));
                    }
                }
                CHECK(same);
            }
        }
    }
}

TEST_CASE("restore: 프레임마다 보이는 크기가 달라도 발 위치가 흔들리지 않는다") {
    // 32×48 칸에서 발바닥은 언제나 y = 44 줄 (아래 여백 3), 몸의 폭 · 높이만 바뀐다
    AtlasBuilder b;
    const SpritePivot feet = SpritePivot::pixel(16, 45);
    for (u32 i = 0; i < 6; ++i) {
        PixelBuffer p = image(32, 48);
        fillRect(p, {16 - 2 - i, 10 + 3 * i, 4 + 2 * i, 35 - 3 * i}, {static_cast<u8>(50 + i), 9, 9, 255});
        REQUIRE(b.addSprite(named("walk_" + std::to_string(i), feet), std::move(p)));
    }
    for (const bool rotate : {false, true}) {
        AtlasBuildOptions o;
        o.allowRotation = rotate;
        o.maxWidth = 64;
        o.maxHeight = 64;
        const auto r = b.build(o);
        REQUIRE(r);
        CHECK(r->statistics.trimmedCount == 6);
        for (const SpriteFrame& f : r->atlas.frames()) {
            for (const bool flip : {false, true}) {
                Sprite s;
                s.transform.position = {300, 400};
                s.transform.flipX = flip;
                const SpriteQuad q = makeQuad(makeDrawData(f, s));
                CHECK(q.vertices[2].y == 400);                              // 내용의 아래쪽 끝 = 발
                CHECK(q.vertices[0].x + q.vertices[1].x == doctest::Approx(600)); // 좌우 중심
            }
        }
    }
}
