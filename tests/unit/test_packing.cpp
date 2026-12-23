#include "TestUtil.hpp"
using namespace testutil;

namespace {
std::vector<std::unique_ptr<IPacker>> packers() {
    std::vector<std::unique_ptr<IPacker>> v;
    v.push_back(std::make_unique<ShelfPacker>());
    for (const auto h : {MaxRectsHeuristic::BestShortSideFit, MaxRectsHeuristic::BestAreaFit, MaxRectsHeuristic::BestLongSideFit}) {
        v.push_back(std::make_unique<MaxRectsPacker>(h));
    }
    return v;
}
} // namespace

TEST_CASE("packing: 꼭 맞는 정사각형 넷은 한 페이지를 가득 채운다") {
    const std::vector<SizeU> items(4, SizeU{32, 32});
    for (const auto& p : packers()) {
        CAPTURE(p->name());
        const PackRequest q{items, {64, 64}};
        const auto r = p->pack(q);
        REQUIRE(r);
        CHECK(r->pageCount == 1);
        CHECK(r->unplaced == 0);
        CHECK(validatePacking(q, *r));
    }
}

TEST_CASE("packing: 회전해야만 들어가는 항목") {
    const std::vector<SizeU> items{{10, 40}};
    for (const auto& p : packers()) {
        CAPTURE(p->name());
        PackRequest q{items, {40, 10}};
        CHECK(p->pack(q)->unplaced == 1);
        q.allowRotation = true;
        const auto r = p->pack(q);
        REQUIRE(r->unplaced == 0);
        CHECK(r->placements[0].rotated);
        CHECK(validatePacking(q, *r));
    }
}

TEST_CASE("packing: 여러 페이지 · 페이지 제한 · 첫 실패에서 중단") {
    const std::vector<SizeU> items(5, SizeU{60, 60});
    for (const auto& p : packers()) {
        CAPTURE(p->name());
        PackRequest q{items, {64, 64}};
        CHECK(p->pack(q)->pageCount == 5);
        q.maxPages = 2;
        auto r = p->pack(q);
        CHECK(r->pageCount == 2);
        CHECK(r->unplaced == 3);
        CHECK(validatePacking(q, *r));
        q.stopAtFirstFailure = true;
        r = p->pack(q);
        CHECK(r->unplaced == 1);
        CHECK(validatePacking(q, *r));
    }
}

TEST_CASE("packing: 크기 0 을 거부하고 빈 입력은 받는다") {
    const std::vector<SizeU> bad{{0, 4}};
    for (const auto& p : packers()) {
        CHECK(p->pack({bad, {8, 8}}).error().code == ErrorCode::InvalidArgument);
        CHECK(p->pack({{}, {0, 8}}).error().code == ErrorCode::InvalidArgument);
        CHECK(p->pack({{}, {8, 8}})->pageCount == 0);
    }
}

TEST_CASE("packing: 검사기가 겹침 · 경계 초과 · 금지된 회전을 찾는다") {
    const std::vector<SizeU> items{{4, 4}, {4, 2}};
    const PackRequest q{items, {8, 8}};
    PackResult r{{{true, false, 0, 0, 0}, {true, false, 0, 4, 0}}, 1, 0};
    CHECK(validatePacking(q, r));
    r.placements[1].x = 3;
    CHECK(validatePacking(q, r).error().message == "placements overlap");
    r.placements[1].x = 5;
    CHECK_FALSE(validatePacking(q, r));
    r.placements[1] = {true, true, 0, 4, 0};
    CHECK_FALSE(validatePacking(q, r));
    r.placements[1] = {};
    CHECK_FALSE(validatePacking(q, r)); // unplaced 가 0 이라고 거짓말한다
    r.placements.pop_back();
    CHECK_FALSE(validatePacking(q, r));
}

TEST_CASE("packing: 무작위 입력에서 겹치지 않고 같은 결과를 낸다") {
    for (u64 seed = 1; seed <= 40; ++seed) {
        Rng rng(seed);
        std::vector<SizeU> items(rng.range(1, 150));
        for (SizeU& s : items) {
            s = {rng.range(1, 70), rng.range(1, 70)};
        }
        PackRequest q{items, {rng.range(64, 200), rng.range(64, 200)}};
        q.allowRotation = rng.chance(50);
        q.maxPages = rng.chance(20) ? 1 : 0;
        for (const auto& p : packers()) {
            CAPTURE(seed);
            CAPTURE(p->name());
            const auto r = p->pack(q);
            REQUIRE(r);
            const auto ok = validatePacking(q, *r);
            CHECK_MESSAGE(ok, (ok ? "" : ok.error().describe()));
            CHECK(*p->pack(q) == *r);
        }
    }
}
