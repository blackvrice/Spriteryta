#pragma once
// 만들어졌거나 파일에서 읽은 아틀라스의 배치 검사.

#include <spriteryta/atlas/TextureAtlas.hpp>
#include <spriteryta/core/Pixels.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

enum class AtlasIssueKind : u8 {
    Overlap = 0,       // 두 영역이 겹친다 (완전히 같은 영역은 중복 이미지 공유로 보고 허용한다)
    PaddingViolation,  // 사이가 padding + 2 × extrusion 보다 좁다
    BorderViolation,   // 페이지 가장자리에서 border + extrusion 보다 가깝다
    PageTooLarge,
    MissingSprite,     // expected 에 있는 id 가 없다
    PageImageMismatch, // 페이지 이미지 개수 · 크기가 메타데이터와 다르다
};
[[nodiscard]] std::string_view atlasIssueName(AtlasIssueKind kind) noexcept;

struct AtlasIssue {
    AtlasIssueKind kind{};
    std::string message;
};

struct AtlasValidateOptions {
    u32 padding = 0;
    u32 border = 0;
    u32 extrusion = 0;
    u32 maxWidth = kMaxImageDimension;
    u32 maxHeight = kMaxImageDimension;
    std::span<const SpriteId> expected{};  // 있어야 하는 스프라이트 (누락 검사)
    std::span<const PixelView> images{};   // 주면 페이지 이미지 크기도 맞춰 본다
    u32 maxIssues = 100;                   // 이만큼 찾으면 그만둔다
};

// 문제 목록 (비어 있으면 정상). 프레임 하나하나의 일관성 (페이지 경계 · 회전 크기) 은 TextureAtlas::create 가 이미 보장한다
[[nodiscard]] Result<std::vector<AtlasIssue>> validateAtlas(const TextureAtlas& atlas, const AtlasValidateOptions& options = {});

} // namespace spriteryta
