#pragma once
// 여러 스프라이트를 페이지 이미지와 메타데이터로 합친다.
//
//   AtlasBuilder builder;
//   builder.addSprite({.name = "unit/walk_0"}, pixels.view());
//   auto result = builder.build({.padding = 2, .trim = true});
//
// 결정론: 스프라이트를 이름의 바이트 순서로 처리하므로 추가한 순서 · 파일 열거 순서가 결과에 영향을 주지 않는다.

#include <unordered_set>

#include <spriteryta/atlas/TextureAtlas.hpp>
#include <spriteryta/core/Pixels.hpp>
#include <spriteryta/packing/Packer.hpp>
#include <spriteryta/sheet/SpriteSheet.hpp>
#include <spriteryta/sprite/Trim.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

enum class AtlasSizeMode : u8 {
    Fit = 0,   // 들어가는 작은 크기를 찾는다 (가변 크기)
    Fixed = 1, // 모든 페이지가 maxWidth × maxHeight
};

struct AtlasBuildOptions {
    u32 maxWidth = 2048;
    u32 maxHeight = 2048;
    AtlasSizeMode sizeMode = AtlasSizeMode::Fit;
    bool powerOfTwo = false;      // 각 변을 2의 거듭제곱으로 (최대 크기는 내림)
    bool square = false;          // 정사각형 페이지
    u32 maxPages = 0;             // 0 = 제한 없음. 넘으면 OutOfRange
    u32 padding = 2;              // 스프라이트 사이의 빈 픽셀 (extrusion 바깥에서 잰다)
    u32 border = 0;               // 페이지 가장자리와 스프라이트 사이의 빈 픽셀
    u32 extrusion = 0;            // 가장자리 픽셀을 바깥으로 늘려 복사할 픽셀 수 (텍스처 번짐 방지)
    bool trim = true;
    u8 alphaThreshold = 0;        // 이 값 이하의 알파는 투명으로 본다. 0 이 아니면 희미한 가장자리가 잘린다
    TransparentPolicy transparentPolicy = TransparentPolicy::KeepOnePixel;
    bool detectDuplicates = true; // 저장할 픽셀이 완전히 같으면 한 번만 저장한다
    bool allowRotation = false;
    PackAlgorithm algorithm = PackAlgorithm::MaxRects;
    MaxRectsHeuristic heuristic = MaxRectsHeuristic::BestShortSideFit;
    const IPacker* customPacker = nullptr; // 주면 algorithm · heuristic 대신 쓴다. build 동안 살아 있어야 한다
};

struct AtlasStatistics {
    u32 spriteCount = 0;
    u32 uniqueCount = 0;       // 실제로 저장한 이미지 수
    u32 duplicateCount = 0;
    u32 rotatedCount = 0;      // 돌려서 저장한 이미지 수
    u32 trimmedCount = 0;
    u32 transparentCount = 0;  // 완전히 투명한 스프라이트 수
    u32 pageCount = 0;
    u64 sourceArea = 0;        // 원본 픽셀 수의 합
    u64 contentArea = 0;       // 저장한 내용의 픽셀 수 (여백 · extrusion 제외, 중복은 한 번)
    u64 pageArea = 0;
    [[nodiscard]] u64 unusedArea() const noexcept { return pageArea - contentArea; }
    [[nodiscard]] f64 efficiency() const noexcept {
        return pageArea == 0 ? 0.0 : static_cast<f64>(contentArea) / static_cast<f64>(pageArea);
    }
    friend bool operator==(const AtlasStatistics&, const AtlasStatistics&) = default;
};

struct AtlasBuildResult {
    TextureAtlas atlas;             // 프레임은 이름순
    std::vector<PixelBuffer> images; // atlas.pages() 와 같은 순서
    AtlasStatistics statistics;
};

class AtlasBuilder {
public:
    // 픽셀을 복사해 보관한다. 이름 · id 중복은 AlreadyExists
    [[nodiscard]] Result<SpriteId> addSprite(SpriteDescriptor descriptor, PixelView pixels);
    [[nodiscard]] Result<SpriteId> addSprite(SpriteDescriptor descriptor, PixelBuffer pixels);
    // 시트의 모든 프레임을 이미지에서 잘라 추가한다. 이름 앞에 namePrefix 를 붙인다
    // (namePrefix 가 있으면 id 는 새 이름에서 만든다). 하나라도 실패하면 아무것도 추가하지 않는다
    [[nodiscard]] Result<void> addSheet(const SpriteSheet& sheet, PixelView image, std::string_view namePrefix = {});
    [[nodiscard]] usize spriteCount() const noexcept { return m_sprites.size(); }
    void clear() noexcept {
        m_sprites.clear();
        m_names.clear();
    }

    // 빌더를 바꾸지 않으므로 옵션을 바꿔 여러 번 부를 수 있다
    [[nodiscard]] Result<AtlasBuildResult> build(const AtlasBuildOptions& options = {}) const;

private:
    struct Entry {
        SpriteDescriptor descriptor;
        PixelBuffer pixels;
    };
    std::vector<Entry> m_sprites;            // 추가한 순서 (build 가 이름순으로 본다)
    std::unordered_set<std::string> m_names; // 중복 확인용 — 순회하지 않는다
};

// 아틀라스에서 스프라이트를 꺼내 원본 크기로 되돌린다 (회전 · Trim 복원). Trim 으로 지운 곳은 (0, 0, 0, 0) 이 된다
[[nodiscard]] Result<PixelBuffer> extractSprite(const SpriteFrame& frame, PixelView page);

} // namespace spriteryta
