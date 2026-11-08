// Static grind edge provider; provenance and policy in grind_world.hpp.
#include "grind_world.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

namespace skate3::viewer::reference::grind {
namespace {

[[noreturn]] void fail(const std::string& message) { throw std::runtime_error(message); }
float fb(std::uint32_t w) { return std::bit_cast<float>(w); }
std::uint32_t ub(float f) { return std::bit_cast<std::uint32_t>(f); }
std::uint32_t be_word(const std::vector<std::uint8_t>& b, std::size_t at) {
    return (std::uint32_t(b.at(at)) << 24) | (std::uint32_t(b.at(at + 1)) << 16) | (std::uint32_t(b.at(at + 2)) << 8) |
           std::uint32_t(b.at(at + 3));
}
void put(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t w) {
    b.at(at) = std::uint8_t(w >> 24);
    b.at(at + 1) = std::uint8_t(w >> 16);
    b.at(at + 2) = std::uint8_t(w >> 8);
    b.at(at + 3) = std::uint8_t(w);
}

// ---- minimal JSON reader for the WMET manifest (serde_json Value semantics
// needed by provider.rs: object indexing, as_str, as_u64, as_bool, as_array) ----
struct Json {
    enum class Kind { null, boolean, number, string, array, object } kind = Kind::null;
    bool boolean{};
    std::optional<std::uint64_t> unsigned_integer; // serde_json PosInt (as_u64)
    std::string text;
    std::vector<Json> items;
    std::vector<std::pair<std::string, Json>> members;
    const Json& operator[](std::string_view key) const {
        static const Json null_value;
        if (kind != Kind::object) return null_value;
        // serde_json keeps the last duplicate key.
        const Json* found = &null_value;
        for (const auto& [k, v] : members)
            if (k == key) found = &v;
        return *found;
    }
    const std::string* as_str() const { return kind == Kind::string ? &text : nullptr; }
    std::optional<std::uint64_t> as_u64() const { return kind == Kind::number ? unsigned_integer : std::nullopt; }
    std::optional<bool> as_bool() const { return kind == Kind::boolean ? std::optional<bool>(boolean) : std::nullopt; }
    const std::vector<Json>* as_array() const { return kind == Kind::array ? &items : nullptr; }
};
class JsonParser {
public:
    explicit JsonParser(std::string_view s) : s_(s) {}
    Json parse() {
        Json v = value();
        space();
        if (at_ != s_.size()) bad();
        return v;
    }
private:
    [[noreturn]] void bad() { fail("Invalid WMET: malformed JSON"); }
    void space() {
        while (at_ < s_.size() && (s_[at_] == ' ' || s_[at_] == '\t' || s_[at_] == '\n' || s_[at_] == '\r')) ++at_;
    }
    char peek() {
        space();
        if (at_ >= s_.size()) bad();
        return s_[at_];
    }
    void expect(char c) {
        if (peek() != c) bad();
        ++at_;
    }
    bool literal(std::string_view word) {
        if (s_.substr(at_, word.size()) != word) return false;
        at_ += word.size();
        return true;
    }
    std::string string_token() {
        expect('"');
        std::string out;
        while (true) {
            if (at_ >= s_.size()) bad();
            const char c = s_[at_++];
            if (c == '"') return out;
            if (c != '\\') { out.push_back(c); continue; }
            if (at_ >= s_.size()) bad();
            const char e = s_[at_++];
            switch (e) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                if (at_ + 4 > s_.size()) bad();
                const unsigned code = static_cast<unsigned>(std::stoul(std::string(s_.substr(at_, 4)), nullptr, 16));
                at_ += 4;
                if (code < 0x80) out.push_back(static_cast<char>(code));
                else if (code < 0x800) { out.push_back(static_cast<char>(0xC0 | (code >> 6))); out.push_back(static_cast<char>(0x80 | (code & 0x3F))); }
                else { out.push_back(static_cast<char>(0xE0 | (code >> 12))); out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (code & 0x3F))); }
                break;
            }
            default: bad();
            }
        }
    }
    Json value() {
        Json v;
        const char c = peek();
        if (c == '{') {
            ++at_;
            v.kind = Json::Kind::object;
            if (peek() == '}') { ++at_; return v; }
            while (true) {
                std::string key = string_token();
                expect(':');
                v.members.emplace_back(std::move(key), value());
                if (peek() == ',') { ++at_; continue; }
                expect('}');
                return v;
            }
        }
        if (c == '[') {
            ++at_;
            v.kind = Json::Kind::array;
            if (peek() == ']') { ++at_; return v; }
            while (true) {
                v.items.push_back(value());
                if (peek() == ',') { ++at_; continue; }
                expect(']');
                return v;
            }
        }
        if (c == '"') { v.kind = Json::Kind::string; v.text = string_token(); return v; }
        if (literal("true")) { v.kind = Json::Kind::boolean; v.boolean = true; return v; }
        if (literal("false")) { v.kind = Json::Kind::boolean; v.boolean = false; return v; }
        if (literal("null")) return v;
        const std::size_t begin = at_;
        while (at_ < s_.size() && (std::isdigit(static_cast<unsigned char>(s_[at_])) || s_[at_] == '-' || s_[at_] == '+' ||
                                   s_[at_] == '.' || s_[at_] == 'e' || s_[at_] == 'E'))
            ++at_;
        if (begin == at_) bad();
        const std::string token(s_.substr(begin, at_ - begin));
        v.kind = Json::Kind::number;
        if (token.find_first_of("-.eE+") == std::string::npos && token.size() <= 20) {
            try {
                std::size_t used = 0;
                const unsigned long long n = std::stoull(token, &used, 10);
                if (used == token.size()) v.unsigned_integer = n;
            } catch (const std::out_of_range&) {
            }
        }
        return v;
    }
    std::string_view s_;
    std::size_t at_ = 0;
};

