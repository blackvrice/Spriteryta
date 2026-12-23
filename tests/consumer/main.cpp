// 패키지만으로 만든 게임: 아틀라스 → 직렬화 → 애니메이션 → 정점
#include <iostream>

#include <spriteryta/Spriteryta.hpp>
#if defined(CONSUMER_USE_IO)
#include <spriteryta/io/AssetFile.hpp>
#include <spriteryta/io/ImageFile.hpp>
#endif
using namespace spriteryta;

#define EXPECT(x)                                                                                                                  \
    do {                                                                                                                           \
        if (!(x)) {                                                                                                                \
            std::cerr << "failed: " #x " (line " << __LINE__ << ")\n";                                                             \
            return 1;                                                                                                              \
        }                                                                                                                          \
    } while (false)

int main() {
    EXPECT(libraryVersion() == (Version{SPRITERYTA_VERSION_MAJOR, SPRITERYTA_VERSION_MINOR, SPRITERYTA_VERSION_PATCH}));
    AtlasBuilder builder;
    std::vector<SpriteId> ids;
    std::vector<PixelBuffer> sources;
    for (u32 i = 0; i < 8; ++i) {
        auto p = PixelBuffer::create({24, 24});
        EXPECT(p);
        for (u32 y = 4; y < 20; ++y) {
            for (u32 x = 4; x < 8 + i; ++x) {
                p->set(x, y, {static_cast<u8>(20 * i), 80, 160, 255});
            }
        }
        SpriteDescriptor d;
        d.name = "walk_" + std::to_string(i);
        d.pivot = SpritePivot::pixel(12, 20);
        const auto id = builder.addSprite(d, p->view());
        EXPECT(id);
        ids.push_back(*id);
        sources.push_back(std::move(*p));
    }
    const auto built = builder.build();
    EXPECT(built);
    const auto bytes = encodeAtlas(built->atlas);
    EXPECT(bytes);
    const auto atlas = decodeAtlas(*bytes);
    EXPECT(atlas && *atlas == built->atlas);
    for (u32 i = 0; i < 8; ++i) {
        const SpriteFrame* f = atlas->find(ids[i]);
        EXPECT(f != nullptr);
        const auto back = extractSprite(*f, built->images[f->region.page].view());
        EXPECT(back && pixelsEqual(back->view(), sources[i].view(), true));
    }
    const auto clip = SpriteClip::fromFps("walk", ids, 10);
    EXPECT(clip);
    SpriteAnimationPlayer player;
    player.play(*clip);
    player.update(250);
    Sprite s;
    s.frame = player.currentSprite();
    s.transform.position = {100, 100};
    SpriteDrawData draw;
    EXPECT(buildDrawData(*atlas, {&s, 1}, {&draw, 1}).written == 1);
    EXPECT(makeQuad(draw).vertices[2].y == 100.0f);
#if defined(CONSUMER_USE_IO)
    EXPECT(savePng("page.png", built->images[0].view()));
    const auto image = loadImage("page.png");
    EXPECT(image && *image == built->images[0]);
    EXPECT(saveAtlas("walk.spatlas", *atlas, FileEncoding::Json));
    const auto loaded = loadAtlas("walk.spatlas");
    EXPECT(loaded && *loaded == *atlas);
#endif
    std::cout << "Spriteryta " << libraryVersionString() << " consumer OK\n";
    return 0;
}
