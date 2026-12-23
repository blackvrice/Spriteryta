# 시작하기

## 1. 아틀라스 만들기

```text
spriteryta pack ./sprites --output ./assets/unit --max-size 2048 --padding 2 --extrude 1 --pivot bottom-center
```

`unit.spatlas` 와 `unit_0.png` … 가 생긴다. 이름은 폴더 기준 상대 경로에서 확장자를 뺀 것이다 (`walk/e_0`).
스프라이트마다 다른 기준점은 `--meta sprites.spmeta` 로 준다. 자주 쓰는 옵션은 `--config pack.json` 에 둔다: `{"max-size": 1024, "trim": true}`.

종료 코드: 0 성공, 1 처리 실패, 2 사용법 오류, 3 검증에서 문제 발견. `--json` 이면 결과가 JSON 하나로 나온다.

## 2. 읽어서 그리기

```cpp
#include <spriteryta/Spriteryta.hpp>
#include <spriteryta/io/AssetFile.hpp>
using namespace spriteryta;

auto atlas = loadAtlas("assets/unit.spatlas");
if (!atlas) { std::cerr << atlas.error().describe(); return 1; }

std::vector<SpriteId> ids;
for (int i = 0; i < 8; ++i) ids.push_back(SpriteId::fromName("walk/e_" + std::to_string(i)));
auto walk = SpriteClip::fromFps("walk", ids, 10);   // walk 는 player 보다 오래 살아야 한다

SpriteAnimationPlayer player;
player.play(*walk);

// 매 프레임
player.update(16, [](const SpriteAnimationNotification& n) {
    if (n.signal == SpriteAnimationSignal::FrameEvent && n.event->name == "Footstep") { /* 소리 */ }
});
Sprite s;
s.frame = player.currentSprite();
s.transform.position = {320, 240};                  // 기준점 (발) 의 화면 위치

std::array<SpriteDrawData, 1> draw;
std::array<SpriteVertex, 4> vertices;
buildDrawData(*atlas, {&s, 1}, draw);
writeVertices(draw, vertices);                      // draw[0].page 의 텍스처로 그린다
```

## 3. 8방향

```cpp
auto resolver = DirectionResolver::create(8);
auto mapping  = DirectionMapping::mirrorLeftFromRight(8);   // 그림은 0 · 1 · 2 · 6 · 7 만 있으면 된다
auto clip     = DirectionalClip::create("walk", std::move(clips), *mapping);

DirectionalAnimationPlayer p;
p.play(*clip, 0);
p.setDirection(resolver->fromVector(velocity, p.direction()));  // 멈추면 보던 방향 유지
applySelection(p.selection(), s);
```

전체 예는 `samples/RTSUnit/main.cpp`. 샘플은 창 없이 실행되고, 폴더를 인자로 주면 `RTSUnit` · `AtlasPacking` 이 PNG 를 저장한다.