std::string json_string(const Json& value, const char* key) {
    const auto* s = value[key].as_str();
    if (!s) fail(std::string("WMET rail missing string ") + key);
    return *s;
}
std::uint64_t json_number(const Json& value, const char* key) {
    const auto n = value[key].as_u64();
    if (!n) fail(std::string("WMET rail missing unsigned ") + key);
    return *n;
}
std::uint64_t parse_id(const Json& value, const char* key) {
    std::string s = json_string(value, key);
    if (s.rfind("0x", 0) == 0) s = s.substr(2);
    // u64::from_str_radix(16): optional leading '+', digits only, no overflow.
    std::string_view digits(s);
    if (!digits.empty() && digits.front() == '+') digits.remove_prefix(1);
    if (digits.empty() || digits.size() > 16 ||
        !std::all_of(digits.begin(), digits.end(), [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; }))
        fail(std::string("Invalid WMET ") + key);
    return std::stoull(std::string(digits), nullptr, 16);
}

} // namespace

// ---- octree.rs ----
OctBounds OctBounds::identity_transformed() const {
    // 8258C1E0 still executes center/half-extent arithmetic for identity.
    OctBounds r;
    for (int i = 0; i < 3; ++i) {
        const float center = (max[i] + min[i]) * 0.5f;
        const float half = (max[i] - min[i]) * 0.5f;
        r.min[i] = center - half;
        r.max[i] = center + half;
    }
    return r;
}
bool OctBounds::overlaps(const OctBounds& b) const {
    for (int i = 0; i < 3; ++i)
        if (!(min[i] <= b.max[i] && b.min[i] <= max[i])) return false;
    return true;
}
OctBounds OctBounds::unite(const OctBounds& b) const {
    OctBounds r;
    for (int i = 0; i < 3; ++i) {
        r.min[i] = std::fmin(min[i], b.min[i]);
        r.max[i] = std::fmax(max[i], b.max[i]);
    }
    return r;
}
OctBounds OctBounds::padded() const {
    OctBounds r;
    for (int i = 0; i < 3; ++i) {
        r.min[i] = min[i] - 1.f;
        r.max[i] = max[i] + 1.f;
    }
    return r;
}
OctBounds OctBounds::cube() const {
    std::array<float, 3> half{}, center{};
    for (int i = 0; i < 3; ++i) half[i] = (max[i] - min[i]) * 0.5f;
    const float radius = std::fmax(std::fmax(half[0], half[1]), half[2]);
    for (int i = 0; i < 3; ++i) center[i] = (max[i] + min[i]) * 0.5f;
    OctBounds r;
    for (int i = 0; i < 3; ++i) {
        r.min[i] = center[i] - radius;
        r.max[i] = center[i] + radius;
    }
    return r;
}
OctBounds OctBounds::inner() const {
    // 82F838B0 loads 82098E30 = BECC_CCCD into 830BDD20: -0.4.
    OctBounds r;
    for (int i = 0; i < 3; ++i) {
        const float padding = (max[i] - min[i]) * fb(0xbecccccdu);
        r.min[i] = min[i] - padding;
        r.max[i] = max[i] + padding;
    }
    return r;
}
OctBounds OctBounds::child(std::size_t index) const {
    const OctBounds in = inner();
    OctBounds r;
    for (int i = 0; i < 3; ++i) {
        const bool high = (index & (std::size_t(1) << i)) != 0;
        r.min[i] = high ? in.min[i] : min[i];
        r.max[i] = high ? max[i] : in.max[i];
    }
    return r;
}
std::optional<std::pair<std::size_t, OctBounds>> OctBounds::containing_child(const OctBounds& entry) const {
    // 82AD6450: the side with the greater containment margin, ties low.
    const OctBounds in = inner();
    std::size_t index = 0;
    for (int i = 0; i < 3; ++i) {
        const float low_margin = entry.min[i] - in.min[i];
        const float high_margin = in.max[i] - entry.max[i];
        if (low_margin <= 0.f && high_margin <= 0.f) return std::nullopt;
        if (low_margin > high_margin) index |= std::size_t(1) << i;
    }
    return std::make_pair(index, child(index));
}
bool OctBounds::movable(const OctBounds& entry) const {
    // 82AD6530: strict comparisons.
    const OctBounds in = inner();
    for (int i = 0; i < 3; ++i)
        if (!(in.max[i] > entry.max[i] || entry.min[i] > in.min[i])) return false;
    return true;
}

