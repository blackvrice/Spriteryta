#include "TestUtil.hpp"
using namespace testutil;

namespace {
GridSplitOptions grid(u32 w, u32 h) {
    GridSplitOptions o;
    o.frameSize = {w, h};
    return o;
}
} // namespace

TEST_CASE("sheet: 행 우선 · 열 우선 격자") {
    auto o = grid(16, 8);
    auto s = splitGrid(SizeU{48, 16}, o);
    REQUIRE(s);
    REQUIRE(s->frames().size() == 6);
    CHECK(s->frames()[1].region.rect == RectU{16, 0, 16, 8});
    CHECK(s->frames()[1].name == "frame_0001");
    CHECK(s->frames()[1].uv == UvRect{1.0f / 3, 0, 2.0f / 3, 0.5f});
    o.order = SheetOrder::ColumnMajor;
    s = splitGrid(SizeU{48, 16}, o);
    CHECK(s->frames()[1].region.rect == RectU{0, 8, 16, 8});
}

TEST_CASE("sheet: 여백 · 간격 · 남는 픽셀") {
    auto o = grid(10, 10);
    o.margin = {2, 3, 1, 0};
    o.spacingX = 1;
    o.spacingY = 2;
    const auto s = splitGrid(SizeU{36, 27}, o); // 가로 33 = 10+1+10+1+10 + 남음 1, 세로 24 = 10+2+10 + 남음 2
    REQUIRE(s);
    REQUIRE(s->frames().size() == 6);
    CHECK(s->frames()[5].region.rect == RectU{24, 15, 10, 10});
    o.requireExactFit = true;
    CHECK(splitGrid(SizeU{36, 27}, o).error().code == ErrorCode::ValidationFailed);
}

TEST_CASE("sheet: 열 · 행 개수로 분할") {
    GridSplitOptions o;
    o.spacingX = o.spacingY = 2;
    const auto s = splitGridByCount(SizeU{34, 22}, 3, 2, o);
    REQUIRE(s);
    CHECK(s->frames()[0].originalSize == SizeU{10, 10});
    CHECK(s->frames()[5].region.rect == RectU{24, 12, 10, 10});
    CHECK(splitGridByCount(SizeU{35, 22}, 3, 2, o).error().code == ErrorCode::ValidationFailed);
    CHECK(splitGridByCount(SizeU{34, 22}, 0, 2, o).error().code == ErrorCode::InvalidArgument);
    CHECK_FALSE(splitGridByCount(SizeU{34, 22}, 0xFFFFFFFF, 0xFFFFFFFF, o)); // 넘침
}

TEST_CASE("sheet: 프레임 순서 지정 · 개수 제한") {
    auto o = grid(8, 8);
    o.frameOrder = {3, 0, 3};
    const auto s = splitGrid(SizeU{16, 16}, o);
    REQUIRE(s);
    REQUIRE(s->frames().size() == 3);
    CHECK(s->frames()[0].region.rect == RectU{8, 8, 8, 8});
    CHECK(s->frames()[1].region.rect == RectU{0, 0, 8, 8});
    o.maxFrames = 2;
    CHECK(splitGrid(SizeU{16, 16}, o)->frames().size() == 2);
    o.frameOrder = {4};
    CHECK(splitGrid(SizeU{16, 16}, o).error().code == ErrorCode::OutOfRange);
}

TEST_CASE("sheet: 빈 프레임 유지 · 제거") {
    PixelBuffer b = image(24, 8);
    b.set(20, 3, {1, 2, 3, 255});
    auto o = grid(8, 8);
    CHECK(splitGrid(b.view(), o)->frames().size() == 3);
    o.emptyFrames = EmptyFramePolicy::Remove;
    const auto s = splitGrid(b.view(), o);
    REQUIRE(s);
    REQUIRE(s->frames().size() == 1);
    CHECK(s->frames()[0].region.rect == RectU{16, 0, 8, 8});
    CHECK(s->frames()[0].name == "frame_0000");
    CHECK(splitGrid(SizeU{24, 8}, o).error().code == ErrorCode::InvalidArgument); // 픽셀이 없다
    CHECK(splitGrid(image(24, 8).view(), o).error().code == ErrorCode::ValidationFailed);
}

