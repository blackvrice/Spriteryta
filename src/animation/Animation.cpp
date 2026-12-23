#include <algorithm>
#include <cmath>
#include <limits>

#include <spriteryta/animation/SpriteAnimationPlayer.hpp>

#include "core/Internal.hpp"

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

Result<SpriteClip> SpriteClip::create(SpriteClipDescriptor d) {
    if (d.name.empty()) {
        return makeError(ErrorCode::InvalidArgument, "clip name is empty");
    }
    if (d.frames.empty()) {
        return makeError(ErrorCode::InvalidArgument, "clip has no frames", d.name);
    }
    if (d.ticksPerSecond == 0) {
        return makeError(ErrorCode::InvalidArgument, "ticksPerSecond is zero", d.name);
    }
    if (d.mode > SpritePlaybackMode::Reverse) {
        return makeError(ErrorCode::InvalidArgument, "unknown playback mode", d.name);
    }
    // PingPong 단계 수 2n - 2 가 u32 에 들어가야 한다
    if (d.frames.size() > std::numeric_limits<u32>::max() / 2 || d.events.size() >= std::numeric_limits<u32>::max()) {
        return makeError(ErrorCode::OutOfRange, "clip has too many frames or events", d.name);
    }
    u64 total = 0;
    for (const SpriteAnimationFrame& f : d.frames) {
        if (!f.sprite.valid()) {
            return makeError(ErrorCode::InvalidArgument, "clip frame has an invalid sprite id", d.name);
        }
        total += f.duration;
    }
    if (total == 0) {
        return makeError(ErrorCode::ValidationFailed, "total clip duration is zero", d.name);
    }
    if (total > kMaxClipDuration) {
        return makeError(ErrorCode::OutOfRange, "total clip duration exceeds 2^31 - 1 ticks", d.name);
    }
    for (const SpriteAnimationEvent& e : d.events) {
        if (e.name.empty()) {
            return makeError(ErrorCode::InvalidArgument, "event name is empty", d.name);
        }
        if (e.frame >= d.frames.size()) {
            return makeError(ErrorCode::OutOfRange, "event '" + e.name + "' refers to a missing frame", d.name);
        }
        if (e.offset != 0 && e.offset >= d.frames[e.frame].duration) {
            return makeError(ErrorCode::OutOfRange, "event '" + e.name + "' offset is past the end of its frame", d.name);
        }
        if (!std::isfinite(e.floatValue)) {
            return makeError(ErrorCode::InvalidArgument, "event '" + e.name + "' value is not finite", d.name);
        }
    }
    return detail::guarded([&]() -> Result<SpriteClip> {
        std::stable_sort(d.events.begin(), d.events.end(), [](const SpriteAnimationEvent& a, const SpriteAnimationEvent& b) {
            return std::pair(a.frame, a.offset) < std::pair(b.frame, b.offset);
        });
        SpriteClip c;
        c.m_eventBegin.assign(d.frames.size() + 1, 0);
        for (const SpriteAnimationEvent& e : d.events) {
            ++c.m_eventBegin[e.frame + 1];
        }
        for (usize i = 1; i < c.m_eventBegin.size(); ++i) {
            c.m_eventBegin[i] += c.m_eventBegin[i - 1];
        }
        c.m_duration = static_cast<u32>(total);
        c.m_data = std::move(d);
        return c;
    });
}

Result<SpriteClip> SpriteClip::fromFps(std::string name, std::span<const SpriteId> sprites, u32 fps, SpritePlaybackMode mode,
                                       std::vector<SpriteAnimationEvent> events, u32 ticksPerSecond) {
    if (fps == 0 || fps > ticksPerSecond) {
        return makeError(ErrorCode::InvalidArgument, "fps must be between 1 and ticksPerSecond", name);
    }
    return detail::guarded([&]() -> Result<SpriteClip> {
        SpriteClipDescriptor d;
        d.name = std::move(name);
        d.mode = mode;
        d.ticksPerSecond = ticksPerSecond;
        d.events = std::move(events);
        d.frames.reserve(sprites.size());
        const auto boundary = [&](u64 i) { return (i * ticksPerSecond + fps / 2) / fps; };
        for (u64 i = 0; i < sprites.size(); ++i) {
            d.frames.push_back({sprites[static_cast<usize>(i)], static_cast<u32>(boundary(i + 1) - boundary(i))});
        }
        return create(std::move(d));
    });
}

