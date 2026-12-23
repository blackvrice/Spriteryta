#pragma once
// 아틀라스 메타데이터 (픽셀 없음). 만든 뒤 바뀌지 않으므로 여러 스레드가 동시에 읽어도 된다.

#include <spriteryta/sprite/SpriteTypes.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

using AtlasRegion = SpriteRegion;

struct AtlasPage {
    SizeU size{};
    std::string imageName; // 페이지 이미지 파일 이름 (메타데이터 파일에 상대적). 비어 있어도 된다
    friend bool operator==(const AtlasPage&, const AtlasPage&) = default;
};

namespace detail {
// id → 번호 해시표 (개방 주소법). 조회는 할당하지 않는다.
class IdIndex {
public:
    static constexpr u32 kNone = 0xFFFF'FFFFu;
    void reset(usize count);
    // 이미 있으면 false
    bool insert(u64 id, u32 index) noexcept;
    [[nodiscard]] u32 find(u64 id) const noexcept {
        if (m_slots.empty()) {
            return kNone;
        }
        for (usize i = mix(id) & m_mask;; i = (i + 1) & m_mask) {
            if (m_slots[i].index == kNone || m_slots[i].id == id) {
                return m_slots[i].index;
            }
        }
    }

private:
    struct Slot {
        u64 id = 0;
        u32 index = kNone;
    };
    [[nodiscard]] static usize mix(u64 id) noexcept {
        return static_cast<usize>((id ^ (id >> 32)) * 0x9E37'79B9'7F4A'7C15ull >> 20);
    }
    std::vector<Slot> m_slots;
    usize m_mask = 0;
};
} // namespace detail

class TextureAtlas {
public:
    TextureAtlas() = default;
    // 모든 프레임을 검사하고 UV 를 계산한다. 프레임 순서는 그대로 유지된다. id · 이름 중복은 AlreadyExists
    [[nodiscard]] static Result<TextureAtlas> create(std::vector<AtlasPage> pages, std::vector<SpriteFrame> frames);

    [[nodiscard]] std::span<const AtlasPage> pages() const noexcept { return m_pages; }
    [[nodiscard]] std::span<const SpriteFrame> frames() const noexcept { return m_frames; }
    // 없으면 nullptr. 평균 O(1), 할당 없음
    [[nodiscard]] const SpriteFrame* find(SpriteId id) const noexcept {
        const u32 i = m_index.find(id.value);
        return i == detail::IdIndex::kNone ? nullptr : &m_frames[i];
    }
    // id 를 따로 준 스프라이트도 이름으로 찾는다 (그 경우 O(n))
    [[nodiscard]] const SpriteFrame* find(std::string_view name) const noexcept;

    // 이미지 파일 이름만 바꾼다. 개수가 다르면 InvalidArgument
    [[nodiscard]] Result<void> setPageImageNames(std::vector<std::string> names);

    friend bool operator==(const TextureAtlas& a, const TextureAtlas& b) {
        return a.m_pages == b.m_pages && a.m_frames == b.m_frames;
    }

private:
    std::vector<AtlasPage> m_pages;
    std::vector<SpriteFrame> m_frames;
    detail::IdIndex m_index;
};

} // namespace spriteryta
