#pragma once
// Thesoryta AssetManager 로더 (헤더 전용). C++23 과 Thesoryta 0.2 · Axiontela 링크가 필요하다.
//
//   (void)manager.addLoader(std::make_shared<spriteryta::SpriteAtlasLoader>());
//   auto atlas = manager.load<spriteryta::TextureAtlas>("assets://unit.spatlas");
//
// 런타임 바이너리 형식만 읽는다 (Spriteryta::Spriteryta 만 있으면 된다). 에셋 종류 이름은 "spriteatlas" · "spriteclips" 다.
// Thesoryta 0.2 는 .spatlas · .spclip 확장자를 모르므로 ("binary" 로 본다) 레지스트리 없이 경로로 읽을 수 있게 "*" 도 받는다 —
// 관리자는 결과 자료형이 맞는 로더만 고르므로 다른 에셋을 가로채지 않는다.
// 로더는 상태가 없어 여러 스레드에서 동시에 불려도 된다.

#include <thesoryta/manager/AssetLoader.hpp>

#include <spriteryta/adapters/AxiontelaAdapter.hpp>
#include <spriteryta/serialization/Binary.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

class SpriteAtlasLoader final : public thesoryta::IAssetLoader {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "spriteryta-atlas"; }
    [[nodiscard]] std::type_index resultType() const noexcept override { return typeid(TextureAtlas); }
    [[nodiscard]] std::vector<std::string> typeNames() const override { return {"spriteatlas", "*"}; }
    [[nodiscard]] thesoryta::Result<thesoryta::LoadResult> load(const thesoryta::LoadContext& context) const override {
        auto atlas = decodeAtlas(context.bytes);
        if (!atlas) {
            auto e = toAxiontela(atlas.error());
            if (e.context.empty()) {
                e.context = std::string(context.virtualPath);
            }
            return std::unexpected(std::move(e));
        }
        const u64 bytes = context.bytes.size() + atlas->frames().size() * sizeof(SpriteFrame);
        return thesoryta::makeLoadResult<TextureAtlas>(std::make_shared<const TextureAtlas>(std::move(*atlas)), bytes);
    }
};

class SpriteClipLoader final : public thesoryta::IAssetLoader {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "spriteryta-clips"; }
    [[nodiscard]] std::type_index resultType() const noexcept override { return typeid(SpriteClipSet); }
    [[nodiscard]] std::vector<std::string> typeNames() const override { return {"spriteclips", "*"}; }
    [[nodiscard]] thesoryta::Result<thesoryta::LoadResult> load(const thesoryta::LoadContext& context) const override {
        auto clips = decodeClips(context.bytes);
        if (!clips) {
            auto e = toAxiontela(clips.error());
            if (e.context.empty()) {
                e.context = std::string(context.virtualPath);
            }
            return std::unexpected(std::move(e));
        }
        return thesoryta::makeLoadResult<SpriteClipSet>(std::make_shared<const SpriteClipSet>(std::move(*clips)),
                                                        context.bytes.size() * 2);
    }
};

} // namespace spriteryta
