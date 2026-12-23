#include <cmath>
#include <numbers>

#include "TestUtil.hpp"
using namespace testutil;

namespace {
// 원본 20×10, 저장 영역 (4,2) 8×6, 페이지 (16, 32) 에 놓임
SpriteFrame trimmed(bool rotated) {
    SpriteFrame f;
    f.name = "t";
    f.id = SpriteId::fromName("t");
    f.originalSize = {20, 10};
    f.sourceRect = {4, 2, 8, 6};
    f.region = {3, rotated ? RectU{16, 32, 6, 8} : RectU{16, 32, 8, 6}, rotated};
    f.uv = computeUv(f.region.rect, {64, 64});
    f.pivot = SpritePivot::bottomCenter(); // (10, 10)
    return f;
}
Vec2 pos(const SpriteQuad& q, usize i) { return {q.vertices[i].x, q.vertices[i].y}; }
Vec2 uv(const SpriteQuad& q, usize i) { return {q.vertices[i].u * 64, q.vertices[i].v * 64}; }
} // namespace

TEST_CASE("draw data: Trim Offset 과 기준점이 화면 위치에 들어간다") {
    Sprite s;
    s.transform.position = {100, 200};
    const SpriteQuad q = makeQuad(makeDrawData(trimmed(false), s));
    CHECK(pos(q, 0) == Vec2{94, 192}); // 100 - 10 + 4, 200 - 10 + 2
    CHECK(pos(q, 2) == Vec2{102, 198});
    CHECK(uv(q, 0) == Vec2{16, 32});
    CHECK(uv(q, 2) == Vec2{24, 38});
}

TEST_CASE("draw data: 회전 패킹은 UV 만 바꾸고 화면 위치는 같다") {
    Sprite s;
    s.transform.position = {100, 200};
    const SpriteQuad a = makeQuad(makeDrawData(trimmed(false), s));
    const SpriteQuad b = makeQuad(makeDrawData(trimmed(true), s));
    for (usize i = 0; i < 4; ++i) {
        CHECK(pos(a, i) == pos(b, i));
    }
    CHECK(uv(b, 0) == Vec2{22, 32}); // 내용의 왼쪽 위 = 영역의 오른쪽 위
    CHECK(uv(b, 1) == Vec2{22, 40});
    CHECK(uv(b, 2) == Vec2{16, 40});
    CHECK(uv(b, 3) == Vec2{16, 32});
}

TEST_CASE("draw data: 반전은 기준점을 축으로 한다") {
    Sprite s;
    s.transform.flipX = true;
    s.transform.flipY = true;
    const SpriteQuad q = makeQuad(makeDrawData(trimmed(false), s));
    CHECK(pos(q, 0) == Vec2{-2, 2}); // 원래 x [-6, 2], y [-8, -2]
    CHECK(pos(q, 2) == Vec2{6, 8});
    CHECK(uv(q, 0) == Vec2{24, 38});
    CHECK(uv(q, 2) == Vec2{16, 32});
    // 감는 방향이 유지된다 (면적의 부호)
    const auto area = [](const SpriteQuad& k) {
        const Vec2 e1 = pos(k, 1) - pos(k, 0);
        const Vec2 e2 = pos(k, 2) - pos(k, 0);
        return e1.x * e2.y - e1.y * e2.x;
    };
    CHECK(area(q) > 0);
}

TEST_CASE("draw data: 배율 → 회전 → 이동 순서") {
    SpriteFrame f = simpleFrame("a", {0, 0, 4, 2});
    f.pivot = SpritePivot::topLeft();
    Sprite s;
    s.transform = {{10, 20}, std::numbers::pi_v<f32> / 2, {2, 3}, false, false};
    const SpriteQuad q = makeQuad(makeDrawData(f, s));
    CHECK(pos(q, 1).x == doctest::Approx(10)); // (8, 0) 을 시계 방향 90도 → (0, 8)
    CHECK(pos(q, 1).y == doctest::Approx(28));
    CHECK(pos(q, 3).x == doctest::Approx(4)); // (0, 6) → (-6, 0)
    CHECK(pos(q, 3).y == doctest::Approx(20));
}

