# API 요약

자세한 규칙은 각 헤더의 주석에 있다. 모두 `namespace spriteryta`, 전체 포함은 `<spriteryta/Spriteryta.hpp>` (io · adapters 제외).

| 헤더 | 내용 |
|---|---|
| `core/Base.hpp` | `Result<T>` · `Error` · `ErrorCode` · `Vec2` · `SizeU` · `RectU` · `UvRect` · `Color` |
| `core/Pixels.hpp` | RGBA8 `PixelView` (비소유) · `PixelBuffer` (소유) · `pixelsEqual` |
| `core/VersionInfo.hpp` | `libraryVersion()` — 헤더 매크로와 비교해 불일치를 찾는다 |
| `sprite/SpriteTypes.hpp` | `SpriteId` · `SpriteHandle` · `SpritePivot` · `SpritePadding` · `SpriteBorder` · `SpriteBounds` · `SpriteTransform` · `SpriteMetadata` · `SpriteRegion` · `SpriteDescriptor` · `SpriteFrame` · `Sprite` |
| `sprite/SpriteCollection.hpp` | 실행 중 추가 · 제거, 옛 핸들 감지 |
| `sprite/Trim.hpp` | `visibleBounds` · `trimRect` · `TransparentPolicy` |
| `sheet/SpriteSheet.hpp` | `splitGrid` · `splitGridByCount` · `splitRects` · `splitByTransparency` |
| `packing/Packer.hpp` | `IPacker` · `ShelfPacker` · `MaxRectsPacker` · `validatePacking` |
| `atlas/TextureAtlas.hpp` | `TextureAtlas` · `AtlasPage` · `AtlasRegion` |
| `atlas/AtlasBuilder.hpp` | `AtlasBuilder` · `AtlasBuildOptions` · `AtlasBuildResult` · `AtlasStatistics` · `extractSprite` |
| `atlas/AtlasValidator.hpp` | `validateAtlas` |
| `animation/SpriteClip.hpp` | `SpriteClip` · `SpriteAnimationFrame` · `SpriteAnimationEvent` · `SpritePlaybackMode` |
| `animation/SpriteAnimationPlayer.hpp` | `SpriteAnimationPlayer` · `SpriteAnimationState` · `SpriteEventSink` |
| `direction/Direction.hpp` | `DirectionResolver` · `DirectionMapping` · `DirectionalSprite` · `DirectionalClip` · `DirectionalAnimationPlayer` |
| `runtime/DrawData.hpp` | `SpriteDrawData` · `SpriteVertex` · `SpriteQuad` · `buildDrawData` · `sortDrawData` · `writeVertices` · `writeIndices` · `buildBatches` · `convertVertices` · `computeNineSlice` |
| `serialization/Binary.hpp` | `encode*` · `decode*` (메모리), `SpriteClipSet` · `SpriteMetadataDocument` |
| `io/ImageFile.hpp` (IO) | `loadImage` · `decodeImage` · `savePng` |
| `io/Json.hpp` (IO) | `*ToJson` · `*FromJson` |
| `io/AssetFile.hpp` (IO) | `load*` · `save*` · `probeAssetFile` |
| `adapters/AxiontelaAdapter.hpp` | `toAxiontela` · `fromAxiontela` |
| `adapters/ThesorytaAdapter.hpp` | `SpriteAtlasLoader` · `SpriteClipLoader` |

## 할당

`update`, 방향 선택, `find`, `buildDrawData`, `sortDrawData`, `writeVertices` 등 매 프레임 부르는 함수는 힙을 쓰지 않는다 (시험으로 확인).

## 직접 만든 패킹 알고리즘

`IPacker` 를 상속해 `AtlasBuildOptions::customPacker` 로 준다. 빌더가 결과를 검사하므로 겹치거나 범위를 벗어난 배치는 오류가 된다.

## 스레드

만든 뒤 바뀌지 않는 객체는 함께 읽어도 된다. 재생기 · 빌더 · `SpriteCollection` 의 변경은 한 스레드에서 한다. SDK 는 스레드를 만들지 않는다.
