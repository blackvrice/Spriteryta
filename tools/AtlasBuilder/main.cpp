// spriteryta — 아틀라스 패킹 · 시트 분할 · 검사 도구.
// 종료 코드: 0 성공 · 1 처리 실패 (파일 · 이미지 · 패킹) · 2 사용법 오류 · 3 검증에서 문제 발견
// 결과는 stdout, 오류는 stderr. --json 이면 stdout 은 JSON 문서 하나뿐이다.

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <locale>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>

#include <serivexa/json/Json.hpp>

#include <spriteryta/Spriteryta.hpp>
#include <spriteryta/io/AssetFile.hpp>
#include <spriteryta/io/ImageFile.hpp>

#if defined(_WIN32)
extern "C" __declspec(dllimport) int __stdcall SetConsoleOutputCP(unsigned int);
#endif

namespace fs = std::filesystem;
using namespace spriteryta;
using serivexa::Array;
using serivexa::Object;
using JsonValue = serivexa::Value;

namespace {

constexpr int kOk = 0;
constexpr int kFailed = 1;
constexpr int kUsage = 2;
constexpr int kInvalid = 3;

constexpr const char* kHelp = R"(spriteryta - sprite and texture atlas tool

usage:
  spriteryta pack <directory> [options]       pack every image into an atlas
  spriteryta split <image> [options]          cut a sprite sheet into frames
  spriteryta inspect <file> [--json]          show what an asset file contains
  spriteryta validate <file.spatlas> [options] check an atlas and its page images
  spriteryta benchmark <directory> [options]  compare packing algorithms on real images
  spriteryta version

pack options:
  --output <path>          output path without extension (default: atlas)
  --format binary|json     metadata format (default: binary)
  --max-size <n>           maximum page width and height (default: 2048)
  --max-width <n> --max-height <n>
  --max-pages <n>          fail instead of adding more pages (default: 0 = no limit)
  --padding <n>            empty pixels between sprites (default: 2)
  --border <n>             empty pixels at the page edges (default: 0)
  --extrude <n>            repeat edge pixels outwards (default: 0)
  --algorithm maxrects|shelf      (default: maxrects)
  --heuristic short-side|area|long-side   MaxRects rule (default: short-side)
  --trim | --no-trim       remove transparent edges (default: on)
  --alpha-threshold <n>    alpha up to n counts as transparent (default: 0)
  --transparent pixel|original|reject     fully transparent images (default: pixel)
  --rotate                 allow 90 degree rotation
  --pot                    power-of-two pages
  --square                 square pages
  --fixed-size             every page has the maximum size
  --no-dedupe              store identical images more than once
  --pivot center|bottom-center|top-left|<x>,<y>   normalized pivot (default: center)
  --meta <file.spmeta>     per-sprite pivots, borders and metadata

split options:
  --width <n> --height <n> | --columns <n> --rows <n> | --auto
  --margin <n> --spacing <n> --order row|column --remove-empty --exact
  --max-frames <n> --alpha-threshold <n> --merge-distance <n> (auto)
  --name <prefix> --pivot <pivot> --duration <ms>
  --output <path>          sheet path without extension (default: next to the image)
  --format binary|json
  --export <directory>     also write every frame as PNG

validate options:
  --padding <n> --border <n> --extrude <n> --max-size <n>
  --no-images              do not check the page images

common:
  --config <file.json>     options as {"max-size": 1024, "trim": false}; the command line wins
  --json                   print the result as JSON

exit codes: 0 success, 1 processing failed, 2 bad usage, 3 validation found problems
)";

struct UsageError {
    std::string message;
};

fs::path toPath(const std::string& utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }
std::string toUtf8(const fs::path& p) {
    const std::u8string s = p.generic_u8string();
    return {s.begin(), s.end()};
}

int report(const Error& e) {
    std::cerr << "spriteryta: error: " << e.describe() << '\n';
    return kFailed;
}

// 명령줄 · 설정 파일의 옵션. 이름이 틀리면 조용히 넘기지 않고 사용법 오류로 끝낸다
class Options {
public:
    Options(std::set<std::string> values, std::set<std::string> flags) : m_values(std::move(values)), m_flags(std::move(flags)) {
        m_values.insert("config");
        m_flags.insert("json");
    }

