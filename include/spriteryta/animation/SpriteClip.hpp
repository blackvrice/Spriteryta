#pragma once
// 스프라이트 애니메이션 데이터. 만든 뒤 바뀌지 않는다. docs/ANIMATION.md
//
// 시간은 정수 tick 이다. 한 tick 의 길이는 클립마다 ticksPerSecond 로 정한다 (기본 1000 = 1ms).
// 뼈대 · 블렌딩 · 상태 기계 같은 범용 애니메이션은 Kinetoryta 의 일이다.

#include <spriteryta/sprite/SpriteTypes.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

struct SpriteAnimationFrame {
    SpriteId sprite{};
    u32 duration = 0; // tick. 0 이면 멈추지 않고 지나가며 이벤트만 낸다
    friend bool operator==(const SpriteAnimationFrame&, const SpriteAnimationFrame&) = default;
};

// 프레임 이벤트. 프레임에 들어온 뒤 offset tick 이 지난 순간 발생한다. 거꾸로 재생해도 "들어온 뒤" 기준은 같다.
struct SpriteAnimationEvent {
    std::string name;
    u32 frame = 0;
    u32 offset = 0;     // 프레임 길이보다 작아야 한다 (길이 0 이면 0 만 가능)
    i64 intValue = 0;   // 사용자 데이터
    f64 floatValue = 0.0;
    std::string text;
    friend bool operator==(const SpriteAnimationEvent&, const SpriteAnimationEvent&) = default;
};

enum class SpritePlaybackMode : u8 {
    Once = 0,     // 앞으로 한 번, 마지막 프레임에서 멈춘다
    Loop = 1,     // 앞으로 반복
    PingPong = 2, // 앞으로 갔다가 되돌아온다: 0 1 2 1 | 0 1 2 1 | … (양 끝 프레임은 겹치지 않는다)
    Reverse = 3,  // 뒤로 한 번, 첫 프레임에서 멈춘다
};

inline constexpr u32 kMaxClipDuration = 0x7FFF'FFFFu; // tick. 한 번 지나가는 길이의 한계
inline constexpr u32 kRepeatForever = 0xFFFF'FFFFu;
// 반복 횟수 0 = 모드의 기본값 (Once · Reverse 1회, Loop · PingPong 무한)
[[nodiscard]] constexpr u32 effectiveRepeatCount(SpritePlaybackMode mode, u32 repeatCount) noexcept {
    if (repeatCount != 0) {
        return repeatCount;
    }
    return mode == SpritePlaybackMode::Loop || mode == SpritePlaybackMode::PingPong ? kRepeatForever : 1;
}

struct SpriteClipDescriptor {
    std::string name;
    std::vector<SpriteAnimationFrame> frames{};
    std::vector<SpriteAnimationEvent> events{};
    SpritePlaybackMode mode = SpritePlaybackMode::Loop; // 기본 재생 방식 (play 에서 바꿀 수 있다)
    u32 repeatCount = 0;
    u32 ticksPerSecond = 1000;
};

class SpriteClip {
public:
    SpriteClip() = default; // 빈 클립 (재생할 수 없다)
    // 오류: 이름 없음 · 프레임 없음 · 전체 길이 0 · 전체 길이가 kMaxClipDuration 초과 · 이벤트의 프레임 번호나 offset 이 범위 밖
    [[nodiscard]] static Result<SpriteClip> create(SpriteClipDescriptor descriptor);
    // 같은 간격의 프레임. fps 가 ticksPerSecond 를 나누지 못하면 나머지를 프레임마다 고르게 나눈다 (누적 오차 없음)
    [[nodiscard]] static Result<SpriteClip> fromFps(std::string name, std::span<const SpriteId> sprites, u32 fps,
                                                    SpritePlaybackMode mode = SpritePlaybackMode::Loop,
                                                    std::vector<SpriteAnimationEvent> events = {}, u32 ticksPerSecond = 1000);

    [[nodiscard]] const std::string& name() const noexcept { return m_data.name; }
    [[nodiscard]] std::span<const SpriteAnimationFrame> frames() const noexcept { return m_data.frames; }
    // 프레임 · offset 순으로 정렬돼 있다 (같으면 준 순서)
    [[nodiscard]] std::span<const SpriteAnimationEvent> events() const noexcept { return m_data.events; }
    [[nodiscard]] std::span<const SpriteAnimationEvent> eventsOf(u32 frame) const noexcept {
        const u32 b = m_eventBegin[frame];
        return std::span(m_data.events).subspan(b, m_eventBegin[frame + 1] - b);
    }
    [[nodiscard]] SpritePlaybackMode mode() const noexcept { return m_data.mode; }
    [[nodiscard]] u32 repeatCount() const noexcept { return m_data.repeatCount; }
    [[nodiscard]] u32 ticksPerSecond() const noexcept { return m_data.ticksPerSecond; }
    [[nodiscard]] bool empty() const noexcept { return m_data.frames.empty(); }
    // 한 번 지나가는 길이 (tick)
    [[nodiscard]] u32 duration() const noexcept { return m_duration; }
    // 모드에 따른 한 반복의 길이. PingPong 은 갔다가 돌아오는 길이
    [[nodiscard]] u64 iterationDuration(SpritePlaybackMode mode) const noexcept;

    // 반복 안의 단계 (프레임을 밟는 순서). 단계 수: PingPong 은 2n - 2 (n = 1 이면 1), 그 밖은 n
    [[nodiscard]] u32 stepCount(SpritePlaybackMode mode) const noexcept;
    [[nodiscard]] u32 stepFrame(SpritePlaybackMode mode, u32 step) const noexcept;

    // 상태 없이 "시작한 뒤 tick 이 지났을 때" 의 프레임 번호. 끝났으면 마지막에 보이는 프레임.
    // 늦게 들어온 클라이언트나 스냅숏에서 재생기 없이 같은 화면을 만들 때 쓴다. 빈 클립이면 0
    [[nodiscard]] u32 sampleFrame(u64 tick, SpritePlaybackMode mode, u32 repeatCount = 0) const noexcept;
    [[nodiscard]] u32 sampleFrame(u64 tick) const noexcept { return sampleFrame(tick, mode(), repeatCount()); }

    friend bool operator==(const SpriteClip& a, const SpriteClip& b) {
        return a.m_data.name == b.m_data.name && a.m_data.frames == b.m_data.frames && a.m_data.events == b.m_data.events &&
               a.m_data.mode == b.m_data.mode && a.m_data.repeatCount == b.m_data.repeatCount &&
               a.m_data.ticksPerSecond == b.m_data.ticksPerSecond;
    }

private:
    SpriteClipDescriptor m_data;
    std::vector<u32> m_eventBegin; // 프레임 f 의 이벤트 = [m_eventBegin[f], m_eventBegin[f + 1])
    u32 m_duration = 0;
};

} // namespace spriteryta
