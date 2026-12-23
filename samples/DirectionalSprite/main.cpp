// 이동 벡터 → 8방향 선택, 오른쪽 그림을 뒤집어 왼쪽에 쓴다
#include "SampleArt.hpp"
using namespace sample;

int main() {
    const DirectionResolver resolver = need(DirectionResolver::create(8));
    const DirectionMapping mapping = need(DirectionMapping::mirrorLeftFromRight(8));
    const char* names[8]{"E", "SE", "S", "SW", "W", "NW", "N", "NE"};
    std::vector<SpriteId> art(8);
    int drawn = 0;
    for (u32 i = 0; i < 8; ++i) {
        if (mapping.usesSource(i)) {
            art[i] = SpriteId::fromName(std::string("unit_") + names[i]);
            ++drawn;
        }
    }
    check(drawn == 5, "five drawings cover eight directions");
    const DirectionalSprite unit = need(DirectionalSprite::create(art, mapping));

    u32 facing = 2;
    for (const Vec2 v : {Vec2{1, 0}, Vec2{1, 1}, Vec2{-1, 1}, Vec2{-1, 0}, Vec2{0, 0}, Vec2{-2, -2}}) {
        facing = resolver.fromVector(v, facing); // 멈추면 보던 방향을 유지한다
        const DirectionalSelection s = unit.select(facing);
        std::cout << "  move (" << v.x << ", " << v.y << ") -> " << names[facing] << (s.flipX ? " (mirrored)" : "") << '\n';
    }
    check(facing == 5, "last direction is north-west");
    check(unit.select(3).sprite == unit.select(1).sprite && unit.select(3).flipX, "SW mirrors SE");
}
