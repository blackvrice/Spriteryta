#include <filesystem>
#include <limits>
#include <fstream>

#include <spriteryta/io/AssetFile.hpp>
#include <spriteryta/io/ImageFile.hpp>

#include "TestUtil.hpp"
using namespace testutil;
namespace fs = std::filesystem;

namespace {
struct TempDir {
    fs::path path = fs::temp_directory_path() / (u8"spriteryta-시험-" + fs::path(std::to_string(reinterpret_cast<std::uintptr_t>(this))).u8string());
    TempDir() {
        fs::remove_all(path);
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
};
SpriteClipSet clipSet() {
    SpriteClipDescriptor d;
    d.name = "attack";
    d.frames = {{SpriteId{0xFFFFFFFFFFFFFFFFull}, 100}, {SpriteId{6}, 0}};
    d.repeatCount = kRepeatForever;
    d.mode = SpritePlaybackMode::Once;
    SpriteAnimationEvent e;
    e.name = "impact";
    e.offset = 99;
    e.intValue = std::numeric_limits<i64>::min();
    e.floatValue = 0.1;
    e.text = "한글 \"따옴표\"\n";
    d.events = {e};
    SpriteClipSet set;
    set.clips.push_back(*SpriteClip::create(d));
    d.repeatCount = 3;
    std::vector<SpriteClip> dirs(2);
    dirs[1] = *SpriteClip::create(d);
    set.directional.push_back(
        *DirectionalClip::create("walk", dirs, *DirectionMapping::custom({{1, true, {0.1f, -2}}, {1, false, {}}})));
    return set;
}
} // namespace

TEST_CASE("io: 이미지 → 아틀라스 → 파일 → 다시 읽어 원본과 비교한다") {
    const TempDir dir;
    Rng rng(4);
    AtlasBuilder b;
    std::vector<PixelBuffer> sources;
    for (u32 i = 0; i < 40; ++i) {
        const auto p = randomSprite(rng, 30);
        const fs::path file = dir.path / (std::to_string(i) + ".png");
        REQUIRE(savePng(file, p.view()));
        auto loaded = loadImage(file);
        REQUIRE(loaded);
        REQUIRE(pixelsEqual(loaded->view(), p.view())); // PNG 는 투명 픽셀의 색도 보존한다
        SpriteDescriptor d = named("s" + std::to_string(i), SpritePivot::normalized(0.1f, 0.7f));
        REQUIRE(d.metadata.set("i", i64{i}));
        REQUIRE(d.metadata.set("f", static_cast<f64>(i)));
        REQUIRE(b.addSprite(d, std::move(*loaded)));
        sources.push_back(p);
    }
    AtlasBuildOptions o;
    o.maxWidth = o.maxHeight = 128;
    o.allowRotation = true;
    auto r = b.build(o);
    REQUIRE(r);
    std::vector<std::string> names;
    for (usize i = 0; i < r->images.size(); ++i) {
        names.push_back("page" + std::to_string(i) + ".png");
        REQUIRE(savePng(dir.path / names.back(), r->images[i].view()));
    }
    REQUIRE(r->atlas.setPageImageNames(names));
    for (const FileEncoding e : {FileEncoding::Binary, FileEncoding::Json}) {
        const fs::path file = dir.path / "unit.spatlas";
        REQUIRE(saveAtlas(file, r->atlas, e));
        CHECK(*probeAssetFile(file) == AssetKind::Atlas);
        const auto atlas = loadAtlas(file);
        REQUIRE_MESSAGE(atlas, (atlas ? "" : atlas.error().describe()));
        CHECK(*atlas == r->atlas);
        for (usize i = 0; i < sources.size(); ++i) {
            const SpriteFrame* f = atlas->find("s" + std::to_string(i));
            REQUIRE(f != nullptr);
            const auto page = loadImage(dir.path / atlas->pages()[f->region.page].imageName);
            REQUIRE(page);
            CHECK(pixelsEqual(extractSprite(*f, page->view())->view(), sources[i].view(), true));
        }
    }
}

TEST_CASE("io: 시트 · 클립 · 메타데이터의 JSON 왕복") {
    const TempDir dir;
    GridSplitOptions g;
    g.frameSize = {8, 8};
    g.frame.pivot = SpritePivot::pixel(0.1f, 1e-7f);
    const auto sheet = splitGrid(SizeU{32, 32}, g);
    for (const FileEncoding e : {FileEncoding::Binary, FileEncoding::Json}) {
        REQUIRE(saveSheet(dir.path / "a.spsheet", *sheet, e));
        CHECK(*loadSheet(dir.path / "a.spsheet") == *sheet);
        REQUIRE(saveClips(dir.path / "a.spclip", clipSet(), e));
        const auto clips = loadClips(dir.path / "a.spclip");
        REQUIRE_MESSAGE(clips, (clips ? "" : clips.error().describe()));
        CHECK(*clips == clipSet());
        SpriteMetadataDocument d;
        d.entries.resize(1);
        d.entries[0].sprite = "x";
        d.entries[0].border = SpriteBorder{1, 0, 0, 2};
        REQUIRE(d.entries[0].metadata.set("whole", 3.0)); // 실수가 정수로 바뀌면 안 된다
        REQUIRE(saveMetadata(dir.path / "a.spmeta", d, e));
        CHECK(*loadMetadata(dir.path / "a.spmeta") == d);
    }
    CHECK(loadAtlas(dir.path / "a.spclip").error().code == ErrorCode::ValidationFailed);
    CHECK(loadAtlas(dir.path / "none").error().code == ErrorCode::NotFound);
}

TEST_CASE("json: 손으로 쓴 클립은 스프라이트 이름을 쓸 수 있다") {
    const auto set = clipsFromJson(R"({"format": "spriteryta.clips", "version": 1, "clips": [
        {"name": "idle", "mode": "loop", "frames": [{"spriteName": "idle_0", "duration": 100}]}]})");
    REQUIRE_MESSAGE(set, (set ? "" : set.error().describe()));
    CHECK(set->clips[0].frames()[0].sprite == SpriteId::fromName("idle_0"));
    CHECK(set->clips[0].ticksPerSecond() == 1000);
}