    void parse(const std::vector<std::string>& args) {
        for (usize i = 0; i < args.size(); ++i) {
            const std::string& a = args[i];
            if (!a.starts_with("--")) {
                positional.push_back(a);
                continue;
            }
            std::string key = a.substr(2);
            std::optional<std::string> inlineValue;
            if (const auto eq = key.find('='); eq != std::string::npos) {
                inlineValue = key.substr(eq + 1);
                key.resize(eq);
            }
            if (m_values.contains(key)) {
                if (!inlineValue && i + 1 >= args.size()) {
                    throw UsageError{"--" + key + " needs a value"};
                }
                m_set[key] = inlineValue ? *inlineValue : args[++i];
            } else if (m_flags.contains(key) && !inlineValue) {
                m_set[key] = "true";
            } else if (key.starts_with("no-") && m_flags.contains(key.substr(3)) && !inlineValue) {
                m_set[key.substr(3)] = "false";
            } else {
                throw UsageError{"unknown option " + a};
            }
        }
        if (const auto it = m_set.find("config"); it != m_set.end()) {
            loadConfig(it->second);
        }
    }

    [[nodiscard]] bool flag(const std::string& key, bool fallback = false) const {
        const auto it = m_set.find(key);
        return it == m_set.end() ? fallback : it->second == "true";
    }
    [[nodiscard]] std::optional<std::string> text(const std::string& key) const {
        const auto it = m_set.find(key);
        return it == m_set.end() ? std::nullopt : std::optional(it->second);
    }
    [[nodiscard]] u32 number(const std::string& key, u32 fallback, u32 max = 1u << 30) const {
        const auto t = text(key);
        if (!t) {
            return fallback;
        }
        u32 v = 0;
        const auto r = std::from_chars(t->data(), t->data() + t->size(), v);
        if (r.ec != std::errc{} || r.ptr != t->data() + t->size() || v > max) {
            throw UsageError{"--" + key + " needs an integer from 0 to " + std::to_string(max) + ", got '" + *t + "'"};
        }
        return v;
    }
    template <class T>
    [[nodiscard]] T choice(const std::string& key, T fallback, std::initializer_list<std::pair<const char*, T>> choices) const {
        const auto t = text(key);
        if (!t) {
            return fallback;
        }
        std::string names;
        for (const auto& [name, value] : choices) {
            if (*t == name) {
                return value;
            }
            names += names.empty() ? "" : ", ";
            names += name;
        }
        throw UsageError{"--" + key + " must be one of: " + names};
    }

    std::vector<std::string> positional;

private:
    void loadConfig(const std::string& file) {
        std::FILE* f = nullptr;
#if defined(_WIN32)
        (void)_wfopen_s(&f, toPath(file).c_str(), L"rb");
#else
        f = std::fopen(file.c_str(), "rb");
#endif
        if (f == nullptr) {
            throw UsageError{"cannot open the config file " + file};
        }
        std::string body(usize{1} << 20, '\0');
        body.resize(std::fread(body.data(), 1, body.size(), f));
        std::fclose(f);
        auto doc = serivexa::json::parse(body, serivexa::json::ParseOptions::jsonc());
        if (!doc || !doc->isObject()) {
            throw UsageError{"config file " + file + ": " + (doc ? "expected an object" : doc.error().describe())};
        }
        for (const auto& [key, value] : *doc->getObject()) {
            std::string v;
            if (m_flags.contains(key) && value.isBool()) {
                v = *value.getBool() ? "true" : "false";
            } else if (m_values.contains(key) && key != "config" && value.isString()) {
                v = *value.getString();
            } else if (m_values.contains(key) && value.isInteger() && value.asUInt()) {
                v = std::to_string(*value.asUInt());
            } else {
                throw UsageError{"config file " + file + ": unknown option or wrong value type for \"" + key + "\""};
            }
            m_set.try_emplace(key, v); // 명령줄이 이긴다
        }
    }

    std::set<std::string> m_values;
    std::set<std::string> m_flags;
    std::map<std::string, std::string> m_set;
};

void printJson(Object o) {
    serivexa::json::WriteOptions w;
    w.indent = 2;
    if (auto t = serivexa::json::write(JsonValue(std::move(o)), w)) {
        std::cout << *t << '\n';
    }
}

