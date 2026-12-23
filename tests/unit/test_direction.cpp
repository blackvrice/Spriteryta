#include <cmath>
#include <limits>
#include <numbers>

#include "TestUtil.hpp"
using namespace testutil;

namespace {
SpriteClip walk(const std::string& name, std::vector<u32> durations, u32 eventFrame = 0) {
    SpriteClipDescriptor d;
    d.name = name;
    for (usize i = 0; i < durations.size(); ++i) {
        d.frames.push_back({SpriteId::fromName(name + std::to_string(i)), durations[i]});
    }
    SpriteAnimationEvent e;
    e.name = "step";
    e.frame = eventFrame;
    d.events.push_back(e);
    auto c = SpriteClip::create(std::move(d));
    REQUIRE(c);
    return *c;
}
} // namespace

TEST_CASE("direction: 8방향의 번호는 동쪽에서 시계 방향으로 커진다") {
    const auto r = DirectionResolver::create(8);
    REQUIRE(r);
    CHECK(r->fromVector({1, 0}) == 0);
    CHECK(r->fromVector({1, 1}) == 1); // +Y 는 아래 → 남동
    CHECK(r->fromVector({0, 1}) == 2);
    CHECK(r->fromVector({-1, 1}) == 3);
    CHECK(r->fromVector({-1, 0}) == 4);
    CHECK(r->fromVector({-1, -1}) == 5);
    CHECK(r->fromVector({0, -1}) == 6);
    CHECK(r->fromVector({1, -1}) == 7);
    CHECK(r->centerDegrees(3) == 135.0);
}

TEST_CASE("direction: 모든 방향 수에서 중심 각도와 가장 가까운 각도가 맞는다") {
    for (const u32 n : {1u, 2u, 3u, 4u, 5u, 7u, 8u, 16u, 32u, 100u, 256u}) {
        CAPTURE(n);
        const auto r = DirectionResolver::create(n);
        REQUIRE(r);
        CHECK(r->count() == n);
        for (u32 i = 0; i < n; ++i) {
            const f64 deg = r->centerDegrees(i);
            const f64 rad = deg * std::numbers::pi / 180.0;
            CHECK(r->fromDegrees(deg) == i);
            CHECK(r->fromRadians(rad) == i);
            CHECK(r->fromVector({static_cast<f32>(std::cos(rad)), static_cast<f32>(std::sin(rad))}) == i);
            const f64 quarter = 90.0 / n; // 반폭의 절반
            CHECK(r->fromDegrees(deg + quarter) == i);
            CHECK(r->fromDegrees(deg - quarter) == i);
        }
    }
    CHECK_FALSE(DirectionResolver::create(0));
    CHECK_FALSE(DirectionResolver::create(kMaxDirections + 1));
}

TEST_CASE("direction: 음수 각도 · 360도 경계 · 여러 바퀴") {
    const auto r = DirectionResolver::create(8);
    CHECK(r->fromDegrees(-45) == 7);
    CHECK(r->fromDegrees(-0.0) == 0);
    CHECK(r->fromDegrees(360) == 0);
    CHECK(r->fromDegrees(359.999) == 0);
    CHECK(r->fromDegrees(337.4) == 7);
    CHECK(r->fromDegrees(337.5) == 0); // 구간의 시작을 포함한다
    CHECK(r->fromDegrees(720 + 90) == 2);
    CHECK(r->fromDegrees(-720 - 90) == 6);
    CHECK(r->fromDegrees(-1e-20) == 0);
}

TEST_CASE("direction: 두 방향의 정확한 중간은 시계 방향 다음 번호") {
    const auto r8 = DirectionResolver::create(8);
    for (u32 i = 0; i < 8; ++i) {
        CHECK(r8->fromDegrees(22.5 + 45.0 * i) == (i + 1) % 8);
    }
    const auto r4 = DirectionResolver::create(4);
    CHECK(r4->fromVector({1, 1}) == 1);
    CHECK(r4->fromVector({-1, 1}) == 2);
    CHECK(r4->fromVector({-1, -1}) == 3);
    CHECK(r4->fromVector({1, -1}) == 0);
    CHECK(r4->fromVector({3, 3}) == 1); // 길이와 무관하다
    const auto r2 = DirectionResolver::create(2);
    CHECK(r2->fromVector({0, 1}) == 1);
    CHECK(r2->fromVector({0, -1}) == 0);
}

TEST_CASE("direction: 영벡터 · 유한하지 않은 값은 fallback") {
    const auto r = DirectionResolver::create(8);
    constexpr f32 inf = std::numeric_limits<f32>::infinity();
    constexpr f32 nan = std::numeric_limits<f32>::quiet_NaN();
    CHECK(r->fromVector({0, 0}, 5) == 5);
    CHECK(r->fromVector({-0.0f, 0}, 5) == 5);
    CHECK(r->fromVector({nan, 1}, 5) == 5);
    CHECK(r->fromVector({inf, 1}, 5) == 5);
    CHECK(r->fromDegrees(inf, 5) == 5);
    CHECK(r->fromRadians(nan, 5) == 5);
    CHECK(r->fromVector({1e-40f, 0}, 5) == 0); // 아주 작아도 방향은 있다
    CHECK(r->fromVector({3e38f, 3e38f}) == 1);
}

