#include <algorithm>

#include "TestUtil.hpp"
using namespace testutil;

namespace {
AtlasBuilder solidSprites(u32 count, u32 side) {
    AtlasBuilder b;
    for (u32 i = 0; i < count; ++i) {
        REQUIRE(b.addSprite(named("s" + std::to_string(i)),
                            image(side, side, {static_cast<u8>(i), static_cast<u8>(i >> 8), 7, 255})));
    }
    return b;
}
AtlasValidateOptions checks(const AtlasBuildOptions& o) {
    AtlasValidateOptions v;
    v.padding = o.padding;
    v.border = o.border;
    v.extrusion = o.extrusion;
    v.maxWidth = o.maxWidth;
    v.maxHeight = o.maxHeight;
    return v;
}
} // namespace

TEST_CASE("atlas: 여러 페이지로 나뉘고 간격을 지킨다") {
    const AtlasBuilder b = solidSprites(30, 30);
    AtlasBuildOptions o;
    o.maxWidth = o.maxHeight = 128;
    o.padding = 3;
    o.border = 2;
    o.extrusion = 1;
    for (const auto a : {PackAlgorithm::Shelf, PackAlgorithm::MaxRects}) {
        o.algorithm = a;
        const auto r = b.build(o);
        REQUIRE(r);
        CHECK(r->statistics.pageCount == 4); // 칸 35, 폭 128 - 4 + 3 = 127 → 한 줄 3개, 페이지당 9개
        const auto issues = validateAtlas(r->atlas, checks(o));
        REQUIRE(issues);
        CHECK(issues->empty());
        CHECK(r->atlas.frames().size() == 30);
        for (const SpriteFrame& f : r->atlas.frames()) {
            const auto back = extractSprite(f, r->images[f.region.page].view());
            REQUIRE(back);
            CHECK(back->get(29, 29).r == std::stoi(f.name.substr(1)));
        }
    }
    o.maxPages = 3;
    CHECK(b.build(o).error().code == ErrorCode::OutOfRange);
}

TEST_CASE("atlas: 크기 규칙 (가변 · 고정 · 2의 거듭제곱 · 정사각형)") {
    const AtlasBuilder b = solidSprites(3, 20);
    AtlasBuildOptions o;
    o.padding = 0;
    auto r = b.build(o);
    CHECK(r->atlas.pages()[0].size.area() <= 40 * 40);
    o.powerOfTwo = true;
    r = b.build(o);
    const SizeU pot = r->atlas.pages()[0].size;
    CHECK((pot.width & (pot.width - 1)) == 0);
    CHECK((pot.height & (pot.height - 1)) == 0);
    o.square = true;
    r = b.build(o);
    CHECK(r->atlas.pages()[0].size.width == r->atlas.pages()[0].size.height);
    o = {};
    o.maxWidth = 100;
    o.maxHeight = 60;
    o.sizeMode = AtlasSizeMode::Fixed;
    CHECK(b.build(o)->atlas.pages()[0].size == SizeU{100, 60});
    o.powerOfTwo = true; // 최대 크기는 내림한다
    CHECK(b.build(o)->atlas.pages()[0].size == SizeU{64, 32});
    o.square = true;
    CHECK(b.build(o)->atlas.pages()[0].size == SizeU{32, 32});
}

TEST_CASE("atlas: 가장자리 크기의 스프라이트도 딱 맞는다") {
    AtlasBuilder b;
    REQUIRE(b.addSprite(named("a"), image(64, 64, {1, 1, 1, 255})));
    AtlasBuildOptions o;
    o.maxWidth = o.maxHeight = 64;
    o.padding = 8; // 페이지 가장자리에는 padding 이 필요 없다
    CHECK(b.build(o)->atlas.pages()[0].size == SizeU{64, 64});
    o.extrusion = 1;
    CHECK(b.build(o).error().code == ErrorCode::OutOfRange);
    o.extrusion = 0;
    o.border = 1;
    CHECK(b.build(o).error().code == ErrorCode::OutOfRange);
    o.border = 40;
    CHECK_FALSE(b.build(o));
}