Octree::Octree(const OctBounds& asset_bounds, std::vector<OctBounds> bounds) : bounds_(std::move(bounds)) {
    // Native entries and node links are uint16; 0xffff is the sentinel.
    if (bounds_.size() > 0xffff) fail("Native grind octree exceeds uint16 entry capacity");
    node_capacity_ = bounds_.size() / 2 + 1;
    nodes_.push_back(Node{asset_bounds.cube(), {}, {}});
    for (std::size_t index = 0; index < bounds_.size(); ++index) insert(index);
}
void Octree::insert(std::size_t entry) {
    std::size_t at = 0;
    while (true) {
        const OctBounds node_bounds = nodes_[at].bounds;
        bool inside = true;
        for (int i = 0; i < 3; ++i)
            if (!(bounds_[entry].min[i] >= node_bounds.min[i] && bounds_[entry].max[i] <= node_bounds.max[i])) inside = false;
        const auto target = inside ? node_bounds.containing_child(bounds_[entry]) : std::nullopt;
        if (!target) {
            nodes_[at].resident.push_back(entry);
            return;
        }
        const auto [slot, child_bounds] = *target;
        if (const auto child = nodes_[at].buckets[slot].child) {
            at = *child;
            continue;
        }
        const bool movable = child_bounds.movable(bounds_[entry]);
        auto& bucket = nodes_[at].buckets[slot];
        bucket.entries.emplace_back(entry, movable);
        const auto movable_count = std::count_if(bucket.entries.begin(), bucket.entries.end(), [](const auto& e) { return e.second; });
        if (movable_count > 3 && nodes_.size() < node_capacity_) split(at, slot, child_bounds);
        return;
    }
}
void Octree::split(std::size_t parent, std::size_t slot, const OctBounds& bounds) {
    // 82AD65D8: walk the old head-first list and prepend each redistributed entry.
    auto entries = std::move(nodes_[parent].buckets[slot].entries);
    nodes_[parent].buckets[slot].entries.clear();
    const std::size_t child = nodes_.size();
    nodes_[parent].buckets[slot].child = child;
    Node node{bounds, {}, {}};
    for (auto it = entries.rbegin(); it != entries.rend(); ++it) {
        const auto [entry, movable] = *it;
        if (movable) {
            const auto target = bounds.containing_child(bounds_[entry]);
            if (!target) fail("native movable predicate guarantees a containing child");
            node.buckets[target->first].entries.emplace_back(entry, target->second.movable(bounds_[entry]));
        } else {
            node.resident.push_back(entry);
        }
    }
    nodes_.push_back(std::move(node));
}
std::vector<std::size_t> Octree::query(const OctBounds& query, std::size_t limit) const {
    // 82AD6D18 pushes resident then ascending leaf lists; 82476158 consumes them
    // LIFO before the descending deferred child nodes.
    std::vector<std::size_t> result;
    if (limit == 0) return result;
    std::vector<std::size_t> stack{0};
    while (!stack.empty()) {
        const std::size_t index = stack.back();
        stack.pop_back();
        const Node& node = nodes_[index];
        std::vector<std::size_t> leaf_slots;
        for (std::size_t slot = 0; slot < 8; ++slot)
            if (node.bounds.child(slot).overlaps(query)) {
                if (node.buckets[slot].child) stack.push_back(*node.buckets[slot].child);
                else leaf_slots.push_back(slot);
            }
        for (auto s = leaf_slots.rbegin(); s != leaf_slots.rend(); ++s) {
            const auto& entries = node.buckets[*s].entries;
            for (auto e = entries.rbegin(); e != entries.rend(); ++e)
                if (bounds_[e->first].overlaps(query)) {
                    result.push_back(e->first);
                    if (result.size() == limit) return result;
                }
        }
        for (auto e = node.resident.rbegin(); e != node.resident.rend(); ++e)
            if (bounds_[*e].overlaps(query)) {
                result.push_back(*e);
                if (result.size() == limit) return result;
            }
    }
    return result;
}