u32 SpriteClip::stepCount(SpritePlaybackMode mode) const noexcept {
    const u32 n = static_cast<u32>(m_data.frames.size());
    return mode == SpritePlaybackMode::PingPong && n > 1 ? 2 * n - 2 : n;
}

u32 SpriteClip::stepFrame(SpritePlaybackMode mode, u32 step) const noexcept {
    const u32 n = static_cast<u32>(m_data.frames.size());
    if (mode == SpritePlaybackMode::Reverse) {
        return n - 1 - step;
    }
    return step < n ? step : 2 * n - 2 - step;
}

u64 SpriteClip::iterationDuration(SpritePlaybackMode mode) const noexcept {
    if (mode == SpritePlaybackMode::PingPong && m_data.frames.size() > 1) {
        return 2 * u64{m_duration} - m_data.frames.front().duration - m_data.frames.back().duration;
    }
    return m_duration;
}

u32 SpriteClip::sampleFrame(u64 tick, SpritePlaybackMode mode, u32 repeatCount) const noexcept {
    if (empty()) {
        return 0;
    }
    const u64 length = iterationDuration(mode);
    const u32 repeats = effectiveRepeatCount(mode, repeatCount);
    if (repeats != kRepeatForever && tick / length >= repeats) {
        return mode == SpritePlaybackMode::PingPong ? 0 : stepFrame(mode, stepCount(mode) - 1);
    }
    u64 t = tick % length;
    const u32 steps = stepCount(mode);
    for (u32 s = 0; s < steps; ++s) {
        const u32 f = stepFrame(mode, s);
        if (t < m_data.frames[f].duration) {
            return f;
        }
        t -= m_data.frames[f].duration;
    }
    return stepFrame(mode, steps - 1);
}

// --- 재생기 -----------------------------------------------------------------------------
bool SpriteAnimationPlayer::play(const SpriteClip& clip, SpritePlaybackMode mode, u32 repeatCount) noexcept {
    if (clip.empty() || mode > SpritePlaybackMode::Reverse) {
        return false;
    }
    const u32 speed = m_state.speedQ16;
    m_clip = &clip;
    m_state = {};
    m_state.speedQ16 = speed;
    m_state.mode = mode;
    m_state.repeatCount = effectiveRepeatCount(mode, repeatCount);
    m_state.playing = true;
    m_state.enterPending = true;
    ++m_revision;
    return true;
}

void SpriteAnimationPlayer::restart() noexcept {
    if (m_clip != nullptr) {
        play(*m_clip, m_state.mode, m_state.repeatCount);
    }
}

void SpriteAnimationPlayer::stop() noexcept {
    restart();
    m_state.playing = false;
    ++m_revision;
}

bool SpriteAnimationPlayer::locate(const SpriteClip& clip, u64 tick, u32& step, u32& elapsed) const noexcept {
    const u32 steps = clip.stepCount(m_state.mode);
    for (u32 s = 0; s < steps; ++s) {
        const u32 d = clip.frames()[clip.stepFrame(m_state.mode, s)].duration;
        if (tick < d) {
            step = s;
            elapsed = static_cast<u32>(tick);
            return true;
        }
        tick -= d;
    }
    return false;
}

Result<void> SpriteAnimationPlayer::seek(u64 tick) {
    if (m_clip == nullptr) {
        return makeError(ErrorCode::InvalidArgument, "no clip is playing");
    }
    u32 step = 0;
    u32 elapsed = 0;
    if (!locate(*m_clip, tick, step, elapsed)) {
        return makeError(ErrorCode::OutOfRange, "seek position is past the end of the clip", m_clip->name());
    }
    m_state.step = step;
    m_state.elapsed = elapsed;
    m_state.remainderQ16 = 0;
    m_state.finished = false;
    m_state.enterPending = true;
    ++m_revision;
    return {};
}

