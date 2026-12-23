#include <limits>

#include "TestUtil.hpp"
using namespace testutil;

namespace {
SpriteAnimationEvent ev(std::string name, u32 frame, u32 offset = 0) {
    SpriteAnimationEvent e;
    e.name = std::move(name);
    e.frame = frame;
    e.offset = offset;
    return e;
}
SpriteClip clip(std::vector<u32> durations, std::vector<SpriteAnimationEvent> events = {},
                SpritePlaybackMode mode = SpritePlaybackMode::Loop, u32 repeat = 0) {
    SpriteClipDescriptor d;
    d.name = "clip";
    for (usize i = 0; i < durations.size(); ++i) {
        d.frames.push_back({SpriteId{i + 1}, durations[i]});
    }
    d.events = std::move(events);
    d.mode = mode;
    d.repeatCount = repeat;
    auto c = SpriteClip::create(std::move(d));
    REQUIRE_MESSAGE(c, (c ? "" : c.error().describe()));
    return *c;
}
// 신호를 "이름@반복" 의 나열로 모은다
struct Log {
    std::string text;
    void operator()(const SpriteAnimationNotification& n) {
        text += n.signal == SpriteAnimationSignal::FrameEvent ? n.event->name
                : n.signal == SpriteAnimationSignal::Finished ? "END"
                                                              : "LOOP";
        text += "@" + std::to_string(n.iteration) + (n.backward ? "< " : " ");
    }
};
} // namespace

TEST_CASE("clip: 잘못된 정의를 거부한다") {
    const auto code = [](std::vector<u32> durations, std::vector<SpriteAnimationEvent> events = {}, std::string name = "c") {
        SpriteClipDescriptor d;
        d.name = std::move(name);
        for (const u32 t : durations) {
            d.frames.push_back({SpriteId{1}, t});
        }
        d.events = std::move(events);
        return SpriteClip::create(std::move(d)).error().code;
    };
    CHECK(code({}) == ErrorCode::InvalidArgument);
    CHECK(code({10}, {}, "") == ErrorCode::InvalidArgument);
    CHECK(code({0, 0}) == ErrorCode::ValidationFailed);
    CHECK(code({kMaxClipDuration, 1}) == ErrorCode::OutOfRange);
    CHECK(code({10}, {ev("x", 1)}) == ErrorCode::OutOfRange);
    CHECK(code({10}, {ev("x", 0, 10)}) == ErrorCode::OutOfRange);
    CHECK(code({10}, {ev("", 0)}) == ErrorCode::InvalidArgument);
}

TEST_CASE("clip: fps 나머지를 고르게 나눠 오차가 쌓이지 않는다") {
    const auto sprites = ids(60);
    const auto c = SpriteClip::fromFps("c", sprites, 60);
    REQUIRE(c);
    CHECK(c->duration() == 1000);
    for (const auto& f : c->frames()) {
        CHECK((f.duration == 16 || f.duration == 17));
    }
    CHECK_FALSE(SpriteClip::fromFps("c", sprites, 0));
    CHECK_FALSE(SpriteClip::fromFps("c", sprites, 1001));
}

TEST_CASE("player: 프레임별 길이 · Once 의 끝") {
    const auto c = clip({10, 30, 5}, {}, SpritePlaybackMode::Once);
    SpriteAnimationPlayer p;
    CHECK_FALSE(p.isPlaying());
    REQUIRE(p.play(c));
    p.update(9);
    CHECK(p.currentFrame() == 0);
    p.update(1);
    CHECK(p.currentFrame() == 1);
    p.update(29);
    CHECK(p.currentFrame() == 1);
    p.update(5);
    CHECK(p.currentFrame() == 2);
    CHECK(p.position() == 44);
    p.update(1);
    CHECK(p.isFinished());
    CHECK_FALSE(p.isPlaying());
    CHECK(p.currentFrame() == 2);
    p.resume();
    CHECK_FALSE(p.isPlaying());
    p.restart();
    CHECK(p.isPlaying());
    CHECK(p.currentFrame() == 0);
}

