#include <axiontela/io/FileIo.hpp>
#include <imagoryta/Imagoryta.hpp>

#include <spriteryta/adapters/AxiontelaAdapter.hpp>
#include <spriteryta/io/AssetFile.hpp>
#include <spriteryta/io/ImageFile.hpp>

#include "core/Internal.hpp"

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {
namespace {

namespace img = imagoryta;

constexpr u64 kMaxAssetBytes = u64{1} << 30; // 메타데이터 파일 하나의 한계 (1 GiB)

img::DecodeOptions decodeOptions() {
    img::DecodeOptions o;
    o.targetFormat = img::PixelFormat::RGBA8;
    o.limits.maxWidth = kMaxImageDimension;
    o.limits.maxHeight = kMaxImageDimension;
    return o;
}

Result<PixelBuffer> toPixels(img::Result<img::Image>&& image) {
    if (!image) {
        return fromAxiontela(image.error());
    }
    const auto v = image->constView();
    const auto view = PixelView::wrap(reinterpret_cast<const u8*>(v.data()), v.spanBytes(), {v.width(), v.height()}, v.rowStride());
    if (!view) {
        return view.failure();
    }
    return PixelBuffer::copyOf(*view);
}

Result<std::string> readAll(const std::filesystem::path& path) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) {
        return makeError(ec == std::errc::no_such_file_or_directory ? ErrorCode::NotFound : ErrorCode::IoError, ec.message(),
                         axiontela::io::displayPath(path));
    }
    if (size > kMaxAssetBytes) {
        return makeError(ErrorCode::OutOfRange, "file is too large", axiontela::io::displayPath(path));
    }
    auto text = axiontela::io::readFile(path);
    if (!text) {
        return fromAxiontela(text.error());
    }
    return std::move(*text);
}

std::span<const u8> asBytes(const std::string& s) { return {reinterpret_cast<const u8*>(s.data()), s.size()}; }

// 오류에 파일 경로를 붙인다
template <class T>
Result<T> located(Result<T>&& r, const std::filesystem::path& path) {
    if (r) {
        return std::move(r);
    }
    Error e = r.error();
    const std::string where = axiontela::io::displayPath(path);
    e.context = e.context.empty() || e.context == where ? where : where + ": " + e.context;
    return Failure{std::move(e)};
}

template <class T, class FromBinary, class FromJson>
Result<T> loadAsset(const std::filesystem::path& path, FromBinary fromBinary, FromJson fromJson) {
    return detail::guarded([&]() -> Result<T> {
        auto data = readAll(path);
        if (!data) {
            return located(Result<T>(data.failure()), path);
        }
        const bool binary = data->size() >= 4 && data->compare(0, 4, "SPRY") == 0;
        return located(binary ? fromBinary(asBytes(*data)) : fromJson(*data), path);
    });
}

Result<void> writeAll(const std::filesystem::path& path, std::string_view bytes) {
    if (auto r = axiontela::io::writeFileAtomic(path, bytes); !r) {
        return fromAxiontela(r.error());
    }
    return {};
}

template <class T, class ToBinary, class ToJson>
Result<void> saveAsset(const std::filesystem::path& path, const T& asset, FileEncoding encoding, ToBinary toBinary, ToJson toJson) {
    return detail::guarded([&]() -> Result<void> {
        if (encoding == FileEncoding::Json) {
            auto text = toJson(asset);
            return text ? writeAll(path, *text) : located(Result<void>(text.failure()), path);
        }
        auto bytes = toBinary(asset);
        return bytes ? writeAll(path, {reinterpret_cast<const char*>(bytes->data()), bytes->size()})
                     : located(Result<void>(bytes.failure()), path);
    });
}

} // namespace

Result<PixelBuffer> loadImage(const std::filesystem::path& path) {
    return detail::guarded([&] { return located(toPixels(img::loadImage(path, decodeOptions())), path); });
}

Result<PixelBuffer> decodeImage(std::span<const u8> bytes) {
    return detail::guarded([&] { return toPixels(img::decodeImage(std::as_bytes(bytes), decodeOptions())); });
}

Result<void> savePng(const std::filesystem::path& path, PixelView pixels) {
    if (pixels.empty()) {
        return makeError(ErrorCode::InvalidArgument, "image is empty");
    }
    return detail::guarded([&]() -> Result<void> {
        img::ImageDescriptor desc;
        desc.width = pixels.width();
        desc.height = pixels.height();
        desc.format = img::PixelFormat::RGBA8;
        desc.alphaMode = img::AlphaMode::Straight;
        const usize bytes = usize{pixels.height() - 1} * pixels.rowStride() + usize{pixels.width()} * kBytesPerPixel;
        auto view = img::ConstImageView::wrap(pixels.pixel(0, 0), bytes, desc, pixels.rowStride());
        if (!view) {
            return fromAxiontela(view.error());
        }
        if (auto r = img::saveImage(path, *view, {}, img::ImageFileFormat::PNG); !r) {
            return located(Result<void>(fromAxiontela(r.error())), path);
        }
        return {};
    });
}

Result<AssetKind> probeAssetFile(const std::filesystem::path& path) {
    return loadAsset<AssetKind>(
        path,
        [](std::span<const u8> b) -> Result<AssetKind> {
            const auto kind = detectBinaryKind(b);
            return kind ? Result<AssetKind>(*kind) : makeError(ErrorCode::ParseError, "unknown binary asset kind");
        },
        [](const std::string& t) { return detectJsonKind(t); });
}

Result<TextureAtlas> loadAtlas(const std::filesystem::path& path) {
    return loadAsset<TextureAtlas>(path, decodeAtlas, atlasFromJson);
}
Result<SpriteSheet> loadSheet(const std::filesystem::path& path) { return loadAsset<SpriteSheet>(path, decodeSheet, sheetFromJson); }
Result<SpriteClipSet> loadClips(const std::filesystem::path& path) {
    return loadAsset<SpriteClipSet>(path, decodeClips, clipsFromJson);
}
Result<SpriteMetadataDocument> loadMetadata(const std::filesystem::path& path) {
    return loadAsset<SpriteMetadataDocument>(path, decodeMetadata, metadataFromJson);
}
Result<void> saveAtlas(const std::filesystem::path& path, const TextureAtlas& atlas, FileEncoding encoding) {
    return saveAsset(path, atlas, encoding, encodeAtlas, atlasToJson);
}
Result<void> saveSheet(const std::filesystem::path& path, const SpriteSheet& sheet, FileEncoding encoding) {
    return saveAsset(path, sheet, encoding, encodeSheet, sheetToJson);
}
Result<void> saveClips(const std::filesystem::path& path, const SpriteClipSet& clips, FileEncoding encoding) {
    return saveAsset(path, clips, encoding, encodeClips, clipsToJson);
}
Result<void> saveMetadata(const std::filesystem::path& path, const SpriteMetadataDocument& document, FileEncoding encoding) {
    return saveAsset(path, document, encoding, encodeMetadata, metadataToJson);
}

} // namespace spriteryta
