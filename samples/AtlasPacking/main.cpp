// 크기가 제각각인 그림을 아틀라스로 합치고 원본과 비교한다. 인자로 폴더를 주면 저장한다 (Spriteryta::IO 필요)
#include "SampleArt.hpp"
#if defined(SAMPLE_HAS_IO)
#include <spriteryta/io/AssetFile.hpp>
#include <spriteryta/io/ImageFile.hpp>
#endif
using namespace sample;

int main([[maybe_unused]] int argc, [[maybe_unused]] char** argv) {
    AtlasBuilder builder;
    std::vector<std::pair<std::string, PixelBuffer>> sources;
    for (int i = 0; i < 40; ++i) {
        const int rx = 3 + i * 7 % 17;
        const int ry = 3 + i * 5 % 13;
        Canvas c(48, 48);
        c.ellipse(24, 24, rx, ry, {static_cast<u8>(40 + 5 * i), static_cast<u8>(220 - 5 * i), 160, 255});
        c.ellipse(24 - rx / 3, 24 - ry / 3, 2, 2, {255, 255, 255, 255});
        sources.emplace_back("gem_" + std::to_string(i), c.take());
        SpriteDescriptor d;
        d.name = sources.back().first;
        (void)need(builder.addSprite(d, sources.back().second.view()));
    }
    AtlasBuildOptions options;
    options.maxWidth = options.maxHeight = 128;
    options.extrusion = 1;
    options.allowRotation = true;
    AtlasBuildResult result = need(builder.build(options));
    std::cout << "  " << result.statistics.pageCount << " page(s), " << static_cast<int>(result.statistics.efficiency() * 100)
              << "% used\n";

    AtlasValidateOptions rules;
    rules.padding = options.padding;
    rules.extrusion = options.extrusion;
    check(need(validateAtlas(result.atlas, rules)).empty(), "no overlaps, spacing kept");
    bool same = true;
    for (const auto& [name, original] : sources) {
        const SpriteFrame* f = result.atlas.find(name);
        same = same && f != nullptr &&
               pixelsEqual(need(extractSprite(*f, result.images[f->region.page].view())).view(), original.view(), true);
    }
    check(same, "every sprite restored from the atlas equals its source");
#if defined(SAMPLE_HAS_IO)
    if (argc > 1) {
        const std::filesystem::path dir = argv[1];
        std::filesystem::create_directories(dir);
        std::vector<std::string> names;
        for (usize i = 0; i < result.images.size(); ++i) {
            names.push_back("gems_" + std::to_string(i) + ".png");
            need(savePng(dir / names.back(), result.images[i].view()));
        }
        need(result.atlas.setPageImageNames(names));
        need(saveAtlas(dir / "gems.spatlas", result.atlas, FileEncoding::Binary));
        check(need(loadAtlas(dir / "gems.spatlas")) == result.atlas, "saved atlas loads back unchanged");
    }
#endif
}
