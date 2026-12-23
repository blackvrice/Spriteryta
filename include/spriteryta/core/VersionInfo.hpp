#pragma once
// 실행 중인 라이브러리의 버전. 헤더의 매크로 (Version.hpp) 와 비교해 헤더 · 라이브러리 불일치를 찾을 수 있다.

#include <spriteryta/core/Base.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

struct Version {
    u32 major = 0;
    u32 minor = 0;
    u32 patch = 0;
    friend constexpr auto operator<=>(const Version&, const Version&) noexcept = default;
};
[[nodiscard]] Version libraryVersion() noexcept;
[[nodiscard]] std::string_view libraryVersionString() noexcept;
[[nodiscard]] std::string_view libraryGitCommit() noexcept;

} // namespace spriteryta
