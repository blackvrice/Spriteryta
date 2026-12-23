#pragma once
// 투명 영역 찾기. "보이는 픽셀" 은 alpha > threshold 인 픽셀이다 (기본 0: 완전 투명만 지운다).

#include <spriteryta/core/Pixels.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

// 완전히 투명한 이미지를 Trim 할 때의 처리
enum class TransparentPolicy : u8 {
    KeepOnePixel = 0, // (0, 0) 의 1×1 만 저장한다. 원본 크기 · 기준점 · ID 는 유지된다 (기본)
    KeepOriginal = 1, // 원본 크기 그대로 저장한다
    Reject = 2,       // ValidationFailed
};

// 보이는 픽셀을 모두 담는 가장 작은 영역. 하나도 없으면 nullopt
[[nodiscard]] std::optional<RectU> visibleBounds(PixelView image, u8 alphaThreshold = 0) noexcept;
// 저장할 영역을 정한다 (visibleBounds + 투명 처리 정책)
[[nodiscard]] Result<RectU> trimRect(PixelView image, u8 alphaThreshold = 0,
                                     TransparentPolicy policy = TransparentPolicy::KeepOnePixel);

} // namespace spriteryta