TEST_CASE("player: 재생 순서 (Loop · PingPong · Reverse)") {
    const auto c = clip({10, 10, 10, 10});
    const auto frames = [&](SpritePlaybackMode m, u32 repeat = 0) {
        SpriteAnimationPlayer p;
        p.play(c, m, repeat);
        std::string s;
        for (int i = 0; i < 9; ++i) {
            s += std::to_string(p.currentFrame());
            CHECK(p.currentFrame() == c.sampleFrame(static_cast<u64>(i) * 10, m, repeat));
            p.update(10);
        }
        return s;
    };
    CHECK(frames(SpritePlaybackMode::Loop) == "012301230");
    CHECK(frames(SpritePlaybackMode::PingPong) == "012321012");
    CHECK(frames(SpritePlaybackMode::PingPong, 1) == "012321000");
    CHECK(frames(SpritePlaybackMode::Reverse) == "321000000");
    CHECK(frames(SpritePlaybackMode::Once, 2) == "012301233");
}

TEST_CASE("player: 한 번의 update 가 여러 프레임을 지나도 이벤트가 순서대로 난다") {
    const auto c = clip({10, 20, 10}, {ev("c", 2, 3), ev("a", 0), ev("b2", 1, 19), ev("b1", 1, 5), ev("b0", 1, 5)});
    SpriteAnimationPlayer p;
    p.play(c, SpritePlaybackMode::Loop, 2);
    Log log;
    p.update(1000, log);
    CHECK(log.text == "a@0 b1@0 b0@0 b2@0 c@0 LOOP@0 a@1 b1@1 b0@1 b2@1 c@1 END@1 ");
    log.text.clear();
    p.play(c, SpritePlaybackMode::PingPong, 1);
    p.update(1000, log);
    CHECK(log.text == "a@0 b1@0 b0@0 b2@0 c@0 b1@0< b0@0< b2@0< END@0< ");
    log.text.clear();
    p.play(c, SpritePlaybackMode::Reverse);
    p.update(1000, log);
    CHECK(log.text == "c@0< b1@0< b0@0< b2@0< a@0< END@0< ");
}

TEST_CASE("player: 반복 경계에서 이벤트는 한 번만 난다") {
    const auto c = clip({10, 10}, {ev("a", 0), ev("b", 1)});
    SpriteAnimationPlayer p;
    p.play(c);
    Log log;
    p.update(0, log);
    CHECK(log.text == "a@0 ");
    p.update(0, log);
    p.update(9, log);
    CHECK(log.text == "a@0 ");
    p.update(1, log);
    CHECK(log.text == "a@0 b@0 ");
    p.update(10, log);
    CHECK(log.text == "a@0 b@0 LOOP@0 a@1 ");
    p.update(0, log);
    CHECK(log.text == "a@0 b@0 LOOP@0 a@1 ");
}

TEST_CASE("player: 길이 0 인 프레임은 이벤트만 내고 지나간다") {
    const auto c = clip({0, 10, 0, 10, 0}, {ev("a", 0), ev("c", 2), ev("e", 4)});
    SpriteAnimationPlayer p;
    p.play(c);
    Log log;
    p.update(0, log);
    CHECK(log.text == "a@0 ");
    CHECK(p.currentFrame() == 1);
    p.update(10, log);
    CHECK(p.currentFrame() == 3);
    p.update(10, log);
    CHECK(log.text == "a@0 c@0 e@0 LOOP@0 a@1 ");
    CHECK(p.currentFrame() == 1);
}