// ---- spline.rs ----
std::vector<std::uint8_t> build_spline_blob(const std::vector<assets::SkateRail>& rails) {
    // TU3 82C1EEF0 reads the rail count with lhz +2.
    if (rails.size() > 0xFFFFu) fail("Pegasus spline table exceeds its uint16 rail count");
    struct Record {
        std::array<std::uint32_t, 6> header{};
        std::vector<std::array<std::uint32_t, 30>> segments;
    };
    std::vector<Record> records;
    for (const auto& rail : rails) {
        Record record;
        if (!rail.native.empty()) {
            const auto& raw = rail.native;
            if (raw.size() < 28) fail("Truncated native rail " + rail.name);
            // .skate is little endian; Pegasus blobs are big endian.
            std::vector<std::uint32_t> words(raw.size() / 4);
            for (std::size_t i = 0; i < words.size(); ++i)
                words[i] = std::uint32_t(raw[4 * i]) | (std::uint32_t(raw[4 * i + 1]) << 8) | (std::uint32_t(raw[4 * i + 2]) << 16) |
                           (std::uint32_t(raw[4 * i + 3]) << 24);
            for (std::size_t i = 0; i < 6; ++i) record.header[i] = words[i];
            // u64 fields use low/high words in the package.
            std::swap(record.header[0], record.header[1]);
            std::swap(record.header[2], record.header[3]);
            if (words[6] != (raw.size() - 28) / 120 || (raw.size() - 28) % 120 != 0)
                fail("Invalid native rail segment count: " + rail.name);
            for (std::size_t at = 7; at + 30 <= words.size(); at += 30) {
                std::array<std::uint32_t, 30> segment{};
                for (std::size_t j = 0; j < 30; ++j) segment[j] = words[at + j];
                record.segments.push_back(segment);
            }
        } else {
            if (rail.points.size() < 2) fail("Rail " + rail.name + " needs two points");
            std::uint64_t id = 1469598103934665603ull;
            const auto mix = [&](std::uint8_t byte) { id = (id ^ byte) * 1099511628211ull; };
            for (const char c : rail.name) mix(static_cast<std::uint8_t>(c));
            for (const auto& p : rail.points)
                for (const float f : p) {
                    const std::uint32_t w = ub(f);
                    mix(std::uint8_t(w >> 24)); mix(std::uint8_t(w >> 16)); mix(std::uint8_t(w >> 8)); mix(std::uint8_t(w));
                }
            record.header = {std::uint32_t(id >> 32), std::uint32_t(id), 0x2c701707u, 0x0007004au, 0u, 0u};
            auto points = rail.points;
            const auto first = points.front(), last = points.back();
            // Closed authored polylines retain their final edge, even when short.
            if (rail.closed && first != last) points.push_back(first);
            for (std::size_t k = 0; k + 1 < points.size(); ++k) {
                const auto& start = points[k];
                const auto& end = points[k + 1];
                std::array<std::uint32_t, 30> segment{};
                for (std::size_t i = 0; i < 3; ++i) {
                    const float delta = end[i] - start[i];
                    segment[i] = ub(-2.f * delta);
                    segment[4 + i] = ub(3.f * delta);
                    segment[12 + i] = ub(start[i]);
                    segment[20 + i] = ub(std::fmin(start[i], end[i]));
                    segment[24 + i] = ub(std::fmax(start[i], end[i]));
                }
                segment[15] = ub(1.f);
                record.segments.push_back(segment);
            }
        }
        if (record.segments.empty()) fail("Rail " + rail.name + " has no segments");
        for (const auto& s : record.segments) {
            for (std::size_t i = 0; i < 28; ++i)
                if (!std::isfinite(fb(s[i]))) fail("Non-finite spline data in " + rail.name);
            for (std::size_t i = 0; i < 3; ++i)
                if (fb(s[20 + i]) > fb(s[24 + i])) fail("Inverted spline bounds in " + rail.name);
        }
        records.push_back(std::move(record));
    }
    std::size_t count = 0;
    for (const auto& r : records) count += r.segments.size();
    const std::size_t base = 16 + records.size() * 32;
    const std::size_t size = count * 144 + base;
    if (size > 0xFFFFFFFFu) fail("Spline blob exceeds uint32 offsets");
    std::vector<std::uint8_t> bytes(size, 0);
    put(bytes, 0, static_cast<std::uint32_t>(records.size()));
    put(bytes, 4, static_cast<std::uint32_t>(count));
    put(bytes, 8, 16);
    put(bytes, 12, static_cast<std::uint32_t>(base));
    std::size_t at = base;
    for (std::size_t index = 0; index < records.size(); ++index) {
        const auto& [header, segments] = records[index];
        const std::size_t r = 16 + index * 32;
        for (std::size_t i = 0; i < 5; ++i) put(bytes, r + i * 4, header[i]);
        put(bytes, r + 20, static_cast<std::uint32_t>(at));
        put(bytes, r + 24, static_cast<std::uint32_t>(at + (segments.size() - 1) * 144));
        put(bytes, r + 28, header[5]);
        for (std::size_t i = 0; i < segments.size(); ++i) {
            for (std::size_t j = 0; j < 30; ++j) put(bytes, at + j * 4, segments[i][j]);
            put(bytes, at + 120, static_cast<std::uint32_t>(r));
            if (i > 0) put(bytes, at + 124, static_cast<std::uint32_t>(at - 144));
            if (i + 1 < segments.size()) put(bytes, at + 128, static_cast<std::uint32_t>(at + 144));
            at += 144;
        }
    }
    return bytes;
}

