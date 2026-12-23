#pragma once
// 클립 재생기. 정수 tick 만 쓰므로 같은 호출 순서면 어디서나 같은 결과가 나온다. docs/ANIMATION.md
//
// 수명: 클립을 소유하지 않는다 — 재생하는 동안 클립이 살아 있고 옮겨지지 않아야 한다.
// 할당하지 않으며 복사가 가볍다 (유닛마다 하나씩 배열에 둘 수 있다).

#include <memory>
#include <type_traits>

#include <spriteryta/animation/SpriteClip.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

enum class SpriteAnimationSignal : u8 {
    FrameEvent = 0,    // 클립에 정의된 이벤트 (event != nullptr)
    LoopCompleted = 1, // 한 반복이 끝나고 다음 반복이 이어진다
    Finished = 2,      // 마지막 반복이 끝났다
};

struct SpriteAnimationNotification {
    SpriteAnimationSignal signal{};
    const SpriteAnimationEvent* event = nullptr; // FrameEvent 일 때만. 클립이 살아 있는 동안 유효
    u32 frame = 0;                               // 그 순간의 프레임 번호
    u32 iteration = 0;                           // 0 부터
    bool backward = false;                       // 되돌아가는 구간 (Reverse, PingPong 의 뒷부분)
};

// 할당하지 않는 콜백 참조. 부르는 동안만 유효하면 된다 (임시 람다를 바로 넘겨도 된다).
class SpriteEventSink {
public:
    SpriteEventSink() noexcept = default;
    template <class F>
        requires(!std::is_same_v<std::remove_cvref_t<F>, SpriteEventSink> &&
                 std::is_invocable_v<F&, const SpriteAnimationNotification&>)
    SpriteEventSink(F&& f) noexcept // NOLINT(google-explicit-constructor)
        : m_object(const_cast<void*>(static_cast<const void*>(std::addressof(f)))),
          m_call([](void* o, const SpriteAnimationNotification& n) { (*static_cast<std::remove_reference_t<F>*>(o))(n); }) {}
    explicit operator bool() const noexcept { return m_call != nullptr; }
    void operator()(const SpriteAnimationNotification& n) const { m_call(m_object, n); }

private:
    void* m_object = nullptr;
    void (*m_call)(void*, const SpriteAnimationNotification&) = nullptr;
};

// 저장 · 네트워크 전송용 재생 상태 (클립 포인터 없음)
struct SpriteAnimationState {
    u32 step = 0;          // 반복 안의 단계
    u32 elapsed = 0;       // 단계 안에서 지난 tick
    u32 iteration = 0;
    u32 repeatCount = 1;   // 실제 횟수 (kRepeatForever = 무한)
    u32 speedQ16 = 65536;  // 배속 16.16 고정소수점
    u32 remainderQ16 = 0;  // 아직 tick 이 되지 않은 나머지
    SpritePlaybackMode mode = SpritePlaybackMode::Loop;
    bool playing = false;
    bool finished = false;
    bool enterPending = false; // offset == elapsed 인 이벤트를 아직 내지 않았다
    friend bool operator==(const SpriteAnimationState&, const SpriteAnimationState&) = default;
};

class SpriteAnimationPlayer {
public:
    static constexpr f32 kMaxSpeed = 256.0f;

    // 클립의 기본 방식으로 처음부터 재생. 빈 클립이면 false 이고 상태는 그대로다. 배속은 유지한다
    bool play(const SpriteClip& clip) noexcept { return play(clip, clip.mode(), clip.repeatCount()); }
    bool play(const SpriteClip& clip, SpritePlaybackMode mode, u32 repeatCount = 0) noexcept;
    void pause() noexcept { m_state.playing = false; }
    // 멈춘 곳에서 이어서. 끝났거나 클립이 없으면 아무 일도 없다
    void resume() noexcept { m_state.playing = m_clip != nullptr && !m_state.finished; }
    // 처음으로 되돌리고 멈춘다
    void stop() noexcept;
    // 같은 클립 · 방식으로 처음부터
    void restart() noexcept;
    // 현재 반복 안의 위치 (tick) 로 옮긴다. 지나친 이벤트는 내지 않는다. 위치와 정확히 같은 때의 이벤트는 다음 update 에서 난다.
    // 한 반복의 길이 이상이면 OutOfRange. 끝난 상태는 풀리지만 재생 여부는 바뀌지 않는다 (끝난 뒤라면 resume 이 필요하다)
    [[nodiscard]] Result<void> seek(u64 tickInIteration);
    // 프레임의 시작으로 옮긴다 (되돌아가는 구간이 있으면 앞으로 가는 쪽). 이벤트 규칙은 seek 와 같다
    [[nodiscard]] Result<void> setFrame(u32 frame);
    // 0 ~ kMaxSpeed. 1/65536 단위로 반올림한다. 범위 밖 · NaN 이면 InvalidArgument
    [[nodiscard]] Result<void> setSpeed(f32 speed);

    // 시간을 보낸다. 한 번에 여러 프레임 · 반복을 지나도 모든 신호를 시간 순서대로 빠짐없이 낸다.
    // 순서: 프레임 이벤트 (offset 순) → 다음 프레임 … → LoopCompleted 또는 Finished.
    // sink 가 없으면 반복을 통째로 건너뛰어 빠르다. sink 가 있으면 지나간 반복 수에 비례한다.
    // sink 안에서 이 재생기의 play · stop · seek 등을 불러도 된다 — 그 순간 남은 시간은 버리고 update 가 끝난다.
    // sink 안에서 pause 하면 같은 시각의 이벤트까지 내고 끝난다.
    void update(u32 deltaTicks, SpriteEventSink sink = {});

    [[nodiscard]] bool isPlaying() const noexcept { return m_state.playing; }
    [[nodiscard]] bool isFinished() const noexcept { return m_state.finished; }
    [[nodiscard]] bool isPaused() const noexcept { return m_clip != nullptr && !m_state.playing && !m_state.finished; }
    [[nodiscard]] const SpriteClip* clip() const noexcept { return m_clip; }
    [[nodiscard]] u32 currentFrame() const noexcept;
    // 클립이 없으면 무효 id
    [[nodiscard]] SpriteId currentSprite() const noexcept;
    [[nodiscard]] u32 iteration() const noexcept { return m_state.iteration; }
    [[nodiscard]] f32 speed() const noexcept { return static_cast<f32>(m_state.speedQ16) / 65536.0f; }
    // 현재 반복 안에서 지난 tick
    [[nodiscard]] u64 position() const noexcept;

    [[nodiscard]] SpriteAnimationState saveState() const noexcept { return m_state; }
    // 저장할 때와 같은 클립을 줘야 한다. 클립에 맞지 않는 상태면 ValidationFailed 이고 재생기는 그대로다
    [[nodiscard]] Result<void> restoreState(const SpriteClip& clip, const SpriteAnimationState& state);

    // 재생 위치를 유지한 채 다른 클립으로 바꾼다 (방향 전환용). 프레임 수 · 길이가 같으면 위치가 정확히 같고 내지 않은 이벤트만 남는다.
    // 다르면 한 반복 안의 진행 비율로 옮긴다. 이미 지난 이벤트를 다시 내지 않는다
    bool switchClipKeepingProgress(const SpriteClip& clip) noexcept;

private:
    [[nodiscard]] bool locate(const SpriteClip& clip, u64 tick, u32& step, u32& elapsed) const noexcept;

    const SpriteClip* m_clip = nullptr;
    SpriteAnimationState m_state{};
    u32 m_revision = 0; // sink 안에서 상태가 바뀌었는지 확인
};

} // namespace spriteryta
