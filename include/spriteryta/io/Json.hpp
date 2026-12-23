#pragma once
// 편집용 JSON 형식 (Spriteryta::IO). 구조는 docs/ATLAS_FORMAT.md. Serivexa 의 엄격한 JSON 으로 읽고 쓴다.
// 같은 데이터는 언제나 같은 텍스트가 된다. 모르는 필드는 오류로 알린다 (오타를 놓치지 않게).

#include <spriteryta/serialization/Binary.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

[[nodiscard]] Result<std::string> atlasToJson(const TextureAtlas& atlas);
[[nodiscard]] Result<std::string> sheetToJson(const SpriteSheet& sheet);
[[nodiscard]] Result<std::string> clipsToJson(const SpriteClipSet& clips);
[[nodiscard]] Result<std::string> metadataToJson(const SpriteMetadataDocument& document);

[[nodiscard]] Result<TextureAtlas> atlasFromJson(std::string_view text);
[[nodiscard]] Result<SpriteSheet> sheetFromJson(std::string_view text);
[[nodiscard]] Result<SpriteClipSet> clipsFromJson(std::string_view text);
[[nodiscard]] Result<SpriteMetadataDocument> metadataFromJson(std::string_view text);

// "format" 필드로 종류를 안다
[[nodiscard]] Result<AssetKind> detectJsonKind(std::string_view text);

} // namespace spriteryta
