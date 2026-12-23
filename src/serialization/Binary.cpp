// 파일 배치 (모든 수는 리틀 엔디언):
//   머리 40바이트: magic "SPRY" · u32 kind · u16 major · u16 minor · u32 endian 표식 0x01020304 · u64 전체 크기 ·
//                  u64 본문 체크섬 (FNV-1a 64, 머리 뒤 모든 바이트) · u32 구역 수 · u32 예약 (0)
//   구역 표: 구역마다 u32 id · u32 레코드 크기 · u64 오프셋 · u64 바이트 수
//   구역: 고정 길이 레코드의 배열. 문자열은 STRS 구역의 번호, 가변 목록은 다른 구역의 [시작, 개수) 로 가리킨다
// 새 MINOR 는 레코드 끝에 필드를 붙이거나 구역을 더한다 — 읽는 쪽은 레코드 크기로 건너뛴다.

#include <algorithm>
#include <bit>
#include <cmath>
#include <memory>
#include <unordered_map>
#include <unordered_set>

#include <spriteryta/serialization/Binary.hpp>

#include "core/Internal.hpp"

namespace spriteryta::inline SPRITERYTA_ABI_NAMESPACE {
namespace {

constexpr u32 kMagic = 0x59525053u; // "SPRY"
constexpr u32 kEndianMark = 0x01020304u;
constexpr usize kHeaderBytes = 40;
constexpr usize kSectionBytes = 24;
constexpr u32 kMaxSections = 64;

constexpr u32 tag(char a, char b, char c, char d) noexcept {
    return static_cast<u32>(static_cast<u8>(a)) | static_cast<u32>(static_cast<u8>(b)) << 8 |
           static_cast<u32>(static_cast<u8>(c)) << 16 | static_cast<u32>(static_cast<u8>(d)) << 24;
}
constexpr u32 kStrings = tag('S', 'T', 'R', 'S');   // 문자열마다 u32 시작 · u32 길이 (STRB 안)
constexpr u32 kStringBytes = tag('S', 'T', 'R', 'B');
constexpr u32 kPages = tag('P', 'A', 'G', 'E');
constexpr u32 kFrames = tag('F', 'R', 'A', 'M');
constexpr u32 kMeta = tag('M', 'E', 'T', 'A');
constexpr u32 kClips = tag('C', 'L', 'I', 'P');
constexpr u32 kClipFrames = tag('C', 'F', 'R', 'M');
constexpr u32 kClipEvents = tag('E', 'V', 'N', 'T');
constexpr u32 kDirClips = tag('D', 'I', 'R', 'C');
constexpr u32 kDirEntries = tag('D', 'E', 'N', 'T');
constexpr u32 kSpriteMeta = tag('S', 'M', 'E', 'T');

class Bytes {
public:
    void u8v(u8 v) { data.push_back(v); }
    void u16v(u16 v) { put(v, 2); }
    void u32v(u32 v) { put(v, 4); }
    void u64v(u64 v) { put(v, 8); }
    void f32v(f32 v) { u32v(std::bit_cast<u32>(v)); }
    std::vector<u8> data;

private:
    void put(u64 v, int n) {
        for (int i = 0; i < n; ++i) {
            data.push_back(static_cast<u8>(v >> (8 * i)));
        }
    }
};

u64 load(const u8* p, int n) noexcept {
    u64 v = 0;
    for (int i = 0; i < n; ++i) {
        v |= u64{p[i]} << (8 * i);
    }
    return v;
}

// --- 쓰기 -------------------------------------------------------------------------------
class Writer {
public:
    // 레코드를 쌓을 구역. 레코드 크기는 끝날 때 전체 크기 / 개수로 확인한다
    struct Section {
        u32 id = 0;
        u32 recordSize = 1;
        Bytes bytes{};
    };
    Section& section(u32 id, u32 recordSize) {
        for (auto& s : m_sections) {
            if (s->id == id) {
                return *s;
            }
        }
        m_sections.push_back(std::make_unique<Section>(Section{id, recordSize, {}}));
        return *m_sections.back();
    }
    u32 string(const std::string& s) {
        const auto [it, fresh] = m_stringIndex.try_emplace(s, m_stringCount);
        if (fresh) {
            Section& table = section(kStrings, 8);
            Section& bytes = section(kStringBytes, 1);
            table.bytes.u32v(static_cast<u32>(bytes.bytes.data.size()));
            table.bytes.u32v(static_cast<u32>(s.size()));
            bytes.bytes.data.insert(bytes.bytes.data.end(), s.begin(), s.end());
            ++m_stringCount;
        }
        return it->second;
    }
    Result<std::vector<u8>> finish(AssetKind kind) {
        Bytes body;
        u64 offset = kHeaderBytes + m_sections.size() * kSectionBytes;
        for (const auto& s : m_sections) {
            // 구역 안의 번호 · 오프셋이 32비트다
            if (s->bytes.data.size() > 0xFFFF'FFFFu) {
                return makeError(ErrorCode::OutOfRange, "asset is too large for the binary format (4 GiB per section)");
            }
            body.u32v(s->id);
            body.u32v(s->recordSize);
            body.u64v(offset);
            body.u64v(s->bytes.data.size());
            offset += s->bytes.data.size();
        }
        for (const auto& s : m_sections) {
            body.data.insert(body.data.end(), s->bytes.data.begin(), s->bytes.data.end());
        }
        Bytes out;
        out.u32v(kMagic);
        out.u32v(static_cast<u32>(kind));
        out.u16v(kFormatMajor);
        out.u16v(kFormatMinor);
        out.u32v(kEndianMark);
        out.u64v(kHeaderBytes + body.data.size());
        out.u64v(detail::fnv1a64(body.data));
        out.u32v(static_cast<u32>(m_sections.size()));
        out.u32v(0);
        out.data.insert(out.data.end(), body.data.begin(), body.data.end());
        return std::move(out.data);
    }

private:
    std::vector<std::unique_ptr<Section>> m_sections;
    std::unordered_map<std::string, u32> m_stringIndex;
    u32 m_stringCount = 0;
};

constexpr u32 kPageRecord = 12;
constexpr u32 kFrameRecord = 88;
constexpr u32 kMetaRecord = 16;
constexpr u32 kClipRecord = 32;
constexpr u32 kClipFrameRecord = 12;
constexpr u32 kEventRecord = 32;
constexpr u32 kDirClipRecord = 12;
constexpr u32 kDirEntryRecord = 20;
constexpr u32 kSpriteMetaRecord = 52;

// 메타데이터를 META 구역에 붙이고 [시작, 개수) 를 쓴다
void writeMetadata(Writer& w, Bytes& out, const SpriteMetadata& m) {
    Bytes& b = w.section(kMeta, kMetaRecord).bytes;
    out.u32v(static_cast<u32>(b.data.size() / kMetaRecord));
    out.u32v(static_cast<u32>(m.size()));
    for (const SpriteMetadata::Entry& e : m.entries()) {
        const u32 key = w.string(e.key);
        u64 payload = 0;
        if (const bool* v = std::get_if<bool>(&e.value)) {
            payload = *v ? 1 : 0;
        } else if (const i64* i = std::get_if<i64>(&e.value)) {
            payload = static_cast<u64>(*i);
        } else if (const f64* d = std::get_if<f64>(&e.value)) {
            payload = std::bit_cast<u64>(*d);
        } else {
            payload = w.string(std::get<std::string>(e.value));
        }
        b.u32v(key);
        b.u32v(static_cast<u32>(e.value.index()));
        b.u64v(payload);
    }
}

void writeBorder(Bytes& b, const SpriteBorder& v) {
    b.u32v(v.left);
    b.u32v(v.top);
    b.u32v(v.right);
    b.u32v(v.bottom);
}

void writeFrames(Writer& w, std::span<const SpriteFrame> frames) {
    Bytes& b = w.section(kFrames, kFrameRecord).bytes;
    for (const SpriteFrame& f : frames) {
        b.u64v(f.id.value);
        b.u32v(w.string(f.name));
        b.u32v(f.originalSize.width);
        b.u32v(f.originalSize.height);
        b.u32v(f.sourceRect.x);
        b.u32v(f.sourceRect.y);
        b.u32v(f.sourceRect.width);
        b.u32v(f.sourceRect.height);
        b.u32v(f.region.page);
        b.u32v(f.region.rect.x);
        b.u32v(f.region.rect.y);
        // 텍스처에 놓인 크기는 sourceRect 와 회전 여부로 정해지므로 쓰지 않는다
        b.u16v(f.region.rotated ? 1 : 0);
        b.u16v(static_cast<u16>(f.pivot.unit));
        b.f32v(f.pivot.x);
        b.f32v(f.pivot.y);
        writeBorder(b, f.border);
        b.u32v(f.durationMs);
        writeMetadata(w, b, f.metadata);
    }
}

void writeClip(Writer& w, const SpriteClip& c) {
    Bytes& frames = w.section(kClipFrames, kClipFrameRecord).bytes;
    Bytes& events = w.section(kClipEvents, kEventRecord).bytes;
    Bytes& b = w.section(kClips, kClipRecord).bytes;
    // 빈 클립 (쓰지 않는 방향) 은 프레임 0개로 쓴다
    b.u32v(w.string(c.name()));
    b.u32v(static_cast<u32>(c.mode()));
    b.u32v(c.repeatCount());
    b.u32v(c.ticksPerSecond());
    b.u32v(static_cast<u32>(frames.data.size() / kClipFrameRecord));
    b.u32v(static_cast<u32>(c.frames().size()));
    b.u32v(static_cast<u32>(events.data.size() / kEventRecord));
    b.u32v(static_cast<u32>(c.events().size()));
    for (const SpriteAnimationFrame& f : c.frames()) {
        frames.u64v(f.sprite.value);
        frames.u32v(f.duration);
    }
    for (const SpriteAnimationEvent& e : c.events()) {
        events.u32v(w.string(e.name));
        events.u32v(e.frame);
        events.u32v(e.offset);
        events.u32v(w.string(e.text));
        events.u64v(static_cast<u64>(e.intValue));
        events.u64v(std::bit_cast<u64>(e.floatValue));
    }
}

// --- 읽기 -------------------------------------------------------------------------------
// 레코드 하나의 필드를 차례로 읽는다. 레코드 크기는 Reader::records 가 미리 확인했다
class Record {
public:
    explicit Record(const u8* p) noexcept : m_p(p) {}
    u16 u16v() noexcept { return static_cast<u16>(take(2)); }
    u32 u32v() noexcept { return static_cast<u32>(take(4)); }
    u64 u64v() noexcept { return take(8); }
    f32 f32v() noexcept { return std::bit_cast<f32>(u32v()); }

private:
    u64 take(int n) noexcept {
        const u64 v = load(m_p, n);
        m_p += n;
        return v;
    }
    const u8* m_p;
};

struct Records {
    std::span<const u8> bytes{};
    u32 recordSize = 1;
    u32 count = 0;
    [[nodiscard]] Record at(u32 i) const noexcept { return Record(bytes.data() + usize{i} * recordSize); }
    [[nodiscard]] bool contains(u32 begin, u32 n) const noexcept { return begin <= count && n <= count - begin; }
};

Failure corrupt(std::string message) { return makeError(ErrorCode::ParseError, std::move(message)); }

class Reader {
public:
    static Result<Reader> open(std::span<const u8> bytes, AssetKind kind) {
        if (bytes.size() < kHeaderBytes || load(bytes.data(), 4) != kMagic) {
            return corrupt("not a Spriteryta binary file");
        }
        Record h(bytes.data() + 4);
        const u32 fileKind = h.u32v();
        const u16 major = h.u16v();
        const u16 minor = h.u16v();
        const u32 endian = h.u32v();
        const u64 total = h.u64v();
        const u64 checksum = h.u64v();
        const u32 sections = h.u32v();
        if (endian != kEndianMark) {
            return corrupt("wrong byte order mark");
        }
        if (major != kFormatMajor) {
            return makeError(ErrorCode::VersionMismatch, "format version " + std::to_string(major) + "." + std::to_string(minor) +
                                                             " is not supported (reader is " + std::to_string(kFormatMajor) + ".x)");
        }
        if (fileKind != static_cast<u32>(kind)) {
            return makeError(ErrorCode::ValidationFailed,
                             "file holds a different asset kind (expected " + std::string(assetKindName(kind)) + ")");
        }
        if (total != bytes.size()) {
            return corrupt("file size does not match the header (truncated or trailing data)");
        }
        if (sections > kMaxSections || sections * kSectionBytes > bytes.size() - kHeaderBytes) {
            return corrupt("section table is out of bounds");
        }
        if (detail::fnv1a64(bytes.subspan(kHeaderBytes)) != checksum) {
            return corrupt("checksum mismatch");
        }
        Reader r;
        const u64 dataBegin = kHeaderBytes + u64{sections} * kSectionBytes;
        for (u32 i = 0; i < sections; ++i) {
            Record s(bytes.data() + kHeaderBytes + i * kSectionBytes);
            const u32 id = s.u32v();
            const u32 recordSize = s.u32v();
            const u64 offset = s.u64v();
            const u64 size = s.u64v();
            if (offset < dataBegin || offset > bytes.size() || size > bytes.size() - offset) {
                return corrupt("section is out of bounds");
            }
            if (recordSize == 0 || size % recordSize != 0 || size / recordSize > 0xFFFF'FFFFu) {
                return corrupt("section record size is invalid");
            }
            if (r.find(id) != nullptr) {
                return corrupt("duplicate section");
            }
            r.m_sections.push_back({id, Records{bytes.subspan(static_cast<usize>(offset), static_cast<usize>(size)), recordSize,
                                                static_cast<u32>(size / recordSize)}});
        }
        auto strings = r.records(kStrings, 8);
        auto stringBytes = r.records(kStringBytes, 1);
        if (!strings || !stringBytes) {
            return corrupt("string table is invalid");
        }
        r.m_strings = *strings;
        r.m_stringBytes = *stringBytes;
        r.m_stringBudget = u64{bytes.size()} * 64 + (u64{1} << 20);
        return r;
    }

