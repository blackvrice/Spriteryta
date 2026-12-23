#pragma once
// 이미지 파일 ↔ RGBA8 픽셀 (Spriteryta::IO). 디코딩 · 인코딩은 Imagoryta 가 한다 — 이 헤더에는 Imagoryta 자료형이 없다.
// 읽기: PNG · JPEG · BMP (8비트가 아닌 채널은 8비트로 바꾼다). 쓰기: PNG

#include <filesystem>

#include <spriteryta/core/Pixels.hpp>

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {

[[nodiscard]] Result<PixelBuffer> loadImage(const std::filesystem::path& path);
[[nodiscard]] Result<PixelBuffer> decodeImage(std::span<const u8> bytes);
// 임시 파일에 쓴 뒤 바꿔 넣는다 — 실패해도 기존 파일이 깨지지 않는다
[[nodiscard]] Result<void> savePng(const std::filesystem::path& path, PixelView pixels);

} // namespace spriteryta
