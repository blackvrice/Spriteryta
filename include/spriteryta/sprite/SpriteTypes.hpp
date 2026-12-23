#pragma once
// 스프라이트 기본 자료형. 좌표 규칙은 docs/SPRITE_COORDINATES.md

#include <span>
#include <vector>

#include <spriteryta/core/Base.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

// 저장 · 직렬화에 쓰는 안정적인 식별자. 기본은 이름의 FNV-1a 64 — 같은 이름이면 다시 빌드해도 같다. 0 은 무효.
// 서로 다른 이름의 해시가 충돌하면 추가할 때 AlreadyExists 로 알린다 (조용히 덮지 않는다).
struct SpriteId {
    u64 value = 0;
    [[nodiscard]] static constexpr SpriteId fromName(std::string_view name) noexcept {
        u64 h = 14695981039346656037ull;
        for (const char c : name) {
            h = (h ^ static_cast<u8>(c)) * 1099511628211ull;
        }
        return SpriteId{h == 0 ? 1 : h};
    }
    [[nodiscard]] constexpr bool valid() const noexcept { return value != 0; }
    friend constexpr auto operator<=>(const SpriteId&, const SpriteId&) noexcept = default;
};

// SpriteCollection 안의 런타임 핸들. 제거된 자리가 다시 쓰이면 generation 이 달라져 옛 핸들은 무효가 된다. 저장하지 않는다.
struct SpriteHandle {
    static constexpr u32 kInvalidIndex = 0xFFFF'FFFFu;
    u32 index = kInvalidIndex;
    u32 generation = 0;
    [[nodiscard]] constexpr bool valid() const noexcept { return index != kInvalidIndex; }
    friend constexpr auto operator<=>(const SpriteHandle&, const SpriteHandle&) noexcept = default;
};

// 기준점. 항상 Trim 이전 원본 이미지 기준이다 — Trim · 회전 패킹이 기준점의 의미를 바꾸지 않는다.
// 원본 밖의 값도 허용한다 (예: 공중에 뜬 유닛의 발 위치).
struct SpritePivot {
    enum class Unit : u8 { Normalized = 0, Pixel = 1 };
    Unit unit = Unit::Normalized;
    f32 x = 0.5f;
    f32 y = 0.5f;

    [[nodiscard]] static constexpr SpritePivot normalized(f32 x, f32 y) noexcept { return {Unit::Normalized, x, y}; }
    [[nodiscard]] static constexpr SpritePivot pixel(f32 x, f32 y) noexcept { return {Unit::Pixel, x, y}; }
    [[nodiscard]] static constexpr SpritePivot topLeft() noexcept { return normalized(0.0f, 0.0f); }
    [[nodiscard]] static constexpr SpritePivot center() noexcept { return normalized(0.5f, 0.5f); }
    [[nodiscard]] static constexpr SpritePivot bottomCenter() noexcept { return normalized(0.5f, 1.0f); }

    // 원본 이미지 왼쪽 위에서 잰 픽셀 위치
    [[nodiscard]] constexpr Vec2 toPixels(SizeU original) const noexcept {
        return unit == Unit::Pixel ? Vec2{x, y}
                                   : Vec2{x * static_cast<f32>(original.width), y * static_cast<f32>(original.height)};
    }
    friend constexpr bool operator==(const SpritePivot&, const SpritePivot&) noexcept = default;
};

struct SpritePadding {
    u32 left = 0;
    u32 top = 0;
    u32 right = 0;
    u32 bottom = 0;
    [[nodiscard]] static constexpr SpritePadding all(u32 v) noexcept { return {v, v, v, v}; }
    friend constexpr bool operator==(const SpritePadding&, const SpritePadding&) noexcept = default;
};

// Nine-Slice 경계 (원본 이미지의 각 변에서 잰 픽셀). 모두 0 이면 나누지 않는다.
struct SpriteBorder {
    u32 left = 0;
    u32 top = 0;
    u32 right = 0;
    u32 bottom = 0;
    [[nodiscard]] constexpr bool none() const noexcept { return left == 0 && top == 0 && right == 0 && bottom == 0; }
    friend constexpr bool operator==(const SpriteBorder&, const SpriteBorder&) noexcept = default;
};

// 기준점을 원점으로 한 로컬 경계 (픽셀)
struct SpriteBounds {
    Vec2 min{};
    Vec2 max{};
    [[nodiscard]] constexpr Vec2 size() const noexcept { return max - min; }
    friend constexpr bool operator==(const SpriteBounds&, const SpriteBounds&) noexcept = default;
};

// 적용 순서: 반전 (기준점 중심) → 배율 → 회전 → 이동. rotation 은 라디안, 화면에서 시계 방향이 양수 (+Y 아래).
struct SpriteTransform {
    Vec2 position{};
    f32 rotation = 0.0f;
    Vec2 scale{1.0f, 1.0f};
    bool flipX = false;
    bool flipY = false;
    friend constexpr bool operator==(const SpriteTransform&, const SpriteTransform&) noexcept = default;
};

