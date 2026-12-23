// 매 프레임 부르는 함수가 힙을 할당하지 않는지 전역 operator new 를 세어 확인한다
#include <atomic>
#include <cstdlib>
#include <new>

#include "TestUtil.hpp"

namespace {
std::atomic<std::size_t> g_allocations{0};
void* countedOrNull(std::size_t n) noexcept {
    ++g_allocations;
    return std::malloc(n == 0 ? 1 : n);
}
void* counted(std::size_t n) {
    if (void* p = countedOrNull(n)) {
        return p;
    }
    throw std::bad_alloc();
}
} // namespace
void* operator new(std::size_t n) { return counted(n); }
void* operator new[](std::size_t n) { return counted(n); }
// libstdc++ 의 stable_sort 가 nothrow 를 쓴다. ASan 이 자기 것을 끼워 넣지 않도록 함께 바꾼다
void* operator new(std::size_t n, const std::nothrow_t&) noexcept { return countedOrNull(n); }
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept { return countedOrNull(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, const std::nothrow_t&) noexcept { std::free(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { std::free(p); }

using namespace testutil;

TEST_CASE("allocation: 런타임 반복 호출은 할당하지 않는다") {
    constexpr u32 kUnits = 500;
    std::vector<SpriteFrame> frames;
    for (u32 i = 0; i < 64; ++i) {
        frames.push_back(simpleFrame("walk_" + std::to_string(i), {i * 8, 0, 8, 8}));
    }
    const auto atlas = TextureAtlas::create({{{512, 8}, ""}}, frames);
    REQUIRE(atlas);
    std::vector<SpriteClip> clips;
    for (u32 d = 0; d < 8; ++d) {
        std::vector<SpriteId> s;
        for (u32 i = 0; i < 8; ++i) {
            s.push_back(frames[d * 8 + i].id);
        }
        SpriteAnimationEvent e;
        e.name = "an event name that is longer than the small string buffer";
        clips.push_back(*SpriteClip::fromFps("walk", s, 10, SpritePlaybackMode::Loop, {e}));
    }
    const auto walk = DirectionalClip::create("walk", clips, *DirectionMapping::mirrorLeftFromRight(8));
    const auto resolver = DirectionResolver::create(8);
    std::vector<DirectionalAnimationPlayer> players(kUnits);
    std::vector<Sprite> sprites(kUnits);
    std::vector<SpriteDrawData> draw(kUnits);
    std::vector<SpriteVertex> vertices(kUnits * 4);
    std::vector<u32> indices(kUnits * 6);
    std::vector<DrawBatch> batches(16);
    SpriteCollection collection;
    const auto handle = collection.add(frames[0]);
    REQUIRE((walk && resolver && handle));
    Rng rng(1);
    u32 events = 0;

    const std::size_t before = g_allocations.load();
    usize written = 0;
    for (u32 i = 0; i < kUnits; ++i) {
        players[i].play(*walk, i % 8);
    }
    for (int tick = 0; tick < 100; ++tick) {
        for (u32 i = 0; i < kUnits; ++i) {
            const Vec2 v{static_cast<f32>(rng.range(0, 200)) - 100.0f, static_cast<f32>(rng.range(0, 200)) - 100.0f};
            players[i].setDirection(resolver->fromVector(v, players[i].direction()));
            players[i].update(16, [&](const SpriteAnimationNotification&) { ++events; });
            sprites[i] = {};
            applySelection(players[i].selection(), sprites[i]);
        }
        written += buildDrawData(*atlas, sprites, draw).written;
        sortDrawData(draw);
        writeVertices(draw, vertices);
        writeIndices(draw.size(), indices);
        buildBatches(draw, batches);
        convertVertices(vertices, {true, 100, true});
        const NineSlice slice = computeNineSlice(atlas->frames()[0], {0, 0, 50, 50});
        written += writeVertices(slice, {}, vertices) == 4 ? 0u : 1u;
        written += collection.get(*handle) == nullptr || !collection.find("walk_0").valid() ? 1u : 0u;
        const auto state = players[0].player().saveState();
        written += players[1].restoreState(*walk, 2, state) ? 0u : 1u;
    }
    const std::size_t after = g_allocations.load();
    CHECK(after - before == 0);
    CHECK(written == kUnits * 100);
    CHECK(events > 0);
}
