#pragma once
// 사각형 패킹 인터페이스와 내장 알고리즘 (Shelf · MaxRects). 픽셀 · 이름을 모르고 크기만 다룬다.
//
// 결정론: 같은 요청이면 같은 결과를 낸다. 같은 크기의 항목은 입력 번호 순서로 처리한다.
// 여백은 호출자가 항목 크기에 더해서 준다 (AtlasBuilder 가 그렇게 한다).

#include <memory>
#include <span>
#include <vector>

#include <spriteryta/core/Base.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

struct PackRequest {
    std::span<const SizeU> items{};
    SizeU bin{};                       // 페이지 하나의 크기
    u32 maxPages = 0;                  // 0 = 제한 없음
    bool allowRotation = false;
    bool stopAtFirstFailure = false;   // 하나라도 놓지 못하면 바로 끝낸다 (크기 탐색용). 결과는 unplaced > 0
};

struct PackPlacement {
    bool placed = false;
    bool rotated = false;              // true 면 차지하는 크기가 (height, width)
    u32 page = 0;
    u32 x = 0;
    u32 y = 0;
    friend bool operator==(const PackPlacement&, const PackPlacement&) = default;
};

struct PackResult {
    std::vector<PackPlacement> placements; // items 와 같은 순서 · 개수
    u32 pageCount = 0;
    u32 unplaced = 0;                      // 놓지 못한 항목 수 (너무 크거나 maxPages 초과)
    friend bool operator==(const PackResult&, const PackResult&) = default;
};

// 직접 만든 알고리즘은 이것을 상속해 AtlasBuildOptions::customPacker 로 준다. pack 은 상태를 바꾸지 않아야 한다.
class IPacker {
public:
    virtual ~IPacker() = default;
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    // 크기 0 인 항목 · bin 은 InvalidArgument
    [[nodiscard]] virtual Result<PackResult> pack(const PackRequest& request) const = 0;
};

enum class PackAlgorithm : u8 { Shelf = 0, MaxRects = 1 };
enum class MaxRectsHeuristic : u8 { BestShortSideFit = 0, BestAreaFit = 1, BestLongSideFit = 2 };

// 높이가 큰 항목부터 선반에 채운다. 빠르지만 크기가 다양하면 낭비가 많다.
class ShelfPacker final : public IPacker {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "shelf"; }
    [[nodiscard]] Result<PackResult> pack(const PackRequest& request) const override;
};

// 남은 공간을 최대 직사각형 목록으로 관리한다.
class MaxRectsPacker final : public IPacker {
public:
    explicit MaxRectsPacker(MaxRectsHeuristic heuristic = MaxRectsHeuristic::BestShortSideFit) noexcept
        : m_heuristic(heuristic) {}
    [[nodiscard]] std::string_view name() const noexcept override;
    [[nodiscard]] Result<PackResult> pack(const PackRequest& request) const override;

private:
    MaxRectsHeuristic m_heuristic;
};

// 결과 검사: 개수 · 페이지 번호 · 경계 · 겹침 · 회전 허용 여부 · unplaced 집계. 문제가 있으면 ValidationFailed
[[nodiscard]] Result<void> validatePacking(const PackRequest& request, const PackResult& result);

} // namespace spriteryta
