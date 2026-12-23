// RTS 유닛: 5개 상태 × 8방향 (그린 그림은 5방향). 공격 판정 · 이동 · 상태 전환은 모두 게임 코드 (Unit) 에 있고
// SDK 는 그림 선택과 이벤트만 준다. 인자로 폴더를 주면 아틀라스 · 클립 · 미리보기를 저장한다 (Spriteryta::IO 필요).
#include <array>
#include <map>
#include <set>

#include "SampleArt.hpp"
#if defined(SAMPLE_HAS_IO)
#include <spriteryta/io/AssetFile.hpp>
#include <spriteryta/io/ImageFile.hpp>
#endif
using namespace sample;

namespace {

constexpr u32 kTicksPerSecond = 60;
constexpr u32 kCanvas = 64;
constexpr int kFeetX = 32;
constexpr int kFeetY = 54; // 발바닥 아래 줄. 모든 그림이 이 점을 기준으로 그려진다

enum class State : u8 { Idle, Walk, Attack, Hit, Death };
constexpr std::array<const char*, 5> kStateNames{"Idle", "Walk", "Attack", "Hit", "Death"};
struct StateInfo {
    u32 frames;
    u32 ticks; // 프레임당
    SpritePlaybackMode mode;
};
constexpr std::array<StateInfo, 5> kStates{StateInfo{4, 12, SpritePlaybackMode::PingPong}, StateInfo{6, 6, SpritePlaybackMode::Loop},
                                           StateInfo{6, 5, SpritePlaybackMode::Once}, StateInfo{3, 5, SpritePlaybackMode::Once},
                                           StateInfo{6, 8, SpritePlaybackMode::Once}};
// 방향마다 보는 쪽 (픽셀 단위 오프셋)
constexpr std::array<std::array<int, 2>, 8> kFacing{{{10, 0}, {7, 5}, {0, 7}, {-7, 5}, {-10, 0}, {-7, -5}, {0, -7}, {7, -5}}};

// 창을 든 병사 한 프레임
PixelBuffer drawUnit(State state, u32 direction, u32 frame) {
    const Color outline{40, 32, 48, 255};
    const Color cloth{70, 110, 200, 255};
    const Color skin{236, 188, 150, 255};
    const Color wood{140, 96, 56, 255};
    const Color metal{210, 220, 230, 255};
    const int fx = kFacing[direction][0];
    const int fy = kFacing[direction][1];
    const int f = static_cast<int>(frame);
    Canvas c(kCanvas, kCanvas);
    if (state == State::Death && f >= 3) { // 쓰러진 모습: 갈수록 납작해진다
        const int h = 8 - (f - 3) * 2;
        c.ellipse(kFeetX, kFeetY - h, 13, h, outline);
        c.ellipse(kFeetX, kFeetY - h, 11, h - 1, cloth);
        c.ellipse(kFeetX + (fx >= 0 ? 12 : -12), kFeetY - 5, 4, 4, skin);
        return c.take();
    }
    const int bob = state == State::Idle ? f / 2 : state == State::Walk ? f % 3 == 1 : state == State::Death ? 3 * f : 0;
    const int recoil = state == State::Hit ? (f == 1 ? 3 : 1) : 0;
    const int bx = kFeetX - fx * recoil / 6;
    const int by = kFeetY - 14 + bob;
    // 다리: 걸을 때 한쪽 발은 언제나 땅에 있다
    const int lift = state == State::Walk ? std::array{0, 3, 1, 0, -3, -1}[frame] : 0;
    c.rect(kFeetX - 5, by + 4, 4, kFeetY - (by + 4) - std::max(lift, 0), outline);
    c.rect(kFeetX + 1, by + 4, 4, kFeetY - (by + 4) - std::max(-lift, 0), outline);
    // 창: 공격 때 앞으로 뻗는다
    const int reach = state == State::Attack ? std::array{0, -4, -6, 12, 8, 3}[frame] : 0;
    const auto spear = [&] {
        const int hx = bx + 5 + fx * reach / 10;
        const int hy = by + fy * reach / 10;
        c.line(hx - fx, std::min(hy - fy + 3, kFeetY - 2), hx + fx, hy + fy - 3, wood); // 발보다 아래로 내려가지 않게
        c.rect(hx + fx - 1, hy + fy - 5, 4, 4, metal);
    };
    if (fy < 0) {
        spear(); // 뒤를 보면 창이 몸에 가린다
    }
    c.ellipse(bx, by, 8, 9, outline);
    c.ellipse(bx, by, 6, 7, state == State::Hit && f == 1 ? Color{250, 120, 110, 255} : cloth);
    c.ellipse(bx + fx / 5, by - 12 + fy / 5, 6, 6, outline);
    c.ellipse(bx + fx / 5, by - 12 + fy / 5, 4, 4, skin);
    if (fy >= 0) {
        c.rect(bx + fx / 2 - 1, by - 13 + fy / 3, 2, 2, outline); // 눈
        spear();
    }
    return c.take();
}

std::string frameName(State s, u32 direction, u32 frame) {
    return std::string("soldier/") + kStateNames[static_cast<usize>(s)] + "/" + std::to_string(direction) + "_" + std::to_string(frame);
}

SpriteAnimationEvent event(const char* name, u32 frame, u32 offset = 0) {
    SpriteAnimationEvent e;
    e.name = name;
    e.frame = frame;
    e.offset = offset;
    return e;
}
std::vector<SpriteAnimationEvent> eventsOf(State s) {
    switch (s) {
    case State::Walk: return {event("Footstep", 0), event("Footstep", 3)};
    case State::Attack: return {event("AttackStart", 0), event("AttackImpact", 3), event("ProjectileSpawn", 3, 2)};
    case State::Death: return {event("DeathComplete", 5, 7)};
    default: return {};
    }
}

struct Assets {
    TextureAtlas atlas;
    std::vector<PixelBuffer> images;
    std::array<DirectionalClip, 5> clips;
    DirectionResolver resolver;
};

Assets buildAssets() {
    const DirectionMapping mapping = need(DirectionMapping::mirrorLeftFromRight(8));
    AtlasBuilder builder;
    Assets a;
    a.resolver = need(DirectionResolver::create(8));
    for (usize si = 0; si < kStates.size(); ++si) {
        const State s = static_cast<State>(si);
        std::vector<SpriteClip> clips(8);
        for (u32 d = 0; d < 8; ++d) {
            if (!mapping.usesSource(d)) {
                continue; // 왼쪽 세 방향은 그리지 않는다
            }
            SpriteClipDescriptor clip;
            clip.name = std::string(kStateNames[si]) + "_" + std::to_string(d);
            clip.mode = kStates[si].mode;
            clip.ticksPerSecond = kTicksPerSecond;
            clip.events = eventsOf(s);
            for (u32 f = 0; f < kStates[si].frames; ++f) {
                SpriteDescriptor sprite;
                sprite.name = frameName(s, d, f);
                sprite.pivot = SpritePivot::pixel(kFeetX, kFeetY);
                clip.frames.push_back({need(builder.addSprite(sprite, drawUnit(s, d, f))), kStates[si].ticks});
            }
            clips[d] = need(SpriteClip::create(clip));
        }
        a.clips[si] = need(DirectionalClip::create(kStateNames[si], std::move(clips), mapping));
    }
    AtlasBuildOptions options;
    options.maxWidth = options.maxHeight = 256; // 일부러 작게: 여러 페이지로 나뉜다
    options.extrusion = 1;
    options.allowRotation = true;
    AtlasBuildResult r = need(builder.build(options));
    std::cout << "atlas: " << r.statistics.spriteCount << " sprites, " << r.statistics.uniqueCount << " unique, "
              << r.statistics.pageCount << " pages, " << r.statistics.rotatedCount << " rotated, " << r.statistics.trimmedCount
              << " trimmed\n";
    a.atlas = std::move(r.atlas);
    a.images = std::move(r.images);
    return a;
}

// --- 게임 코드 (SDK 밖의 일) ---------------------------------------------------------------
struct Command {
    u32 tick;
    enum Kind : u8 { Move, Stop, Attack, TakeHit, Die } kind;
    Vec2 velocity{};
};

struct Unit {
    const Assets* assets = nullptr;
    State state = State::Idle;
    Vec2 position{200, 200};
    Vec2 velocity{};
    int targetHealth = 30;
    bool removable = false;
    DirectionalAnimationPlayer animation;
    std::map<std::string, int> eventCount;

