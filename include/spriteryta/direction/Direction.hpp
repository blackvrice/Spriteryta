#pragma once
// 방향 선택과 방향별 스프라이트 · 클립. docs/SPRITE_COORDINATES.md "방향"
//
// 기준: 방향 0 = 오른쪽 (+X, 동). 번호는 화면에서 시계 방향으로 커진다 (+Y 가 아래이므로 각도 atan2(y, x) 가 커지는 방향).
//   8방향: 0 동 · 1 남동 · 2 남 · 3 남서 · 4 서 · 5 북서 · 6 북 · 7 북동
// 구간: 방향 i 는 [중심 - 반폭, 중심 + 반폭). 두 방향의 정확한 중간은 시계 방향 다음 번호가 된다.
// +Y 가 위인 좌표를 쓰는 게임은 y 의 부호를 바꿔 넘긴다.

#include <spriteryta/animation/SpriteAnimationPlayer.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

inline constexpr u32 kMaxDirections = 256;

class DirectionResolver {
public:
    DirectionResolver() = default; // 1방향
    // 1 ~ kMaxDirections. 1 · 2 · 4 · 8 · 16 · 32 뿐 아니라 아무 수나 된다
    [[nodiscard]] static Result<DirectionResolver> create(u32 directionCount);

    [[nodiscard]] u32 count() const noexcept { return static_cast<u32>(m_boundaries.size()); }
    // 가장 가까운 방향. 영벡터 · 유한하지 않은 값이면 fallback (보통 직전 방향) 을 그대로 돌려준다
    // 경계 판정은 외적의 부호로 하므로 플랫폼의 삼각함수 구현 차이가 결과에 들어가지 않는다
    [[nodiscard]] u32 fromVector(Vec2 v, u32 fallback = 0) const noexcept;
    // 도 단위. 음수 · 360 이상도 된다. 유한하지 않으면 fallback
    [[nodiscard]] u32 fromDegrees(f64 degrees, u32 fallback = 0) const noexcept;
    [[nodiscard]] u32 fromRadians(f64 radians, u32 fallback = 0) const noexcept;
    // 방향의 중심 각도 [0, 360)
    [[nodiscard]] f64 centerDegrees(u32 direction) const noexcept { return 360.0 * (direction % count()) / count(); }

private:
    struct Boundary {
        f64 x = 1.0;
        f64 y = 0.0;
    };
    std::vector<Boundary> m_boundaries{Boundary{}}; // 방향 i 구간의 시작 (중심 - 반폭) 방향 벡터
};

// 방향 하나가 어느 그림을 어떻게 쓰는가
struct DirectionEntry {
    u32 source = 0;      // 그림을 가져올 방향 번호
    bool flipX = false;
    Vec2 pivotOffset{};  // 원본 픽셀 단위. 반전하기 전 좌표로 준다
    friend bool operator==(const DirectionEntry&, const DirectionEntry&) = default;
};

class DirectionMapping {
public:
    DirectionMapping() : m_entries(1) {}
    // 방향마다 자기 그림
    [[nodiscard]] static Result<DirectionMapping> identity(u32 directionCount);
    // 왼쪽을 보는 방향은 오른쪽 그림을 뒤집어 쓴다 (8방향이면 0 · 1 · 2 · 6 · 7 의 다섯 장이면 된다). 방향 수는 짝수여야 한다
    [[nodiscard]] static Result<DirectionMapping> mirrorLeftFromRight(u32 directionCount);
    // 직접 정한다. source 가 범위 밖이거나 pivotOffset 이 유한하지 않으면 오류
    [[nodiscard]] static Result<DirectionMapping> custom(std::vector<DirectionEntry> entries);

    [[nodiscard]] u32 count() const noexcept { return static_cast<u32>(m_entries.size()); }
    [[nodiscard]] std::span<const DirectionEntry> entries() const noexcept { return m_entries; }
    [[nodiscard]] const DirectionEntry& operator[](u32 direction) const noexcept { return m_entries[direction % m_entries.size()]; }
    // 그림이 실제로 필요한 방향인가
    [[nodiscard]] bool usesSource(u32 direction) const noexcept;
    friend bool operator==(const DirectionMapping&, const DirectionMapping&) = default;

private:
    std::vector<DirectionEntry> m_entries;
};

