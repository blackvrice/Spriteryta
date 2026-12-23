#include <bit>
#include <cmath>
#include <limits>

#include "TestUtil.hpp"
using namespace testutil;

namespace {
TextureAtlas sampleAtlas() {
    std::vector<SpriteFrame> frames;
    for (u32 i = 0; i < 6; ++i) {
        SpriteFrame f = simpleFrame("유닛/걷기_" + std::to_string(i), {i * 9, 1, 8, 6});
        f.originalSize = {20, 30};
        f.sourceRect = {i, 2, 8, 6};
        f.region.page = i % 2;
        if (i % 3 == 0) {
            f.region.rotated = true;
            f.region.rect = {i * 9, 1, 6, 8};
        }
        f.pivot = i % 2 == 0 ? SpritePivot::pixel(-1.5f, 0.1f) : SpritePivot::normalized(0.3f, 1.0f);
        f.border = {i, 1, 2, 3};
        f.durationMs = i * 7;
        CHECK(f.metadata.set("hp", i64{-5}));
        CHECK(f.metadata.set("speed", 0.1));
        CHECK(f.metadata.set("whole", 3.0));
        CHECK(f.metadata.set("name", std::string("이름\0x", 8)));
        CHECK(f.metadata.set("fly", i % 2 == 0));
        frames.push_back(std::move(f));
    }
    frames[1].id = SpriteId{0x1234};
    auto a = TextureAtlas::create({{{64, 64}, "a_0.png"}, {{100, 20}, ""}}, std::move(frames));
    REQUIRE_MESSAGE(a, (a ? "" : a.error().describe()));
    return *a;
}
SpriteClipSet sampleClips() {
    SpriteClipSet set;
    SpriteClipDescriptor d;
    d.name = "attack";
    d.frames = {{SpriteId{5}, 100}, {SpriteId{6}, 0}, {SpriteId{7}, 33}};
    d.mode = SpritePlaybackMode::PingPong;
    d.repeatCount = kRepeatForever;
    d.ticksPerSecond = 60;
    SpriteAnimationEvent e;
    e.name = "impact";
    e.offset = 99;
    e.intValue = std::numeric_limits<i64>::min();
    e.floatValue = -0.0;
    e.text = "arrow";
    d.events = {e, e};
    set.clips.push_back(*SpriteClip::create(d));
    std::vector<SpriteClip> dirs(4);
    d.name = "walk_e";
    dirs[0] = *SpriteClip::create(d);
    d.name = "walk_s";
    dirs[1] = *SpriteClip::create(d);
    d.name = "walk_n";
    dirs[3] = *SpriteClip::create(d);
    auto dc = DirectionalClip::create("walk", dirs, *DirectionMapping::mirrorLeftFromRight(4)); // 서쪽 클립은 비어 있다
    REQUIRE(dc);
    set.directional.push_back(*dc);
    return set;
}
SpriteMetadataDocument sampleMetadata() {
    SpriteMetadataDocument d;
    d.entries.resize(2);
    d.entries[0].sprite = "a";
    d.entries[0].pivot = SpritePivot::pixel(1, 2);
    d.entries[0].durationMs = 0;
    d.entries[1].sprite = "b";
    d.entries[1].border = SpriteBorder{1, 2, 3, 4};
    CHECK(d.entries[1].metadata.set("k", true));
    return d;
}
void put32(std::vector<u8>& b, usize at, u32 v) {
    for (usize i = 0; i < 4; ++i) {
        b[at + i] = static_cast<u8>(v >> (8 * i));
    }
}
// 내용을 바꾼 뒤 체크섬을 다시 맞춘다 — 구조 검사까지 도달하게
void fixChecksum(std::vector<u8>& b) {
    u64 h = 14695981039346656037ull;
    for (usize i = 40; i < b.size(); ++i) {
        h = (h ^ b[i]) * 1099511628211ull;
    }
    put32(b, 24, static_cast<u32>(h));
    put32(b, 28, static_cast<u32>(h >> 32));
}
} // namespace

TEST_CASE("binary: 네 형식 모두 왕복해도 같다") {
    const auto atlas = sampleAtlas();
    const auto bytes = encodeAtlas(atlas);
    REQUIRE(bytes);
    CHECK(detectBinaryKind(*bytes) == AssetKind::Atlas);
    const auto back = decodeAtlas(*bytes);
    REQUIRE_MESSAGE(back, (back ? "" : back.error().describe()));
    CHECK(*back == atlas);
    CHECK(*encodeAtlas(*back) == *bytes);

    GridSplitOptions g;
    g.frameSize = {8, 8};
    auto sheet = splitGrid(SizeU{64, 32}, g);
    sheet->setImageName("시트.png");
    CHECK(*decodeSheet(*encodeSheet(*sheet)) == *sheet);

    const auto clips = sampleClips();
    const auto clipsBack = decodeClips(*encodeClips(clips));
    REQUIRE_MESSAGE(clipsBack, (clipsBack ? "" : clipsBack.error().describe()));
    CHECK(*clipsBack == clips);
    CHECK(std::signbit(clipsBack->clips[0].events()[0].floatValue));
    CHECK(clipsBack->findDirectional("walk")->clips()[2].empty());

    const auto meta = sampleMetadata();
    CHECK(*decodeMetadata(*encodeMetadata(meta)) == meta);
    CHECK(decodeAtlas(*encodeAtlas(TextureAtlas{})).value() == TextureAtlas{});
}