// 사용자 정의 메타데이터: 키 (바이트 순 정렬) → bool · i64 · f64 · string
class SpriteMetadata {
public:
    using Value = std::variant<bool, i64, f64, std::string>;
    struct Entry {
        std::string key;
        Value value;
        friend bool operator==(const Entry&, const Entry&) = default;
    };

    // 이미 있는 키는 값을 바꾼다. 빈 키 · 유한하지 않은 f64 는 InvalidArgument
    [[nodiscard]] Result<void> set(std::string_view key, Value value);
    [[nodiscard]] const Value* find(std::string_view key) const noexcept;
    template <class T>
    [[nodiscard]] const T* get(std::string_view key) const noexcept {
        const Value* v = find(key);
        return v == nullptr ? nullptr : std::get_if<T>(v);
    }
    bool erase(std::string_view key) noexcept;
    [[nodiscard]] bool empty() const noexcept { return m_entries.empty(); }
    [[nodiscard]] usize size() const noexcept { return m_entries.size(); }
    [[nodiscard]] std::span<const Entry> entries() const noexcept { return m_entries; }
    friend bool operator==(const SpriteMetadata&, const SpriteMetadata&) = default;

private:
    std::vector<Entry> m_entries;
};

// 텍스처 안의 영역. rect 는 텍스처에 실제로 놓인 크기다 (rotated 면 폭 · 높이가 원본과 바뀌어 있다).
// rotated: 내용이 시계 방향으로 90도 돌려 저장됐다.
struct SpriteRegion {
    u32 page = 0;
    RectU rect{};
    bool rotated = false;
    // 회전하기 전 내용 크기
    [[nodiscard]] constexpr SizeU contentSize() const noexcept {
        return rotated ? SizeU{rect.height, rect.width} : rect.size();
    }
    friend constexpr bool operator==(const SpriteRegion&, const SpriteRegion&) noexcept = default;
};

// 스프라이트를 만들 때 사용자가 주는 정보 (픽셀 제외)
struct SpriteDescriptor {
    std::string name;             // 비어 있으면 안 되고 묶음 안에서 하나뿐이어야 한다
    SpriteId id{};                // 무효 (0) 이면 SpriteId::fromName(name)
    SpritePivot pivot = SpritePivot::center();
    SpriteBorder border{};
    u32 durationMs = 0;           // 기본 프레임 길이 (0 = 지정 안 함)
    SpriteMetadata metadata{};
};

// 텍스처에 놓인 스프라이트 한 장
struct SpriteFrame {
    SpriteId id{};
    std::string name;
    SizeU originalSize{};         // Trim 이전 크기. 원본 영역은 (0, 0, originalSize)
    RectU sourceRect{};           // 원본 안에서 실제로 저장된 영역 (Trim 결과). x · y 가 Trim Offset
    SpriteRegion region{};        // 텍스처 페이지 · 위치 · 회전
    UvRect uv{};                  // region.rect 의 정규화 좌표 (페이지 크기로 계산된 값)
    SpritePivot pivot = SpritePivot::center();
    SpriteBorder border{};
    u32 durationMs = 0;
    SpriteMetadata metadata{};

    [[nodiscard]] Vec2 trimOffset() const noexcept {
        return {static_cast<f32>(sourceRect.x), static_cast<f32>(sourceRect.y)};
    }
    [[nodiscard]] Vec2 pivotPixels() const noexcept { return pivot.toPixels(originalSize); }
    [[nodiscard]] bool trimmed() const noexcept { return sourceRect != RectU{0, 0, originalSize.width, originalSize.height}; }
    friend bool operator==(const SpriteFrame&, const SpriteFrame&) = default;
};

// 화면에 그릴 스프라이트 하나 (가벼운 값, 할당 없음)
struct Sprite {
    SpriteId frame{};
    SpriteTransform transform{};
    Vec2 pivotOffset{};           // 원본 픽셀 단위로 기준점에 더한다 (방향별 보정 등)
    Color color{};
    i32 layer = 0;
    u32 sortKey = 0;              // 같은 layer 안의 순서 (작은 값 먼저)
    friend bool operator==(const Sprite&, const Sprite&) = default;
};

[[nodiscard]] UvRect computeUv(const RectU& rect, SizeU texture) noexcept;
// Trim 이전 원본 전체의 경계 / 실제 그려지는 내용의 경계
[[nodiscard]] SpriteBounds originalBounds(const SpriteFrame& frame) noexcept;
[[nodiscard]] SpriteBounds contentBounds(const SpriteFrame& frame) noexcept;
// 이름 · 크기 · 영역 · 기준점의 일관성 검사 (페이지 경계는 texture 로)
[[nodiscard]] Result<void> validateFrame(const SpriteFrame& frame, SizeU texture);

} // namespace spriteryta
