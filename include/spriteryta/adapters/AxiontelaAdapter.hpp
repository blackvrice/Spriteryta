#pragma once
// spriteryta::Result ↔ axiontela::Result 변환 (헤더 전용). C++23 과 Axiontela::Base 링크가 필요하다.
// Spriteryta 자체는 이 헤더를 요구하지 않는다 — Axiontela 를 쓰는 프로젝트가 골라서 포함한다.

#include <axiontela/base/Error.hpp>

#include <spriteryta/core/Base.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

static_assert(static_cast<u16>(ErrorCode::IoError) == static_cast<u16>(axiontela::ErrorCode::IoError) &&
              static_cast<u16>(ErrorCode::OutOfRange) == static_cast<u16>(axiontela::ErrorCode::OutOfRange) &&
              static_cast<u16>(ErrorCode::PermissionDenied) == static_cast<u16>(axiontela::ErrorCode::PermissionDenied) &&
              static_cast<u16>(ErrorCode::OutOfMemory) == static_cast<u16>(axiontela::ErrorCode::OutOfMemory) &&
              static_cast<u16>(ErrorCode::SystemError) == static_cast<u16>(axiontela::ErrorCode::SystemError));

[[nodiscard]] inline axiontela::Error toAxiontela(const Error& e) {
    return axiontela::Error{static_cast<axiontela::ErrorCode>(e.code), e.message, e.context, 0};
}
template <class T>
[[nodiscard]] axiontela::Result<T> toAxiontela(Result<T>&& r) {
    if (!r) {
        return std::unexpected<axiontela::Error>(toAxiontela(r.error()));
    }
    if constexpr (std::is_void_v<T>) {
        return {};
    } else {
        return std::move(*r);
    }
}
// Spriteryta 에 없는 코드 (RateLimited · Timeout · Cancelled) 는 SystemError 가 된다
[[nodiscard]] inline Failure fromAxiontela(const axiontela::Error& e) {
    const auto raw = static_cast<u16>(e.code);
    const bool known = raw <= static_cast<u16>(ErrorCode::PermissionDenied) || raw == static_cast<u16>(ErrorCode::OutOfMemory) ||
                       raw == static_cast<u16>(ErrorCode::SystemError);
    return makeError(known ? static_cast<ErrorCode>(raw) : ErrorCode::SystemError, e.message, e.context);
}

} // namespace spriteryta
