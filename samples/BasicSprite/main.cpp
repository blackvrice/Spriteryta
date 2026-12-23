// 스프라이트 하나를 등록하고 그리기 정점을 만든다
#include "SampleArt.hpp"
using namespace sample;

int main() {
    // 32×32 텍스처의 (8, 4) 에 놓인 16×24 스프라이트. 기준점은 발 (아래 가운데)
    SpriteFrame hero;
    hero.name = "hero";
    hero.id = SpriteId::fromName(hero.name);
    hero.originalSize = {16, 24};
    hero.sourceRect = {0, 0, 16, 24};
    hero.region.rect = {8, 4, 16, 24};
    hero.uv = computeUv(hero.region.rect, {32, 32});
    hero.pivot = SpritePivot::bottomCenter();
    need(validateFrame(hero, {32, 32}));

    SpriteCollection sprites;
    const SpriteHandle handle = need(sprites.add(hero));
    check(sprites.get(handle) != nullptr, "sprite registered");

    Sprite s;
    s.frame = hero.id;
    s.transform.position = {100, 200};
    s.transform.scale = {2, 2};
    const SpriteQuad quad = makeQuad(makeDrawData(*sprites.get(handle), s));
    for (const SpriteVertex& v : quad.vertices) {
        std::cout << "  (" << v.x << ", " << v.y << ")  uv (" << v.u << ", " << v.v << ")\n";
    }
    check(quad.vertices[0].x == 84 && quad.vertices[0].y == 152, "top left corner");
    check(quad.vertices[2].x == 116 && quad.vertices[2].y == 200, "feet stay at y = 200");

    check(sprites.remove(handle) && sprites.get(handle) == nullptr, "removed handle is invalid");
}
