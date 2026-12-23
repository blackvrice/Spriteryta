#include <algorithm>
#include <bit>
#include <unordered_set>

#include <spriteryta/atlas/AtlasValidator.hpp>
#include <spriteryta/atlas/TextureAtlas.hpp>

#include "core/Internal.hpp"
#include "packing/Overlap.hpp"

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

void detail::IdIndex::reset(usize count) {
    // 적재율 1/2 이하 — 빈 칸이 반드시 있어 탐색이 끝난다
    const usize capacity = std::bit_ceil(count * 2 + 2);
    m_slots.assign(capacity, Slot{});
    m_mask = capacity - 1;
}

bool detail::IdIndex::insert(u64 id, u32 index) noexcept {
    for (usize i = mix(id) & m_mask;; i = (i + 1) & m_mask) {
        if (m_slots[i].index == kNone) {
            m_slots[i] = {id, index};
            return true;
        }
        if (m_slots[i].id == id) {
            return false;
        }
    }
}

Result<TextureAtlas> TextureAtlas::create(std::vector<AtlasPage> pages, std::vector<SpriteFrame> frames) {
    return detail::guarded([&]() -> Result<TextureAtlas> {
        for (usize i = 0; i < pages.size(); ++i) {
            if (!detail::dimensionsValid(pages[i].size)) {
                return makeError(ErrorCode::ValidationFailed, "page size " + detail::sizeText(pages[i].size) + " is invalid",
                                 "page " + std::to_string(i));
            }
        }
        if (frames.size() >= detail::IdIndex::kNone) {
            return makeError(ErrorCode::OutOfRange, "too many sprites");
        }
        TextureAtlas a;
        a.m_index.reset(frames.size());
        std::unordered_set<std::string_view> names;
        names.reserve(frames.size());
        for (u32 i = 0; i < frames.size(); ++i) {
            SpriteFrame& f = frames[i];
            if (!f.id.valid()) {
                f.id = SpriteId::fromName(f.name);
            }
            if (f.region.page >= pages.size()) {
                return makeError(ErrorCode::ValidationFailed, "sprite refers to a missing page", f.name);
            }
            const SizeU page = pages[f.region.page].size;
            if (auto ok = validateFrame(f, page); !ok) {
                return ok.failure();
            }
            if (!names.insert(f.name).second) {
                return makeError(ErrorCode::AlreadyExists, "duplicate sprite name", f.name);
            }
            if (!a.m_index.insert(f.id.value, i)) {
                return makeError(ErrorCode::AlreadyExists, "duplicate sprite id", f.name);
            }
            f.uv = computeUv(f.region.rect, page);
        }
        a.m_pages = std::move(pages);
        a.m_frames = std::move(frames);
        return a;
    });
}

const SpriteFrame* TextureAtlas::find(std::string_view name) const noexcept {
    if (const SpriteFrame* f = find(SpriteId::fromName(name)); f != nullptr && f->name == name) {
        return f;
    }
    const auto it = std::find_if(m_frames.begin(), m_frames.end(), [&](const SpriteFrame& f) { return f.name == name; });
    return it == m_frames.end() ? nullptr : &*it;
}

Result<void> TextureAtlas::setPageImageNames(std::vector<std::string> names) {
    if (names.size() != m_pages.size()) {
        return makeError(ErrorCode::InvalidArgument, "image name count does not match the page count");
    }
    for (usize i = 0; i < names.size(); ++i) {
        m_pages[i].imageName = std::move(names[i]);
    }
    return {};
}

std::string_view atlasIssueName(AtlasIssueKind kind) noexcept {
    switch (kind) {
    case AtlasIssueKind::Overlap: return "Overlap";
    case AtlasIssueKind::PaddingViolation: return "PaddingViolation";
    case AtlasIssueKind::BorderViolation: return "BorderViolation";
    case AtlasIssueKind::PageTooLarge: return "PageTooLarge";
    case AtlasIssueKind::MissingSprite: return "MissingSprite";
    case AtlasIssueKind::PageImageMismatch: return "PageImageMismatch";
    }
    return "Unknown";
}