TEST_CASE("player: 프레임 하나짜리 PingPong") {
    const auto c = clip({10}, {ev("a", 0)});
    SpriteAnimationPlayer p;
    p.play(c, SpritePlaybackMode::PingPong, 3);
    Log log;
    p.update(25, log);
    CHECK(log.text == "a@0 LOOP@0 a@1 LOOP@1 a@2 ");
    p.update(5, log);
    CHECK(p.isFinished());
    CHECK(c.iterationDuration(SpritePlaybackMode::PingPong) == 10);
}

TEST_CASE("player: 큰 DeltaTime 은 이벤트가 없으면 반복 수에 비례하지 않는다") {
    const auto c = clip({1, 1, 1});
    SpriteAnimationPlayer p;
    p.play(c);
    REQUIRE(p.setSpeed(256.0f));
    p.update(0xFFFFFFFF);
    const u64 total = u64{0xFFFFFFFF} * 256;
    CHECK(p.currentFrame() == total % 3);
    CHECK(p.iteration() == static_cast<u32>(total / 3 % kRepeatForever));
    p.play(c, SpritePlaybackMode::Loop, 1000000000);
    p.update(0xFFFFFFFF);
    CHECK(p.isFinished());
    CHECK(p.iteration() == 999999999);
}

TEST_CASE("player: update 를 어떻게 나눠도 같은 신호 · 상태가 나온다") {
    for (u64 seed = 1; seed <= 300; ++seed) {
        CAPTURE(seed);
        Rng rng(seed);
        std::vector<u32> durations(rng.range(1, 6));
        for (u32& d : durations) {
            d = rng.chance(20) ? 0 : rng.range(1, 12);
        }
        durations[rng.range(0, static_cast<u32>(durations.size()) - 1)] = 7;
        std::vector<SpriteAnimationEvent> events;
        for (u32 i = 0; i < 5; ++i) {
            const u32 f = rng.range(0, static_cast<u32>(durations.size()) - 1);
            events.push_back(ev("e" + std::to_string(i), f, durations[f] == 0 ? 0 : rng.range(0, durations[f] - 1)));
        }
        const auto c = clip(durations, events);
        const auto mode = static_cast<SpritePlaybackMode>(rng.range(0, 3));
        const u32 repeat = rng.range(0, 4);
        SpriteAnimationPlayer whole;
        SpriteAnimationPlayer steps;
        SpriteAnimationPlayer silent;
        SpriteAnimationPlayer random;
        for (auto* p : {&whole, &steps, &silent, &random}) {
            p->play(c, mode, repeat);
            REQUIRE(p->setSpeed(1.37f));
        }
        const u32 total = rng.range(1, 200);
        Log a;
        Log b;
        Log d;
        whole.update(total, a);
        for (u32 t = 0; t < total; ++t) {
            steps.update(1, b);
        }
        silent.update(total);
        for (u32 t = 0; t < total;) {
            const u32 dt = std::min(total - t, rng.range(0, 30));
            random.update(dt, d);
            t += dt;
        }
        CHECK(a.text == d.text);
        CHECK(a.text == b.text);
        CHECK(whole.saveState() == steps.saveState());
        CHECK(whole.saveState() == silent.saveState());
        if (repeat == 0) { // sampleFrame 은 상태 없이 같은 답을 낸다
            const u64 ticks = (u64{total} * whole.saveState().speedQ16) >> 16;
            CHECK(whole.currentFrame() == c.sampleFrame(ticks, mode, repeat));
        }
    }
}

