// 클립 재생 · 프레임 이벤트 · 상태 저장
#include "SampleArt.hpp"
using namespace sample;

int main() {
    SpriteClipDescriptor d;
    d.name = "attack";
    d.mode = SpritePlaybackMode::Once;
    for (int i = 0; i < 4; ++i) {
        d.frames.push_back({SpriteId::fromName("attack_" + std::to_string(i)), i == 2 ? 50u : 100u}); // ms
    }
    SpriteAnimationEvent hit;
    hit.name = "AttackImpact";
    hit.frame = 2;
    hit.offset = 20;
    hit.intValue = 12; // 게임이 해석할 값
    d.events.push_back(hit);
    const SpriteClip clip = need(SpriteClip::create(d));

    std::string log;
    const auto sink = [&](const SpriteAnimationNotification& n) {
        log += n.signal == SpriteAnimationSignal::FrameEvent ? n.event->name + ";" : "Finished;";
    };
    SpriteAnimationPlayer player;
    player.play(clip);
    for (int tick = 0; tick < 30; ++tick) {
        player.update(16, sink);
    }
    check(log == "AttackImpact;Finished;", "events fire once, in order");
    check(player.isFinished() && player.currentFrame() == 3, "stays on the last frame");

    log.clear();
    player.restart();
    player.update(100000, sink); // 긴 멈춤 뒤에도 빠지지 않는다
    check(log == "AttackImpact;Finished;", "one large step gives the same events");

    player.play(clip, SpritePlaybackMode::PingPong);
    player.update(330);
    const SpriteAnimationState saved = player.saveState();
    player.update(77);
    SpriteAnimationPlayer other;
    need(other.restoreState(clip, saved));
    other.update(77);
    check(other.saveState() == player.saveState(), "restored player continues identically");
}