TEST_CASE("binary: 머리 검사 (magic · 버전 · 엔디언 · 종류 · 길이 · 체크섬)") {
    const auto good = *encodeAtlas(sampleAtlas());
    const auto with = [&](usize at, u8 v) {
        auto b = good;
        b[at] = v;
        return decodeAtlas(b).error();
    };
    CHECK(with(0, 'X').code == ErrorCode::ParseError);
    CHECK(with(8, 9).code == ErrorCode::VersionMismatch);
    CHECK(with(12, 9).message == "wrong byte order mark");
    CHECK(with(4, 2).code == ErrorCode::ValidationFailed);
    CHECK(with(good.size() - 1, static_cast<u8>(good.back() ^ 1)).message == "checksum mismatch");
    auto b = good;
    b[10] = 7; // 더 높은 MINOR 는 읽는다
    CHECK(decodeAtlas(b));
    b = good;
    b.push_back(0);
    CHECK_FALSE(decodeAtlas(b));
    CHECK_FALSE(decodeAtlas({}));
    CHECK(decodeSheet(good).error().code == ErrorCode::ValidationFailed);
    CHECK_FALSE(detectBinaryKind(std::span(good).first(3)));
}

TEST_CASE("binary: 어디에서 잘려도 오류로 끝난다") {
    const auto good = *encodeClips(sampleClips());
    for (usize n = 0; n < good.size(); ++n) {
        auto b = std::vector(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(n));
        CHECK_FALSE(decodeClips(b));
        if (n >= 40) { // 크기 · 체크섬을 맞춰도 구역이 범위 밖이다
            put32(b, 16, static_cast<u32>(n));
            fixChecksum(b);
            CHECK_FALSE(decodeClips(b));
        }
    }
}

TEST_CASE("binary: 체크섬을 맞춘 무작위 변조에도 멈추거나 과하게 할당하지 않는다") {
    const std::vector<std::vector<u8>> files{*encodeAtlas(sampleAtlas()), *encodeClips(sampleClips()),
                                             *encodeMetadata(sampleMetadata())};
    Rng rng(2024);
    u32 accepted = 0;
    constexpr u32 interesting[]{0, 1, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0xFFFFFFFE, 40, 64, 0x10000};
    for (int round = 0; round < 60000; ++round) {
        const usize which = rng.range(0, 2);
        auto b = files[which];
        for (u32 k = rng.range(1, 4); k > 0; --k) {
            if (rng.chance(50)) {
                b[rng.range(40, static_cast<u32>(b.size()) - 1)] = static_cast<u8>(rng.next());
            } else {
                put32(b, rng.range(9, static_cast<u32>(b.size()) / 4 - 1) * usize{4}, interesting[rng.range(0, 8)]);
            }
        }
        fixChecksum(b);
        if (which == 0) {
            if (const auto a = decodeAtlas(b)) {
                ++accepted;
                for (const SpriteFrame& f : a->frames()) { // 받아들였다면 불변식이 지켜져야 한다
                    REQUIRE(f.region.page < a->pages().size());
                    REQUIRE(f.region.rect.fitsIn(a->pages()[f.region.page].size));
                    REQUIRE(f.region.contentSize() == f.sourceRect.size());
                    REQUIRE(a->find(f.id) == &f);
                }
            }
        } else if (which == 1) {
            if (const auto c = decodeClips(b)) {
                ++accepted;
                for (const SpriteClip& clip : c->clips) {
                    SpriteAnimationPlayer p;
                    p.play(clip);
                    p.update(1000);
                    REQUIRE(p.currentFrame() < clip.frames().size());
                }
            }
        } else if (decodeMetadata(b)) {
            ++accepted;
        }
    }
    CHECK(accepted > 0); // 변조 가운데 일부는 유효한 값이다 (예: 색인이 아닌 숫자)
}

TEST_CASE("binary: 완전히 무작위인 입력") {
    Rng rng(9);
    for (int i = 0; i < 20000; ++i) {
        std::vector<u8> b(rng.range(0, 200));
        for (u8& x : b) {
            x = static_cast<u8>(rng.next());
        }
        CHECK_FALSE(decodeAtlas(b));
        CHECK_FALSE(decodeMetadata(b));
    }
}

TEST_CASE("metadata document: 검사 · 적용") {
    auto d = sampleMetadata();
    CHECK(validateMetadata(d));
    SpriteDescriptor s = named("a");
    s.durationMs = 9;
    s.border = {1, 1, 1, 1};
    REQUIRE(applyMetadata(d.entries[0], s));
    CHECK(s.pivot == SpritePivot::pixel(1, 2));
    CHECK(s.durationMs == 0);
    CHECK(s.border == SpriteBorder{1, 1, 1, 1}); // 없는 값은 유지
    d.entries[1].sprite = "a";
    CHECK(validateMetadata(d).error().code == ErrorCode::AlreadyExists);
    CHECK_FALSE(encodeMetadata(d));
    d.entries[1].sprite = "";
    CHECK_FALSE(validateMetadata(d));
}
