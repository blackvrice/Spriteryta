#include <cstring>

#include <spriteryta/core/Pixels.hpp>

#include "core/Internal.hpp"

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

Result<PixelView> PixelView::wrap(const u8* data, usize bytes, SizeU size, usize rowStride) {
    if (data == nullptr || size.empty()) {
        return makeError(ErrorCode::InvalidArgument, "image is empty (zero size or null data)");
    }
    if (!detail::dimensionsValid(size)) {
        return makeError(ErrorCode::OutOfRange, "image " + detail::sizeText(size) + " exceeds the dimension limit");
    }
    const u64 rowBytes = u64{size.width} * kBytesPerPixel;
    const u64 stride = rowStride == 0 ? rowBytes : u64{rowStride};
    if (stride < rowBytes) {
        return makeError(ErrorCode::InvalidArgument, "row stride is smaller than one row");
    }
    if (bytes < rowBytes || (size.height > 1 && (u64{bytes} - rowBytes) / (size.height - 1) < stride)) {
        return makeError(ErrorCode::InvalidArgument, "pixel buffer is too small for " + detail::sizeText(size));
    }
    return PixelView(data, size, static_cast<usize>(stride));
}

Result<PixelView> PixelView::subView(const RectU& rect) const {
    if (empty() || rect.empty() || !rect.fitsIn(m_size)) {
        return makeError(ErrorCode::OutOfRange,
                         "region " + detail::rectText(rect) + " is outside the image " + detail::sizeText(m_size));
    }
    return PixelView(pixel(rect.x, rect.y), rect.size(), m_stride);
}

Result<PixelBuffer> PixelBuffer::create(SizeU size) {
    if (size.empty()) {
        return makeError(ErrorCode::InvalidArgument, "image size is zero");
    }
    if (!detail::dimensionsValid(size)) {
        return makeError(ErrorCode::OutOfRange, "image " + detail::sizeText(size) + " exceeds the dimension limit");
    }
    return detail::guarded([&]() -> Result<PixelBuffer> {
        PixelBuffer b;
        b.m_bytes.resize(static_cast<usize>(size.area()) * kBytesPerPixel);
        b.m_size = size;
        return b;
    });
}

Result<PixelBuffer> PixelBuffer::copyOf(PixelView view) {
    if (view.empty()) {
        return makeError(ErrorCode::InvalidArgument, "source image is empty");
    }
    auto b = create(view.size());
    if (b) {
        for (u32 y = 0; y < view.height(); ++y) {
            std::memcpy(b->pixel(0, y), view.pixel(0, y), usize{view.width()} * kBytesPerPixel);
        }
    }
    return b;
}

void PixelBuffer::set(u32 x, u32 y, Color c) noexcept {
    u8* p = pixel(x, y);
    p[0] = c.r;
    p[1] = c.g;
    p[2] = c.b;
    p[3] = c.a;
}

Color PixelBuffer::get(u32 x, u32 y) const noexcept {
    const u8* p = pixel(x, y);
    return {p[0], p[1], p[2], p[3]};
}

bool pixelsEqual(PixelView a, PixelView b, bool ignoreInvisibleRgb) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    if (a.empty()) {
        return true;
    }
    const usize rowBytes = usize{a.width()} * kBytesPerPixel;
    for (u32 y = 0; y < a.height(); ++y) {
        const u8* pa = a.pixel(0, y);
        const u8* pb = b.pixel(0, y);
        if (std::memcmp(pa, pb, rowBytes) == 0) {
            continue;
        }
        if (!ignoreInvisibleRgb) {
            return false;
        }
        for (usize i = 0; i < rowBytes; i += kBytesPerPixel) {
            if ((pa[i + 3] != 0 || pb[i + 3] != 0) && std::memcmp(pa + i, pb + i, kBytesPerPixel) != 0) {
                return false;
            }
        }
    }
    return true;
}

} // namespace spriteryta