TEST_CASE("mapping: 왼쪽 방향은 오른쪽 그림을 뒤집는다") {
    const auto m = DirectionMapping::mirrorLeftFromRight(8);
    REQUIRE(m);
    const std::vector<std::pair<u32, bool>> expected{{0, false}, {1, false}, {2, false}, {1, true},
                                                     {0, true},  {7, true},  {6, false}, {7, false}};
    for (u32 i = 0; i < 8; ++i) {
        CAPTURE(i);
        CHECK((*m)[i].source == expected[i].first);
        CHECK((*m)[i].flipX == expected[i].second);
    }
    CHECK(m->usesSource(6));
    CHECK_FALSE(m->usesSource(4));
    CHECK_FALSE(DirectionMapping::mirrorLeftFromRight(3));
    CHECK(DirectionMapping::custom({{1, false, {}}}).error().code == ErrorCode::OutOfRange);
    CHECK_FALSE(DirectionMapping::custom({}));
    CHECK_FALSE(DirectionMapping::custom({{0, false, {std::numeric_limits<f32>::infinity(), 0}}}));
}

TEST_CASE("directional sprite: 선택 · 반전 합성 · 기준점 보정") {
    auto m = DirectionMapping::custom({{0, false, {}}, {0, true, {2, -1}}});
    REQUIRE(m);
    const auto s = DirectionalSprite::create({SpriteId{7}, SpriteId{}}, *m); // 쓰지 않는 방향은 비워도 된다
    REQUIRE(s);
    Sprite sprite;
    applySelection(s->select(1), sprite);
    CHECK(sprite.frame == SpriteId{7});
    CHECK(sprite.transform.flipX);
    CHECK(sprite.pivotOffset == Vec2{2, -1});
    sprite = {};
    sprite.transform.flipX = true;
    applySelection(s->select(1), sprite);
    CHECK_FALSE(sprite.transform.flipX);
    CHECK_FALSE(DirectionalSprite::create({SpriteId{}, SpriteId{7}}, *m));
    CHECK_FALSE(DirectionalSprite::create({SpriteId{7}}, *m));
    CHECK_FALSE(DirectionalSprite{}.select(3).sprite.valid());
}

TEST_CASE("directional player: 방향을 바꿔도 진행이 유지되고 이벤트가 중복 · 누락되지 않는다") {
    std::vector<SpriteClip> clips;
    for (u32 d = 0; d < 8; ++d) {
        clips.push_back(walk("w" + std::to_string(d) + "_", {10, 10, 10}, 1));
    }
    const auto dc = DirectionalClip::create("walk", clips, *DirectionMapping::identity(8));
    REQUIRE(dc);
    DirectionalAnimationPlayer p;
    REQUIRE(p.play(*dc, 0));
    u32 events = 0;
    Rng rng(5);
    for (int t = 0; t < 300; ++t) {
        p.setDirection(rng.range(0, 7)); // 매 tick 방향이 바뀐다
        p.update(1, [&](const SpriteAnimationNotification& n) { events += n.signal == SpriteAnimationSignal::FrameEvent; });
        CHECK(p.player().currentFrame() == static_cast<u32>((t + 1) / 10 % 3));
        CHECK(p.selection().sprite == SpriteId::fromName("w" + std::to_string(p.direction()) + "_" + std::to_string((t + 1) / 10 % 3)));
    }
    CHECK(events == 10);
    p.update(15);
    p.setDirection((p.direction() + 1) % 8, DirectionChangePolicy::Restart);
    CHECK(p.player().position() == 0);
    p.setDirection(8 + 3);
    CHECK(p.direction() == 3);
}

TEST_CASE("directional player: 길이가 다른 클립은 진행 비율을 옮긴다") {
    const auto dc = DirectionalClip::create("w", {walk("a", {10, 10}), walk("b", {20, 20, 20, 20})}, *DirectionMapping::identity(2));
    REQUIRE(dc);
    DirectionalAnimationPlayer p;
    p.play(*dc, 0);
    p.update(15);
    p.setDirection(1);
    CHECK(p.player().position() == 60);
    CHECK(p.player().currentFrame() == 3);
    p.play(*dc, 0, SpritePlaybackMode::Once);
    p.update(100);
    p.setDirection(1);
    CHECK(p.player().isFinished()); // 끝난 상태는 끝난 채로 마지막 프레임을 보인다
    CHECK(p.player().currentFrame() == 3);
}

TEST_CASE("directional player: 상태 복원") {
    const auto dc = DirectionalClip::create("w", {walk("a", {10, 10}), walk("b", {10, 10})}, *DirectionMapping::identity(2));
    DirectionalAnimationPlayer p;
    p.play(*dc, 1);
    p.update(13);
    DirectionalAnimationPlayer q;
    REQUIRE(q.restoreState(*dc, p.direction(), p.player().saveState()));
    CHECK(q.selection() == p.selection());
    CHECK_FALSE(DirectionalAnimationPlayer{}.selection().sprite.valid());
    CHECK_FALSE(q.play(DirectionalClip{}, 0));
    CHECK_FALSE(DirectionalClip::create("w", {walk("a", {10}), SpriteClip{}}, *DirectionMapping::identity(2)));
}