// 부동소수점 std::from_chars 는 Apple libc++ 에 없다 — 로캘에 영향받지 않는 스트림으로 읽는다. 전체가 숫자여야 한다
std::optional<f32> parseF32(std::string_view s) {
    std::istringstream in{std::string(s)};
    in.imbue(std::locale::classic());
    f32 v = 0.0f;
    in >> std::noskipws >> v;
    if (in.fail() || in.peek() != std::istringstream::traits_type::eof()) {
        return std::nullopt;
    }
    return v;
}

SpritePivot parsePivot(const Options& o) {
    const auto t = o.text("pivot");
    if (!t || *t == "center") {
        return SpritePivot::center();
    }
    if (*t == "bottom-center") {
        return SpritePivot::bottomCenter();
    }
    if (*t == "top-left") {
        return SpritePivot::topLeft();
    }
    const std::string_view text = *t;
    if (const auto comma = text.find(','); comma != std::string_view::npos) {
        const auto x = parseF32(text.substr(0, comma));
        const auto y = parseF32(text.substr(comma + 1));
        if (x && y) {
            return SpritePivot::normalized(*x, *y);
        }
    }
    throw UsageError{"--pivot must be center, bottom-center, top-left or <x>,<y>"};
}

FileEncoding parseFormat(const Options& o) {
    return o.choice("format", FileEncoding::Binary, {{"binary", FileEncoding::Binary}, {"json", FileEncoding::Json}});
}

AtlasBuildOptions packOptions(const Options& o) {
    AtlasBuildOptions b;
    const u32 size = o.number("max-size", 2048, kMaxImageDimension);
    b.maxWidth = o.number("max-width", size, kMaxImageDimension);
    b.maxHeight = o.number("max-height", size, kMaxImageDimension);
    b.maxPages = o.number("max-pages", 0);
    b.padding = o.number("padding", 2, 4096);
    b.border = o.number("border", 0, 4096);
    b.extrusion = o.number("extrude", 0, 4096);
    b.algorithm = o.choice("algorithm", PackAlgorithm::MaxRects, {{"maxrects", PackAlgorithm::MaxRects}, {"shelf", PackAlgorithm::Shelf}});
    b.heuristic = o.choice("heuristic", MaxRectsHeuristic::BestShortSideFit,
                           {{"short-side", MaxRectsHeuristic::BestShortSideFit},
                            {"area", MaxRectsHeuristic::BestAreaFit},
                            {"long-side", MaxRectsHeuristic::BestLongSideFit}});
    b.trim = o.flag("trim", true);
    b.alphaThreshold = static_cast<u8>(o.number("alpha-threshold", 0, 255));
    b.transparentPolicy = o.choice("transparent", TransparentPolicy::KeepOnePixel,
                                   {{"pixel", TransparentPolicy::KeepOnePixel},
                                    {"original", TransparentPolicy::KeepOriginal},
                                    {"reject", TransparentPolicy::Reject}});
    b.allowRotation = o.flag("rotate");
    b.powerOfTwo = o.flag("pot");
    b.square = o.flag("square");
    b.sizeMode = o.flag("fixed-size") ? AtlasSizeMode::Fixed : AtlasSizeMode::Fit;
    b.detectDuplicates = o.flag("dedupe", true);
    return b;
}
const std::set<std::string> kPackValues{"max-size", "max-width", "max-height", "max-pages", "padding", "border", "extrude",
                                        "algorithm", "heuristic", "alpha-threshold", "transparent", "pivot", "meta"};
const std::set<std::string> kPackFlags{"trim", "rotate", "pot", "square", "fixed-size", "dedupe"};