TEST_CASE("player: 일시정지 · 정지 · 배속 · 위치 이동") {
    const auto c = clip({10, 10, 10}, {ev("a", 0), ev("b", 1, 4)});
    SpriteAnimationPlayer p;
    CHECK(p.seek(0).error().code == ErrorCode::InvalidArgument);
    p.play(c);
    p.update(12);
    p.pause();
    CHECK(p.isPaused());
    p.update(100);
    CHECK(p.position() == 12);
    p.resume();
    p.update(1);
    CHECK(p.position() == 13);
    REQUIRE(p.setSpeed(0.5f));
    p.update(1);
    CHECK(p.position() == 13);
    p.update(1);
    CHECK(p.position() == 14);
    REQUIRE(p.setSpeed(0.0f));
    p.update(1000);
    CHECK(p.position() == 14);
    CHECK_FALSE(p.setSpeed(-1.0f));
    CHECK_FALSE(p.setSpeed(std::numeric_limits<f32>::quiet_NaN()));
    CHECK_FALSE(p.setSpeed(257.0f));
    REQUIRE(p.setSpeed(1.0f));
    Log log;
    REQUIRE(p.seek(14)); // 위치와 같은 때의 이벤트는 다음 update 에서 난다
    p.update(0, log);
    CHECK(log.text == "b@0 ");
    CHECK(p.seek(30).error().code == ErrorCode::OutOfRange);
    REQUIRE(p.setFrame(2));
    CHECK(p.currentFrame() == 2);
    CHECK(p.setFrame(3).error().code == ErrorCode::OutOfRange);
    p.stop();
    CHECK(p.currentFrame() == 0);
    CHECK_FALSE(p.isPlaying());
    p.resume();
    CHECK(p.isPlaying());
}

TEST_CASE("player: 상태 저장 · 복원 뒤 같은 결과가 이어진다") {
    const auto c = clip({7, 0, 11, 3}, {ev("a", 0), ev("b", 1), ev("c", 2, 10)});
    SpriteAnimationPlayer p;
    p.play(c, SpritePlaybackMode::PingPong, 5);
    REQUIRE(p.setSpeed(0.7f));
    p.update(33);
    const SpriteAnimationState s = p.saveState();
    SpriteAnimationPlayer q;
    REQUIRE(q.restoreState(c, s));
    Log a;
    Log b;
    for (int i = 0; i < 40; ++i) {
        p.update(3, a);
        q.update(3, b);
    }
    CHECK(a.text == b.text);
    CHECK(p.saveState() == q.saveState());
    auto bad = s;
    bad.step = 100;
    CHECK(q.restoreState(c, bad).error().code == ErrorCode::ValidationFailed);
    bad = s;
    bad.elapsed = 1000;
    CHECK_FALSE(q.restoreState(c, bad));
    bad = s;
    bad.speedQ16 = 0xFFFFFFFF;
    CHECK_FALSE(q.restoreState(c, bad));
    CHECK_FALSE(q.restoreState(SpriteClip{}, s));
    CHECK(p.saveState() == q.saveState());
}

TEST_CASE("player: 이벤트 안에서 재생기를 바꿔도 안전하다") {
    const auto c = clip({10, 10}, {ev("a", 0), ev("b", 1), ev("b", 1)});
    const auto other = clip({5}, {ev("z", 0)});
    SpriteAnimationPlayer p;
    p.play(c);
    std::string seen;
    p.update(1000, [&](const SpriteAnimationNotification& n) {
        seen += n.event->name;
        if (n.event->name == "b") {
            p.play(other);
        }
    });
    CHECK(seen == "ab");
    CHECK(p.clip() == &other);
    CHECK(p.position() == 0);
    p.play(c);
    seen.clear();
    p.update(1000, [&](const SpriteAnimationNotification& n) {
        seen += n.event->name;
        p.pause();
    });
    CHECK(seen == "a");
    CHECK(p.isPaused());
    CHECK(p.position() == 0);
    p.resume();
    p.update(10, [&](const SpriteAnimationNotification& n) { seen += n.event->name; });
    CHECK(seen == "abb"); // a 가 다시 나지 않는다
}

TEST_CASE("player: 빈 클립은 재생하지 않는다") {
    SpriteAnimationPlayer p;
    CHECK_FALSE(p.play(SpriteClip{}));
    p.update(100);
    CHECK_FALSE(p.currentSprite().valid());
    CHECK(SpriteClip{}.sampleFrame(5) == 0);
}