TEST_CASE("sheet: 잘못된 입력을 거부한다") {
    CHECK(splitGrid(SizeU{16, 16}, grid(0, 8)).error().code == ErrorCode::InvalidArgument);
    CHECK(splitGrid(SizeU{0, 16}, grid(8, 8)).error().code == ErrorCode::InvalidArgument);
    CHECK(splitGrid(SizeU{16, 16}, grid(17, 8)).error().code == ErrorCode::OutOfRange);
    CHECK_FALSE(splitGrid(SizeU{16, 16}, grid(0xFFFFFFFF, 0xFFFFFFFF)));
    auto o = grid(8, 8);
    o.margin = SpritePadding::all(8);
    CHECK(splitGrid(SizeU{16, 16}, o).error().code == ErrorCode::ValidationFailed);
    o.margin = SpritePadding::all(0xFFFFFFFF); // 합이 넘친다
    CHECK_FALSE(splitGrid(SizeU{16, 16}, o));
    o.margin = {};
    o.spacingX = 0xFFFFFFFF;
    CHECK(splitGrid(SizeU{16, 16}, o)->frames().size() == 2);
}

TEST_CASE("sheet: 사용자 사각형 · 이름 중복 · 영역 초과") {
    std::vector<SheetRect> r{{"a", {0, 0, 4, 4}}, {"b", {4, 4, 12, 12}, SpritePivot::bottomCenter(), 50}};
    auto s = splitRects({16, 16}, r);
    REQUIRE(s);
    CHECK(s->find("b")->durationMs == 50);
    CHECK(s->find("zz") == nullptr);
    r[1].name = "a";
    CHECK(splitRects({16, 16}, r).error().code == ErrorCode::AlreadyExists);
    r[1] = {"b", {10, 10, 7, 1}};
    CHECK(splitRects({16, 16}, r).error().code == ErrorCode::OutOfRange);
    r[1] = {"b", {0xFFFFFFFF, 0, 2, 2}};
    CHECK_FALSE(splitRects({16, 16}, r));
    r[1] = {"b", {1, 1, 0, 2}};
    CHECK(splitRects({16, 16}, r).error().code == ErrorCode::InvalidArgument);
}

TEST_CASE("sheet: 투명 영역으로 자동 분할") {
    PixelBuffer b = image(40, 30);
    const Color c{9, 9, 9, 255};
    fillRect(b, {22, 1, 6, 8}, c);  // 첫 줄 오른쪽 (조금 더 위)
    fillRect(b, {2, 3, 6, 6}, c);   // 첫 줄 왼쪽
    fillRect(b, {5, 20, 4, 4}, c);  // 둘째 줄
    b.set(9, 24, c);                // 대각선으로 이어진 픽셀
    const auto s = splitByTransparency(b.view());
    REQUIRE(s);
    REQUIRE(s->frames().size() == 3);
    CHECK(s->frames()[0].region.rect == RectU{2, 3, 6, 6});
    CHECK(s->frames()[1].region.rect == RectU{22, 1, 6, 8});
    CHECK(s->frames()[2].region.rect == RectU{5, 20, 5, 5});
    CHECK(splitByTransparency(image(4, 4).view()).error().code == ErrorCode::ValidationFailed);
}

TEST_CASE("sheet: 자동 분할은 오목한 모양을 하나로 본다") {
    PixelBuffer b = image(9, 5);
    const Color c{9, 9, 9, 255};
    fillRect(b, {0, 0, 2, 5}, c); // U 자: 아래쪽에서만 이어진다
    fillRect(b, {7, 0, 2, 5}, c);
    fillRect(b, {0, 4, 9, 1}, c);
    CHECK(splitByTransparency(b.view())->frames().size() == 1);
}

TEST_CASE("sheet: 가까운 조각 합치기 · 작은 조각 버리기 · 개수 제한") {
    PixelBuffer b = image(30, 10);
    const Color c{9, 9, 9, 255};
    fillRect(b, {0, 0, 4, 4}, c);
    fillRect(b, {6, 0, 4, 4}, c); // 간격 2
    b.set(25, 5, c);
    AutoSplitOptions o;
    CHECK(splitByTransparency(b.view(), o)->frames().size() == 3);
    o.mergeDistance = 1;
    CHECK(splitByTransparency(b.view(), o)->frames().size() == 3);
    o.mergeDistance = 2;
    o.minFrameWidth = 2;
    const auto s = splitByTransparency(b.view(), o);
    REQUIRE(s->frames().size() == 1);
    CHECK(s->frames()[0].region.rect == RectU{0, 0, 10, 4});
    o.maxFrames = 2;
    CHECK(splitByTransparency(b.view(), o).error().code == ErrorCode::OutOfRange);
}
