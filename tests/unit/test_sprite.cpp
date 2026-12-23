#include <cmath>
#include <limits>

#include "TestUtil.hpp"
using namespace testutil;

TEST_CASE("result: 값과 오류를 구분한다") {
    Result<int> ok = 3;
    Result<int> bad = makeError(ErrorCode::NotFound, "nope", "here");
    CHECK(ok);
    CHECK(*ok == 3);
    CHECK_FALSE(bad);
    CHECK(bad.error().describe() == "NotFound: nope [here]");
    Result<void> v = bad.failure();
    CHECK(v.error().code == ErrorCode::NotFound);
}

TEST_CASE("sprite id: 이름에서 언제나 같은 값이 나온다") {
    CHECK(SpriteId::fromName("a").value == 0xaf63dc4c8601ec8cull); // FNV-1a 64 공개 시험값
    static_assert(SpriteId::fromName("").value == 0xcbf29ce484222325ull);
    CHECK_FALSE(SpriteId{}.valid());
}

TEST_CASE("pivot: 정규화 · 픽셀 단위를 원본 픽셀로 바꾼다") {
    CHECK(SpritePivot::bottomCenter().toPixels({10, 20}) == Vec2{5, 20});
    CHECK(SpritePivot::center().toPixels({7, 5}) == Vec2{3.5f, 2.5f});
    CHECK(SpritePivot::pixel(-3, 40).toPixels({7, 5}) == Vec2{-3, 40});
}

TEST_CASE("metadata: 정렬 · 교체 · 자료형 · 거부") {
    SpriteMetadata m;
    CHECK(m.set("z", i64{1}));
    CHECK(m.set("a", std::string("x")));
    CHECK(m.set("z", 2.5));
    CHECK(m.size() == 2);
    CHECK(m.entries()[0].key == "a");
    CHECK(m.get<i64>("z") == nullptr);
    REQUIRE(m.get<f64>("z") != nullptr);
    CHECK(*m.get<f64>("z") == 2.5);
    CHECK_FALSE(m.set("", true));
    CHECK_FALSE(m.set("n", std::numeric_limits<f64>::quiet_NaN()));
    CHECK(m.erase("a"));
    CHECK_FALSE(m.erase("a"));
}

TEST_CASE("collection: 생성 · 제거 · 옛 핸들 무효") {
    SpriteCollection c;
    const auto a = c.add(simpleFrame("a"));
    const auto b = c.add(simpleFrame("b"));
    REQUIRE((a && b));
    CHECK(c.add(simpleFrame("a")).error().code == ErrorCode::AlreadyExists);
    CHECK(c.get(*a)->name == "a");
    CHECK(c.find("b") == *b);
    CHECK(c.remove(*a));
    CHECK_FALSE(c.remove(*a));
    CHECK(c.get(*a) == nullptr);
    CHECK_FALSE(c.find("a").valid());
    const auto d = c.add(simpleFrame("d"));
    REQUIRE(d);
    CHECK(d->index == a->index); // 자리를 다시 쓴다
    CHECK(d->generation != a->generation);
    CHECK(c.get(*a) == nullptr);
    c.clear();
    CHECK(c.empty());
    CHECK(c.get(*b) == nullptr);
    CHECK(c.get(SpriteHandle{}) == nullptr);
}

TEST_CASE("collection: 이동 · 복사 뒤에도 독립적으로 쓸 수 있다") {
    SpriteCollection a;
    const auto h = a.add(simpleFrame("a"));
    REQUIRE(h);
    SpriteCollection copy = a;
    CHECK(a.remove(*h));
    CHECK(copy.get(*h) != nullptr);
    const SpriteCollection moved = std::move(copy);
    CHECK(moved.get(*h)->name == "a");
}

TEST_CASE("trim: 보이는 영역과 임계값") {
    PixelBuffer b = image(8, 6);
    b.set(2, 1, {1, 1, 1, 255});
    b.set(5, 4, {1, 1, 1, 10});
    CHECK(visibleBounds(b.view()) == RectU{2, 1, 4, 4});
    CHECK(visibleBounds(b.view(), 10) == RectU{2, 1, 1, 1});
    CHECK_FALSE(visibleBounds(b.view(), 255));
}

TEST_CASE("trim: 완전히 투명한 이미지의 정책") {
    const PixelBuffer b = image(8, 6);
    CHECK(*trimRect(b.view()) == RectU{0, 0, 1, 1});
    CHECK(*trimRect(b.view(), 0, TransparentPolicy::KeepOriginal) == RectU{0, 0, 8, 6});
    CHECK(trimRect(b.view(), 0, TransparentPolicy::Reject).error().code == ErrorCode::ValidationFailed);
}

TEST_CASE("pixels: 잘못된 버퍼를 거부한다") {
    const u8 data[16] = {};
    CHECK_FALSE(PixelView::wrap(nullptr, 16, {1, 1}));
    CHECK_FALSE(PixelView::wrap(data, 16, {0, 1}));
    CHECK_FALSE(PixelView::wrap(data, 16, {3, 2}));
    CHECK_FALSE(PixelView::wrap(data, 16, {2, 2}, 4));
    CHECK_FALSE(PixelView::wrap(data, 16, {1, 0xFFFFFFFF}, std::numeric_limits<usize>::max()));
    CHECK(PixelView::wrap(data, 16, {2, 2}));
    CHECK_FALSE(PixelBuffer::create({kMaxImageDimension + 1, 1}));
    PixelBuffer a = image(2, 2);
    const PixelBuffer moved = std::move(a);
    CHECK(a.empty()); // NOLINT(bugprone-use-after-move) — 이동 뒤 상태를 약속한다
    CHECK(moved.width() == 2);
}
