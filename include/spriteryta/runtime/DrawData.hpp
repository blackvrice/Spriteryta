#pragma once
// 렌더러에 넘길 CPU 데이터 (정점 · 그리기 정보). GPU 호출은 하지 않는다. docs/SPRITE_COORDINATES.md
//
// 여기의 함수는 모두 할당하지 않는다 — 결과는 호출자가 준 연속 메모리에 쓴다.

#include <array>

#include <spriteryta/atlas/TextureAtlas.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

using TexturePageId = u32;

// GPU 정점 버퍼에 그대로 복사할 수 있는 배치 (20바이트, 빈틈 없음)
struct SpriteVertex {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 u = 0.0f;
    f32 v = 0.0f;
    Color color{};
    friend bool operator==(const SpriteVertex&, const SpriteVertex&) = default;
};
static_assert(sizeof(SpriteVertex) == 20 && std::is_trivially_copyable_v<SpriteVertex>);

// 정점 순서: 왼쪽 위 → 오른쪽 위 → 오른쪽 아래 → 왼쪽 아래 (회전 전 화면 기준). 반전해도 감는 방향은 같다 (UV 를 바꾼다)
struct SpriteQuad {
    std::array<SpriteVertex, 4> vertices{};
};
static_assert(sizeof(SpriteQuad) == 80);
inline constexpr std::array<u32, 6> kQuadIndices{0, 1, 2, 0, 2, 3};

// 스프라이트 하나를 그리는 데 필요한 모든 값. 프레임 · 아틀라스를 다시 찾지 않아도 된다
struct SpriteDrawData {
    TexturePageId page = 0;
    UvRect uv{};
    bool uvRotated = false;    // 텍스처에 시계 방향 90도로 저장됨
    Vec2 position{};           // 기준점의 화면 위치
    Vec2 offset{};             // 기준점 → 내용 왼쪽 위 (배율 · 반전 적용 전, 픽셀). Trim Offset 이 들어 있다
    Vec2 size{};               // 내용 크기 (배율 적용 전)
    f32 rotation = 0.0f;
    Vec2 scale{1.0f, 1.0f};
    Color color{};
    bool flipX = false;
    bool flipY = false;
    i32 layer = 0;
    u32 sortKey = 0;
    u32 order = 0;             // buildDrawData 의 입력 순서. 나머지가 같을 때 순서를 정한다
    friend bool operator==(const SpriteDrawData&, const SpriteDrawData&) = default;
};

[[nodiscard]] SpriteDrawData makeDrawData(const SpriteFrame& frame, const Sprite& sprite, u32 order = 0) noexcept;
[[nodiscard]] SpriteQuad makeQuad(const SpriteDrawData& data) noexcept;

// sprites 를 아틀라스에서 찾아 out 에 이어 쓴다. 없는 스프라이트는 건너뛴다. out 이 차면 멈춘다
struct BuildDrawDataResult {
    usize written = 0;
    usize missing = 0;  // 아틀라스에 없던 수
    usize consumed = 0; // 처리한 입력 수. sprites.size() 보다 작으면 out 이 모자랐다 (이어서 부르면 된다)
};
BuildDrawDataResult buildDrawData(const TextureAtlas& atlas, std::span<const Sprite> sprites,
                                  std::span<SpriteDrawData> out) noexcept;
// layer → sortKey → page → order 순. 제자리 정렬이고 결과가 하나로 정해진다
void sortDrawData(std::span<SpriteDrawData> data) noexcept;
// 스프라이트마다 정점 4개. 쓴 정점 수를 돌려준다. out 이 모자라면 온전한 사각형까지만 쓴다
usize writeVertices(std::span<const SpriteDrawData> data, std::span<SpriteVertex> out) noexcept;
// 사각형마다 색인 6개 (kQuadIndices + 4i). 쓴 색인 수를 돌려준다
usize writeIndices(usize quadCount, std::span<u32> out, u32 firstVertex = 0) noexcept;

// 연속으로 같은 페이지를 쓰는 구간 (그리기 호출 하나)
struct DrawBatch {
    TexturePageId page = 0;
    u32 firstSprite = 0;
    u32 spriteCount = 0;
};
// 쓴 구간 수를 돌려준다. out 이 모자라면 거기서 멈춘다
usize buildBatches(std::span<const SpriteDrawData> data, std::span<DrawBatch> out) noexcept;

// 렌더러의 좌표 규칙. 기본값은 SDK 와 같다 (+Y 아래, UV 원점 왼쪽 위)
struct RenderConvention {
    bool yUp = false;        // 화면 +Y 가 위
    f32 viewHeight = 0.0f;   // yUp 일 때 y' = viewHeight - y
    bool uvBottomLeft = false; // v' = 1 - v
};
void convertVertices(std::span<SpriteVertex> vertices, const RenderConvention& convention) noexcept;

// --- Nine-Slice ----------------------------------------------------------------------------
struct NineSlicePatch {
    RectF source{}; // 원본 이미지 안의 영역 (픽셀)
    RectF target{}; // 그릴 영역
    UvRect uv{};
};
struct NineSlice {
    TexturePageId page = 0;
    bool uvRotated = false;
    u32 count = 0; // 비어 있지 않은 조각 수 (최대 9). 위 → 아래, 왼쪽 → 오른쪽
    std::array<NineSlicePatch, 9> patches{};
};
// target 에 맞게 나눈다. 모서리는 크기를 유지하고 변 · 가운데만 늘어난다. target 이 경계보다 작으면 경계를 비율대로 줄인다.
// Trim 으로 지워진 부분은 조각에서도 빠진다 (화면 위치는 그대로다). 경계가 0 이면 조각 하나
[[nodiscard]] NineSlice computeNineSlice(const SpriteFrame& frame, const RectF& target) noexcept;
[[nodiscard]] NineSlice computeNineSlice(const SpriteFrame& frame, const SpriteBorder& border, const RectF& target) noexcept;
// 조각마다 정점 4개. 쓴 정점 수를 돌려준다
usize writeVertices(const NineSlice& slice, Color color, std::span<SpriteVertex> out) noexcept;

} // namespace spriteryta