void decode_spline_blob(const std::vector<std::uint8_t>& bytes, std::vector<Primitive>& primitives,
                        std::vector<PrimitiveMetadata>& metadata) {
    primitives.clear();
    metadata.clear();
    const std::size_t base = be_word(bytes, 12);
    const std::uint32_t count = be_word(bytes, 4);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t s = base + i * 144;
        const std::size_t r = be_word(bytes, s + 120);
        std::array<G4, 4> c{};
        for (std::size_t v = 0; v < 4; ++v)
            for (std::size_t j = 0; j < 4; ++j) c[v][j] = fb(be_word(bytes, s + v * 16 + j * 4));
        const auto& [a, b, cc, d] = c;
        G4 end{};
        for (std::size_t j = 0; j < 4; ++j) end[j] = (a[j] + b[j]) + (cc[j] + d[j]);
        float length = 0.f;
        for (std::size_t j = 0; j < 3; ++j) length += (end[j] - d[j]) * (end[j] - d[j]);
        if (!std::isfinite(length)) fail("Spline segment " + std::to_string(i) + " has a non-finite contact chord");
        // Original 82C1E568 / 82C1F098 emit every segment (no knot filtering).
        const float horizontal_tolerance = fb(0x37800000u);
        const bool vertical = std::fabs(end[0] - d[0]) <= horizontal_tolerance && std::fabs(end[2] - d[2]) <= horizontal_tolerance;
        primitives.push_back(Primitive{d, end, static_cast<std::uint64_t>((r - 16) / 32 + 1)});
        PrimitiveMetadata m;
        m.spline_guids = {(std::uint64_t(be_word(bytes, r)) << 32) | be_word(bytes, r + 4),
                          (std::uint64_t(be_word(bytes, r + 8)) << 32) | be_word(bytes, r + 12)};
        m.segment_index = static_cast<std::uint32_t>((s - be_word(bytes, r + 20)) / 144);
        m.flags = vertical ? 0x80000000u : 0u;
        metadata.push_back(m);
    }
}

