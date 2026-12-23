// 시트를 격자 · 자동 감지로 나눈다
#include "SampleArt.hpp"
using namespace sample;

int main() {
    Canvas canvas(4 * 18 + 2, 2 * 18 + 2); // 16×16 칸, 여백 · 간격 2
    for (int i = 0; i < 7; ++i) {          // 여덟째 칸은 비어 있다
        canvas.ellipse(10 + i % 4 * 18, 10 + i / 4 * 18, 3 + i % 4, 6, {static_cast<u8>(60 + 25 * i), 120, 200, 255});
    }
    const PixelBuffer image = canvas.take();

    GridSplitOptions grid;
    grid.frameSize = {16, 16};
    grid.margin = SpritePadding::all(2);
    grid.spacingX = grid.spacingY = 2;
    grid.frame.namePrefix = "ball_";
    check(need(splitGrid(image.view(), grid)).frames().size() == 8, "grid: 8 cells");
    grid.emptyFrames = EmptyFramePolicy::Remove;
    const SpriteSheet sheet = need(splitGrid(image.view(), grid));
    check(sheet.frames().size() == 7, "grid: empty cell removed");
    grid.order = SheetOrder::ColumnMajor;
    check(need(splitGrid(image.view(), grid)).frames()[1].region.rect == RectU{2, 20, 16, 16}, "grid: column order");

    const SpriteSheet found = need(splitByTransparency(image.view()));
    check(found.frames().size() == 7, "auto: 7 shapes found");
    for (const SpriteFrame& f : found.frames()) {
        std::cout << "  " << f.name << "  " << f.region.rect.x << "," << f.region.rect.y << "  " << f.region.rect.width << "x"
                  << f.region.rect.height << '\n';
    }

    grid.frameSize = {0, 16};
    const auto bad = splitGrid(image.view(), grid);
    check(!bad && bad.error().code == ErrorCode::InvalidArgument, "zero-sized cells are rejected");
}