Result<std::vector<AtlasIssue>> validateAtlas(const TextureAtlas& atlas, const AtlasValidateOptions& o) {
    return detail::guarded([&]() -> Result<std::vector<AtlasIssue>> {
        std::vector<AtlasIssue> issues;
        const auto full = [&] { return issues.size() >= o.maxIssues; };
        const auto add = [&](AtlasIssueKind kind, std::string message) {
            if (!full()) {
                issues.push_back({kind, std::move(message)});
            }
        };
        const auto pages = atlas.pages();
        const auto frames = atlas.frames();
        for (usize i = 0; i < pages.size(); ++i) {
            if (pages[i].size.width > o.maxWidth || pages[i].size.height > o.maxHeight) {
                add(AtlasIssueKind::PageTooLarge, "page " + std::to_string(i) + " is " + detail::sizeText(pages[i].size));
            }
        }
        if (!o.images.empty()) {
            if (o.images.size() != pages.size()) {
                add(AtlasIssueKind::PageImageMismatch, std::to_string(o.images.size()) + " images for " +
                                                           std::to_string(pages.size()) + " pages");
            }
            for (usize i = 0; i < std::min(o.images.size(), pages.size()); ++i) {
                if (o.images[i].size() != pages[i].size) {
                    add(AtlasIssueKind::PageImageMismatch, "page " + std::to_string(i) + " is " +
                                                               detail::sizeText(pages[i].size) + " but its image is " +
                                                               detail::sizeText(o.images[i].size()));
                }
            }
        }
        for (const SpriteId id : o.expected) {
            if (atlas.find(id) == nullptr) {
                add(AtlasIssueKind::MissingSprite, "sprite id " + std::to_string(id.value) + " is missing");
            }
        }
        const u64 edge = u64{o.border} + o.extrusion;
        const u64 gap = u64{o.padding} + 2 * u64{o.extrusion};
        if (edge > kMaxImageDimension || gap > kMaxImageDimension) {
            return makeError(ErrorCode::InvalidArgument, "padding, border or extrusion is too large");
        }
        // 오른쪽 · 아래로 gap 만큼 부풀린 사각형끼리 겹치면 간격이 gap 보다 좁다
        std::vector<detail::PagedRect> rects;
        rects.reserve(frames.size());
        for (u32 i = 0; i < frames.size(); ++i) {
            RectU r = frames[i].region.rect;
            const SizeU page = pages[frames[i].region.page].size;
            if (r.x < edge || r.y < edge || r.right() + edge > page.width || r.bottom() + edge > page.height) {
                add(AtlasIssueKind::BorderViolation, "'" + frames[i].name + "' is too close to the page edge");
            }
            r.width += static_cast<u32>(gap);
            r.height += static_cast<u32>(gap);
            rects.push_back({frames[i].region.page, r, i});
        }
        // 이미지를 공유하는 프레임은 하나만 남긴다 (공유가 많아도 쌍의 수가 폭발하지 않게)
        std::sort(rects.begin(), rects.end(), [](const detail::PagedRect& a, const detail::PagedRect& b) {
            return std::tie(a.page, a.rect.x, a.rect.y, a.rect.width, a.rect.height, a.index) <
                   std::tie(b.page, b.rect.x, b.rect.y, b.rect.width, b.rect.height, b.index);
        });
        rects.erase(std::unique(rects.begin(), rects.end(),
                                [](const detail::PagedRect& a, const detail::PagedRect& b) {
                                    return a.page == b.page && a.rect == b.rect;
                                }),
                    rects.end());
        detail::forEachOverlap(rects, [&](u32 a, u32 b) {
            const bool overlap = frames[a].region.rect.intersects(frames[b].region.rect);
            add(overlap ? AtlasIssueKind::Overlap : AtlasIssueKind::PaddingViolation,
                "'" + frames[a].name + "' and '" + frames[b].name + "'" +
                    (overlap ? " overlap" : " are closer than the required gap"));
            return !full();
        });
        return issues;
    });
}

} // namespace spriteryta