Result<void> SpriteAnimationPlayer::setFrame(u32 frame) {
    if (m_clip == nullptr) {
        return makeError(ErrorCode::InvalidArgument, "no clip is playing");
    }
    const u32 n = static_cast<u32>(m_clip->frames().size());
    if (frame >= n) {
        return makeError(ErrorCode::OutOfRange, "frame index is out of range", m_clip->name());
    }
    m_state.step = m_state.mode == SpritePlaybackMode::Reverse ? n - 1 - frame : frame;
    m_state.elapsed = 0;
    m_state.remainderQ16 = 0;
    m_state.finished = false;
    m_state.enterPending = true;
    ++m_revision;
    return {};
}

Result<void> SpriteAnimationPlayer::setSpeed(f32 speed) {
    if (!(speed >= 0.0f && speed <= kMaxSpeed)) {
        return makeError(ErrorCode::InvalidArgument, "speed must be between 0 and 256");
    }
    m_state.speedQ16 = static_cast<u32>(std::llround(static_cast<f64>(speed) * 65536.0));
    return {};
}

void SpriteAnimationPlayer::update(u32 deltaTicks, SpriteEventSink sink) {
    if (!m_state.playing || m_clip == nullptr) {
        return;
    }
    const SpriteClip& clip = *m_clip;
    SpriteAnimationState& s = m_state;
    // 최대 (2^32 - 1) × 2^24 + 2^16 < 2^64
    const u64 scaled = u64{deltaTicks} * s.speedQ16 + s.remainderQ16;
    u64 left = scaled >> 16;
    s.remainderQ16 = static_cast<u32>(scaled & 0xFFFF);

    const u32 steps = clip.stepCount(s.mode);
    const u32 frameCount = static_cast<u32>(clip.frames().size());
    const u64 length = clip.iterationDuration(s.mode);
    const u32 revision = m_revision;

    // 이벤트를 받을 사람이 없으면 온전한 반복은 위치를 바꾸지 않으므로 건너뛴다 (마지막 반복은 끝 처리를 위해 남긴다)
    if (!sink && left >= length) {
        u64 skip = left / length;
        if (s.repeatCount != kRepeatForever) {
            skip = std::min<u64>(skip, s.repeatCount - 1 - s.iteration);
        }
        s.iteration = static_cast<u32>((s.iteration + skip) % kRepeatForever);
        left -= skip * length;
    }

    // 부른 뒤 재생기가 다른 클립 · 위치로 바뀌었으면 false
    const auto send = [&](SpriteAnimationSignal signal, const SpriteAnimationEvent* e, u32 frame, u32 iteration, bool backward) {
        if (sink) {
            sink(SpriteAnimationNotification{signal, e, frame, iteration, backward});
        }
        return m_revision == revision;
    };

    while (true) {
        const u32 frame = clip.stepFrame(s.mode, s.step);
        const u32 duration = clip.frames()[frame].duration;
        const bool backward = s.mode == SpritePlaybackMode::Reverse || s.step >= frameCount;
        const u32 from = s.elapsed;
        const bool leaving = left >= duration - from;
        const u32 to = leaving ? duration : from + static_cast<u32>(left);
        const bool inclusive = s.enterPending;
        // 이벤트를 내는 동안 보이는 상태는 이미 그 시각까지 나아간 상태다
        s.enterPending = false;
        if (sink) {
            for (const SpriteAnimationEvent& e : clip.eventsOf(frame)) {
                const bool after = e.offset > from || (inclusive && e.offset == from);
                if (!after || e.offset > to) {
                    continue;
                }
                if (!s.playing && e.offset != s.elapsed) {
                    return; // sink 가 멈췄다. 같은 시각의 이벤트까지는 모두 냈다
                }
                s.elapsed = e.offset;
                if (!send(SpriteAnimationSignal::FrameEvent, &e, frame, s.iteration, backward)) {
                    return;
                }
            }
            if (!s.playing) {
                return;
            }
        }
        left -= to - from;
        s.elapsed = to;
        if (!leaving) {
            return;
        }
        if (s.step + 1 < steps) {
            ++s.step;
            s.elapsed = 0;
            s.enterPending = true;
        } else {
            const u32 done = s.iteration;
            if (s.repeatCount != kRepeatForever && done + 1 >= s.repeatCount) {
                s.playing = false;
                s.finished = true;
                s.remainderQ16 = 0;
                if (s.mode == SpritePlaybackMode::PingPong) {
                    s.step = 0; // 출발한 프레임으로 돌아온 모습으로 끝난다
                    s.elapsed = 0;
                }
                (void)send(SpriteAnimationSignal::Finished, nullptr, currentFrame(), done, backward);
                return;
            }
            // 무한 반복에서 횟수가 넘치면 0 부터 다시 센다
            s.iteration = done + 1 == kRepeatForever ? 0 : done + 1;
            s.step = 0;
            s.elapsed = 0;
            s.enterPending = true;
            if (!send(SpriteAnimationSignal::LoopCompleted, nullptr, frame, done, backward) || !s.playing) {
                return;
            }
        }
        // 남은 시간이 없어도 새 프레임에 들어온 순간의 이벤트 (offset 0) 는 이번 update 에 속한다 — 반복문이 처리한다.
        // 길이 0 인 프레임도 같은 방식으로 지나간다. 전체 길이가 0 이 아니므로 반드시 끝난다
    }
}