// ---- provider.rs ----
StaticProvider StaticProvider::from_map(const std::vector<assets::SkateRail>& rails,
                                        const std::vector<assets::SkateExtension>& extensions) {
    if (rails.empty()) return {};
    if (std::all_of(rails.begin(), rails.end(), [](const auto& r) { return r.native.empty(); })) return authored(rails);
    const assets::SkateExtension* extension = nullptr;
    std::size_t wmet = 0;
    for (const auto& e : extensions)
        if (std::string_view(e.tag.data(), 4) == "WMET") {
            if (wmet++ == 0) extension = &e;
        }
    if (!extension) fail("Stock grind provider requires WMET source identity metadata");
    if (extension->schema != 1 || wmet != 1) fail("Expected exactly one WMET schema 1 extension");
    const Json manifest =
        JsonParser(std::string_view(reinterpret_cast<const char*>(extension->payload.data()), extension->payload.size())).parse();
    const auto* records = manifest["grind_splines"].as_array();
    if (!records) fail("WMET grind_splines array missing");
    // The map's own rails have WMET records; HOST skate.Park objects merged at load (assets::merge_skate_object) append theirs,
    // already placed in world space and named "object:<instance>/...", after them.
    const std::size_t stock = records->size();
    const auto* mode = manifest["grind_coordinate_policy"]["mode"].as_str();
    if (stock && (!mode || *mode != "world_space")) fail("Static grind provider requires verified world_space spline payloads");
    if (stock > rails.size()) fail("WMET/package rail count mismatch");
    for (std::size_t rail = stock; rail < rails.size(); ++rail)
        if (!rails[rail].name.starts_with("object:") || rails[rail].name.find('/') == std::string::npos)
            fail("WMET/package rail count mismatch");
    const auto bytes = build_spline_blob(rails);
    StaticProvider provider;
    decode_spline_blob(bytes, provider.primitives_, provider.metadata_);
    const auto word = [&](std::size_t at) { return be_word(bytes, at); };
    struct Source {
        std::string stream_file, asset_id;
        std::uint64_t section_index{}, section_offset{};
        bool operator==(const Source&) const = default;
    };
    std::vector<std::pair<Source, std::vector<std::size_t>>> grouped;
    std::vector<OctBounds> spatial_bounds;
    spatial_bounds.reserve(provider.primitives_.size());
    std::size_t ordinal = 0;
    for (std::size_t rail = 0; rail < rails.size(); ++rail) {
        const auto& package_rail = rails[rail];
        if (package_rail.native.empty()) fail("Stock rail " + package_rail.name + " lacks native cubic payload");
        const std::size_t header = 16 + rail * 32;
        const std::size_t first = word(header + 20);
        const std::size_t last = word(header + 24);
        const std::size_t count = (last - first) / 144 + 1;
        Source source;
        if (rail >= stock) { // a placed object: one source (search group) per object instance
            source = Source{"object", package_rail.name.substr(0, package_rail.name.find('/')), 0, 0};
        } else {
            const Json& record = (*records)[rail];
            source = Source{json_string(record, "stream_file"), json_string(record, "asset_id"), json_number(record, "section_index"),
                            json_number(record, "section_offset")};
            const std::uint64_t source_rail = json_number(record, "rail_index");
            const std::string expected_name =
                source.asset_id + "_" + std::to_string(source.section_index) + "_" + std::to_string(source_rail);
            if (package_rail.name != expected_name) fail("Stock rail provenance/name mismatch: " + package_rail.name);
            const std::uint64_t spline_id = (std::uint64_t(word(header)) << 32) | word(header + 4);
            const std::uint64_t type_signature = (std::uint64_t(word(header + 8)) << 32) | word(header + 12);
            const auto closed = record["closed"].as_bool();
            if (parse_id(record, "spline_id") != spline_id || json_number(record, "segment_count") != count ||
                parse_id(record, "type_signature") != type_signature || json_number(record, "flags") != word(header + 16) ||
                json_number(record, "trailing_word") != word(header + 28) || !closed || *closed != package_rail.closed)
                fail("Stock rail native identity/count mismatch: " + package_rail.name);
        }
        std::size_t asset = grouped.size();
        for (std::size_t g = 0; g < grouped.size(); ++g)
            if (grouped[g].first == source) { asset = g; break; }
        if (asset == grouped.size()) grouped.emplace_back(source, std::vector<std::size_t>{});
        for (std::size_t segment = 0; segment < count; ++segment) {
            const std::size_t at = first + 144 * segment;
            OctBounds b;
            for (int i = 0; i < 3; ++i) {
                b.min[i] = fb(word(at + 80 + i * 4));
                b.max[i] = fb(word(at + 96 + i * 4));
            }
            spatial_bounds.push_back(b.identity_transformed());
            grouped[asset].second.push_back(ordinal);
            ++ordinal;
        }
    }
    for (auto& [source, indices] : grouped) {
        if (indices.empty()) fail("Empty stock grind source section");
        OctBounds bounds = spatial_bounds[indices[0]];
        for (std::size_t k = 1; k < indices.size(); ++k) bounds = bounds.unite(spatial_bounds[indices[k]]);
        bounds = bounds.padded();
        std::vector<OctBounds> local;
        local.reserve(indices.size());
        for (const std::size_t i : indices) local.push_back(spatial_bounds[i]);
        Asset a{bounds, std::move(indices), std::nullopt};
        a.tree.emplace(bounds, std::move(local));
        provider.assets_.push_back(std::move(a));
    }
    provider.static_count_ = provider.primitives_.size();
    return provider;
}

StaticProvider StaticProvider::authored(const std::vector<assets::SkateRail>& rails) {
    const auto bytes = build_spline_blob(rails);
    StaticProvider provider;
    decode_spline_blob(bytes, provider.primitives_, provider.metadata_);
    std::vector<OctBounds> authored_bounds;
    for (const auto& p : provider.primitives_) {
        OctBounds b;
        for (int i = 0; i < 3; ++i) {
            b.min[i] = std::fmin(p.start[i], p.end[i]);
            b.max[i] = std::fmax(p.start[i], p.end[i]);
        }
        authored_bounds.push_back(b);
    }
    if (!authored_bounds.empty()) {
        OctBounds bounds = authored_bounds[0];
        for (std::size_t k = 1; k < authored_bounds.size(); ++k) bounds = bounds.unite(authored_bounds[k]);
        bounds = bounds.padded();
        std::vector<std::size_t> indices(provider.primitives_.size());
        for (std::size_t i = 0; i < indices.size(); ++i) indices[i] = i;
        Asset a{bounds, std::move(indices), std::nullopt};
        a.tree.emplace(bounds, authored_bounds);
        provider.assets_.push_back(std::move(a));
    }
    provider.static_count_ = provider.primitives_.size();
    return provider;
}

