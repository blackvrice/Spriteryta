#pragma once
// 구현 전용 도우미 (설치하지 않는다).

#include <exception>
#include <limits>
#include <new>
#include <span>
#include <stdexcept>

#include <spriteryta/core/Base.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE::detail {

// 내부 예외 (할당 실패 등) 를 공개 경계에서 Error 로 바꾼다
template <class F>
auto guarded(F&& body) -> decltype(body()) {
    try {
        return body();
    } catch (const std::bad_alloc&) {
        return makeError(ErrorCode::OutOfMemory, "memory allocation failed");
    } catch (const std::length_error&) {
        return makeError(ErrorCode::OutOfMemory, "container size limit exceeded");
    } catch (const std::exception& e) {
        return makeError(ErrorCode::Unknown, e.what());
    }
}

inline constexpr u64 kFnvOffset = 14695981039346656037ull;
inline constexpr u64 kFnvPrime = 1099511628211ull;

[[nodiscard]] inline u64 fnv1a64(std::span<const u8> bytes, u64 h = kFnvOffset) noexcept {
    for (const u8 b : bytes) {
        h = (h ^ b) * kFnvPrime;
    }
    return h;
}

[[nodiscard]] inline bool dimensionsValid(SizeU s) noexcept {
    return !s.empty() && s.width <= kMaxImageDimension && s.height <= kMaxImageDimension;
}

[[nodiscard]] inline std::string sizeText(SizeU s) { return std::to_string(s.width) + "x" + std::to_string(s.height); }
[[nodiscard]] inline std::string rectText(const RectU& r) {
    return "(" + std::to_string(r.x) + ", " + std::to_string(r.y) + ", " + std::to_string(r.width) + "x" +
           std::to_string(r.height) + ")";
}

} // namespace spriteryta::detail
