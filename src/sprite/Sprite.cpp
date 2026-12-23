#include <algorithm>
#include <cmath>

#include <spriteryta/sprite/SpriteCollection.hpp>
#include <spriteryta/sprite/Trim.hpp>

#include "core/Internal.hpp"

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

Result<void> SpriteMetadata::set(std::string_view key, Value value) {
    if (key.empty()) {
        return makeError(ErrorCode::InvalidArgument, "metadata key is empty");
    }
    if (const f64* d = std::get_if<f64>(&value); d != nullptr && !std::isfinite(*d)) {
        return makeError(ErrorCode::InvalidArgument, "metadata number is not finite", std::string(key));
    }
    return detail::guarded([&]() -> Result<void> {
        const auto it = std::lower_bound(m_entries.begin(), m_entries.end(), key,
                                         [](const Entry& e, std::string_view k) { return e.key < k; });
        if (it != m_entries.end() && it->key == key) {
            it->value = std::move(value);
        } else {
            m_entries.insert(it, Entry{std::string(key), std::move(value)});
        }
        return {};
    });
}

const SpriteMetadata::Value* SpriteMetadata::find(std::string_view key) const noexcept {
    const auto it = std::lower_bound(m_entries.begin(), m_entries.end(), key,
                                     [](const Entry& e, std::string_view k) { return e.key < k; });
    return it != m_entries.end() && it->key == key ? &it->value : nullptr;
}

bool SpriteMetadata::erase(std::string_view key) noexcept {
    const auto it = std::find_if(m_entries.begin(), m_entries.end(), [&](const Entry& e) { return e.key == key; });
    if (it == m_entries.end()) {
        return false;
    }
    m_entries.erase(it);
    return true;
}

UvRect computeUv(const RectU& rect, SizeU texture) noexcept {
    if (texture.empty()) {
        return {};
    }
    // 배정밀도로 나눈 뒤 한 번만 반올림한다 — 어느 플랫폼에서나 같은 값
    const f64 w = texture.width;
    const f64 h = texture.height;
    return {static_cast<f32>(rect.x / w), static_cast<f32>(rect.y / h),
            static_cast<f32>(static_cast<f64>(rect.right()) / w), static_cast<f32>(static_cast<f64>(rect.bottom()) / h)};
}

SpriteBounds originalBounds(const SpriteFrame& frame) noexcept {
    const Vec2 p = frame.pivotPixels();
    return {Vec2{} - p, Vec2{static_cast<f32>(frame.originalSize.width), static_cast<f32>(frame.originalSize.height)} - p};
}

SpriteBounds contentBounds(const SpriteFrame& frame) noexcept {
    const Vec2 p = frame.pivotPixels();
    return {frame.trimOffset() - p,
            Vec2{static_cast<f32>(frame.sourceRect.right()), static_cast<f32>(frame.sourceRect.bottom())} - p};
}

Result<void> validateFrame(const SpriteFrame& f, SizeU texture) {
    if (f.name.empty()) {
        return makeError(ErrorCode::InvalidArgument, "sprite name is empty");
    }
    if (!f.id.valid()) {
        return makeError(ErrorCode::InvalidArgument, "sprite id is invalid (0)", f.name);
    }
    if (!detail::dimensionsValid(f.originalSize)) {
        return makeError(ErrorCode::ValidationFailed, "original size " + detail::sizeText(f.originalSize) + " is invalid",
                         f.name);
    }
    if (f.sourceRect.empty() || !f.sourceRect.fitsIn(f.originalSize)) {
        return makeError(ErrorCode::ValidationFailed,
                         "source rect " + detail::rectText(f.sourceRect) + " is outside the original image", f.name);
    }
    if (f.region.contentSize() != f.sourceRect.size()) {
        return makeError(ErrorCode::ValidationFailed, "texture region size does not match the source rect", f.name);
    }
    if (!f.region.rect.fitsIn(texture)) {
        return makeError(ErrorCode::ValidationFailed,
                         "region " + detail::rectText(f.region.rect) + " is outside the page " + detail::sizeText(texture),
                         f.name);
    }
    if (!std::isfinite(f.pivot.x) || !std::isfinite(f.pivot.y)) {
        return makeError(ErrorCode::ValidationFailed, "pivot is not finite", f.name);
    }
    if (u64{f.border.left} + f.border.right > f.originalSize.width ||
        u64{f.border.top} + f.border.bottom > f.originalSize.height) {
        return makeError(ErrorCode::ValidationFailed, "nine-slice border exceeds the original image", f.name);
    }
    return {};
}