std::vector<std::size_t> StaticProvider::query(const std::array<float, 3>& min, const std::array<float, 3>& max) const {
    for (int i = 0; i < 3; ++i)
        if (!std::isfinite(min[i]) || !std::isfinite(max[i]) || min[i] > max[i]) fail("Invalid grind query bounds");
    const OctBounds query{min, max};
    std::array<float, 3> delta{};
    for (int i = 0; i < 3; ++i) delta[i] = min[i] - max[i];
    const float square = (delta[0] * delta[0] + delta[1] * delta[1]) + delta[2] * delta[2];
    if (!(square > fb(0x37800000u))) return {};
    std::vector<std::size_t> result;
    for (const auto& asset : assets_) {
        if (!asset.bounds.overlaps(query)) continue;
        for (const std::size_t local : asset.tree->query(query, 40 - result.size())) result.push_back(asset.indices[local]);
        if (result.size() == 40) break;
    }
    // ==== park grinds ==== 82C1EAD8 then calls the living-world provider (dword_8308469C vt+4) and the terrain manager
    // (dword_830846A0 vt+4) with the same box; each adds while the result holds fewer than 0x28 and stops when it is full.
    // (1) LWDynamicObjectMan vt+4 82C4C4E0 (vtable 0x82323318; shared with LWVehicleMan): per entity, skip it when its matrix
    // translation is >= 15 m from the box centre (82C4C5D0..5F4: msum3 of (r3 - (min + max) * 0.5) >= 225.0f at 0x822F8F68),
    // else every segment of its grind splines whose AABB through the matrix overlaps the box.
    if (result.size() < 40 && !objects_.empty()) {
        std::array<float, 3> centre{};
        for (int i = 0; i < 3; ++i) centre[i] = (min[i] + max[i]) * 0.5f;
        for (const auto& o : objects_) {
            float d[3];
            for (int i = 0; i < 3; ++i) d[i] = o.source.rows[3][static_cast<std::size_t>(i)] - centre[static_cast<std::size_t>(i)];
            if ((d[0] * d[0] + d[1] * d[1]) + d[2] * d[2] >= fb(0x43610000u)) continue;
            for (std::size_t k = 0; k < o.count; ++k)
                if (o.segment_bounds[k].overlaps(query)) {
                    result.push_back(o.first + k);
                    if (result.size() == 40) return result;
                }
        }
    }
    // (2) the terrain manager vt+4 82868860 (vtable 0x82315440): the pieces of its octree (TM+0x3B64) that the box meets, not
    // ghosts (piece +0xC0), whose model AABB (modelData +0x40) through the piece matrix overlaps the box -> 82C1F098 with the
    // model's tSplineData (modelData +0x88) and that matrix.
    if (result.size() < 40)
        for (const auto& p : pieces_) {
            if (!p.bounds.overlaps(query)) continue;
            for (std::size_t k = 0; k < p.count; ++k)
                if (p.segment_bounds[k].overlaps(query)) {
                    result.push_back(p.first + k);
                    if (result.size() == 40) return result;
                }
        }
    return result;
}

// ==== park grinds ====
namespace {
using Rows = std::array<std::array<float, 4>, 4>;
// x r0 + y r1 + z r2 + r3 as the vmaddfp chains of 82C1F098 / 82C4C4E0 order it: ((r0 x + r3) + r1 y) + r2 z, each step fused.
G4 placed_point(const Rows& r, const G4& p) {
    G4 out{};
    for (std::size_t j = 0; j < 4; ++j) out[j] = std::fma(r[2][j], p[2], std::fma(r[1][j], p[1], std::fma(r[0][j], p[0], r[3][j])));
    return out;
}
// AABBoxTemplate::Transform 8258C1E0: centre c = (min + max) * 0.5 through the rows ((r0 cx + r3) + r1 cy) + r2 cz; extent
// e = (max - min) * 0.5 through the absolute rows (|r0| ex + |r1| ey) + |r2| ez (|r1| ey first); result [c - e, c + e].
OctBounds placed_bounds(const Rows& r, const std::array<float, 3>& lo, const std::array<float, 3>& hi) {
    float c[3], e[3];
    for (std::size_t i = 0; i < 3; ++i) { c[i] = (hi[i] + lo[i]) * 0.5f; e[i] = (hi[i] - lo[i]) * 0.5f; }
    OctBounds b;
    for (std::size_t j = 0; j < 3; ++j) {
        const float centre = std::fma(r[2][j], c[2], std::fma(r[1][j], c[1], std::fma(r[0][j], c[0], r[3][j])));
        const float extent = std::fma(std::fabs(r[2][j]), e[2], std::fma(std::fabs(r[0][j]), e[0], std::fabs(r[1][j]) * e[1]));
        b.min[j] = centre - extent;
        b.max[j] = centre + extent;
    }
    return b;
}
float native_float(const std::vector<std::uint8_t>& raw, std::size_t at) {
    std::uint32_t w = 0;
    for (std::size_t k = 0; k < 4; ++k) w |= std::uint32_t(raw[at + k]) << (8 * k); // .skate / park model rails are little endian
    return fb(w);
}
} // namespace