TEST_CASE("atlas: extrusion 은 가장자리 픽셀을 바깥으로 늘린다") {
    PixelBuffer s = image(3, 2);
    for (u32 y = 0; y < 2; ++y) {
        for (u32 x = 0; x < 3; ++x) {
            s.set(x, y, {static_cast<u8>(10 * y + x + 1), 0, 0, 255});
        }
    }
    AtlasBuilder b;
    REQUIRE(b.addSprite(named("a"), s.view()));
    for (const bool rotate : {false, true}) {
        AtlasBuildOptions o;
        o.extrusion = 2;
        o.maxWidth = rotate ? 6 : 7;
        o.maxHeight = rotate ? 7 : 6;
        o.allowRotation = rotate;
        const auto r = b.build(o);
        REQUIRE(r);
        const SpriteFrame& f = r->atlas.frames()[0];
        CHECK(f.region.rotated == rotate);
        const RectU q = f.region.rect;
        const PixelBuffer& page = r->images[0];
        CHECK(page.size() == SizeU{o.maxWidth, o.maxHeight});
        // 바깥 픽셀 = 영역 안의 가장 가까운 픽셀
        for (u32 y = 0; y < page.height(); ++y) {
            for (u32 x = 0; x < page.width(); ++x) {
                const u32 nx = std::clamp(x, q.x, q.x + q.width - 1);
                const u32 ny = std::clamp(y, q.y, q.y + q.height - 1);
                CHECK(page.get(x, y) == page.get(nx, ny));
            }
        }
        CHECK(pixelsEqual(extractSprite(f, page.view())->view(), s.view()));
    }
}

TEST_CASE("atlas: 90도 회전은 시계 방향이다") {
    PixelBuffer s = image(1, 3);
    s.set(0, 0, {1, 0, 0, 255});
    s.set(0, 1, {2, 0, 0, 255});
    s.set(0, 2, {3, 0, 0, 255});
    AtlasBuilder b;
    REQUIRE(b.addSprite(named("a"), s.view()));
    AtlasBuildOptions o;
    o.maxWidth = 3;
    o.maxHeight = 1;
    o.allowRotation = true;
    const auto r = b.build(o);
    REQUIRE(r);
    CHECK(r->images[0].get(0, 0).r == 3); // 위쪽 끝이 오른쪽으로 간다
    CHECK(r->images[0].get(2, 0).r == 1);
    CHECK(r->statistics.rotatedCount == 1);
}

TEST_CASE("atlas: 중복 이미지는 한 번 저장하고 이름 · 기준점은 따로 유지한다") {
    AtlasBuilder b;
    PixelBuffer big = image(10, 10);
    fillRect(big, {3, 4, 5, 5}, {8, 8, 8, 255});
    PixelBuffer other = big;
    other.set(5, 5, {9, 8, 8, 255});
    REQUIRE(b.addSprite(named("a"), image(5, 5, {8, 8, 8, 255})));
    REQUIRE(b.addSprite(named("b", SpritePivot::bottomCenter()), big.view())); // Trim 하면 a 와 같은 픽셀
    REQUIRE(b.addSprite(named("c"), other.view()));
    auto r = b.build();
    REQUIRE(r);
    CHECK(r->statistics.uniqueCount == 2);
    CHECK(r->statistics.duplicateCount == 1);
    const SpriteFrame* fa = r->atlas.find("a");
    const SpriteFrame* fb = r->atlas.find("b");
    CHECK(fa->region == fb->region);
    CHECK(fb->sourceRect == RectU{3, 4, 5, 5});
    CHECK(fb->pivotPixels() == Vec2{5, 10});
    CHECK(validateAtlas(r->atlas)->empty()); // 공유는 겹침이 아니다
    AtlasBuildOptions o;
    o.detectDuplicates = false;
    CHECK(b.build(o)->statistics.uniqueCount == 3);
}

TEST_CASE("atlas: 투명한 스프라이트의 정책") {
    AtlasBuilder b;
    REQUIRE(b.addSprite(named("empty", SpritePivot::bottomCenter()), image(12, 9)));
    REQUIRE(b.addSprite(named("full"), image(4, 4, {1, 1, 1, 255})));
    AtlasBuildOptions o;
    auto r = b.build(o);
    REQUIRE(r);
    const SpriteFrame* f = r->atlas.find("empty");
    CHECK(f->sourceRect == RectU{0, 0, 1, 1});
    CHECK(f->originalSize == SizeU{12, 9});
    CHECK(f->pivotPixels() == Vec2{6, 9});
    CHECK(r->statistics.transparentCount == 1);
    o.transparentPolicy = TransparentPolicy::KeepOriginal;
    CHECK(b.build(o)->atlas.find("empty")->sourceRect == RectU{0, 0, 12, 9});
    o.transparentPolicy = TransparentPolicy::Reject;
    CHECK(b.build(o).error().context == "empty");
}

