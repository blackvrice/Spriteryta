// CLI 시험용 입력을 만든다: make_images <폴더>
#include <iostream>

#include <spriteryta/io/ImageFile.hpp>
using namespace spriteryta;

int main(int argc, char** argv) {
    if (argc != 2) {
        return 2;
    }
    const std::filesystem::path root = argv[1];
    std::filesystem::create_directories(root / "sprites" / "unit");
    const auto save = [](const std::filesystem::path& p, const PixelBuffer& b) {
        const auto r = savePng(p, b.view());
        if (!r) {
            std::cerr << r.error().describe() << '\n';
            std::exit(1);
        }
    };
    for (u32 i = 0; i < 12; ++i) {
        auto b = PixelBuffer::create({20 + i, 24});
        for (u32 y = 4; y < 20; ++y) {
            for (u32 x = 3; x < 12 + i; ++x) {
                b->set(x, y, {static_cast<u8>(x * 9), static_cast<u8>(y * 9), static_cast<u8>(i * 20), 255});
            }
        }
        save(root / "sprites" / (i < 6 ? "" : "unit") / ("s" + std::to_string(i % 6) + ".png"), *b);
    }
    auto sheet = PixelBuffer::create({64, 32});
    for (u32 i = 0; i < 7; ++i) { // 여덟째 칸은 비어 있다
        for (u32 k = 4; k < 12; ++k) {
            for (u32 x = 4; x < 12; ++x) {
                sheet->set(i % 4 * 16 + x, i / 4 * 16 + k, {static_cast<u8>(30 * i), 200, 10, 255});
            }
        }
    }
    save(root / "sheet.png", *sheet);
    return 0;
}
