#include <algorithm>
#include <cmath>

#include <spriteryta/direction/Direction.hpp>

#include "core/Internal.hpp"

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {
namespace {

constexpr f64 kPi = 3.14159265358979323846;

// 0 ≤ a ≤ π/4 의 sin · cos (Taylor). 사칙연산만 쓰므로 IEEE 754 배정밀도면 어디서나 같은 값이다
f64 sinSmall(f64 a) noexcept {
    const f64 q = a * a;
    f64 term = a;
    f64 sum = a;
    for (int k = 1; k <= 9; ++k) {
        term *= -q / ((2.0 * k) * (2.0 * k + 1.0));
        sum += term;
    }
    return sum;
}
f64 cosSmall(f64 a) noexcept {
    const f64 q = a * a;
    f64 term = 1.0;
    f64 sum = 1.0;
    for (int k = 1; k <= 9; ++k) {
        term *= -q / ((2.0 * k - 1.0) * (2.0 * k));
        sum += term;
    }
    return sum;
}

// 원의 num/den 바퀴 방향의 단위 벡터. 사분면 · 45도 대칭을 정수로 처리해 축과 대각선이 정확하다
void unitVector(u32 num, u32 den, f64& x, f64& y) noexcept {
    const u32 quadrant = num * 4 / den;
    const u32 rest = num * 4 - quadrant * den; // 사분면 안의 위치 rest/den × 90도
    f64 c = 0.0;
    f64 s = 0.0;
    if (rest * 2 == den) {
        c = s = 1.0; // 정확한 대각선. 길이는 부호 판정에 영향을 주지 않는다
    } else if (rest * 2 < den) {
        const f64 a = kPi / 2.0 * rest / den;
        c = cosSmall(a);
        s = sinSmall(a);
    } else {
        const f64 a = kPi / 2.0 * (den - rest) / den;
        c = sinSmall(a);
        s = cosSmall(a);
    }
    switch (quadrant & 3u) {
    case 0: x = c; y = s; break;
    case 1: x = -s; y = c; break;
    case 2: x = -c; y = -s; break;
    default: x = s; y = -c; break;
    }
}

Result<void> checkCount(usize n) {
    if (n == 0 || n > kMaxDirections) {
        return makeError(ErrorCode::InvalidArgument, "direction count must be between 1 and 256");
    }
    return {};
}

} // namespace

Result<DirectionResolver> DirectionResolver::create(u32 n) {
    if (auto ok = checkCount(n); !ok) {
        return ok.failure();
    }
    return detail::guarded([&]() -> Result<DirectionResolver> {
        DirectionResolver r;
        r.m_boundaries.resize(n);
        for (u32 i = 0; i < n; ++i) {
            // 시작 각도 = (i - 1/2) / n 바퀴 = (2i - 1) / 2n
            unitVector((2 * i + 2 * n - 1) % (2 * n), 2 * n, r.m_boundaries[i].x, r.m_boundaries[i].y);
        }
        return r;
    });
}

u32 DirectionResolver::fromVector(Vec2 v, u32 fallback) const noexcept {
    const u32 n = count();
    if (!std::isfinite(v.x) || !std::isfinite(v.y) || (v.x == 0.0f && v.y == 0.0f)) {
        return fallback % n;
    }
    if (n == 1) {
        return 0;
    }
    const f64 x = v.x;
    const f64 y = v.y;
    if (n == 2) {
        // 구간이 정확히 반 바퀴라 좌우만 보면 된다. 위쪽은 방향 0 의 시작 경계 (포함), 아래쪽은 방향 1 의 시작이다
        return x > 0.0 || (x == 0.0 && y < 0.0) ? 0 : 1;
    }
    // atan2 는 후보를 고르는 데만 쓰고 최종 판정은 경계와의 외적으로 한다
    const f64 turn = std::atan2(y, x) / (2.0 * kPi);
    const i64 guess = static_cast<i64>(std::floor(turn * n + 0.5));
    const u32 g = static_cast<u32>(((guess % n) + n) % n);
    const auto cross = [&](u32 i) { return m_boundaries[i % n].x * y - m_boundaries[i % n].y * x; };
    if (cross(g) < 0.0) {
        return (g + n - 1) % n;
    }
    if (cross(g + 1) >= 0.0) {
        return (g + 1) % n;
    }
    return g;
}

u32 DirectionResolver::fromDegrees(f64 degrees, u32 fallback) const noexcept {
    const u32 n = count();
    if (!std::isfinite(degrees)) {
        return fallback % n;
    }
    f64 d = std::fmod(degrees, 360.0); // fmod 는 정확하다
    if (d < 0.0) {
        d += 360.0;
    }
    // 구간 끝 (2i + 1) × 180 / n 과 비교한다. 양변에 n 을 곱해 나눗셈 오차를 피한다
    const f64 scaled = d * n;
    const u32 i = static_cast<u32>(std::floor((scaled + 180.0) / 360.0));
    return i % n;
}

u32 DirectionResolver::fromRadians(f64 radians, u32 fallback) const noexcept {
    return fromDegrees(radians * (180.0 / kPi), fallback);
}

Result<DirectionMapping> DirectionMapping::identity(u32 n) {
    if (auto ok = checkCount(n); !ok) {
        return ok.failure();
    }
    return detail::guarded([&]() -> Result<DirectionMapping> {
        DirectionMapping m;
        m.m_entries.resize(n);
        for (u32 i = 0; i < n; ++i) {
            m.m_entries[i].source = i;
        }
        return m;
    });
}

Result<DirectionMapping> DirectionMapping::mirrorLeftFromRight(u32 n) {
    auto m = identity(n);
    if (!m) {
        return m;
    }
    if (n % 2 != 0) {
        return makeError(ErrorCode::InvalidArgument, "mirroring needs an even direction count");
    }
    for (u32 i = 0; i < n; ++i) {
        // 중심 각도가 90도와 270도 사이 (왼쪽) 인 방향
        if (4 * i > n && 4 * i < 3 * n) {
            m->m_entries[i] = {(n / 2 + n - i) % n, true, {}};
        }
    }
    return m;
}

Result<DirectionMapping> DirectionMapping::custom(std::vector<DirectionEntry> entries) {
    if (auto ok = checkCount(entries.size()); !ok) {
        return ok.failure();
    }
    for (const DirectionEntry& e : entries) {
        if (e.source >= entries.size()) {
            return makeError(ErrorCode::OutOfRange, "direction mapping refers to a missing direction");
        }
        if (!std::isfinite(e.pivotOffset.x) || !std::isfinite(e.pivotOffset.y)) {
            return makeError(ErrorCode::InvalidArgument, "direction pivot offset is not finite");
        }
    }
    DirectionMapping m;
    m.m_entries = std::move(entries);
    return m;
}

bool DirectionMapping::usesSource(u32 direction) const noexcept {
    return std::any_of(m_entries.begin(), m_entries.end(), [&](const DirectionEntry& e) { return e.source == direction; });
}

void applySelection(const DirectionalSelection& selection, Sprite& sprite) noexcept {
    sprite.frame = selection.sprite;
    sprite.transform.flipX = sprite.transform.flipX != selection.flipX;
    sprite.pivotOffset = sprite.pivotOffset + selection.pivotOffset;
}

Result<DirectionalSprite> DirectionalSprite::create(std::vector<SpriteId> sprites, DirectionMapping mapping) {
    if (sprites.size() != mapping.count()) {
        return makeError(ErrorCode::InvalidArgument, "sprite count does not match the direction count");
    }
    for (u32 i = 0; i < sprites.size(); ++i) {
        if (mapping.usesSource(i) && !sprites[i].valid()) {
            return makeError(ErrorCode::InvalidArgument, "direction " + std::to_string(i) + " has no sprite");
        }
    }
    DirectionalSprite d;
    d.m_sprites = std::move(sprites);
    d.m_mapping = std::move(mapping);
    return d;
}

DirectionalSelection DirectionalSprite::select(u32 direction) const noexcept {
    if (m_sprites.empty()) {
        return {};
    }
    const DirectionEntry& e = m_mapping[direction];
    return {m_sprites[e.source], e.flipX, e.pivotOffset};
}

Result<DirectionalClip> DirectionalClip::create(std::string name, std::vector<SpriteClip> clips, DirectionMapping mapping) {
    if (name.empty()) {
        return makeError(ErrorCode::InvalidArgument, "directional clip name is empty");
    }
    if (clips.size() != mapping.count()) {
        return makeError(ErrorCode::InvalidArgument, "clip count does not match the direction count", name);
    }
    for (u32 i = 0; i < clips.size(); ++i) {
        if (mapping.usesSource(i) && clips[i].empty()) {
            return makeError(ErrorCode::InvalidArgument, "direction " + std::to_string(i) + " has no clip", name);
        }
    }
    DirectionalClip c;
    c.m_name = std::move(name);
    c.m_clips = std::move(clips);
    c.m_mapping = std::move(mapping);
    return c;
}

bool DirectionalAnimationPlayer::play(const DirectionalClip& clip, u32 direction) noexcept {
    if (clip.empty()) {
        return false;
    }
    const SpriteClip& c = clip.clipFor(direction);
    return play(clip, direction, c.mode(), c.repeatCount());
}

bool DirectionalAnimationPlayer::play(const DirectionalClip& clip, u32 direction, SpritePlaybackMode mode,
                                      u32 repeatCount) noexcept {
    if (clip.empty() || !m_player.play(clip.clipFor(direction), mode, repeatCount)) {
        return false;
    }
    m_clip = &clip;
    m_direction = direction % clip.directionCount();
    return true;
}

void DirectionalAnimationPlayer::setDirection(u32 direction, DirectionChangePolicy policy) noexcept {
    if (m_clip == nullptr) {
        return;
    }
    direction %= m_clip->directionCount();
    if (direction == m_direction) {
        return;
    }
    m_direction = direction;
    m_player.switchClipKeepingProgress(m_clip->clipFor(direction));
    if (policy == DirectionChangePolicy::Restart) {
        const bool paused = m_player.isPaused();
        m_player.restart();
        if (paused) {
            m_player.pause();
        }
    }
}

DirectionalSelection DirectionalAnimationPlayer::selection() const noexcept {
    if (m_clip == nullptr) {
        return {};
    }
    const DirectionEntry& e = m_clip->mapping()[m_direction];
    return {m_player.currentSprite(), e.flipX, e.pivotOffset};
}

Result<void> DirectionalAnimationPlayer::restoreState(const DirectionalClip& clip, u32 direction,
                                                      const SpriteAnimationState& state) {
    if (clip.empty()) {
        return makeError(ErrorCode::InvalidArgument, "directional clip is empty");
    }
    if (auto ok = m_player.restoreState(clip.clipFor(direction), state); !ok) {
        return ok;
    }
    m_clip = &clip;
    m_direction = direction % clip.directionCount();
    return {};
}

} // namespace spriteryta