    void enter(State s) {
        state = s;
        animation.play(assets->clips[static_cast<usize>(s)], animation.direction());
    }
    void command(const Command& c) {
        if (state == State::Death) {
            return;
        }
        switch (c.kind) {
        case Command::Move:
            velocity = c.velocity;
            animation.setDirection(assets->resolver.fromVector(velocity, animation.direction())); // 걷던 박자를 유지한다
            if (state != State::Walk) {
                enter(State::Walk);
            }
            break;
        case Command::Stop:
            velocity = {};
            enter(State::Idle);
            break;
        case Command::Attack:
            velocity = {};
            enter(State::Attack);
            break;
        case Command::TakeHit:
            velocity = {};
            enter(State::Hit);
            break;
        case Command::Die:
            velocity = {};
            enter(State::Death);
            break;
        }
    }
    void tick() {
        position = position + velocity;
        animation.update(1, [this](const SpriteAnimationNotification& n) {
            if (n.signal == SpriteAnimationSignal::Finished) {
                if (state == State::Attack || state == State::Hit) {
                    enter(State::Idle); // 재생기를 콜백 안에서 바꿔도 된다
                }
                return;
            }
            if (n.signal != SpriteAnimationSignal::FrameEvent) {
                return;
            }
            ++eventCount[n.event->name];
            if (n.event->name == "AttackImpact") {
                targetHealth -= 10; // 피해 계산은 게임의 일
            } else if (n.event->name == "DeathComplete") {
                removable = true;
            }
        });
    }
};

struct Trace {
    std::vector<SpriteDrawData> draws;
    std::map<std::string, int> events;
    std::set<u32> pages;
    int pageChanges = 0;
    int mirrored = 0;
    int targetHealth = 0;
    bool removable = false;
};

Trace simulate(const Assets& assets) {
    const std::vector<Command> script{{20, Command::Move, {1, 0}},    {50, Command::Move, {1, 1}},   {71, Command::Move, {0, 1}},
                                      {95, Command::Move, {-1, 1}},   {118, Command::Move, {-1, 0}}, {140, Command::Attack},
                                      {200, Command::Move, {0, -1}},  {230, Command::Attack},        {239, Command::TakeHit},
                                      {270, Command::Move, {-1, -1}}, {300, Command::Stop},          {330, Command::Attack},
                                      {380, Command::Die}};
    Unit unit;
    unit.assets = &assets;
    unit.enter(State::Idle);
    Trace t;
    usize next = 0;
    for (u32 tick = 0; tick < 480; ++tick) {
        while (next < script.size() && script[next].tick == tick) {
            unit.command(script[next++]);
        }
        unit.tick();
        Sprite s;
        s.transform.position = unit.position;
        applySelection(unit.animation.selection(), s);
        SpriteDrawData d;
        if (buildDrawData(assets.atlas, {&s, 1}, {&d, 1}).written != 1) {
            check(false, "sprite missing from the atlas");
        }
        t.pages.insert(d.page);
        t.pageChanges += !t.draws.empty() && t.draws.back().page != d.page ? 1 : 0;
        t.mirrored += d.flipX ? 1 : 0;
        t.draws.push_back(d);
    }
    t.events = unit.eventCount;
    t.targetHealth = unit.targetHealth;
    t.removable = unit.removable;
    return t;
}

#if defined(SAMPLE_HAS_IO)
void exportAssets(Assets& a, const std::filesystem::path& dir) {
    std::filesystem::create_directories(dir);
    std::vector<std::string> names;
    for (usize i = 0; i < a.images.size(); ++i) {
        names.push_back("soldier_" + std::to_string(i) + ".png");
        need(savePng(dir / names.back(), a.images[i].view()));
    }
    need(a.atlas.setPageImageNames(names));
    need(saveAtlas(dir / "soldier.spatlas", a.atlas, FileEncoding::Binary));
    SpriteClipSet set;
    set.directional.assign(a.clips.begin(), a.clips.end());
    need(saveClips(dir / "soldier.spclip", set, FileEncoding::Json));
    check(need(loadAtlas(dir / "soldier.spatlas")) == a.atlas && need(loadClips(dir / "soldier.spclip")) == set, "files load back unchanged");
    // 미리보기: 상태 × 방향의 가운데 프레임을 아틀라스에서 꺼내 늘어놓는다 (반전 포함)
    Canvas preview(8 * kCanvas, 5 * kCanvas);
    preview.rect(0, 0, 8 * kCanvas, 5 * kCanvas, {92, 128, 84, 255});
    for (u32 row = 0; row < 5; ++row) {
        for (u32 d = 0; d < 8; ++d) {
            DirectionalAnimationPlayer p;
            p.play(a.clips[row], d);
            need(p.player().setFrame(kStates[row].frames / 2));
            const DirectionalSelection s = p.selection();
            const SpriteFrame* f = a.atlas.find(s.sprite);
            const PixelBuffer image = need(extractSprite(*f, a.images[f->region.page].view()));
            for (u32 y = 0; y < kCanvas; ++y) {
                for (u32 x = 0; x < kCanvas; ++x) {
                    const Color c = image.get(s.flipX ? kCanvas - 1 - x : x, y);
                    if (c.a != 0) {
                        preview.dot(static_cast<int>(d * kCanvas + x), static_cast<int>(row * kCanvas + y), c);
                    }
                }
            }
        }
    }
    need(savePng(dir / "soldier_preview.png", preview.take().view()));
}
#endif

} // namespace