TEST_CASE("json: 잘못된 문서를 위치와 함께 거부한다") {
    const auto text = *atlasToJson(*TextureAtlas::create({{{16, 16}, "p"}}, {simpleFrame("a")}));
    REQUIRE(atlasFromJson(text));
    const auto replaced = [&](std::string_view from, std::string_view to) {
        std::string t = text;
        const auto at = t.find(from);
        REQUIRE(at != std::string::npos);
        t.replace(at, from.size(), to);
        const auto r = atlasFromJson(t);
        REQUIRE_FALSE(r);
        return r.error();
    };
    CHECK(replaced("\"name\"", "\"nmae\"").context == "sprites[0]");
    CHECK(replaced("\"version\": 1", "\"version\": 2").code == ErrorCode::VersionMismatch);
    CHECK(replaced("spriteryta.atlas", "spriteryta.sheet").code == ErrorCode::ValidationFailed);
    CHECK(replaced("\"page\": 0", "\"page\": -1").code == ErrorCode::ParseError);
    CHECK(replaced("\"page\": 0", "\"page\": 1").code == ErrorCode::ValidationFailed);
    CHECK_FALSE(atlasFromJson(""));
    CHECK_FALSE(atlasFromJson("[]"));
    CHECK_FALSE(atlasFromJson(std::string(100000, '[')));
    Rng rng(6);
    for (int i = 0; i < 5000; ++i) { // 한 글자씩 망가뜨려도 멈추지 않는다
        std::string t = text;
        t[rng.range(0, static_cast<u32>(t.size()) - 1)] = static_cast<char>(rng.next());
        (void)atlasFromJson(t);
        (void)detectJsonKind(t);
    }
}

TEST_CASE("image: 손상된 이미지는 오류") {
    const TempDir dir;
    CHECK(loadImage(dir.path / "none.png").error().code == ErrorCode::NotFound);
    std::ofstream(dir.path / "bad.png") << "\x89PNG broken";
    CHECK_FALSE(loadImage(dir.path / "bad.png"));
    CHECK_FALSE(decodeImage({}));
    CHECK_FALSE(savePng(dir.path / "x.png", PixelView{}));
}
