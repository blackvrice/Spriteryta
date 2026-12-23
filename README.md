# Spriteryta

독립 C++20 스프라이트 · 텍스처 아틀라스 SDK. 네임스페이스 `spriteryta`, CMake 타깃 `Spriteryta::Spriteryta` · `Spriteryta::IO`.
게임 엔진 · 그래픽 API · 창 시스템에 종속되지 않고 GPU 없는 서버에서도 동작한다.

> 상태: **v0.1.0.** Windows x64 (MSVC 19.44) 에서 정적 · 공유 × Debug · Release, AddressSanitizer, 정적 분석, 바이너리 패키지, 독립 소비자를 확인했다.
> Linux x64 (GCC 14) 에서도 정적 · 공유 × Debug · Release 와 ASan + UBSan 시험을 통과했다. **macOS 는 미검증**이다. 정확한 범위는 [docs/TEST_REPORT.md](docs/TEST_REPORT.md).

## 있는 것

| 영역 | 내용 |
|---|---|
| 스프라이트 | 이름에서 만드는 안정적인 `SpriteId`, 세대 핸들 `SpriteCollection`, 원본 크기 · Trim · 기준점 · UV · Nine-Slice 경계 · 사용자 메타데이터 |
| 시트 분할 | 고정 크기 · 행열 개수 · 사용자 사각형 · 투명 영역 자동 감지, 여백 · 간격 · 순서 · 빈 칸 제거 |
| 아틀라스 | Shelf · MaxRects (BSSF · BAF · BLSF), 여러 페이지, 90도 회전, padding · border · extrusion, 중복 제거 (픽셀 비교), 통계, 검사기, 원본 복원 |
| 애니메이션 | 정수 tick, 프레임별 길이, Once · Loop · PingPong · Reverse, 순서가 보장되는 이벤트, 상태 저장 · 복원 |
| 방향 | 1 ~ 256방향, 벡터 · 각도, 좌우 반전 재사용, 방향별 기준점 보정, 진행률을 유지하는 방향 전환 |
| 그리기 데이터 | 할당 없는 정점 · 색인 · 배치 생성, 정렬, Nine-Slice, 렌더러 좌표 변환 |
| 파일 | `.spatlas` · `.spsheet` · `.spclip` · `.spmeta` — 런타임 바이너리와 편집용 JSON |
| 도구 | `spriteryta pack · split · inspect · validate · benchmark` |

없는 것 (GPU 렌더링, Graphoryta · Kinetoryta 어댑터, 다각형 패킹, C ABI 등) 은 [docs/LIMITATIONS.md](docs/LIMITATIONS.md) 와 [ROADMAP.md](ROADMAP.md) 에 있다.

## 빠른 시작

```cpp
#include <spriteryta/Spriteryta.hpp>
using namespace spriteryta;

AtlasBuilder builder;
SpriteDescriptor d;
d.name = "unit/walk_0";
d.pivot = SpritePivot::bottomCenter();              // Trim 뒤에도 발 위치가 유지된다
if (auto id = builder.addSprite(d, pixels.view()); !id) { /* id.error().describe() */ }
auto built = builder.build({.maxWidth = 1024, .maxHeight = 1024, .extrusion = 1});
```

```cmake
find_package(Spriteryta CONFIG REQUIRED)
target_link_libraries(MyGame PRIVATE Spriteryta::Spriteryta)
```

```text
spriteryta pack ./sprites --output ./atlas/unit --max-size 2048 --padding 2 --trim
spriteryta validate ./atlas/unit.spatlas --padding 2
```

## 문서

[시작하기](docs/GETTING_STARTED.md) · [구조](docs/ARCHITECTURE.md) · [API](docs/API_REFERENCE.md) · [좌표](docs/SPRITE_COORDINATES.md) ·
[애니메이션](docs/ANIMATION.md) · [파일 형식](docs/ATLAS_FORMAT.md) · [빌드](docs/BUILD.md) · [패키지](docs/PACKAGING.md) ·
[의존성](docs/DEPENDENCIES.md) · [성능](docs/PERFORMANCE.md) · [시험 결과](docs/TEST_REPORT.md) · [한계](docs/LIMITATIONS.md) · [변경 기록](CHANGELOG.md)

라이선스: MIT ([LICENSE](LICENSE))