int main([[maybe_unused]] int argc, [[maybe_unused]] char** argv) {
    Assets assets = buildAssets();
    check(assets.atlas.pages().size() > 1, "atlas uses several pages");

    // Trim 뒤에도 발 위치가 같다: 서 있는 모든 그림의 아래쪽 끝이 기준점과 일치한다
    bool feet = true;
    for (usize s = 0; s < 4; ++s) {
        for (u32 d = 0; d < 8; ++d) {
            for (const SpriteAnimationFrame& f : assets.clips[s].clipFor(d).frames()) {
                feet = feet && contentBounds(*assets.atlas.find(f.sprite)).max.y == 0.0f;
            }
        }
    }
    check(feet, "feet stay on the pivot in every standing frame after trimming");

    const Trace t = simulate(assets);
    for (const auto& [name, count] : t.events) {
        std::cout << "  event " << name << " x" << count << '\n';
    }
    // 걷기 120 tick 이 방향 전환 네 번을 지나도 박자가 끊기지 않는다: 0, 18, 36 … → 7번. 다른 두 걷기는 30 tick 씩 → 2번씩
    check(t.events.at("Footstep") == 7 + 2 + 2, "direction changes keep the walk cycle");
    // 두 번째 공격은 9 tick 만에 맞아서 끊긴다 (타격은 15 tick 째)
    check(t.events.at("AttackStart") == 3 && t.events.at("AttackImpact") == 2 && t.events.at("ProjectileSpawn") == 2,
          "attack events, interrupted attack has no impact");
    check(t.targetHealth == 10, "game code applied the damage");
    check(t.events.at("DeathComplete") == 1 && t.removable, "death animation reports its end once");
    check(t.mirrored > 0, "left-facing frames are mirrored");
    check(t.pages.size() > 1 && t.pageChanges > 0, "playback crosses atlas pages");

    const Trace again = simulate(buildAssets());
    check(again.draws == t.draws && again.events == t.events, "same ticks give the same result");
#if defined(SAMPLE_HAS_IO)
    if (argc > 1) {
        exportAssets(assets, argv[1]);
    }
#endif
}