// 폴더의 모든 이미지를 이름순으로 읽는다. 이름 = 폴더 기준 상대 경로에서 확장자를 뺀 것 (구분자 '/')
Result<AtlasBuilder> loadDirectory(const Options& o, const fs::path& outputBase) {
    const fs::path root = toPath(o.positional[0]);
    std::error_code ec;
    if (!fs::is_directory(root, ec)) {
        return makeError(ErrorCode::NotFound, "not a directory", toUtf8(root));
    }
    const fs::path outputDir = fs::weakly_canonical(fs::absolute(outputBase, ec).parent_path(), ec);
    const std::string pagePrefix = toUtf8(outputBase.filename()) + "_";
    std::map<std::string, fs::path> files;
    for (auto it = fs::recursive_directory_iterator(root, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        std::string ext = toUtf8(it->path().extension());
        std::transform(ext.begin(), ext.end(), ext.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
        if (!it->is_regular_file(ec) || (ext != ".png" && ext != ".jpg" && ext != ".jpeg" && ext != ".bmp")) {
            continue;
        }
        // 지난번에 같은 폴더로 내보낸 페이지 이미지는 입력이 아니다
        const std::string stem = toUtf8(it->path().stem());
        if (!outputBase.empty() && stem.starts_with(pagePrefix) && stem.size() > pagePrefix.size() &&
            stem.find_first_not_of("0123456789", pagePrefix.size()) == std::string::npos &&
            fs::weakly_canonical(fs::absolute(it->path()).parent_path(), ec) == outputDir) {
            continue;
        }
        const std::string name = toUtf8(it->path().lexically_relative(root).replace_extension());
        if (const auto [pos, fresh] = files.emplace(name, it->path()); !fresh) {
            return makeError(ErrorCode::AlreadyExists, "two images share the sprite name '" + name + "'",
                             toUtf8(pos->second) + ", " + toUtf8(it->path()));
        }
    }
    if (ec) {
        return makeError(ErrorCode::IoError, "cannot read the directory: " + ec.message(), toUtf8(root));
    }
    if (files.empty()) {
        return makeError(ErrorCode::NotFound, "no PNG, JPEG or BMP images found", toUtf8(root));
    }
    std::map<std::string, SpriteMetadataEntry> meta;
    if (const auto file = o.text("meta")) {
        auto doc = loadMetadata(toPath(*file));
        if (!doc) {
            return doc.failure();
        }
        for (SpriteMetadataEntry& e : doc->entries) {
            if (!files.contains(e.sprite)) {
                return makeError(ErrorCode::NotFound, "metadata names a sprite that is not in the directory", e.sprite);
            }
            meta.emplace(e.sprite, std::move(e));
        }
    }
    const SpritePivot pivot = parsePivot(o);
    AtlasBuilder builder;
    for (const auto& [name, path] : files) {
        auto pixels = loadImage(path);
        if (!pixels) {
            return pixels.failure();
        }
        SpriteDescriptor d;
        d.name = name;
        d.pivot = pivot;
        if (const auto m = meta.find(name); m != meta.end()) {
            if (auto ok = applyMetadata(m->second, d); !ok) {
                return ok.failure();
            }
        }
        if (auto id = builder.addSprite(std::move(d), std::move(*pixels)); !id) {
            return id.failure();
        }
    }
    return builder;
}

Object statisticsJson(const AtlasStatistics& s) {
    Object o;
    o.set("sprites", s.spriteCount);
    o.set("unique", s.uniqueCount);
    o.set("duplicates", s.duplicateCount);
    o.set("trimmed", s.trimmedCount);
    o.set("rotated", s.rotatedCount);
    o.set("transparent", s.transparentCount);
    o.set("pages", s.pageCount);
    o.set("sourcePixels", s.sourceArea);
    o.set("contentPixels", s.contentArea);
    o.set("pagePixels", s.pageArea);
    o.set("unusedPixels", s.unusedArea());
    o.set("efficiency", s.efficiency());
    return o;
}

Array issuesJson(const std::vector<AtlasIssue>& issues) {
    Array a;
    for (const AtlasIssue& i : issues) {
        Object o;
        o.set("kind", atlasIssueName(i.kind));
        o.set("message", i.message);
        a.push_back(std::move(o));
    }
    return a;
}

std::string percent(f64 v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f%%", v * 100.0);
    return buf;
}

int runPack(const std::vector<std::string>& args) {
    auto values = kPackValues;
    values.insert({"output", "format"});
    Options o(std::move(values), kPackFlags);
    o.parse(args);
    if (o.positional.size() != 1) {
        throw UsageError{"pack needs exactly one directory"};
    }
    const AtlasBuildOptions build = packOptions(o);
    const FileEncoding encoding = parseFormat(o);
    const fs::path base = toPath(o.text("output").value_or("atlas"));
    if (!base.has_filename()) {
        throw UsageError{"--output needs a file name without extension"};
    }
    auto builder = loadDirectory(o, base);
    if (!builder) {
        return report(builder.error());
    }
    auto r = builder->build(build);
    if (!r) {
        return report(r.error());
    }
    AtlasValidateOptions v;
    v.padding = build.padding;
    v.border = build.border;
    v.extrusion = build.extrusion;
    v.maxWidth = build.maxWidth;
    v.maxHeight = build.maxHeight;
    const auto issues = validateAtlas(r->atlas, v);
    if (!issues || !issues->empty()) {
        return report(issues ? Error{ErrorCode::ValidationFailed, "internal error: " + issues->front().message, {}} : issues.error());
    }
    if (base.has_parent_path()) {
        std::error_code ec;
        fs::create_directories(base.parent_path(), ec);
        if (ec) {
            return report({ErrorCode::IoError, "cannot create the output directory: " + ec.message(), toUtf8(base.parent_path())});
        }
    }
    std::vector<std::string> names;
    for (usize i = 0; i < r->images.size(); ++i) {
        names.push_back(toUtf8(base.filename()) + "_" + std::to_string(i) + ".png");
        if (auto ok = savePng(base.parent_path() / toPath(names.back()), r->images[i].view()); !ok) {
            return report(ok.error());
        }
    }
    if (auto ok = r->atlas.setPageImageNames(names); !ok) {
        return report(ok.error());
    }
    fs::path meta = base;
    meta += ".spatlas";
    if (auto ok = saveAtlas(meta, r->atlas, encoding); !ok) {
        return report(ok.error());
    }
    const AtlasStatistics& s = r->statistics;
    if (o.flag("json")) {
        Object out;
        out.set("atlas", toUtf8(meta));
        Array pages;
        for (usize i = 0; i < names.size(); ++i) {
            Object p;
            p.set("image", names[i]);
            p.set("width", r->atlas.pages()[i].size.width);
            p.set("height", r->atlas.pages()[i].size.height);
            pages.push_back(std::move(p));
        }
        out.set("pages", std::move(pages));
        out.set("statistics", statisticsJson(s));
        printJson(std::move(out));
        return kOk;
    }
    std::cout << "packed " << s.spriteCount << " sprites (" << s.uniqueCount << " unique, " << s.duplicateCount << " duplicates, "
              << s.trimmedCount << " trimmed, " << s.rotatedCount << " rotated) into " << s.pageCount << " page(s)\n";
    for (usize i = 0; i < names.size(); ++i) {
        std::cout << "  " << names[i] << "  " << r->atlas.pages()[i].size.width << "x" << r->atlas.pages()[i].size.height << '\n';
    }
    std::cout << "space used " << percent(s.efficiency()) << " (" << s.unusedArea() << " pixels unused)\n"
              << "wrote " << toUtf8(meta) << '\n';
    return kOk;
}

int runSplit(const std::vector<std::string>& args) {
    Options o({"width", "height", "columns", "rows", "margin", "spacing", "order", "max-frames", "alpha-threshold", "merge-distance",
               "name", "pivot", "duration", "output", "format", "export"},
              {"auto", "remove-empty", "exact"});
    o.parse(args);
    if (o.positional.size() != 1) {
        throw UsageError{"split needs exactly one image"};
    }
    const bool bySize = o.text("width") || o.text("height");
    const bool byCount = o.text("columns") || o.text("rows");
    if (int{bySize} + int{byCount} + int{o.flag("auto")} != 1) {
        throw UsageError{"choose one of --width/--height, --columns/--rows or --auto"};
    }
    SheetFrameOptions frame;
    frame.namePrefix = o.text("name").value_or(toUtf8(toPath(o.positional[0]).stem()) + "_");
    frame.pivot = parsePivot(o);
    frame.durationMs = o.number("duration", 0);
    const SheetOrder order = o.choice("order", SheetOrder::RowMajor, {{"row", SheetOrder::RowMajor}, {"column", SheetOrder::ColumnMajor}});
    const u8 threshold = static_cast<u8>(o.number("alpha-threshold", 0, 255));
    const FileEncoding encoding = parseFormat(o);

    GridSplitOptions g;
    g.frameSize = {o.number("width", 0), o.number("height", 0)};
    g.margin = SpritePadding::all(o.number("margin", 0));
    g.spacingX = g.spacingY = o.number("spacing", 0);
    g.order = order;
    g.maxFrames = o.number("max-frames", 0);
    g.emptyFrames = o.flag("remove-empty") ? EmptyFramePolicy::Remove : EmptyFramePolicy::Keep;
    g.alphaThreshold = threshold;
    g.requireExactFit = o.flag("exact");
    g.frame = frame;
    AutoSplitOptions a;
    a.alphaThreshold = threshold;
    a.mergeDistance = o.number("merge-distance", 0);
    a.order = order;
    a.maxFrames = o.number("max-frames", a.maxFrames);
    a.frame = frame;
    const u32 columns = o.number("columns", 0);
    const u32 rows = o.number("rows", 0);

    const fs::path imagePath = toPath(o.positional[0]);
    auto image = loadImage(imagePath);
    if (!image) {
        return report(image.error());
    }
    auto sheet = o.flag("auto") ? splitByTransparency(image->view(), a)
                 : byCount      ? splitGridByCount(image->view(), columns, rows, g)
                                : splitGrid(image->view(), g);
    if (!sheet) {
        return report(sheet.error());
    }
    fs::path out = o.text("output") ? toPath(*o.text("output")) : fs::path(imagePath).replace_extension();
    out += ".spsheet";
    std::error_code ec;
    if (out.has_parent_path()) {
        fs::create_directories(out.parent_path(), ec);
    }
    // 시트 파일이 있는 폴더에서 본 이미지 경로
    const fs::path relative = fs::absolute(imagePath, ec).lexically_relative(fs::absolute(out, ec).parent_path());
    sheet->setImageName(toUtf8(relative.empty() ? fs::absolute(imagePath, ec) : relative));
    if (auto ok = saveSheet(out, *sheet, encoding); !ok) {
        return report(ok.error());
    }
    if (const auto dir = o.text("export")) {
        const fs::path folder = toPath(*dir);
        fs::create_directories(folder, ec);
        for (const SpriteFrame& f : sheet->frames()) {
            const auto pixels = image->view().subView(f.region.rect);
            if (!pixels) {
                return report(pixels.error());
            }
            if (auto ok = savePng(folder / toPath(f.name + ".png"), *pixels); !ok) {
                return report(ok.error());
            }
        }
    }
    if (o.flag("json")) {
        Object j;
        j.set("sheet", toUtf8(out));
        j.set("frames", sheet->frames().size());
        printJson(std::move(j));
    } else {
        std::cout << "split " << toUtf8(imagePath) << " into " << sheet->frames().size() << " frames\nwrote " << toUtf8(out) << '\n';
    }
    return kOk;
}

int runInspect(const std::vector<std::string>& args) {
    Options o({}, {});
    o.parse(args);
    if (o.positional.size() != 1) {
        throw UsageError{"inspect needs exactly one file"};
    }
    const fs::path path = toPath(o.positional[0]);
    const auto kind = probeAssetFile(path);
    if (!kind) {
        return report(kind.error());
    }
    Object j;
    j.set("kind", assetKindName(*kind));
    std::string text = "kind: " + std::string(assetKindName(*kind)) + "\n";
    const auto rect = [](const RectU& r) {
        return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.width) + "x" + std::to_string(r.height);
    };
    const auto addFrames = [&](std::span<const SpriteFrame> frames) {
        Array a;
        text += "sprites: " + std::to_string(frames.size()) + "\n";
        for (const SpriteFrame& f : frames) {
            text += "  " + f.name + "  page " + std::to_string(f.region.page) + "  at " + rect(f.region.rect) +
                    (f.region.rotated ? "  rotated" : "") + "  original " + std::to_string(f.originalSize.width) + "x" +
                    std::to_string(f.originalSize.height) + "  offset " + std::to_string(f.sourceRect.x) + "," +
                    std::to_string(f.sourceRect.y) + "\n";
            Object fo;
            fo.set("name", f.name);
            fo.set("page", f.region.page);
            fo.set("rect", Array{f.region.rect.x, f.region.rect.y, f.region.rect.width, f.region.rect.height});
            fo.set("rotated", f.region.rotated);
            fo.set("original", Array{f.originalSize.width, f.originalSize.height});
            fo.set("offset", Array{f.sourceRect.x, f.sourceRect.y});
            fo.set("pivotPixels", Array{f.pivotPixels().x, f.pivotPixels().y});
            a.push_back(std::move(fo));
        }
        j.set("sprites", std::move(a));
    };
    if (*kind == AssetKind::Atlas) {
        const auto atlas = loadAtlas(path);
        if (!atlas) {
            return report(atlas.error());
        }
        Array pages;
        for (const AtlasPage& p : atlas->pages()) {
            text += "page: " + p.imageName + "  " + std::to_string(p.size.width) + "x" + std::to_string(p.size.height) + "\n";
            Object po;
            po.set("image", p.imageName);
            po.set("size", Array{p.size.width, p.size.height});
            pages.push_back(std::move(po));
        }
        j.set("pages", std::move(pages));
        addFrames(atlas->frames());
    } else if (*kind == AssetKind::Sheet) {
        const auto sheet = loadSheet(path);
        if (!sheet) {
            return report(sheet.error());
        }
        text += "image: " + sheet->imageName() + "\n";
        j.set("image", sheet->imageName());
        addFrames(sheet->frames());
    } else if (*kind == AssetKind::ClipSet) {
        const auto clips = loadClips(path);
        if (!clips) {
            return report(clips.error());
        }
        Array a;
        const auto add = [&](const std::string& name, u32 directions, const SpriteClip& c) {
            text += "clip: " + name + "  " + std::to_string(directions) + " direction(s)  " + std::to_string(c.frames().size()) +
                    " frames  " + std::to_string(c.duration()) + "/" + std::to_string(c.ticksPerSecond()) + " s  " +
                    std::to_string(c.events().size()) + " events\n";
            Object co;
            co.set("name", name);
            co.set("directions", directions);
            co.set("frames", c.frames().size());
            co.set("ticks", c.duration());
            co.set("ticksPerSecond", c.ticksPerSecond());
            co.set("events", c.events().size());
            a.push_back(std::move(co));
        };
        for (const SpriteClip& c : clips->clips) {
            add(c.name(), 1, c);
        }
        for (const DirectionalClip& d : clips->directional) {
            add(d.name(), d.directionCount(), d.clipFor(0));
        }
        j.set("clips", std::move(a));
    } else {
        const auto meta = loadMetadata(path);
        if (!meta) {
            return report(meta.error());
        }
        text += "entries: " + std::to_string(meta->entries.size()) + "\n";
        j.set("entries", meta->entries.size());
    }
    if (o.flag("json")) {
        printJson(std::move(j));
    } else {
        std::cout << text;
    }
    return kOk;
}

int runValidate(const std::vector<std::string>& args) {
    Options o({"padding", "border", "extrude", "max-size"}, {"images"});
    o.parse(args);
    if (o.positional.size() != 1) {
        throw UsageError{"validate needs exactly one .spatlas file"};
    }
    AtlasValidateOptions v;
    v.padding = o.number("padding", 0, 4096);
    v.border = o.number("border", 0, 4096);
    v.extrusion = o.number("extrude", 0, 4096);
    v.maxWidth = v.maxHeight = o.number("max-size", kMaxImageDimension, kMaxImageDimension);
    const fs::path path = toPath(o.positional[0]);
    const auto atlas = loadAtlas(path);
    if (!atlas) {
        // 읽을 수 없는 아틀라스는 검증 실패다. 파일이 없거나 읽지 못한 것은 처리 실패로 둔다
        const ErrorCode c = atlas.error().code;
        const int code = report(atlas.error());
        return c == ErrorCode::NotFound || c == ErrorCode::IoError || c == ErrorCode::PermissionDenied ? code : kInvalid;
    }
    std::vector<PixelBuffer> images;
    std::vector<PixelView> views;
    if (o.flag("images", true)) {
        for (const AtlasPage& p : atlas->pages()) {
            auto image = loadImage(path.parent_path() / toPath(p.imageName));
            if (!image) {
                return report(image.error());
            }
            images.push_back(std::move(*image));
        }
        for (const PixelBuffer& b : images) {
            views.push_back(b.view());
        }
        v.images = views;
    }
    const auto issues = validateAtlas(*atlas, v);
    if (!issues) {
        return report(issues.error());
    }
    if (o.flag("json")) {
        Object j;
        j.set("valid", issues->empty());
        j.set("issues", issuesJson(*issues));
        printJson(std::move(j));
    } else {
        for (const AtlasIssue& i : *issues) {
            std::cout << atlasIssueName(i.kind) << ": " << i.message << '\n';
        }
        std::cout << (issues->empty() ? "valid: " : "invalid: ") << atlas->frames().size() << " sprites, " << atlas->pages().size()
                  << " page(s), " << issues->size() << " issue(s)\n";
    }
    return issues->empty() ? kOk : kInvalid;
}

int runBenchmark(const std::vector<std::string>& args) {
    auto values = kPackValues;
    values.insert("iterations");
    Options o(std::move(values), kPackFlags);
    o.parse(args);
    if (o.positional.size() != 1) {
        throw UsageError{"benchmark needs exactly one directory"};
    }
    AtlasBuildOptions b = packOptions(o);
    const u32 iterations = std::max(1u, o.number("iterations", 3, 1000));
    auto builder = loadDirectory(o, {});
    if (!builder) {
        return report(builder.error());
    }
    Array results;
    if (!o.flag("json")) {
        std::cout << builder->spriteCount() << " sprites, best of " << iterations << " runs (image loading excluded)\n";
    }
    using Setting = std::tuple<const char*, PackAlgorithm, MaxRectsHeuristic>;
    for (const auto& [name, algorithm, heuristic] :
         {Setting{"shelf", PackAlgorithm::Shelf, {}}, Setting{"maxrects short-side", PackAlgorithm::MaxRects, MaxRectsHeuristic::BestShortSideFit},
          Setting{"maxrects area", PackAlgorithm::MaxRects, MaxRectsHeuristic::BestAreaFit},
          Setting{"maxrects long-side", PackAlgorithm::MaxRects, MaxRectsHeuristic::BestLongSideFit}}) {
        b.algorithm = algorithm;
        b.heuristic = heuristic;
        f64 best = 1e300;
        AtlasStatistics stats;
        for (u32 i = 0; i < iterations; ++i) {
            const auto t0 = std::chrono::steady_clock::now();
            const auto r = builder->build(b);
            const f64 ms = std::chrono::duration<f64, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (!r) {
                return report(r.error());
            }
            best = std::min(best, ms);
            stats = r->statistics;
        }
        if (o.flag("json")) {
            Object j;
            j.set("algorithm", name);
            j.set("milliseconds", best);
            j.set("statistics", statisticsJson(stats));
            results.push_back(std::move(j));
        } else {
            std::printf("  %-20s %10.3f ms  %3u page(s)  %s used\n", name, best, stats.pageCount, percent(stats.efficiency()).c_str());
        }
    }
    if (o.flag("json")) {
        Object j;
        j.set("results", std::move(results));
        printJson(std::move(j));
    }
    return kOk;
}

int run(const std::vector<std::string>& args) {
    try {
        if (args.empty()) {
            std::cerr << kHelp;
            return kUsage;
        }
        const std::string& command = args[0];
        const std::vector<std::string> rest(args.begin() + 1, args.end());
        if (command == "help" || command == "--help" || command == "-h" ||
            std::any_of(rest.begin(), rest.end(), [](const std::string& a) { return a == "--help" || a == "-h"; })) {
            std::cout << kHelp;
            return kOk;
        }
        if (command == "version" || command == "--version") {
            std::cout << "spriteryta " << libraryVersionString() << '\n';
            return kOk;
        }
        if (command == "pack") {
            return runPack(rest);
        }
        if (command == "split") {
            return runSplit(rest);
        }
        if (command == "inspect") {
            return runInspect(rest);
        }
        if (command == "validate") {
            return runValidate(rest);
        }
        if (command == "benchmark") {
            return runBenchmark(rest);
        }
        throw UsageError{"unknown command '" + command + "'"};
    } catch (const UsageError& e) {
        std::cerr << "spriteryta: " << e.message << "\nrun 'spriteryta help' for usage\n";
        return kUsage;
    } catch (const std::exception& e) {
        std::cerr << "spriteryta: error: " << e.what() << '\n';
        return kFailed;
    }
}

} // namespace

#if defined(_WIN32)
int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(65001);
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) {
        const std::u8string s = fs::path(argv[i]).u8string();
        args.emplace_back(s.begin(), s.end());
    }
    return run(args);
}
#else
int main(int argc, char** argv) { return run({argv + 1, argv + argc}); }
#endif
