#pragma once
// 한 장의 이미지에 놓인 프레임 모음과 분할 함수.
//
// 분할은 픽셀을 복사하지 않고 영역만 만든다. 각 프레임은 원본 크기 = 칸 크기, Trim 없음, 회전 없음이다.
// 같은 입력 · 옵션이면 언제나 같은 순서 · 이름이 나온다.

#include <spriteryta/core/Pixels.hpp>
#include <spriteryta/sprite/SpriteTypes.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

class SpriteSheet {
public:
    SpriteSheet() = default;
    // 프레임의 UV 를 다시 계산하고 모든 프레임을 검사한다. 이름 · id 중복은 AlreadyExists
    [[nodiscard]] static Result<SpriteSheet> create(std::string imageName, SizeU imageSize, std::vector<SpriteFrame> frames);

    [[nodiscard]] const std::string& imageName() const noexcept { return m_imageName; }
    void setImageName(std::string name) { m_imageName = std::move(name); }
    [[nodiscard]] SizeU imageSize() const noexcept { return m_imageSize; }
    [[nodiscard]] std::span<const SpriteFrame> frames() const noexcept { return m_frames; }
    [[nodiscard]] const SpriteFrame* find(std::string_view name) const noexcept;
    friend bool operator==(const SpriteSheet&, const SpriteSheet&) = default;

private:
    std::string m_imageName;
    SizeU m_imageSize{};
    std::vector<SpriteFrame> m_frames;
};

enum class SheetOrder : u8 { RowMajor = 0, ColumnMajor = 1 };
enum class EmptyFramePolicy : u8 { Keep = 0, Remove = 1 }; // Remove 는 픽셀이 필요하다

// 만들어지는 프레임의 공통 속성
struct SheetFrameOptions {
    std::string namePrefix = "frame_"; // 이름 = prefix + 결과 순번 (최소 4자리: frame_0000)
    SpritePivot pivot = SpritePivot::center();
    u32 durationMs = 0;
};

struct GridSplitOptions {
    SizeU frameSize{};            // splitGrid 에서 필수. splitGridByCount 에서는 쓰지 않는다
    SpritePadding margin{};       // 이미지 가장자리에서 건너뛸 픽셀
    u32 spacingX = 0;             // 칸 사이 간격
    u32 spacingY = 0;
    SheetOrder order = SheetOrder::RowMajor;
    std::vector<u32> frameOrder{}; // 비어 있지 않으면 order 로 매긴 칸 번호 중 이 칸들만 이 순서로 쓴다 (중복 가능)
    u32 maxFrames = 0;            // 0 = 제한 없음
    EmptyFramePolicy emptyFrames = EmptyFramePolicy::Keep;
    u8 alphaThreshold = 0;
    bool requireExactFit = false; // true 면 칸으로 나누어떨어지지 않고 남는 픽셀이 있을 때 오류
    SheetFrameOptions frame{};
};

// 고정 크기 격자. 오른쪽 · 아래에 남는 불완전한 칸은 버린다 (requireExactFit 으로 금지할 수 있다).
[[nodiscard]] Result<SpriteSheet> splitGrid(SizeU imageSize, const GridSplitOptions& options);
[[nodiscard]] Result<SpriteSheet> splitGrid(PixelView image, const GridSplitOptions& options);
// 열 · 행 개수로 칸 크기를 구한다. 나누어떨어지지 않으면 ValidationFailed
[[nodiscard]] Result<SpriteSheet> splitGridByCount(SizeU imageSize, u32 columns, u32 rows, const GridSplitOptions& options);
[[nodiscard]] Result<SpriteSheet> splitGridByCount(PixelView image, u32 columns, u32 rows, const GridSplitOptions& options);

struct SheetRect {
    std::string name;
    RectU rect{};
    SpritePivot pivot = SpritePivot::center();
    u32 durationMs = 0;
};
[[nodiscard]] Result<SpriteSheet> splitRects(SizeU imageSize, std::span<const SheetRect> rects);

struct AutoSplitOptions {
    u8 alphaThreshold = 0;
    u32 mergeDistance = 0;      // 경계 상자 사이의 빈 픽셀이 이 값 이하이면 한 프레임으로 합친다
    u32 minFrameWidth = 1;      // 합친 뒤 이보다 작은 조각은 버린다
    u32 minFrameHeight = 1;
    SheetOrder order = SheetOrder::RowMajor; // 줄 (또는 열) 을 묶은 뒤 그 안에서 정렬한다
    u32 maxFrames = 65536;      // 노이즈 이미지로 인한 과도한 작업을 막는다. 넘으면 OutOfRange
    SheetFrameOptions frame{};
};
// 투명 픽셀로 떨어진 덩어리 (8방향 연결) 마다 프레임을 만든다. 완전히 투명하면 ValidationFailed
[[nodiscard]] Result<SpriteSheet> splitByTransparency(PixelView image, const AutoSplitOptions& options = {});

} // namespace spriteryta
