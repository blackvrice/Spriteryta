#pragma once
// RGBA8 픽셀 컨테이너. 아틀라스 합성 · Trim 에 필요한 최소 기능만 둔다.
// 디코딩 · 형식 변환 · 크기 조절은 Imagoryta 의 일이다 (Spriteryta::IO 가 연결한다).
//
// 형식: 채널당 8비트 R, G, B, A 순서. straight alpha 를 전제하지만 값은 해석하지 않고 그대로 복사한다.

#include <span>
#include <vector>

#include <spriteryta/core/Base.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

inline constexpr usize kBytesPerPixel = 4;

// 비소유 읽기 뷰. 가리키는 메모리는 뷰보다 오래 살아야 한다.
class PixelView {
public:
    PixelView() noexcept = default;
    // rowStride 0 = width × 4. 버퍼가 작거나 크기가 0 · 한계 초과면 오류
    [[nodiscard]] static Result<PixelView> wrap(const u8* data, usize bytes, SizeU size, usize rowStride = 0);

    [[nodiscard]] SizeU size() const noexcept { return m_size; }
    [[nodiscard]] u32 width() const noexcept { return m_size.width; }
    [[nodiscard]] u32 height() const noexcept { return m_size.height; }
    [[nodiscard]] usize rowStride() const noexcept { return m_stride; }
    [[nodiscard]] bool empty() const noexcept { return m_data == nullptr || m_size.empty(); }
    [[nodiscard]] const u8* pixel(u32 x, u32 y) const noexcept {
        assert(x < m_size.width && y < m_size.height);
        return m_data + usize{y} * m_stride + usize{x} * kBytesPerPixel;
    }
    // 부분 영역 (복사 없음). 영역이 밖으로 나가거나 비어 있으면 오류
    [[nodiscard]] Result<PixelView> subView(const RectU& rect) const;

private:
    friend class PixelBuffer;
    PixelView(const u8* data, SizeU size, usize stride) noexcept : m_data(data), m_size(size), m_stride(stride) {}
    const u8* m_data = nullptr;
    SizeU m_size{};
    usize m_stride = 0;
};

// 소유 버퍼 (빈틈 없는 행)
class PixelBuffer {
public:
    PixelBuffer() noexcept = default;
    PixelBuffer(const PixelBuffer&) = default;
    PixelBuffer& operator=(const PixelBuffer&) = default;
    // 이동된 버퍼는 비어 있다 (empty() == true)
    PixelBuffer(PixelBuffer&& o) noexcept : m_size(std::exchange(o.m_size, {})), m_bytes(std::exchange(o.m_bytes, {})) {}
    PixelBuffer& operator=(PixelBuffer&& o) noexcept {
        m_size = std::exchange(o.m_size, {});
        m_bytes = std::exchange(o.m_bytes, {});
        return *this;
    }
    ~PixelBuffer() = default;
    // 0 으로 초기화 (완전 투명)
    [[nodiscard]] static Result<PixelBuffer> create(SizeU size);
    [[nodiscard]] static Result<PixelBuffer> copyOf(PixelView view);

    [[nodiscard]] SizeU size() const noexcept { return m_size; }
    [[nodiscard]] u32 width() const noexcept { return m_size.width; }
    [[nodiscard]] u32 height() const noexcept { return m_size.height; }
    [[nodiscard]] bool empty() const noexcept { return m_size.empty(); }
    [[nodiscard]] PixelView view() const noexcept { return {m_bytes.data(), m_size, usize{m_size.width} * kBytesPerPixel}; }
    [[nodiscard]] u8* pixel(u32 x, u32 y) noexcept {
        assert(x < m_size.width && y < m_size.height);
        return m_bytes.data() + (usize{y} * m_size.width + x) * kBytesPerPixel;
    }
    [[nodiscard]] const u8* pixel(u32 x, u32 y) const noexcept { return view().pixel(x, y); }
    void set(u32 x, u32 y, Color c) noexcept;
    [[nodiscard]] Color get(u32 x, u32 y) const noexcept;
    [[nodiscard]] const std::vector<u8>& bytes() const noexcept { return m_bytes; }

    friend bool operator==(const PixelBuffer&, const PixelBuffer&) = default;

private:
    SizeU m_size{};
    std::vector<u8> m_bytes;
};

// 같은 크기이고 모든 픽셀이 같은가. ignoreInvisibleRgb 면 양쪽 알파가 0 인 픽셀의 RGB 차이는 무시한다
[[nodiscard]] bool pixelsEqual(PixelView a, PixelView b, bool ignoreInvisibleRgb = false) noexcept;

} // namespace spriteryta
