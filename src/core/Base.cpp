#include <spriteryta/core/Base.hpp>
#include <spriteryta/core/VersionInfo.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

std::string_view errorCodeName(ErrorCode code) noexcept {
    switch (code) {
    case ErrorCode::Unknown: return "Unknown";
    case ErrorCode::InvalidArgument: return "InvalidArgument";
    case ErrorCode::NotFound: return "NotFound";
    case ErrorCode::AlreadyExists: return "AlreadyExists";
    case ErrorCode::ParseError: return "ParseError";
    case ErrorCode::ValidationFailed: return "ValidationFailed";
    case ErrorCode::VersionMismatch: return "VersionMismatch";
    case ErrorCode::IoError: return "IoError";
    case ErrorCode::Unsupported: return "Unsupported";
    case ErrorCode::OutOfRange: return "OutOfRange";
    case ErrorCode::PermissionDenied: return "PermissionDenied";
    case ErrorCode::OutOfMemory: return "OutOfMemory";
    case ErrorCode::SystemError: return "SystemError";
    }
    return "Unknown";
}

std::string Error::describe() const {
    std::string s(errorCodeName(code));
    s += ": ";
    s += message;
    if (!context.empty()) {
        s += " [";
        s += context;
        s += "]";
    }
    return s;
}

Version libraryVersion() noexcept {
    return {SPRITERYTA_VERSION_MAJOR, SPRITERYTA_VERSION_MINOR, SPRITERYTA_VERSION_PATCH};
}
std::string_view libraryVersionString() noexcept { return SPRITERYTA_VERSION_STRING; }
std::string_view libraryGitCommit() noexcept { return SPRITERYTA_GIT_COMMIT; }

} // namespace spriteryta
