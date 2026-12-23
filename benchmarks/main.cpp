// spriteryta_bench [--quick]  — 결과를 마크다운 표로 출력한다. docs/PERFORMANCE.md 의 숫자는 이 출력만 쓴다.
// 시간: 여러 번 재어 중앙값. 메모리: 전역 operator new 로 잰 최대 증가량 (수행 전 대비).
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <new>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <malloc.h>
#include <windows.h>
#include <psapi.h>
#elif defined(__APPLE__)
#include <malloc/malloc.h>
#include <sys/resource.h>
#else
#include <malloc.h>
#include <sys/resource.h>
#endif

#include <spriteryta/Spriteryta.hpp>

namespace {
// 단일 스레드 프로그램이다
std::size_t g_live = 0;
std::size_t g_peak = 0;
std::size_t g_count = 0;
std::size_t blockSize(void* p) {
#if defined(_WIN32)
    return _msize(p);
#elif defined(__APPLE__)
    return malloc_size(p);
#else
    return malloc_usable_size(p);
#endif
}
void* track(std::size_t n) {
    void* p = std::malloc(n == 0 ? 1 : n);
    if (p == nullptr) {
        throw std::bad_alloc();
    }
    g_live += blockSize(p);
    g_peak = std::max(g_peak, g_live);
    ++g_count;
    return p;
}
void untrack(void* p) {
    if (p != nullptr) {
        g_live -= blockSize(p);
        std::free(p);
    }
}
} // namespace
void* operator new(std::size_t n) { return track(n); }
void* operator new[](std::size_t n) { return track(n); }
void operator delete(void* p) noexcept { untrack(p); }
void operator delete[](void* p) noexcept { untrack(p); }
void operator delete(void* p, std::size_t) noexcept { untrack(p); }
void operator delete[](void* p, std::size_t) noexcept { untrack(p); }

namespace {
using namespace spriteryta;

volatile u64 g_sink = 0;

struct Measure {
    f64 ms = 0.0;
    f64 peakMiB = 0.0;
    std::size_t allocations = 0;
};
Measure measure(int runs, const std::function<void()>& f) {
    std::vector<f64> times;
    Measure m;
    for (int i = 0; i < runs; ++i) {
        const std::size_t base = g_live;
        const std::size_t count = g_count;
        g_peak = g_live;
        const auto t0 = std::chrono::steady_clock::now();
        f();
        const f64 ms = std::chrono::duration<f64, std::milli>(std::chrono::steady_clock::now() - t0).count();
        m.allocations = g_count - count;
        m.peakMiB = static_cast<f64>(g_peak - base) / (1024.0 * 1024.0);
        times.push_back(ms);
    }
    std::sort(times.begin(), times.end());
    m.ms = times[times.size() / 2];
    return m;
}

class Rng {
public:
    explicit Rng(u64 s) : m_s(s) {}
    u32 range(u32 lo, u32 hi) {
        m_s ^= m_s >> 12;
        m_s ^= m_s << 25;
        m_s ^= m_s >> 27;
        return lo + static_cast<u32>((m_s * 0x2545F4914F6CDD1Dull >> 32) % (hi - lo + 1));
    }

private:
    u64 m_s;
};

[[noreturn]] void die(const Error& e) {
    std::fprintf(stderr, "%s\n", e.describe().c_str());
    std::exit(1);
}

AtlasBuilder makeSprites(u32 count) {
    Rng rng(20260101);
    AtlasBuilder b;
    for (u32 i = 0; i < count; ++i) {
        const u32 w = rng.range(16, 64);
        const u32 h = rng.range(16, 64);
        auto p = PixelBuffer::create({w, h});
        const u32 margin = rng.range(0, 6);
        for (u32 y = margin; y < h - margin; ++y) {
            for (u32 x = margin; x < w - margin; ++x) {
                p->set(x, y, {static_cast<u8>(x * 4), static_cast<u8>(y * 4), static_cast<u8>(i), static_cast<u8>(128 + i / 256 % 128)});
            }
        }
        SpriteDescriptor d;
        d.name = "sprites/" + std::to_string(i);
        if (auto r = b.addSprite(std::move(d), std::move(*p)); !r) {
            die(r.error());
        }
    }
    return b;
}
} // namespace

