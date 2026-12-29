#include <doctest/doctest.h>

#include <spriteryta/runtime/NineSlice.hpp>

using namespace spriteryta;

TEST_CASE("Spriteryta v0.2: NineSlice quad subdivision and area preservation") {
    const NineSliceRect src{0.0f, 0.0f, 32.0f, 32.0f};
    const NineSliceRect dst{10.0f, 20.0f, 100.0f, 60.0f};
    const NineSliceBorder border{8.0f, 8.0f, 8.0f, 8.0f};

    const auto quads = computeNineSliceQuads(src, dst, border);
    REQUIRE(quads.size() == 9u);

    // 모서리 크기 보존(8x8) 및 전체 면적 합 일치 검증
    CHECK(quads[0].dst.w == doctest::Approx(8.0f));
    CHECK(quads[0].dst.h == doctest::Approx(8.0f));
    CHECK(quads[4].dst.w == doctest::Approx(84.0f));
    CHECK(quads[4].dst.h == doctest::Approx(44.0f));

    f32 totalArea = 0.0f;
    for (const auto& q : quads) {
        totalArea += q.dst.w * q.dst.h;
    }
    CHECK(totalArea == doctest::Approx(dst.w * dst.h));
}