    // 없는 구역은 비어 있는 것으로 본다. 레코드가 이 버전이 아는 것보다 짧으면 오류
    [[nodiscard]] Result<Records> records(u32 id, u32 minimumSize) const {
        const Records* s = find(id);
        if (s == nullptr) {
            return Records{};
        }
        if (s->recordSize < minimumSize) {
            return corrupt("section record is too short");
        }
        return *s;
    }
    [[nodiscard]] Result<std::string> string(u32 index) const {
        if (index >= m_strings.count) {
            return corrupt("string index is out of range");
        }
        Record r = m_strings.at(index);
        const u32 begin = r.u32v();
        const u32 length = r.u32v();
        if (m_stringBytes.recordSize != 1 || !m_stringBytes.contains(begin, length)) {
            return corrupt("string is out of bounds");
        }
        // 큰 문자열 하나를 수많은 레코드가 가리켜 메모리를 부풀리는 파일을 막는다
        if (length > m_stringBudget) {
            return corrupt("strings expand to too much memory");
        }
        m_stringBudget -= length;
        return std::string(reinterpret_cast<const char*>(m_stringBytes.bytes.data()) + begin, length);
    }

private:
    struct Entry {
        u32 id;
        Records records;
    };
    [[nodiscard]] const Records* find(u32 id) const noexcept {
        const auto it = std::find_if(m_sections.begin(), m_sections.end(), [&](const Entry& e) { return e.id == id; });
        return it == m_sections.end() ? nullptr : &it->records;
    }
    std::vector<Entry> m_sections;
    Records m_strings;
    Records m_stringBytes;
    mutable u64 m_stringBudget = 0;
};

// 여러 레코드가 같은 가변 목록 · 문자열을 가리키면 작은 파일이 큰 메모리로 부풀 수 있다.
// 쓰는 쪽은 목록을 공유하지 않으므로 전체 합이 구역의 레코드 수를 넘으면 잘못된 파일이다
class Budget {
public:
    explicit Budget(u64 limit) noexcept : m_left(limit) {}
    bool take(u64 n) noexcept {
        if (n > m_left) {
            return false;
        }
        m_left -= n;
        return true;
    }

private:
    u64 m_left;
};

Result<SpriteMetadata> readMetadata(const Reader& r, const Records& meta, Budget& budget, u32 begin, u32 count) {
    if (!meta.contains(begin, count) || !budget.take(count)) {
        return corrupt("metadata range is out of bounds");
    }
    SpriteMetadata out;
    for (u32 i = 0; i < count; ++i) {
        Record rec = meta.at(begin + i);
        auto key = r.string(rec.u32v());
        if (!key) {
            return key.failure();
        }
        const u32 type = rec.u32v();
        const u64 payload = rec.u64v();
        SpriteMetadata::Value value;
        switch (type) {
        case 0:
            if (payload > 1) {
                return corrupt("metadata bool is invalid");
            }
            value = payload == 1;
            break;
        case 1: value = static_cast<i64>(payload); break;
        case 2: value = std::bit_cast<f64>(payload); break;
        case 3: {
            if (payload > 0xFFFF'FFFFu) {
                return corrupt("string index is out of range");
            }
            auto s = r.string(static_cast<u32>(payload));
            if (!s) {
                return s.failure();
            }
            value = std::move(*s);
            break;
        }
        default: return corrupt("metadata type is unknown");
        }
        if (out.find(*key) != nullptr) {
            return corrupt("duplicate metadata key");
        }
        if (auto ok = out.set(*key, std::move(value)); !ok) {
            return ok.failure();
        }
    }
    return out;
}

SpriteBorder readBorder(Record& rec) noexcept {
    SpriteBorder b;
    b.left = rec.u32v();
    b.top = rec.u32v();
    b.right = rec.u32v();
    b.bottom = rec.u32v();
    return b;
}

Result<SpritePivot> readPivot(u16 unit, f32 x, f32 y) {
    if (unit > 1) {
        return corrupt("pivot unit is unknown");
    }
    if (!std::isfinite(x) || !std::isfinite(y)) {
        return corrupt("pivot is not finite");
    }
    return SpritePivot{static_cast<SpritePivot::Unit>(unit), x, y};
}

Result<std::vector<SpriteFrame>> readFrames(const Reader& r) {
    auto records = r.records(kFrames, kFrameRecord);
    auto meta = r.records(kMeta, kMetaRecord);
    if (!records) {
        return records.failure();
    }
    if (!meta) {
        return meta.failure();
    }
    Budget budget(meta->count);
    std::vector<SpriteFrame> frames;
    frames.reserve(records->count);
    for (u32 i = 0; i < records->count; ++i) {
        Record rec = records->at(i);
        SpriteFrame f;
        f.id.value = rec.u64v();
        auto name = r.string(rec.u32v());
        if (!name) {
            return name.failure();
        }
        f.name = std::move(*name);
        f.originalSize.width = rec.u32v();
        f.originalSize.height = rec.u32v();
        f.sourceRect.x = rec.u32v();
        f.sourceRect.y = rec.u32v();
        f.sourceRect.width = rec.u32v();
        f.sourceRect.height = rec.u32v();
        f.region.page = rec.u32v();
        f.region.rect.x = rec.u32v();
        f.region.rect.y = rec.u32v();
        const u16 rotated = rec.u16v();
        if (rotated > 1) {
            return corrupt("rotation flag is invalid");
        }
        f.region.rotated = rotated == 1;
        f.region.rect.width = f.region.rotated ? f.sourceRect.height : f.sourceRect.width;
        f.region.rect.height = f.region.rotated ? f.sourceRect.width : f.sourceRect.height;
        const u16 unit = rec.u16v();
        const f32 px = rec.f32v();
        const f32 py = rec.f32v();
        auto pivot = readPivot(unit, px, py);
        if (!pivot) {
            return pivot.failure();
        }
        f.pivot = *pivot;
        f.border = readBorder(rec);
        f.durationMs = rec.u32v();
        const u32 metaBegin = rec.u32v();
        const u32 metaCount = rec.u32v();
        auto metadata = readMetadata(r, *meta, budget, metaBegin, metaCount);
        if (!metadata) {
            return metadata.failure();
        }
        f.metadata = std::move(*metadata);
        if (!f.id.valid()) {
            return corrupt("sprite id is invalid");
        }
        frames.push_back(std::move(f));
    }
    return frames;
}

struct ClipTables {
    Records clips;
    Records frames;
    Records events;
    Budget frameBudget{0};
    Budget eventBudget{0};
};

Result<SpriteClip> readClip(const Reader& r, ClipTables& t, u32 index, bool allowEmpty) {
    Record rec = t.clips.at(index);
    SpriteClipDescriptor d;
    auto name = r.string(rec.u32v());
    if (!name) {
        return name.failure();
    }
    d.name = std::move(*name);
    const u32 mode = rec.u32v();
    d.repeatCount = rec.u32v();
    d.ticksPerSecond = rec.u32v();
    const u32 frameBegin = rec.u32v();
    const u32 frameCount = rec.u32v();
    const u32 eventBegin = rec.u32v();
    const u32 eventCount = rec.u32v();
    if (mode > static_cast<u32>(SpritePlaybackMode::Reverse)) {
        return corrupt("playback mode is unknown");
    }
    d.mode = static_cast<SpritePlaybackMode>(mode);
    if (allowEmpty && frameCount == 0 && eventCount == 0) {
        return SpriteClip{};
    }
    if (!t.frames.contains(frameBegin, frameCount) || !t.frameBudget.take(frameCount) ||
        !t.events.contains(eventBegin, eventCount) || !t.eventBudget.take(eventCount)) {
        return corrupt("clip range is out of bounds");
    }
    d.frames.reserve(frameCount);
    for (u32 i = 0; i < frameCount; ++i) {
        Record f = t.frames.at(frameBegin + i);
        const SpriteId id{f.u64v()};
        d.frames.push_back({id, f.u32v()});
    }
    d.events.reserve(eventCount);
    for (u32 i = 0; i < eventCount; ++i) {
        Record e = t.events.at(eventBegin + i);
        SpriteAnimationEvent ev;
        auto eventName = r.string(e.u32v());
        ev.frame = e.u32v();
        ev.offset = e.u32v();
        auto text = r.string(e.u32v());
        ev.intValue = static_cast<i64>(e.u64v());
        ev.floatValue = std::bit_cast<f64>(e.u64v());
        if (!eventName || !text) {
            return corrupt("event string is out of range");
        }
        ev.name = std::move(*eventName);
        ev.text = std::move(*text);
        d.events.push_back(std::move(ev));
    }
    return SpriteClip::create(std::move(d));
}

} // namespace

std::string_view assetKindName(AssetKind kind) noexcept {
    switch (kind) {
    case AssetKind::Atlas: return "atlas";
    case AssetKind::Sheet: return "sheet";
    case AssetKind::ClipSet: return "clips";
    case AssetKind::Metadata: return "metadata";
    }
    return "unknown";
}

const SpriteClip* SpriteClipSet::findClip(std::string_view name) const noexcept {
    const auto it = std::find_if(clips.begin(), clips.end(), [&](const SpriteClip& c) { return c.name() == name; });
    return it == clips.end() ? nullptr : &*it;
}
const DirectionalClip* SpriteClipSet::findDirectional(std::string_view name) const noexcept {
    const auto it = std::find_if(directional.begin(), directional.end(), [&](const DirectionalClip& c) { return c.name() == name; });
    return it == directional.end() ? nullptr : &*it;
}

Result<void> validateMetadata(const SpriteMetadataDocument& document) {
    return detail::guarded([&]() -> Result<void> {
        std::unordered_set<std::string_view> names;
        for (const SpriteMetadataEntry& e : document.entries) {
            if (e.sprite.empty()) {
                return makeError(ErrorCode::ValidationFailed, "metadata entry has no sprite name");
            }
            if (!names.insert(e.sprite).second) {
                return makeError(ErrorCode::AlreadyExists, "duplicate metadata entry", e.sprite);
            }
            if (e.pivot && (!std::isfinite(e.pivot->x) || !std::isfinite(e.pivot->y))) {
                return makeError(ErrorCode::ValidationFailed, "pivot is not finite", e.sprite);
            }
        }
        return {};
    });
}

Result<void> applyMetadata(const SpriteMetadataEntry& entry, SpriteDescriptor& d) {
    if (entry.pivot) {
        d.pivot = *entry.pivot;
    }
    if (entry.border) {
        d.border = *entry.border;
    }
    if (entry.durationMs) {
        d.durationMs = *entry.durationMs;
    }
    for (const SpriteMetadata::Entry& e : entry.metadata.entries()) {
        if (auto ok = d.metadata.set(e.key, e.value); !ok) {
            return ok;
        }
    }
    return {};
}

std::optional<AssetKind> detectBinaryKind(std::span<const u8> bytes) noexcept {
    if (bytes.size() < 8 || load(bytes.data(), 4) != kMagic) {
        return std::nullopt;
    }
    const u64 kind = load(bytes.data() + 4, 4);
    return kind >= 1 && kind <= 4 ? std::optional(static_cast<AssetKind>(kind)) : std::nullopt;
}

Result<std::vector<u8>> encodeAtlas(const TextureAtlas& atlas) {
    return detail::guarded([&]() -> Result<std::vector<u8>> {
        Writer w;
        Bytes& pages = w.section(kPages, kPageRecord).bytes;
        for (const AtlasPage& p : atlas.pages()) {
            pages.u32v(p.size.width);
            pages.u32v(p.size.height);
            pages.u32v(w.string(p.imageName));
        }
        writeFrames(w, atlas.frames());
        return w.finish(AssetKind::Atlas);
    });
}

Result<std::vector<u8>> encodeSheet(const SpriteSheet& sheet) {
    return detail::guarded([&]() -> Result<std::vector<u8>> {
        Writer w;
        Bytes& pages = w.section(kPages, kPageRecord).bytes;
        pages.u32v(sheet.imageSize().width);
        pages.u32v(sheet.imageSize().height);
        pages.u32v(w.string(sheet.imageName()));
        writeFrames(w, sheet.frames());
        return w.finish(AssetKind::Sheet);
    });
}

Result<std::vector<u8>> encodeClips(const SpriteClipSet& set) {
    return detail::guarded([&]() -> Result<std::vector<u8>> {
        // CLIP 구역: 독립 클립이 먼저, 그 뒤로 방향별 클립의 클립. DIRC 가 자기 몫의 시작을 가리킨다
        Writer w;
        w.section(kClips, kClipRecord);
        for (const SpriteClip& c : set.clips) {
            if (c.empty()) {
                return makeError(ErrorCode::InvalidArgument, "cannot save an empty clip");
            }
            writeClip(w, c);
        }
        for (const DirectionalClip& d : set.directional) {
            if (d.empty()) {
                return makeError(ErrorCode::InvalidArgument, "cannot save an empty directional clip");
            }
            Bytes& b = w.section(kDirClips, kDirClipRecord).bytes;
            Bytes& entries = w.section(kDirEntries, kDirEntryRecord).bytes;
            b.u32v(w.string(d.name()));
            b.u32v(d.directionCount());
            b.u32v(static_cast<u32>(w.section(kClips, kClipRecord).bytes.data.size() / kClipRecord));
            for (const DirectionEntry& e : d.mapping().entries()) {
                entries.u32v(e.source);
                entries.u32v(e.flipX ? 1 : 0);
                entries.f32v(e.pivotOffset.x);
                entries.f32v(e.pivotOffset.y);
                entries.u32v(0);
            }
            for (const SpriteClip& c : d.clips()) {
                writeClip(w, c);
            }
        }
        return w.finish(AssetKind::ClipSet);
    });
}

Result<std::vector<u8>> encodeMetadata(const SpriteMetadataDocument& document) {
    if (auto ok = validateMetadata(document); !ok) {
        return ok.failure();
    }
    return detail::guarded([&]() -> Result<std::vector<u8>> {
        Writer w;
        Bytes& b = w.section(kSpriteMeta, kSpriteMetaRecord).bytes;
        for (const SpriteMetadataEntry& e : document.entries) {
            const SpritePivot pivot = e.pivot.value_or(SpritePivot{});
            b.u32v(w.string(e.sprite));
            b.u32v((e.pivot ? 1u : 0u) | (e.border ? 2u : 0u) | (e.durationMs ? 4u : 0u));
            b.u32v(static_cast<u32>(pivot.unit));
            b.f32v(pivot.x);
            b.f32v(pivot.y);
            writeBorder(b, e.border.value_or(SpriteBorder{}));
            b.u32v(e.durationMs.value_or(0));
            writeMetadata(w, b, e.metadata);
            b.u32v(0);
        }
        return w.finish(AssetKind::Metadata);
    });
}

Result<TextureAtlas> decodeAtlas(std::span<const u8> bytes) {
    return detail::guarded([&]() -> Result<TextureAtlas> {
        auto r = Reader::open(bytes, AssetKind::Atlas);
        if (!r) {
            return r.failure();
        }
        auto records = r->records(kPages, kPageRecord);
        if (!records) {
            return records.failure();
        }
        std::vector<AtlasPage> pages;
        pages.reserve(records->count);
        for (u32 i = 0; i < records->count; ++i) {
            Record rec = records->at(i);
            AtlasPage p;
            p.size.width = rec.u32v();
            p.size.height = rec.u32v();
            auto name = r->string(rec.u32v());
            if (!name) {
                return name.failure();
            }
            p.imageName = std::move(*name);
            pages.push_back(std::move(p));
        }
        auto frames = readFrames(*r);
        if (!frames) {
            return frames.failure();
        }
        return TextureAtlas::create(std::move(pages), std::move(*frames));
    });
}

Result<SpriteSheet> decodeSheet(std::span<const u8> bytes) {
    return detail::guarded([&]() -> Result<SpriteSheet> {
        auto r = Reader::open(bytes, AssetKind::Sheet);
        if (!r) {
            return r.failure();
        }
        auto pages = r->records(kPages, kPageRecord);
        if (!pages || pages->count != 1) {
            return corrupt("a sheet needs exactly one image record");
        }
        Record rec = pages->at(0);
        SizeU size;
        size.width = rec.u32v();
        size.height = rec.u32v();
        auto name = r->string(rec.u32v());
        if (!name) {
            return name.failure();
        }
        auto frames = readFrames(*r);
        if (!frames) {
            return frames.failure();
        }
        return SpriteSheet::create(std::move(*name), size, std::move(*frames));
    });
}

Result<SpriteClipSet> decodeClips(std::span<const u8> bytes) {
    return detail::guarded([&]() -> Result<SpriteClipSet> {
        auto r = Reader::open(bytes, AssetKind::ClipSet);
        if (!r) {
            return r.failure();
        }
        auto clips = r->records(kClips, kClipRecord);
        auto frames = r->records(kClipFrames, kClipFrameRecord);
        auto events = r->records(kClipEvents, kEventRecord);
        auto dirs = r->records(kDirClips, kDirClipRecord);
        auto entries = r->records(kDirEntries, kDirEntryRecord);
        if (!clips || !frames || !events || !dirs || !entries) {
            return corrupt("clip section is invalid");
        }
        ClipTables t{*clips, *frames, *events, Budget(frames->count), Budget(events->count)};
        // 방향별 클립의 몫은 뒤쪽에 빈틈없이 이어져 있다
        u32 next = clips->count;
        if (dirs->count > 0) {
            Record first = dirs->at(0);
            (void)first.u32v();
            (void)first.u32v();
            next = first.u32v();
            if (next > clips->count) {
                return corrupt("directional clip range is out of bounds");
            }
        }
        SpriteClipSet out;
        out.clips.reserve(next);
        for (u32 i = 0; i < next; ++i) {
            auto c = readClip(*r, t, i, false);
            if (!c) {
                return c.failure();
            }
            out.clips.push_back(std::move(*c));
        }
        u32 entryBegin = 0;
        for (u32 i = 0; i < dirs->count; ++i) {
            Record rec = dirs->at(i);
            auto name = r->string(rec.u32v());
            const u32 count = rec.u32v();
            const u32 begin = rec.u32v();
            if (!name) {
                return name.failure();
            }
            if (count == 0 || count > kMaxDirections || begin != next || !clips->contains(begin, count) ||
                !entries->contains(entryBegin, count)) {
                return corrupt("directional clip range is out of bounds");
            }
            std::vector<DirectionEntry> mapping;
            std::vector<SpriteClip> own;
            for (u32 k = 0; k < count; ++k) {
                Record e = entries->at(entryBegin + k);
                DirectionEntry entry;
                entry.source = e.u32v();
                const u32 flip = e.u32v();
                entry.pivotOffset.x = e.f32v();
                entry.pivotOffset.y = e.f32v();
                if (flip > 1) {
                    return corrupt("direction flip flag is invalid");
                }
                entry.flipX = flip == 1;
                mapping.push_back(entry);
                auto c = readClip(*r, t, begin + k, true);
                if (!c) {
                    return c.failure();
                }
                own.push_back(std::move(*c));
            }
            next += count;
            entryBegin += count;
            auto m = DirectionMapping::custom(std::move(mapping));
            if (!m) {
                return m.failure();
            }
            auto d = DirectionalClip::create(std::move(*name), std::move(own), std::move(*m));
            if (!d) {
                return d.failure();
            }
            out.directional.push_back(std::move(*d));
        }
        if (next != clips->count) {
            return corrupt("clip records are not fully used");
        }
        return out;
    });
}

Result<SpriteMetadataDocument> decodeMetadata(std::span<const u8> bytes) {
    return detail::guarded([&]() -> Result<SpriteMetadataDocument> {
        auto r = Reader::open(bytes, AssetKind::Metadata);
        if (!r) {
            return r.failure();
        }
        auto records = r->records(kSpriteMeta, kSpriteMetaRecord);
        auto meta = r->records(kMeta, kMetaRecord);
        if (!records || !meta) {
            return corrupt("metadata section is invalid");
        }
        Budget budget(meta->count);
        SpriteMetadataDocument out;
        out.entries.reserve(records->count);
        for (u32 i = 0; i < records->count; ++i) {
            Record rec = records->at(i);
            SpriteMetadataEntry e;
            auto name = r->string(rec.u32v());
            if (!name) {
                return name.failure();
            }
            e.sprite = std::move(*name);
            const u32 flags = rec.u32v();
            const u32 unit = rec.u32v();
            const f32 x = rec.f32v();
            const f32 y = rec.f32v();
            const SpriteBorder border = readBorder(rec);
            const u32 duration = rec.u32v();
            const u32 metaBegin = rec.u32v();
            const u32 metaCount = rec.u32v();
            if ((flags & 1u) != 0) {
                auto pivot = readPivot(static_cast<u16>(std::min(unit, 0xFFFFu)), x, y);
                if (!pivot) {
                    return pivot.failure();
                }
                e.pivot = *pivot;
            }
            if ((flags & 2u) != 0) {
                e.border = border;
            }
            if ((flags & 4u) != 0) {
                e.durationMs = duration;
            }
            auto m = readMetadata(*r, *meta, budget, metaBegin, metaCount);
            if (!m) {
                return m.failure();
            }
            e.metadata = std::move(*m);
            out.entries.push_back(std::move(e));
        }
        if (auto ok = validateMetadata(out); !ok) {
            return ok.failure();
        }
        return out;
    });
}

} // namespace spriteryta
