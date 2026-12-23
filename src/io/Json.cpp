#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>

#include <serivexa/json/Json.hpp>

#include <spriteryta/adapters/AxiontelaAdapter.hpp>
#include <spriteryta/io/Json.hpp>

#include "core/Internal.hpp"

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {
namespace {

using serivexa::Array;
using serivexa::Object;
using serivexa::Value;

constexpr u32 kJsonVersion = 1;

std::string_view formatName(AssetKind kind) {
    switch (kind) {
    case AssetKind::Atlas: return "spriteryta.atlas";
    case AssetKind::Sheet: return "spriteryta.sheet";
    case AssetKind::ClipSet: return "spriteryta.clips";
    case AssetKind::Metadata: return "spriteryta.metadata";
    }
    return "";
}

// --- 쓰기 -------------------------------------------------------------------------------
Value rectValue(const RectU& r) { return Array{r.x, r.y, r.width, r.height}; }
Value sizeValue(SizeU s) { return Array{s.width, s.height}; }
Value borderValue(const SpriteBorder& b) { return Array{b.left, b.top, b.right, b.bottom}; }
Value pivotValue(const SpritePivot& p) {
    Object o;
    o.set("unit", p.unit == SpritePivot::Unit::Pixel ? "pixel" : "normalized");
    o.set("x", p.x);
    o.set("y", p.y);
    return o;
}
// 64비트 id 는 JSON 숫자로 쓰면 많은 도구에서 정밀도를 잃으므로 16진 문자열로 쓴다
Value idValue(SpriteId id) {
    std::array<char, 16> buf{};
    const auto end = std::to_chars(buf.data(), buf.data() + buf.size(), id.value, 16).ptr;
    const std::string digits(buf.data(), end);
    return "0x" + std::string(16 - digits.size(), '0') + digits;
}
// 실수는 {"float": n} 으로 감싼다 — 3.0 이 정수 3 으로 읽혀 자료형이 바뀌지 않게
Value metadataValue(const SpriteMetadata& m) {
    Object o;
    for (const SpriteMetadata::Entry& e : m.entries()) {
        if (const bool* b = std::get_if<bool>(&e.value)) {
            o.set(e.key, *b);
        } else if (const i64* i = std::get_if<i64>(&e.value)) {
            o.set(e.key, *i);
        } else if (const f64* d = std::get_if<f64>(&e.value)) {
            Object f;
            f.set("float", *d);
            o.set(e.key, std::move(f));
        } else {
            o.set(e.key, std::get<std::string>(e.value));
        }
    }
    return o;
}

Value frameValue(const SpriteFrame& f, bool sheet) {
    Object o;
    o.set("name", f.name);
    if (f.id != SpriteId::fromName(f.name)) {
        o.set("id", idValue(f.id));
    }
    if (!sheet) {
        o.set("page", f.region.page);
    }
    o.set("position", Array{f.region.rect.x, f.region.rect.y});
    o.set("source", rectValue(f.sourceRect));
    o.set("original", sizeValue(f.originalSize));
    if (f.region.rotated) {
        o.set("rotated", true);
    }
    o.set("pivot", pivotValue(f.pivot));
    if (!f.border.none()) {
        o.set("border", borderValue(f.border));
    }
    if (f.durationMs != 0) {
        o.set("durationMs", f.durationMs);
    }
    if (!f.metadata.empty()) {
        o.set("metadata", metadataValue(f.metadata));
    }
    return o;
}

constexpr std::array<std::string_view, 4> kModes{"once", "loop", "pingpong", "reverse"};

Value clipValue(const SpriteClip& c) {
    Object o;
    o.set("name", c.name());
    o.set("mode", kModes[static_cast<usize>(c.mode())]);
    if (c.repeatCount() == kRepeatForever) {
        o.set("repeat", "forever");
    } else if (c.repeatCount() != 0) {
        o.set("repeat", c.repeatCount());
    }
    o.set("ticksPerSecond", c.ticksPerSecond());
    Array frames;
    for (const SpriteAnimationFrame& f : c.frames()) {
        Object fo;
        fo.set("sprite", idValue(f.sprite));
        fo.set("duration", f.duration);
        frames.push_back(std::move(fo));
    }
    o.set("frames", std::move(frames));
    if (!c.events().empty()) {
        Array events;
        for (const SpriteAnimationEvent& e : c.events()) {
            Object eo;
            eo.set("name", e.name);
            eo.set("frame", e.frame);
            if (e.offset != 0) {
                eo.set("offset", e.offset);
            }
            if (e.intValue != 0) {
                eo.set("int", e.intValue);
            }
            if (e.floatValue != 0.0 || std::signbit(e.floatValue)) {
                eo.set("float", e.floatValue);
            }
            if (!e.text.empty()) {
                eo.set("text", e.text);
            }
            events.push_back(std::move(eo));
        }
        o.set("events", std::move(events));
    }
    return o;
}

Object document(AssetKind kind) {
    Object o;
    o.set("format", formatName(kind));
    o.set("version", kJsonVersion);
    return o;
}

Result<std::string> render(Object o) {
    serivexa::json::WriteOptions w;
    w.indent = 2;
    w.serialization.limits.maxOutputBytes = usize{1} << 30;
    auto text = serivexa::json::write(Value(std::move(o)), w);
    if (!text) {
        return fromAxiontela(text.error().toAxiontelaError());
    }
    text->push_back('\n');
    return std::move(*text);
}

// --- 읽기 -------------------------------------------------------------------------------
// 첫 오류만 기억하고 이후 읽기는 기본값을 준다. 마지막에 한 번 확인한다
class Loader {
public:
    [[nodiscard]] bool failed() const noexcept { return m_error.has_value(); }
    [[nodiscard]] Failure failure() const { return Failure{*m_error}; }
    void fail(std::string message, const std::string& where) {
        if (!m_error) {
            m_error = Error{ErrorCode::ParseError, std::move(message), where};
        }
    }

    // 객체이고 모르는 키가 없어야 한다
    const Object* object(const Value& v, std::initializer_list<std::string_view> keys, const std::string& where) {
        const Object* o = v.getObject();
        if (o == nullptr) {
            fail("expected an object", where);
            return nullptr;
        }
        for (const auto& [key, value] : *o) {
            if (std::find(keys.begin(), keys.end(), key) == keys.end()) {
                fail("unknown field '" + key + "'", where);
                return nullptr;
            }
        }
        return o;
    }
    const Array& array(const Value* v, const std::string& where) {
        static const Array empty;
        const Array* a = v == nullptr ? nullptr : v->getArray();
        if (a == nullptr) {
            fail("expected an array", where);
            return empty;
        }
        return *a;
    }
    template <class T>
    T integer(const Value* v, const std::string& where) {
        if (v != nullptr) {
            if (auto r = v->as<T>()) {
                return *r;
            }
        }
        fail("expected an integer in range", where);
        return T{};
    }
    f64 number(const Value* v, const std::string& where) {
        if (v != nullptr) {
            if (auto r = v->asDouble()) {
                return *r;
            }
        }
        fail("expected a number", where);
        return 0.0;
    }
    f32 real(const Value* v, const std::string& where) {
        const f64 d = number(v, where);
        const f32 f = static_cast<f32>(d);
        if (!std::isfinite(f)) {
            fail("number is out of range", where);
            return 0.0f;
        }
        return f;
    }
    bool boolean(const Value* v, const std::string& where) {
        const bool* b = v == nullptr ? nullptr : v->getBool();
        if (b == nullptr) {
            fail("expected true or false", where);
            return false;
        }
        return *b;
    }
    std::string string(const Value* v, const std::string& where) {
        const std::string* s = v == nullptr ? nullptr : v->getString();
        if (s == nullptr) {
            fail("expected a string", where);
            return {};
        }
        return *s;
    }
    template <usize N>
    std::array<u32, N> numbers(const Value* v, const std::string& where) {
        std::array<u32, N> out{};
        const Array& a = array(v, where);
        if (a.size() != N) {
            fail("expected " + std::to_string(N) + " integers", where);
            return out;
        }
        for (usize i = 0; i < N; ++i) {
            out[i] = integer<u32>(&a[i], where);
        }
        return out;
    }
    SpriteId id(const Value* v, const std::string& where) {
        const std::string s = string(v, where);
        u64 value = 0;
        if (s.size() > 2 && s.size() <= 18 && s.compare(0, 2, "0x") == 0) {
            const auto r = std::from_chars(s.data() + 2, s.data() + s.size(), value, 16);
            if (r.ec == std::errc{} && r.ptr == s.data() + s.size() && value != 0) {
                return SpriteId{value};
            }
        }
        fail("expected a sprite id such as \"0x0123456789abcdef\"", where);
        return {};
    }
    SpritePivot pivot(const Value& v, const std::string& where) {
        SpritePivot p;
        const Object* o = object(v, {"unit", "x", "y"}, where);
        if (o != nullptr) {
            const std::string unit = string(o->find("unit"), where + ".unit");
            if (unit != "pixel" && unit != "normalized") {
                fail("pivot unit must be \"pixel\" or \"normalized\"", where);
            }
            p.unit = unit == "pixel" ? SpritePivot::Unit::Pixel : SpritePivot::Unit::Normalized;
            p.x = real(o->find("x"), where + ".x");
            p.y = real(o->find("y"), where + ".y");
        }
        return p;
    }
    SpriteBorder border(const Value& v, const std::string& where) {
        const auto n = numbers<4>(&v, where);
        return {n[0], n[1], n[2], n[3]};
    }
    SpriteMetadata metadata(const Value& v, const std::string& where) {
        SpriteMetadata m;
        const Object* o = v.getObject();
        if (o == nullptr) {
            fail("expected an object", where);
            return m;
        }
        for (const auto& [key, value] : *o) {
            const std::string at = where + "." + key;
            SpriteMetadata::Value mv;
            if (value.isBool()) {
                mv = boolean(&value, at);
            } else if (value.isInteger()) {
                mv = integer<i64>(&value, at);
            } else if (value.isFloat()) {
                mv = number(&value, at);
            } else if (value.isString()) {
                mv = string(&value, at);
            } else if (const Object* f = object(value, {"float"}, at)) {
                mv = number(f->find("float"), at);
            }
            if (auto ok = m.set(key, std::move(mv)); !ok) {
                fail(ok.error().message, at);
            }
        }
        return m;
    }

    // 문서 머리 (format · version) 를 확인하고 최상위 객체를 돌려준다
    const Object* document(const Value& root, AssetKind kind, std::initializer_list<std::string_view> keys) {
        const Object* any = root.getObject();
        if (any == nullptr) {
            fail("expected an object", "document");
            return nullptr;
        }
        if (const std::string f = string(any->find("format"), "format"); !failed() && f != formatName(kind)) {
            m_error = Error{ErrorCode::ValidationFailed,
                            "document format is '" + f + "', expected '" + std::string(formatName(kind)) + "'", "format"};
        }
        if (const u32 v = integer<u32>(any->find("version"), "version"); !failed() && v != kJsonVersion) {
            m_error = Error{ErrorCode::VersionMismatch, "document version " + std::to_string(v) + " is not supported", "version"};
        }
        return failed() ? nullptr : object(root, keys, "document");
    }

private:
    std::optional<Error> m_error;
};

Result<Value> parse(std::string_view text) {
    serivexa::json::ParseOptions o;
    o.allowByteOrderMark = true;
    o.serialization.limits.maxInputBytes = usize{1} << 30;
    o.serialization.limits.maxTotalAllocation = usize{4} << 30;
    auto v = serivexa::json::parse(text, o);
    if (!v) {
        return fromAxiontela(v.error().toAxiontelaError());
    }
    return std::move(*v);
}

SpriteFrame readFrame(Loader& l, const Value& v, bool sheet, const std::string& where) {
    SpriteFrame f;
    const Object* o = l.object(v, {"name", "id", "page", "position", "source", "original", "rotated", "pivot", "border",
                                   "durationMs", "metadata"},
                               where);
    if (o == nullptr) {
        return f;
    }
    f.name = l.string(o->find("name"), where + ".name");
    const Value* id = o->find("id");
    f.id = id != nullptr ? l.id(id, where + ".id") : SpriteId::fromName(f.name);
    if (!sheet) {
        f.region.page = l.integer<u32>(o->find("page"), where + ".page");
    }
    const auto position = l.numbers<2>(o->find("position"), where + ".position");
    const auto source = l.numbers<4>(o->find("source"), where + ".source");
    const auto original = l.numbers<2>(o->find("original"), where + ".original");
    if (const Value* r = o->find("rotated")) {
        f.region.rotated = l.boolean(r, where + ".rotated");
    }
    f.sourceRect = {source[0], source[1], source[2], source[3]};
    f.originalSize = {original[0], original[1]};
    f.region.rect = {position[0], position[1], f.region.rotated ? source[3] : source[2], f.region.rotated ? source[2] : source[3]};
    if (const Value* p = o->find("pivot")) {
        f.pivot = l.pivot(*p, where + ".pivot");
    }
    if (const Value* b = o->find("border")) {
        f.border = l.border(*b, where + ".border");
    }
    if (const Value* d = o->find("durationMs")) {
        f.durationMs = l.integer<u32>(d, where + ".durationMs");
    }
    if (const Value* m = o->find("metadata")) {
        f.metadata = l.metadata(*m, where + ".metadata");
    }
    return f;
}

std::vector<SpriteFrame> readFrames(Loader& l, const Value* v, bool sheet) {
    std::vector<SpriteFrame> frames;
    const Array& a = l.array(v, "sprites");
    frames.reserve(a.size());
    for (usize i = 0; i < a.size() && !l.failed(); ++i) {
        frames.push_back(readFrame(l, a[i], sheet, "sprites[" + std::to_string(i) + "]"));
    }
    return frames;
}

// 프레임의 "sprite" 는 id ("0x…") 이다. 손으로 쓸 때는 "spriteName" 에 이름을 준다
Result<SpriteClip> readClip(Loader& l, const Value& v, const std::string& where) {
    SpriteClipDescriptor d;
    const Object* o = l.object(v, {"name", "mode", "repeat", "ticksPerSecond", "frames", "events"}, where);
    if (o == nullptr) {
        return l.failure();
    }
    d.name = l.string(o->find("name"), where + ".name");
    const std::string mode = l.string(o->find("mode"), where + ".mode");
    const auto it = std::find(kModes.begin(), kModes.end(), mode);
    if (it == kModes.end()) {
        l.fail("mode must be once, loop, pingpong or reverse", where + ".mode");
    } else {
        d.mode = static_cast<SpritePlaybackMode>(it - kModes.begin());
    }
    if (const Value* r = o->find("repeat")) {
        d.repeatCount = r->isString() && *r->getString() == "forever" ? kRepeatForever : l.integer<u32>(r, where + ".repeat");
    }
    if (const Value* t = o->find("ticksPerSecond")) {
        d.ticksPerSecond = l.integer<u32>(t, where + ".ticksPerSecond");
    }
    const Array& frames = l.array(o->find("frames"), where + ".frames");
    d.frames.reserve(frames.size());
    for (usize i = 0; i < frames.size() && !l.failed(); ++i) {
        const std::string at = where + ".frames[" + std::to_string(i) + "]";
        if (const Object* f = l.object(frames[i], {"sprite", "spriteName", "duration"}, at)) {
            const Value* name = f->find("spriteName");
            const SpriteId id = name != nullptr ? SpriteId::fromName(l.string(name, at)) : l.id(f->find("sprite"), at + ".sprite");
            d.frames.push_back({id, l.integer<u32>(f->find("duration"), at + ".duration")});
        }
    }
    if (const Value* ev = o->find("events")) {
        const Array& events = l.array(ev, where + ".events");
        for (usize i = 0; i < events.size() && !l.failed(); ++i) {
            const std::string at = where + ".events[" + std::to_string(i) + "]";
            const Object* e = l.object(events[i], {"name", "frame", "offset", "int", "float", "text"}, at);
            if (e == nullptr) {
                break;
            }
            SpriteAnimationEvent out;
            out.name = l.string(e->find("name"), at + ".name");
            out.frame = l.integer<u32>(e->find("frame"), at + ".frame");
            if (const Value* x = e->find("offset")) {
                out.offset = l.integer<u32>(x, at + ".offset");
            }
            if (const Value* x = e->find("int")) {
                out.intValue = l.integer<i64>(x, at + ".int");
            }
            if (const Value* x = e->find("float")) {
                out.floatValue = l.number(x, at + ".float");
            }
            if (const Value* x = e->find("text")) {
                out.text = l.string(x, at + ".text");
            }
            d.events.push_back(std::move(out));
        }
    }
    if (l.failed()) {
        return l.failure();
    }
    return SpriteClip::create(std::move(d));
}

} // namespace

Result<std::string> atlasToJson(const TextureAtlas& atlas) {
    return detail::guarded([&]() -> Result<std::string> {
        Object o = document(AssetKind::Atlas);
        Array pages;
        for (const AtlasPage& p : atlas.pages()) {
            Object po;
            po.set("image", p.imageName);
            po.set("size", sizeValue(p.size));
            pages.push_back(std::move(po));
        }
        o.set("pages", std::move(pages));
        Array sprites;
        sprites.reserve(atlas.frames().size());
        for (const SpriteFrame& f : atlas.frames()) {
            sprites.push_back(frameValue(f, false));
        }
        o.set("sprites", std::move(sprites));
        return render(std::move(o));
    });
}

Result<std::string> sheetToJson(const SpriteSheet& sheet) {
    return detail::guarded([&]() -> Result<std::string> {
        Object o = document(AssetKind::Sheet);
        o.set("image", sheet.imageName());
        o.set("size", sizeValue(sheet.imageSize()));
        Array sprites;
        for (const SpriteFrame& f : sheet.frames()) {
            sprites.push_back(frameValue(f, true));
        }
        o.set("sprites", std::move(sprites));
        return render(std::move(o));
    });
}

Result<std::string> clipsToJson(const SpriteClipSet& set) {
    return detail::guarded([&]() -> Result<std::string> {
        Object o = document(AssetKind::ClipSet);
        Array clips;
        for (const SpriteClip& c : set.clips) {
            if (c.empty()) {
                return makeError(ErrorCode::InvalidArgument, "cannot save an empty clip");
            }
            clips.push_back(clipValue(c));
        }
        o.set("clips", std::move(clips));
        Array directional;
        for (const DirectionalClip& d : set.directional) {
            if (d.empty()) {
                return makeError(ErrorCode::InvalidArgument, "cannot save an empty directional clip");
            }
            Object dobj;
            dobj.set("name", d.name());
            Array directions;
            for (u32 i = 0; i < d.directionCount(); ++i) {
                const DirectionEntry& e = d.mapping()[i];
                Object eo;
                eo.set("source", e.source);
                if (e.flipX) {
                    eo.set("flipX", true);
                }
                if (e.pivotOffset != Vec2{}) {
                    eo.set("pivotOffset", Array{e.pivotOffset.x, e.pivotOffset.y});
                }
                if (!d.clips()[i].empty()) {
                    eo.set("clip", clipValue(d.clips()[i]));
                }
                directions.push_back(std::move(eo));
            }
            dobj.set("directions", std::move(directions));
            directional.push_back(std::move(dobj));
        }
        o.set("directional", std::move(directional));
        return render(std::move(o));
    });
}

Result<std::string> metadataToJson(const SpriteMetadataDocument& doc) {
    if (auto ok = validateMetadata(doc); !ok) {
        return ok.failure();
    }
    return detail::guarded([&]() -> Result<std::string> {
        Object o = document(AssetKind::Metadata);
        Array entries;
        for (const SpriteMetadataEntry& e : doc.entries) {
            Object eo;
            eo.set("sprite", e.sprite);
            if (e.pivot) {
                eo.set("pivot", pivotValue(*e.pivot));
            }
            if (e.border) {
                eo.set("border", borderValue(*e.border));
            }
            if (e.durationMs) {
                eo.set("durationMs", *e.durationMs);
            }
            if (!e.metadata.empty()) {
                eo.set("metadata", metadataValue(e.metadata));
            }
            entries.push_back(std::move(eo));
        }
        o.set("entries", std::move(entries));
        return render(std::move(o));
    });
}

Result<TextureAtlas> atlasFromJson(std::string_view text) {
    return detail::guarded([&]() -> Result<TextureAtlas> {
        auto root = parse(text);
        if (!root) {
            return root.failure();
        }
        Loader l;
        const Object* o = l.document(*root, AssetKind::Atlas, {"format", "version", "pages", "sprites"});
        if (o == nullptr) {
            return l.failure();
        }
        std::vector<AtlasPage> pages;
        for (const Value& v : l.array(o->find("pages"), "pages")) {
            const std::string at = "pages[" + std::to_string(pages.size()) + "]";
            const Object* p = l.object(v, {"image", "size"}, at);
            if (p == nullptr) {
                break;
            }
            const auto size = l.numbers<2>(p->find("size"), at + ".size");
            pages.push_back({{size[0], size[1]}, l.string(p->find("image"), at + ".image")});
        }
        auto frames = readFrames(l, o->find("sprites"), false);
        if (l.failed()) {
            return l.failure();
        }
        return TextureAtlas::create(std::move(pages), std::move(frames));
    });
}

Result<SpriteSheet> sheetFromJson(std::string_view text) {
    return detail::guarded([&]() -> Result<SpriteSheet> {
        auto root = parse(text);
        if (!root) {
            return root.failure();
        }
        Loader l;
        const Object* o = l.document(*root, AssetKind::Sheet, {"format", "version", "image", "size", "sprites"});
        if (o == nullptr) {
            return l.failure();
        }
        std::string image = l.string(o->find("image"), "image");
        const auto size = l.numbers<2>(o->find("size"), "size");
        auto frames = readFrames(l, o->find("sprites"), true);
        if (l.failed()) {
            return l.failure();
        }
        return SpriteSheet::create(std::move(image), {size[0], size[1]}, std::move(frames));
    });
}

Result<SpriteClipSet> clipsFromJson(std::string_view text) {
    return detail::guarded([&]() -> Result<SpriteClipSet> {
        auto root = parse(text);
        if (!root) {
            return root.failure();
        }
        Loader l;
        const Object* o = l.document(*root, AssetKind::ClipSet, {"format", "version", "clips", "directional"});
        if (o == nullptr) {
            return l.failure();
        }
        SpriteClipSet set;
        if (const Value* clips = o->find("clips")) {
            for (const Value& v : l.array(clips, "clips")) {
                auto c = readClip(l, v, "clips[" + std::to_string(set.clips.size()) + "]");
                if (!c) {
                    return c.failure();
                }
                set.clips.push_back(std::move(*c));
            }
        }
        if (const Value* directional = o->find("directional")) {
            for (const Value& v : l.array(directional, "directional")) {
                const std::string at = "directional[" + std::to_string(set.directional.size()) + "]";
                const Object* d = l.object(v, {"name", "directions"}, at);
                if (d == nullptr) {
                    return l.failure();
                }
                std::string name = l.string(d->find("name"), at + ".name");
                std::vector<DirectionEntry> mapping;
                std::vector<SpriteClip> clips;
                for (const Value& e : l.array(d->find("directions"), at + ".directions")) {
                    const std::string where = at + ".directions[" + std::to_string(mapping.size()) + "]";
                    const Object* eo = l.object(e, {"source", "flipX", "pivotOffset", "clip"}, where);
                    if (eo == nullptr) {
                        return l.failure();
                    }
                    DirectionEntry entry;
                    entry.source = l.integer<u32>(eo->find("source"), where + ".source");
                    if (const Value* f = eo->find("flipX")) {
                        entry.flipX = l.boolean(f, where + ".flipX");
                    }
                    if (const Value* p = eo->find("pivotOffset")) {
                        const Array& xy = l.array(p, where + ".pivotOffset");
                        if (xy.size() != 2) {
                            l.fail("expected 2 numbers", where + ".pivotOffset");
                        } else {
                            entry.pivotOffset = {l.real(&xy[0], where + ".pivotOffset"), l.real(&xy[1], where + ".pivotOffset")};
                        }
                    }
                    mapping.push_back(entry);
                    SpriteClip clip;
                    if (const Value* cv = eo->find("clip")) {
                        auto c = readClip(l, *cv, where + ".clip");
                        if (!c) {
                            return c.failure();
                        }
                        clip = std::move(*c);
                    }
                    clips.push_back(std::move(clip));
                }
                if (l.failed()) {
                    return l.failure();
                }
                auto m = DirectionMapping::custom(std::move(mapping));
                if (!m) {
                    return m.failure();
                }
                auto dc = DirectionalClip::create(std::move(name), std::move(clips), std::move(*m));
                if (!dc) {
                    return dc.failure();
                }
                set.directional.push_back(std::move(*dc));
            }
        }
        if (l.failed()) {
            return l.failure();
        }
        return set;
    });
}

Result<SpriteMetadataDocument> metadataFromJson(std::string_view text) {
    return detail::guarded([&]() -> Result<SpriteMetadataDocument> {
        auto root = parse(text);
        if (!root) {
            return root.failure();
        }
        Loader l;
        const Object* o = l.document(*root, AssetKind::Metadata, {"format", "version", "entries"});
        if (o == nullptr) {
            return l.failure();
        }
        SpriteMetadataDocument doc;
        for (const Value& v : l.array(o->find("entries"), "entries")) {
            const std::string at = "entries[" + std::to_string(doc.entries.size()) + "]";
            const Object* eo = l.object(v, {"sprite", "pivot", "border", "durationMs", "metadata"}, at);
            if (eo == nullptr) {
                break;
            }
            SpriteMetadataEntry e;
            e.sprite = l.string(eo->find("sprite"), at + ".sprite");
            if (const Value* p = eo->find("pivot")) {
                e.pivot = l.pivot(*p, at + ".pivot");
            }
            if (const Value* b = eo->find("border")) {
                e.border = l.border(*b, at + ".border");
            }
            if (const Value* d = eo->find("durationMs")) {
                e.durationMs = l.integer<u32>(d, at + ".durationMs");
            }
            if (const Value* m = eo->find("metadata")) {
                e.metadata = l.metadata(*m, at + ".metadata");
            }
            doc.entries.push_back(std::move(e));
        }
        if (l.failed()) {
            return l.failure();
        }
        if (auto ok = validateMetadata(doc); !ok) {
            return ok.failure();
        }
        return doc;
    });
}

Result<AssetKind> detectJsonKind(std::string_view text) {
    return detail::guarded([&]() -> Result<AssetKind> {
        auto root = parse(text);
        if (!root) {
            return root.failure();
        }
        const std::string* format = (*root)["format"].getString();
        for (const AssetKind k : {AssetKind::Atlas, AssetKind::Sheet, AssetKind::ClipSet, AssetKind::Metadata}) {
            if (format != nullptr && *format == formatName(k)) {
                return k;
            }
        }
        return makeError(ErrorCode::ParseError, "not a Spriteryta JSON document (missing or unknown \"format\")");
    });
}

} // namespace spriteryta