TEST_CASE("draw data: 대량 출력 · 모자란 버퍼 · 없는 스프라이트") {
    auto atlas = TextureAtlas::create({{{64, 64}, ""}, {{64, 64}, ""}},
                                      {simpleFrame("a"), [] {
                                           auto f = simpleFrame("b");
                                           f.region.page = 1;
                                           return f;
                                       }()});
    REQUIRE(atlas);
    std::vector<Sprite> sprites(6);
    for (usize i = 0; i < sprites.size(); ++i) {
        sprites[i].frame = SpriteId::fromName(i == 2 ? "none" : i % 2 == 0 ? "a" : "b");
        sprites[i].layer = i == 5 ? -1 : 0;
    }
    std::vector<SpriteDrawData> out(6);
    auto r = buildDrawData(*atlas, sprites, out);
    CHECK(r.written == 5);
    CHECK(r.missing == 1);
    CHECK(r.consumed == 6);
    CHECK(out[2].order == 3);
    sortDrawData(std::span(out).first(5));
    CHECK(out[0].order == 5); // layer 가 먼저, 같으면 페이지별로 모인다
    CHECK(out[1].order == 0);
    CHECK(out[2].order == 4);
    CHECK(out[3].order == 1);
    std::vector<DrawBatch> batches(8);
    CHECK(buildBatches(std::span(out).first(5), batches) == 3);
    CHECK(batches[2].firstSprite == 3);
    CHECK(batches[2].spriteCount == 2);
    CHECK(buildBatches(std::span(out).first(5), std::span(batches).first(1)) == 1);
    std::vector<SpriteVertex> v(4 * 3 + 2);
    CHECK(writeVertices(std::span(out).first(5), v) == 12);
    std::vector<u32> idx(12);
    CHECK(writeIndices(5, idx, 100) == 12);
    CHECK(idx[6] == 104);
    CHECK(idx[11] == 107);
    std::vector<SpriteDrawData> small(2);
    r = buildDrawData(*atlas, sprites, small);
    CHECK(r.written == 2);
    CHECK(r.consumed == 3); // 이어서 부르면 나머지를 받는다 (없는 스프라이트까지 넘어갔다)
    CHECK(buildDrawData(*atlas, std::span(sprites).subspan(r.consumed), small).written == 2);
}

TEST_CASE("draw data: 렌더러 좌표 변환") {
    std::array<SpriteVertex, 1> v{SpriteVertex{3, 10, 0.25f, 0.25f, {}}};
    convertVertices(v, {true, 100, true});
    CHECK(v[0].y == 90);
    CHECK(v[0].v == 0.75f);
    CHECK(v[0].x == 3);
}

TEST_CASE("nine-slice: 모서리는 그대로 가운데만 늘어난다") {
    SpriteFrame f = simpleFrame("a", {0, 0, 16, 16});
    f.uv = computeUv(f.region.rect, {16, 16});
    f.border = {4, 4, 4, 4};
    const NineSlice s = computeNineSlice(f, {10, 20, 100, 50});
    REQUIRE(s.count == 9);
    CHECK(s.patches[0].target == RectF{10, 20, 4, 4});
    CHECK(s.patches[4].target == RectF{14, 24, 92, 42});
    CHECK(s.patches[4].uv == UvRect{0.25f, 0.25f, 0.75f, 0.75f});
    CHECK(s.patches[8].target == RectF{106, 66, 4, 4});
    std::array<SpriteVertex, 36> v{};
    CHECK(writeVertices(s, {}, v) == 36);
}

TEST_CASE("nine-slice: 작은 목표 · 경계 없음 · 잘못된 입력") {
    SpriteFrame f = simpleFrame("a", {0, 0, 16, 16});
    f.border = {4, 0, 12, 0};
    NineSlice s = computeNineSlice(f, {0, 0, 8, 10});
    REQUIRE(s.count == 2);
    CHECK(s.patches[0].target == RectF{0, 0, 2, 10}); // 4 : 12 비율 유지
    CHECK(s.patches[1].target == RectF{2, 0, 6, 10});
    s = computeNineSlice(f, SpriteBorder{}, {0, 0, 8, 10});
    CHECK(s.count == 1);
    CHECK(computeNineSlice(f, {0, 0, 0, 10}).count == 0);
    CHECK(computeNineSlice(f, SpriteBorder{10, 0, 10, 0}, {0, 0, 8, 10}).count == 0);
    CHECK(computeNineSlice(f, SpriteBorder{0xFFFFFFFF, 0, 1, 0}, {0, 0, 8, 10}).count == 0);
}

TEST_CASE("nine-slice: Trim · 회전 패킹에서도 위치와 UV 가 맞는다") {
    // 1:1 크기로 그리면 조각들의 화면 → 텍스처 대응이 보통 그리기와 같아야 한다
    for (const bool rotated : {false, true}) {
        CAPTURE(rotated);
        SpriteFrame f = trimmed(rotated);
        f.border = {6, 3, 5, 4};
        f.pivot = SpritePivot::topLeft();
        const SpriteQuad whole = makeQuad(makeDrawData(f, {}));
        const NineSlice s = computeNineSlice(f, {0, 0, 20, 10});
        REQUIRE(s.count > 1);
        std::array<SpriteVertex, 36> v{};
        const usize n = writeVertices(s, {}, v);
        f32 area = 0;
        for (usize i = 0; i < s.count; ++i) {
            area += s.patches[i].target.width * s.patches[i].target.height;
        }
        CHECK(area == 48);
        const Vec2 p0 = pos(whole, 0);
        const Vec2 u0 = uv(whole, 0);
        const Vec2 du = uv(whole, 1) - u0; // 화면 +X 로 8픽셀
        const Vec2 dv = uv(whole, 3) - u0; // 화면 +Y 로 6픽셀
        for (usize i = 0; i < n; ++i) {
            const f32 a = (v[i].x - p0.x) / 8;
            const f32 b = (v[i].y - p0.y) / 6;
            CHECK(v[i].u * 64 == doctest::Approx(u0.x + du.x * a + dv.x * b));
            CHECK(v[i].v * 64 == doctest::Approx(u0.y + du.y * a + dv.y * b));
        }
    }
}