TEST_CASE("atlas: 추가한 순서가 결과를 바꾸지 않는다") {
    Rng rng(77);
    std::vector<std::pair<std::string, PixelBuffer>> sprites;
    for (u32 i = 0; i < 60; ++i) {
        sprites.emplace_back("n" + std::to_string(rng.next()), randomSprite(rng, 40));
    }
    AtlasBuildOptions o;
    o.maxWidth = o.maxHeight = 128;
    o.allowRotation = true;
    std::optional<AtlasBuildResult> first;
    for (int round = 0; round < 4; ++round) {
        AtlasBuilder b;
        for (const auto& [n, p] : sprites) {
            REQUIRE(b.addSprite(named(n), p.view()));
        }
        auto r = b.build(o);
        REQUIRE(r);
        if (first) {
            CHECK(r->atlas == first->atlas);
            CHECK(r->images == first->images);
            CHECK(r->statistics == first->statistics);
        } else {
            first = std::move(*r);
        }
        for (usize i = sprites.size() - 1; i > 0; --i) {
            std::swap(sprites[i], sprites[rng.range(0, static_cast<u32>(i))]);
        }
    }
}

TEST_CASE("atlas: 스프라이트를 더해도 기존 ID 가 유지된다") {
    AtlasBuilder b = solidSprites(5, 8);
    const auto before = b.build();
    REQUIRE(b.addSprite(named("another"), image(20, 20, {3, 3, 3, 255})));
    const auto after = b.build();
    for (const SpriteFrame& f : before->atlas.frames()) {
        REQUIRE(after->atlas.find(f.id) != nullptr);
        CHECK(after->atlas.find(f.id)->name == f.name);
    }
}

TEST_CASE("atlas: 빌더의 오류") {
    AtlasBuilder b;
    CHECK(b.build().error().code == ErrorCode::InvalidArgument);
    CHECK_FALSE(b.addSprite(named(""), image(1, 1)));
    CHECK_FALSE(b.addSprite(named("a"), PixelView{}));
    REQUIRE(b.addSprite(named("a"), image(4, 4)));
    CHECK(b.addSprite(named("a"), image(4, 4)).error().code == ErrorCode::AlreadyExists);
    SpriteDescriptor d = named("b");
    d.border = {3, 0, 2, 0};
    CHECK(b.addSprite(d, image(4, 4)).error().code == ErrorCode::InvalidArgument);
    d = named("c");
    d.id = SpriteId::fromName("a"); // 다른 이름, 같은 id
    REQUIRE(b.addSprite(d, image(4, 4)));
    CHECK(b.build().error().code == ErrorCode::AlreadyExists);
    AtlasBuildOptions o;
    o.maxWidth = 0;
    CHECK_FALSE(b.build(o));
    o.maxWidth = kMaxImageDimension + 1;
    CHECK(b.build(o).error().code == ErrorCode::OutOfRange);
    o = {};
    o.padding = 0xFFFFFFFF;
    CHECK(b.build(o).error().code == ErrorCode::OutOfRange);
}

TEST_CASE("atlas: 시트 추가는 전부 성공하거나 아무것도 바꾸지 않는다") {
    Rng rng(3);
    PixelBuffer sheetImage = image(32, 16);
    for (u32 y = 0; y < 16; ++y) {
        for (u32 x = 0; x < 32; ++x) {
            sheetImage.set(x, y, {static_cast<u8>(rng.next()), 1, 2, 255});
        }
    }
    GridSplitOptions g;
    g.frameSize = {16, 16};
    const auto sheet = splitGrid(sheetImage.view(), g);
    AtlasBuilder b;
    REQUIRE(b.addSprite(named("u/frame_0001"), image(2, 2)));
    CHECK_FALSE(b.addSheet(*sheet, sheetImage.view(), "u/"));
    CHECK(b.spriteCount() == 1);
    CHECK_FALSE(b.addSheet(*sheet, image(8, 8).view()));
    REQUIRE(b.addSheet(*sheet, sheetImage.view(), "v/"));
    CHECK(b.spriteCount() == 3);
    const auto r = b.build();
    const SpriteFrame* f = r->atlas.find("v/frame_0001");
    REQUIRE(f != nullptr);
    CHECK(pixelsEqual(extractSprite(*f, r->images[f->region.page].view())->view(), sheetImage.view().subView({16, 0, 16, 16})->subView({0, 0, 16, 16}).value()));
}

