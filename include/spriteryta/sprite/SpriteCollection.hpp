#pragma once
// 여러 아틀라스 · 시트의 프레임을 모아 실행 중에 넣고 빼는 묶음.
//
// 소유권: 프레임을 값으로 소유한다. get() 이 준 포인터는 다음 add / remove / clear 까지 유효하다.
// 스레드: 동시에 읽는 것은 안전하다. add / remove 는 호출자가 다른 접근과 겹치지 않게 한다.

#include <unordered_map>

#include <spriteryta/sprite/SpriteTypes.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

class SpriteCollection {
public:
    // id 가 무효면 이름에서 만든다. 같은 id 가 있으면 AlreadyExists
    [[nodiscard]] Result<SpriteHandle> add(SpriteFrame frame);
    // 옛 핸들이면 false
    bool remove(SpriteHandle handle) noexcept;
    void clear() noexcept;

    [[nodiscard]] const SpriteFrame* get(SpriteHandle handle) const noexcept;
    [[nodiscard]] SpriteHandle find(SpriteId id) const noexcept;
    [[nodiscard]] SpriteHandle find(std::string_view name) const noexcept { return find(SpriteId::fromName(name)); }
    [[nodiscard]] usize size() const noexcept { return m_index.size(); }
    [[nodiscard]] bool empty() const noexcept { return m_index.empty(); }

private:
    struct Slot {
        std::optional<SpriteFrame> frame;
        u32 generation = 1;
    };
    std::vector<Slot> m_slots;
    std::vector<u32> m_free;
    std::unordered_map<u64, u32> m_index;
};

} // namespace spriteryta
