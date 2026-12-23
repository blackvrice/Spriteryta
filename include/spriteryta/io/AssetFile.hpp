#pragma once
// .spatlas · .spsheet · .spclip · .spmeta 파일 읽기 · 쓰기 (Spriteryta::IO).
// 읽을 때는 확장자가 아니라 내용으로 바이너리 · JSON 을 가린다.

#include <filesystem>

#include <spriteryta/io/Json.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

enum class FileEncoding : u8 { Binary = 0, Json = 1 };

[[nodiscard]] Result<AssetKind> probeAssetFile(const std::filesystem::path& path);

[[nodiscard]] Result<TextureAtlas> loadAtlas(const std::filesystem::path& path);
[[nodiscard]] Result<SpriteSheet> loadSheet(const std::filesystem::path& path);
[[nodiscard]] Result<SpriteClipSet> loadClips(const std::filesystem::path& path);
[[nodiscard]] Result<SpriteMetadataDocument> loadMetadata(const std::filesystem::path& path);

// 임시 파일에 쓴 뒤 바꿔 넣는다
[[nodiscard]] Result<void> saveAtlas(const std::filesystem::path& path, const TextureAtlas& atlas, FileEncoding encoding);
[[nodiscard]] Result<void> saveSheet(const std::filesystem::path& path, const SpriteSheet& sheet, FileEncoding encoding);
[[nodiscard]] Result<void> saveClips(const std::filesystem::path& path, const SpriteClipSet& clips, FileEncoding encoding);
[[nodiscard]] Result<void> saveMetadata(const std::filesystem::path& path, const SpriteMetadataDocument& document,
                                        FileEncoding encoding);

} // namespace spriteryta
