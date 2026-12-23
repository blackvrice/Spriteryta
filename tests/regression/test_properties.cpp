// 대량 데이터와 수명
#include <algorithm>
#include <unordered_map>

#include "TestUtil.hpp"
using namespace testutil;

TEST_CASE("bulk: 스프라이트 3000개를 여러 페이지에 담고 모두 찾는다") {
    Rng rng(11);
    AtlasBuilder b;
    for (u32 i = 0; i < 3000; ++i) {
        REQUIRE(b.addSprite(named("bulk/" + std::to_string(i)), randomSprite(rng, 24)));
    }
    AtlasBuildOptions o;
    o.maxWidth = o.maxHeight = 256;
    const auto r = b.build(o);
    REQUIRE(r);
    CHECK(r->statistics.pageCount > 1);
    CHECK(validateAtlas(r->atlas, {.padding = 2})->empty());
    for (u32 i = 0; i < 3000; ++i) {
        CHECK(r->atlas.find(SpriteId::fromName("bulk/" + std::to_string(i))) != nullptr);
    }
}

TEST_CASE("bulk: 100000개 id 조회는 모두 정확하다") {
    std::vector<SpriteFrame> frames;
    frames.reserve(100000);
    for (u32 i = 0; i < 100000; ++i) {
        frames.push_back(simpleFrame("n" + std::to_string(i), {0, 0, 1, 1}));
    }
    const auto atlas = TextureAtlas::create({{{1, 1}, ""}}, std::move(frames));
    REQUIRE(atlas);
    bool ok = true;
    for (const SpriteFrame& f : atlas->frames()) {
        ok = ok && atlas->find(f.id) == &f && atlas->find(SpriteId::fromName(f.name + "x")) == nullptr;
    }
    CHECK(ok);
    const TextureAtlas copy = *atlas; // 색인은 번호라서 복사본에서도 자기 프레임을 가리킨다
    CHECK(copy.find("n5") == &copy.frames()[5]);
}

TEST_CASE("collection: 무작위 추가 · 제거가 기준 모델과 같다") {
    Rng rng(42);
    SpriteCollection c;
    std::unordered_map<std::string, SpriteHandle> model;
    std::vector<std::pair<std::string, SpriteHandle>> dead;
    for (int i = 0; i < 20000; ++i) {
        const std::string name = "k" + std::to_string(rng.range(0, 300));
        const auto it = model.find(name);
        if (rng.chance(50)) {
            const auto h = c.add(simpleFrame(name));
            REQUIRE(h.has_value() == (it == model.end()));
            if (h) {
                model.emplace(name, *h);
            }
        } else if (it != model.end()) {
            REQUIRE(c.remove(it->second));
            dead.push_back(*it);
            model.erase(it);
        } else {
            REQUIRE_FALSE(c.find(name).valid());
        }
    }
    CHECK(c.size() == model.size());
    for (const auto& [name, h] : model) {
        CHECK(c.get(h)->name == name);
    }
    const bool allDead = std::all_of(dead.begin(), dead.end(), [&](const auto& d) { return c.get(d.second) == nullptr; });
    CHECK(allDead);
}
