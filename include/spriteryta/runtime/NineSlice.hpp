#pragma once
// 9-Slice UI/스프라이트 분할 유틸리티 (Runtime 모듈, v0.2.0).
//
// - 원본 텍스처 사각형과 상/하/좌/우 테두리(NineSliceBorder)를 기준으로
//   대상 크기에 맞춰 최대 9개의 (원본 UV 픽셀 사각형, 대상 화면 사각형) 쿼드를 계산한다.

#include <algorithm>
#include <array>
#include <vector>

#include <spriteryta/core/Base.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

struct NineSliceRect {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 w = 0.0f;
    f32 h = 0.0f;
};

struct NineSliceBorder {
    f32 left = 0.0f;
    f32 top = 0.0f;
    f32 right = 0.0f;
    f32 bottom = 0.0f;
};

struct NineSliceQuad {
    NineSliceRect src; // 원본 스프라이트 영역 (픽셀 또는 UV 공간)
    NineSliceRect dst; // 대상 렌더링 영역
};

// 원본 영역(src)과 테두리(border)로부터 대상 영역(dst)에 대응하는 9-Slice 쿼드 목록을 생성한다.
[[nodiscard]] inline std::vector<NineSliceQuad> computeNineSliceQuads(NineSliceRect src, NineSliceRect dst,
                                                                      NineSliceBorder border) {
    std::vector<NineSliceQuad> quads;
    if (src.w <= 0.0f || src.h <= 0.0f || dst.w <= 0.0f || dst.h <= 0.0f) {
        return quads;
    }

    const f32 sl = std::clamp(border.left, 0.0f, src.w);
    const f32 sr = std::clamp(border.right, 0.0f, src.w - sl);
    const f32 st = std::clamp(border.top, 0.0f, src.h);
    const f32 sb = std::clamp(border.bottom, 0.0f, src.h - st);

    // 대상 크기가 양쪽 테두리 합보다 작으면 비율로 축소
    const f32 hScale = (sl + sr > dst.w && (sl + sr) > 0.0f) ? (dst.w / (sl + sr)) : 1.0f;
    const f32 vScale = (st + sb > dst.h && (st + sb) > 0.0f) ? (dst.h / (st + sb)) : 1.0f;
    const f32 dl = sl * hScale;
    const f32 dr = sr * hScale;
    const f32 dt = st * vScale;
    const f32 db = sb * vScale;

    const std::array<f32, 4> sx{src.x, src.x + sl, src.x + src.w - sr, src.x + src.w};
    const std::array<f32, 4> sy{src.y, src.y + st, src.y + src.h - sb, src.y + src.h};
    const std::array<f32, 4> dx{dst.x, dst.x + dl, dst.x + dst.w - dr, dst.x + dst.w};
    const std::array<f32, 4> dy{dst.y, dst.y + dt, dst.y + dst.h - db, dst.y + dst.h};

    quads.reserve(9u);
    for (usize r = 0; r < 3u; ++r) {
        const f32 sh = sy[r + 1u] - sy[r];
        const f32 dh = dy[r + 1u] - dy[r];
        if (sh <= 0.0f || dh <= 0.0f) continue;
        for (usize c = 0; c < 3u; ++c) {
            const f32 sw = sx[c + 1u] - sx[c];
            const f32 dw = dx[c + 1u] - dx[c];
            if (sw <= 0.0f || dw <= 0.0f) continue;
            quads.push_back(NineSliceQuad{
                NineSliceRect{sx[c], sy[r], sw, sh},
                NineSliceRect{dx[c], dy[r], dw, dh},
            });
        }
    }
    return quads;
}

} // namespace spriteryta
