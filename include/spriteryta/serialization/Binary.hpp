#pragma once
// 런타임용 바이너리 형식 (.spatlas · .spsheet · .spclip · .spmeta). docs/ATLAS_FORMAT.md
//
// 메모리 ↔ 바이트만 다룬다. 파일 읽기 · 쓰기와 편집용 JSON 은 Spriteryta::IO (io/AssetFile.hpp · io/Json.hpp) 에 있다.
// 읽기는 신뢰할 수 없는 입력을 전제한다: 모든 크기 · 개수 · 오프셋을 남은 바이트와 비교한 뒤에만 할당한다.

#include <spriteryta/atlas/TextureAtlas.hpp>
#include <spriteryta/direction/Direction.hpp>
#include <spriteryta/sheet/SpriteSheet.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

inline constexpr u16 kFormatMajor = 1; // 다르면 읽지 못한다 (VersionMismatch)
inline constexpr u16 kFormatMinor = 0; // 더 큰 값도 읽는다 (모르는 구역 · 필드는 건너뛴다)

enum class AssetKind : u32 { Atlas = 1, Sheet = 2, ClipSet = 3, Metadata = 4 };
[[nodiscard]] std::string_view assetKindName(AssetKind kind) noexcept;

// .spclip 한 파일의 내용
struct SpriteClipSet {
    std::vector<SpriteClip> clips;
    std::vector<DirectionalClip> directional;
    [[nodiscard]] const SpriteClip* findClip(std::string_view name) const noexcept;
    [[nodiscard]] const DirectionalClip* findDirectional(std::string_view name) const noexcept;
    friend bool operator==(const SpriteClipSet&, const SpriteClipSet&) = default;
};

// .spmeta 한 파일의 내용: 스프라이트 이름마다 덧붙일 속성. 값이 없는 항목은 원래 값을 유지한다
struct SpriteMetadataEntry {
    std::string sprite;
    std::optional<SpritePivot> pivot;
    std::optional<SpriteBorder> border;
    std::optional<u32> durationMs;
    SpriteMetadata metadata; // 같은 키는 덮어쓴다
    friend bool operator==(const SpriteMetadataEntry&, const SpriteMetadataEntry&) = default;
};
struct SpriteMetadataDocument {
    std::vector<SpriteMetadataEntry> entries;
    friend bool operator==(const SpriteMetadataDocument&, const SpriteMetadataDocument&) = default;
};
// 이름이 비었거나 중복되면 오류
[[nodiscard]] Result<void> validateMetadata(const SpriteMetadataDocument& document);
[[nodiscard]] Result<void> applyMetadata(const SpriteMetadataEntry& entry, SpriteDescriptor& descriptor);

[[nodiscard]] Result<std::vector<u8>> encodeAtlas(const TextureAtlas& atlas);
[[nodiscard]] Result<std::vector<u8>> encodeSheet(const SpriteSheet& sheet);
[[nodiscard]] Result<std::vector<u8>> encodeClips(const SpriteClipSet& clips);
[[nodiscard]] Result<std::vector<u8>> encodeMetadata(const SpriteMetadataDocument& document);

[[nodiscard]] Result<TextureAtlas> decodeAtlas(std::span<const u8> bytes);
[[nodiscard]] Result<SpriteSheet> decodeSheet(std::span<const u8> bytes);
[[nodiscard]] Result<SpriteClipSet> decodeClips(std::span<const u8> bytes);
[[nodiscard]] Result<SpriteMetadataDocument> decodeMetadata(std::span<const u8> bytes);

// 머리만 보고 종류를 안다. 바이너리 형식이 아니면 nullopt
[[nodiscard]] std::optional<AssetKind> detectBinaryKind(std::span<const u8> bytes) noexcept;

} // namespace spriteryta