int main(int argc, char** argv) {
    const bool quick = argc > 1 && std::string_view(argv[1]) == "--quick";
#if defined(_MSC_FULL_VER) && !defined(__clang__)
    std::printf("compiler: MSVC %d, config: %s, library %s\n\n", _MSC_FULL_VER, SPRITERYTA_BENCH_CONFIG, std::string(libraryVersionString()).c_str());
#else
    std::printf("compiler: %s, config: %s, library %s\n\n", __VERSION__, SPRITERYTA_BENCH_CONFIG, std::string(libraryVersionString()).c_str());
#endif

    std::printf("### Atlas build (2048x2048 pages, padding 2, trim, duplicate detection)\n\n");
    std::printf("| sprites | algorithm | time (ms) | pages | area used | peak extra memory (MiB) |\n|---:|---|---:|---:|---:|---:|\n");
    std::optional<AtlasBuildResult> last;
    for (const u32 n : {100u, 1000u, 10000u}) {
        if (quick && n > 1000) {
            continue;
        }
        const AtlasBuilder b = makeSprites(n);
        struct Setting {
            const char* name;
            PackAlgorithm a;
            MaxRectsHeuristic h;
        };
        for (const Setting& s : {Setting{"Shelf", PackAlgorithm::Shelf, {}},
                                 Setting{"MaxRects short side", PackAlgorithm::MaxRects, MaxRectsHeuristic::BestShortSideFit},
                                 Setting{"MaxRects area", PackAlgorithm::MaxRects, MaxRectsHeuristic::BestAreaFit},
                                 Setting{"MaxRects long side", PackAlgorithm::MaxRects, MaxRectsHeuristic::BestLongSideFit}}) {
            AtlasBuildOptions o;
            o.algorithm = s.a;
            o.heuristic = s.h;
            AtlasStatistics stats;
            const Measure m = measure(quick ? 1 : 5, [&] {
                auto r = b.build(o);
                if (!r) {
                    die(r.error());
                }
                stats = r->statistics;
                last = std::move(*r);
            });
            std::printf("| %u | %s | %.2f | %u | %.1f%% | %.1f |\n", n, s.name, m.ms, stats.pageCount, stats.efficiency() * 100.0, m.peakMiB);
        }
    }

    std::printf("\n### Serialization (binary, in memory)\n\n| sprites | bytes | encode (ms) | decode (ms) |\n|---:|---:|---:|---:|\n");
    const auto frames = [](u32 n) {
        std::vector<SpriteFrame> f(n);
        for (u32 i = 0; i < n; ++i) {
            f[i].name = "sprites/" + std::to_string(i);
            f[i].id = SpriteId::fromName(f[i].name);
            f[i].originalSize = {32, 32};
            f[i].sourceRect = {2, 2, 28, 28};
            f[i].region.rect = {i % 64 * 32, i / 64 % 64 * 32, 28, 28};
            f[i].region.page = i / 4096;
        }
        std::vector<AtlasPage> pages(n / 4096 + 1, AtlasPage{{2048, 2048}, "page.png"});
        auto a = TextureAtlas::create(std::move(pages), std::move(f));
        if (!a) {
            die(a.error());
        }
        return std::move(*a);
    };
    for (const u32 n : {100u, 1000u, 10000u, 100000u}) {
        const TextureAtlas a = frames(n);
        std::vector<u8> bytes;
        const Measure e = measure(quick ? 1 : 9, [&] { bytes = *encodeAtlas(a); });
        const Measure d = measure(quick ? 1 : 9, [&] { g_sink = g_sink + decodeAtlas(bytes)->frames().size(); });
        std::printf("| %u | %zu | %.3f | %.3f |\n", n, bytes.size(), e.ms, d.ms);
    }

    std::printf("\n### Runtime (one thread)\n\n| operation | count per run | time (ms) | ns per item | heap allocations |\n|---|---:|---:|---:|---:|\n");
    const auto row = [](const char* name, u32 count, const Measure& m) {
        std::printf("| %s | %u | %.3f | %.1f | %zu |\n", name, count, m.ms, m.ms * 1e6 / count, m.allocations);
    };
    constexpr u32 kN = 100000;
    const int runs = quick ? 3 : 25;
    const TextureAtlas atlas = frames(kN);
    Rng rng(7);
    std::vector<SpriteId> lookups(kN);
    for (SpriteId& id : lookups) {
        id = atlas.frames()[rng.range(0, kN - 1)].id;
    }
    row("Sprite lookup by id, 100,000 sprites, random order", kN, measure(runs, [&] {
            u64 sum = 0;
            for (const SpriteId id : lookups) {
                sum += atlas.find(id)->region.rect.x;
            }
            g_sink = g_sink + sum;
        }));
    std::vector<SpriteId> clipSprites(8);
    for (u32 i = 0; i < 8; ++i) {
        clipSprites[i] = atlas.frames()[i].id;
    }
    SpriteAnimationEvent ev;
    ev.name = "Footstep";
    const auto clip = SpriteClip::fromFps("walk", clipSprites, 10, SpritePlaybackMode::Loop, {ev});
    std::vector<SpriteAnimationPlayer> players(kN);
    for (u32 i = 0; i < kN; ++i) {
        players[i].play(*clip);
        players[i].update(rng.range(0, 799));
    }
    row("Animation update, 16 ticks, no sink", kN, measure(runs, [&] {
            for (SpriteAnimationPlayer& p : players) {
                p.update(16);
            }
        }));
    u64 events = 0;
    row("Animation update, 16 ticks, event sink", kN, measure(runs, [&] {
            for (SpriteAnimationPlayer& p : players) {
                p.update(16, [&](const SpriteAnimationNotification&) { ++events; });
            }
        }));
    g_sink = g_sink + events;
    std::vector<Vec2> vectors(kN);
    for (Vec2& v : vectors) {
        v = {static_cast<f32>(rng.range(0, 2000)) - 1000.5f, static_cast<f32>(rng.range(0, 2000)) - 1000.5f};
    }
    for (const u32 n : {8u, 32u}) {
        const auto resolver = DirectionResolver::create(n);
        row(n == 8 ? "Direction from vector, 8 directions" : "Direction from vector, 32 directions", kN, measure(runs, [&] {
                u64 sum = 0;
                for (const Vec2 v : vectors) {
                    sum += resolver->fromVector(v);
                }
                g_sink = g_sink + sum;
            }));
    }
    std::vector<Sprite> sprites(kN);
    for (u32 i = 0; i < kN; ++i) {
        sprites[i].frame = lookups[i];
        sprites[i].transform.position = vectors[i];
        sprites[i].sortKey = rng.range(0, 4000);
    }
    std::vector<SpriteDrawData> draws(kN);
    std::vector<SpriteVertex> vertices(usize{kN} * 4);
    row("Draw data (includes lookup)", kN, measure(runs, [&] { g_sink = g_sink + buildDrawData(atlas, sprites, draws).written; }));
    row("Draw data build + sort by layer/key/page", kN, measure(runs, [&] {
            buildDrawData(atlas, sprites, draws);
            sortDrawData(draws);
        }));
    row("Vertices, no rotation", kN, measure(runs, [&] { g_sink = g_sink + writeVertices(draws, vertices); }));
    for (SpriteDrawData& d : draws) {
        d.rotation = 0.5f;
    }
    row("Vertices, rotated", kN, measure(runs, [&] { g_sink = g_sink + writeVertices(draws, vertices); }));

    f64 peak = 0.0;
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS c{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &c, sizeof(c))) {
        peak = static_cast<f64>(c.PeakWorkingSetSize) / (1024.0 * 1024.0);
    }
#else
    rusage u{};
    getrusage(RUSAGE_SELF, &u);
#if defined(__APPLE__)
    peak = static_cast<f64>(u.ru_maxrss) / (1024.0 * 1024.0); // 바이트
#else
    peak = static_cast<f64>(u.ru_maxrss) / 1024.0; // KiB
#endif
#endif
    std::printf("\nprocess peak working set: %.0f MiB\n", peak);
    return 0;
}