struct DirectionalSelection {
    SpriteId sprite{};
    bool flipX = false;
    Vec2 pivotOffset{};
    friend bool operator==(const DirectionalSelection&, const DirectionalSelection&) = default;
};

// 선택 결과를 그릴 스프라이트에 적용한다. flipX 는 이미 있는 반전과 합쳐진다 (배타적 논리합)
void applySelection(const DirectionalSelection& selection, Sprite& sprite) noexcept;

// 방향마다 정지 그림 한 장
class DirectionalSprite {
public:
    DirectionalSprite() = default;
    // sprites 의 개수 = 방향 수. mapping 이 쓰는 방향의 id 는 유효해야 한다 (쓰지 않는 방향은 비워 둬도 된다)
    [[nodiscard]] static Result<DirectionalSprite> create(std::vector<SpriteId> sprites, DirectionMapping mapping);
    [[nodiscard]] u32 directionCount() const noexcept { return m_mapping.count(); }
    // 빈 객체면 무효 id
    [[nodiscard]] DirectionalSelection select(u32 direction) const noexcept;

private:
    std::vector<SpriteId> m_sprites;
    DirectionMapping m_mapping;
};

// 방향마다 클립 하나. 클립을 값으로 소유한다
class DirectionalClip {
public:
    DirectionalClip() = default;
    // clips 의 개수 = 방향 수. mapping 이 쓰는 방향의 클립은 비어 있으면 안 된다
    [[nodiscard]] static Result<DirectionalClip> create(std::string name, std::vector<SpriteClip> clips, DirectionMapping mapping);
    [[nodiscard]] const std::string& name() const noexcept { return m_name; }
    [[nodiscard]] u32 directionCount() const noexcept { return m_mapping.count(); }
    [[nodiscard]] bool empty() const noexcept { return m_clips.empty(); }
    [[nodiscard]] const DirectionMapping& mapping() const noexcept { return m_mapping; }
    [[nodiscard]] std::span<const SpriteClip> clips() const noexcept { return m_clips; }
    // 그 방향에서 실제로 재생할 클립 (반전 매핑을 따라간다). 빈 객체에서 부르면 안 된다
    [[nodiscard]] const SpriteClip& clipFor(u32 direction) const noexcept { return m_clips[m_mapping[direction].source]; }
    friend bool operator==(const DirectionalClip&, const DirectionalClip&) = default;

private:
    std::string m_name;
    std::vector<SpriteClip> m_clips;
    DirectionMapping m_mapping;
};

enum class DirectionChangePolicy : u8 {
    KeepProgress = 0, // 재생 위치를 유지한다 (걷는 중 방향 전환)
    Restart = 1,      // 새 방향의 처음부터
};

// 방향이 있는 클립의 재생기. DirectionalClip 을 소유하지 않는다 (재생하는 동안 살아 있어야 한다).
class DirectionalAnimationPlayer {
public:
    // 클립의 기본 방식으로 처음부터. 빈 클립이면 false
    bool play(const DirectionalClip& clip, u32 direction) noexcept;
    bool play(const DirectionalClip& clip, u32 direction, SpritePlaybackMode mode, u32 repeatCount = 0) noexcept;
    // 방향 번호는 방향 수로 나눈 나머지를 쓴다. 같은 방향이면 아무 일도 없다
    void setDirection(u32 direction, DirectionChangePolicy policy = DirectionChangePolicy::KeepProgress) noexcept;
    void update(u32 deltaTicks, SpriteEventSink sink = {}) { m_player.update(deltaTicks, sink); }

    [[nodiscard]] u32 direction() const noexcept { return m_direction; }
    [[nodiscard]] const DirectionalClip* clip() const noexcept { return m_clip; }
    [[nodiscard]] DirectionalSelection selection() const noexcept;
    // pause · seek · setSpeed · 상태 조회용
    [[nodiscard]] SpriteAnimationPlayer& player() noexcept { return m_player; }
    [[nodiscard]] const SpriteAnimationPlayer& player() const noexcept { return m_player; }
    [[nodiscard]] Result<void> restoreState(const DirectionalClip& clip, u32 direction, const SpriteAnimationState& state);

private:
    const DirectionalClip* m_clip = nullptr;
    u32 m_direction = 0;
    SpriteAnimationPlayer m_player;
};

} // namespace spriteryta