// --- SpriteCollection -------------------------------------------------------------------
Result<SpriteHandle> SpriteCollection::add(SpriteFrame frame) {
    if (frame.name.empty() && !frame.id.valid()) {
        return makeError(ErrorCode::InvalidArgument, "sprite needs a name or an id");
    }
    if (!frame.id.valid()) {
        frame.id = SpriteId::fromName(frame.name);
    }
    if (m_index.contains(frame.id.value)) {
        return makeError(ErrorCode::AlreadyExists, "a sprite with the same id is already in the collection", frame.name);
    }
    return detail::guarded([&]() -> Result<SpriteHandle> {
        // remove() 가 할당하지 않도록 (noexcept) 빈 자리 목록의 용량을 미리 잡는다
        if (m_free.empty()) {
            m_free.reserve(m_slots.size() + 1);
            m_slots.emplace_back();
            m_free.push_back(static_cast<u32>(m_slots.size() - 1));
        }
        const u32 index = m_free.back();
        m_index.emplace(frame.id.value, index);
        m_free.pop_back();
        m_slots[index].frame.emplace(std::move(frame));
        return SpriteHandle{index, m_slots[index].generation};
    });
}

bool SpriteCollection::remove(SpriteHandle handle) noexcept {
    const SpriteFrame* f = get(handle);
    if (f == nullptr) {
        return false;
    }
    m_index.erase(f->id.value);
    Slot& slot = m_slots[handle.index];
    slot.frame.reset();
    slot.generation = slot.generation == 0xFFFF'FFFFu ? 1 : slot.generation + 1;
    m_free.push_back(handle.index);
    return true;
}

void SpriteCollection::clear() noexcept {
    for (u32 i = 0; i < m_slots.size(); ++i) {
        if (m_slots[i].frame) {
            remove({i, m_slots[i].generation});
        }
    }
}

const SpriteFrame* SpriteCollection::get(SpriteHandle handle) const noexcept {
    if (handle.index >= m_slots.size()) {
        return nullptr;
    }
    const Slot& slot = m_slots[handle.index];
    return slot.generation == handle.generation && slot.frame ? &*slot.frame : nullptr;
}

SpriteHandle SpriteCollection::find(SpriteId id) const noexcept {
    const auto it = m_index.find(id.value);
    return it == m_index.end() ? SpriteHandle{} : SpriteHandle{it->second, m_slots[it->second].generation};
}

// --- Trim -------------------------------------------------------------------------------
std::optional<RectU> visibleBounds(PixelView image, u8 threshold) noexcept {
    if (image.empty()) {
        return std::nullopt;
    }
    const u32 w = image.width();
    const u32 h = image.height();
    const auto visible = [&](u32 x, u32 y) { return image.pixel(x, y)[3] > threshold; };
    const auto rowVisible = [&](u32 y) {
        for (u32 x = 0; x < w; ++x) {
            if (visible(x, y)) {
                return true;
            }
        }
        return false;
    };
    u32 top = 0;
    while (top < h && !rowVisible(top)) {
        ++top;
    }
    if (top == h) {
        return std::nullopt;
    }
    u32 bottom = h;
    while (!rowVisible(bottom - 1)) {
        --bottom;
    }
    u32 left = w;
    u32 right = 0;
    for (u32 y = top; y < bottom; ++y) {
        for (u32 x = 0; x < left; ++x) {
            if (visible(x, y)) {
                left = x;
                break;
            }
        }
        for (u32 x = w; x > right; --x) {
            if (visible(x - 1, y)) {
                right = x;
                break;
            }
        }
    }
    return RectU{left, top, right - left, bottom - top};
}

Result<RectU> trimRect(PixelView image, u8 threshold, TransparentPolicy policy) {
    if (image.empty()) {
        return makeError(ErrorCode::InvalidArgument, "image is empty");
    }
    if (const auto r = visibleBounds(image, threshold)) {
        return *r;
    }
    switch (policy) {
    case TransparentPolicy::KeepOriginal: return RectU{0, 0, image.width(), image.height()};
    case TransparentPolicy::Reject: return makeError(ErrorCode::ValidationFailed, "image is fully transparent");
    case TransparentPolicy::KeepOnePixel: break;
    }
    return RectU{0, 0, 1, 1};
}

} // namespace spriteryta