u32 SpriteAnimationPlayer::currentFrame() const noexcept {
    return m_clip == nullptr ? 0 : m_clip->stepFrame(m_state.mode, m_state.step);
}

SpriteId SpriteAnimationPlayer::currentSprite() const noexcept {
    return m_clip == nullptr ? SpriteId{} : m_clip->frames()[currentFrame()].sprite;
}

u64 SpriteAnimationPlayer::position() const noexcept {
    if (m_clip == nullptr) {
        return 0;
    }
    u64 t = m_state.elapsed;
    for (u32 i = 0; i < m_state.step; ++i) {
        t += m_clip->frames()[m_clip->stepFrame(m_state.mode, i)].duration;
    }
    return t;
}

Result<void> SpriteAnimationPlayer::restoreState(const SpriteClip& clip, const SpriteAnimationState& s) {
    if (clip.empty()) {
        return makeError(ErrorCode::InvalidArgument, "clip is empty");
    }
    const bool ok = s.mode <= SpritePlaybackMode::Reverse && s.step < clip.stepCount(s.mode) &&
                    s.elapsed <= clip.frames()[clip.stepFrame(s.mode, s.step)].duration && s.repeatCount != 0 &&
                    s.iteration < s.repeatCount && s.speedQ16 <= static_cast<u32>(kMaxSpeed) * 65536u &&
                    s.remainderQ16 < 65536 && !(s.playing && s.finished);
    if (!ok) {
        return makeError(ErrorCode::ValidationFailed, "saved animation state does not match the clip", clip.name());
    }
    m_clip = &clip;
    m_state = s;
    ++m_revision;
    return {};
}

bool SpriteAnimationPlayer::switchClipKeepingProgress(const SpriteClip& clip) noexcept {
    if (clip.empty() || m_clip == nullptr) {
        return false;
    }
    if (&clip == m_clip) {
        return true;
    }
    const auto a = m_clip->frames();
    const auto b = clip.frames();
    const bool same = a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const auto& x, const auto& y) {
        return x.duration == y.duration;
    });
    if (!same) {
        const u64 oldLength = m_clip->iterationDuration(m_state.mode);
        const u64 newLength = clip.iterationDuration(m_state.mode);
        u32 step = clip.stepCount(m_state.mode) - 1;
        u32 elapsed = clip.frames()[clip.stepFrame(m_state.mode, step)].duration;
        if (m_state.finished && m_state.mode == SpritePlaybackMode::PingPong) {
            step = 0;
            elapsed = 0;
        } else if (!m_state.finished) {
            // 전체 길이가 2^31 미만이라 한 반복은 2^32 미만이다 — 곱이 64비트를 넘지 않는다
            const u64 mapped = position() * newLength / oldLength;
            (void)locate(clip, mapped, step, elapsed);
        }
        const bool atStart = m_state.enterPending && position() == 0;
        m_state.step = step;
        m_state.elapsed = elapsed;
        m_state.enterPending = atStart;
    }
    m_clip = &clip;
    ++m_revision;
    return true;
}

} // namespace spriteryta