namespace {
class BrokenPacker final : public IPacker {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "broken"; }
    [[nodiscard]] Result<PackResult> pack(const PackRequest& r) const override {
        PackResult out;
        out.placements.assign(r.items.size(), PackPlacement{true, false, 0, 0, 0});
        out.pageCount = 1;
        return out;
    }
};
} // namespace

TEST_CASE("atlas: 사용자 패커의 잘못된 결과를 믿지 않는다") {
    const AtlasBuilder b = solidSprites(3, 8);
    const BrokenPacker broken;
    const MaxRectsPacker good;
    AtlasBuildOptions o;
    o.customPacker = &broken;
    CHECK(b.build(o).error().code == ErrorCode::ValidationFailed);
    o.customPacker = &good;
    CHECK(b.build(o)->atlas == b.build()->atlas);
}

TEST_CASE("validator: 겹침 · 간격 · 가장자리 · 누락 · 이미지 크기") {
    const std::vector<AtlasPage> pages{{{32, 32}, "p.png"}};
    const auto make = [&](RectU second) {
        auto a = TextureAtlas::create(pages, {simpleFrame("a", {2, 2, 8, 8}), simpleFrame("b", second)});
        REQUIRE(a);
        return *a;
    };
    AtlasValidateOptions o;
    CHECK(validateAtlas(make({10, 2, 8, 8}), o)->empty());
    CHECK(validateAtlas(make({9, 9, 8, 8}), o)->at(0).kind == AtlasIssueKind::Overlap);
    o.padding = 1;
    CHECK(validateAtlas(make({10, 2, 8, 8}), o)->at(0).kind == AtlasIssueKind::PaddingViolation);
    CHECK(validateAtlas(make({11, 2, 8, 8}), o)->empty());
    o.border = 3;
    CHECK(validateAtlas(make({11, 3, 8, 8}), o)->at(0).kind == AtlasIssueKind::BorderViolation);
    o = {};
    const std::vector<SpriteId> expected{SpriteId::fromName("a"), SpriteId::fromName("gone")};
    o.expected = expected;
    o.maxWidth = 16;
    const auto issues = validateAtlas(make({20, 20, 8, 8}), o);
    REQUIRE(issues->size() == 2);
    CHECK(issues->at(0).kind == AtlasIssueKind::PageTooLarge);
    CHECK(issues->at(1).kind == AtlasIssueKind::MissingSprite);
    o = {};
    const PixelBuffer wrong = image(31, 32);
    const std::vector<PixelView> views{wrong.view()};
    o.images = views;
    CHECK(validateAtlas(make({20, 20, 8, 8}), o)->at(0).kind == AtlasIssueKind::PageImageMismatch);
}

TEST_CASE("texture atlas: 일관성 없는 프레임을 거부한다") {
    const std::vector<AtlasPage> pages{{{32, 32}, ""}};
    const auto code = [&](SpriteFrame f) { return TextureAtlas::create(pages, {std::move(f)}).error().code; };
    auto f = simpleFrame("a");
    f.region.page = 1;
    CHECK(code(f) == ErrorCode::ValidationFailed);
    f = simpleFrame("a", {30, 0, 8, 8});
    CHECK(code(f) == ErrorCode::ValidationFailed);
    f = simpleFrame("a", {0xFFFFFFFC, 0, 8, 8});
    CHECK(code(f) == ErrorCode::ValidationFailed);
    f = simpleFrame("a", {0, 0, 8, 4});
    f.region.rotated = true;
    CHECK(code(f) == ErrorCode::ValidationFailed);
    CHECK(TextureAtlas::create(pages, {simpleFrame("a"), simpleFrame("a")}).error().code == ErrorCode::AlreadyExists);
    CHECK(TextureAtlas::create({}, {})->find("a") == nullptr);
    CHECK(TextureAtlas{}.find(SpriteId::fromName("a")) == nullptr);
}