void StaticProvider::place(Placed& p) {
    const Rows& rows = p.source.rows;
    p.bounds = placed_bounds(rows, p.source.bounds_min, p.source.bounds_max);
    std::size_t at = p.first;
    for (const auto& rail : *p.source.rails) {
        const std::size_t segments = (rail.native.size() - 28) / 120;
        for (std::size_t s = 0; s < segments; ++s, ++at) {
            const std::size_t base = 28 + s * 120;
            std::array<G4, 4> c{}; // A, B, C, D (segment +0 / +0x10 / +0x20 / +0x30)
            for (std::size_t v = 0; v < 4; ++v)
                for (std::size_t j = 0; j < 4; ++j) c[v][j] = native_float(rail.native, base + v * 16 + j * 4);
            G4 end{};
            for (std::size_t j = 0; j < 4; ++j) end[j] = (c[0][j] + c[1][j]) + (c[2][j] + c[3][j]);
            std::array<float, 3> lo{}, hi{};
            for (std::size_t i = 0; i < 3; ++i) { lo[i] = native_float(rail.native, base + 80 + i * 4); hi[i] = native_float(rail.native, base + 96 + i * 4); }
            p.segment_bounds[at - p.first] = placed_bounds(rows, lo, hi);
            Primitive& prim = primitives_[at];
            prim.start = placed_point(rows, c[3]);
            prim.end = placed_point(rows, end);
            // 82C1F098 (82C1F25C..F284): |end - start| in x and z (y and w zeroed) none > 2^-16 (0x820C1E98) -> bit 31. 82C4C4E0 writes
            // bit 31 from an unwritten stack word (r27 = var_14C): PROVISIONAL clear.
            const float tolerance = fb(0x37800000u);
            const bool vertical = p.vertical_flag && !(std::fabs(prim.end[0] - prim.start[0]) > tolerance) &&
                                  !(std::fabs(prim.end[2] - prim.start[2]) > tolerance);
            metadata_[at].flags = vertical ? 0x80000000u : 0u;
        }
    }
}

void StaticProvider::set_placed(std::vector<PlacedSplines> objects, std::vector<PlacedSplines> pieces) {
    primitives_.resize(static_count_);
    metadata_.resize(static_count_);
    objects_.clear();
    pieces_.clear();
    const auto add = [&](std::vector<Placed>& out, PlacedSplines source, bool piece) {
        if (!source.rails) return;
        Placed p;
        p.vertical_flag = piece;
        p.first = primitives_.size();
        for (std::size_t r = 0; r < source.rails->size(); ++r) {
            const auto& rail = (*source.rails)[r];
            if (rail.native.size() < 28 || (rail.native.size() - 28) % 120 != 0) fail("Placed grind rail " + rail.name + " is not a native rail");
            const std::pair<std::uint64_t, std::size_t> key{source.model, r};
            std::uint64_t owner = 0;
            for (const auto& [k, v] : placed_owners_) if (k == key) { owner = v; break; }
            if (!owner) { owner = 0x100000000ull + placed_owners_.size(); placed_owners_.push_back({key, owner}); } // HOST: TU3's header pointer
            const std::size_t segments = (rail.native.size() - 28) / 120;
            const auto word = [&](std::size_t at) {
                std::uint32_t w = 0;
                for (std::size_t k = 0; k < 4; ++k) w |= std::uint32_t(rail.native[at + k]) << (8 * k);
                return w;
            };
            for (std::size_t s = 0; s < segments; ++s) {
                primitives_.push_back(Primitive{{}, {}, owner});
                PrimitiveMetadata m;
                // the header's u64 words as the static blob reads them (low / high stored little endian)
                m.spline_guids = {(std::uint64_t(word(4)) << 32) | word(0), (std::uint64_t(word(12)) << 32) | word(8)};
                m.segment_index = static_cast<std::uint32_t>(s);
                metadata_.push_back(m);
            }
        }
        p.count = primitives_.size() - p.first;
        p.segment_bounds.resize(p.count);
        p.source = std::move(source);
        place(p);
        out.push_back(std::move(p));
    };
    for (auto& o : objects) add(objects_, std::move(o), false);
    for (auto& p : pieces) add(pieces_, std::move(p), true);
}

void StaticProvider::move_object(std::size_t object, const std::array<std::array<float, 4>, 4>& rows) {
    if (object >= objects_.size()) return;
    objects_[object].source.rows = rows;
    place(objects_[object]);
}

} // namespace skate3::viewer::reference::grind
