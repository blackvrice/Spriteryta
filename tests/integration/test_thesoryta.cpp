#include <thesoryta/manager/AssetManager.hpp>
#include <thesoryta/vfs/MemoryFileProvider.hpp>
#include <thesoryta/vfs/VirtualFileSystem.hpp>

#include <spriteryta/adapters/ThesorytaAdapter.hpp>

#include "TestUtil.hpp"

TEST_CASE("thesoryta: AssetManager 가 아틀라스 · 클립을 읽는다") {
    using namespace testutil;
    const auto atlas = TextureAtlas::create({{{16, 16}, "p.png"}}, {simpleFrame("a")});
    SpriteClipSet clips;
    clips.clips.push_back(*SpriteClip::fromFps("idle", ids(3), 10));
    auto mem = std::make_shared<thesoryta::MemoryFileProvider>();
    REQUIRE(mem->add("unit.spatlas", std::span<const u8>(*encodeAtlas(*atlas))));
    REQUIRE(mem->add("unit.spclip", std::span<const u8>(*encodeClips(clips))));
    REQUIRE(mem->add("bad.spatlas", std::string_view("broken")));
    auto vfs = std::make_shared<thesoryta::VirtualFileSystem>();
    REQUIRE(vfs->mount("assets://", mem));
    auto manager = thesoryta::AssetManager::create({.vfs = vfs});
    REQUIRE(manager);
    REQUIRE((*manager)->addLoader(std::make_shared<SpriteAtlasLoader>()));
    REQUIRE((*manager)->addLoader(std::make_shared<SpriteClipLoader>()));
    const auto a = (*manager)->loadNow<TextureAtlas>("assets://unit.spatlas");
    REQUIRE_MESSAGE(a, (a ? "" : a.error().describe()));
    CHECK(*a->get() == *atlas);
    const auto c = (*manager)->loadNow<SpriteClipSet>("assets://unit.spclip");
    REQUIRE(c);
    CHECK(*c->get() == clips);
    const auto bad = (*manager)->loadNow<TextureAtlas>("assets://bad.spatlas");
    REQUIRE_FALSE(bad);
    CHECK(bad.error().code == axiontela::ErrorCode::ParseError);
}

TEST_CASE("axiontela: Result 변환") {
    using namespace testutil;
    CHECK(*toAxiontela(Result<int>(3)) == 3);
    const auto e = toAxiontela(Result<int>(makeError(ErrorCode::NotFound, "m", "c")));
    CHECK(e.error().code == axiontela::ErrorCode::NotFound);
    CHECK(fromAxiontela(e.error()).error.describe() == "NotFound: m [c]");
    CHECK(toAxiontela(Result<void>{}).has_value());
}
