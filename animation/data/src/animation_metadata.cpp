#include "skate3/anim/animation_metadata.hpp"
#include <bit>
#include <cmath>
#include <optional>
#include <stdexcept>

// Port of skate-data animation_metadata.rs (validation, lookup, merge) and
// animation_metadata/{native,blend_space,selection_space}.rs (lossless
// original ABIN metadata layouts; no pose codec or numerical decoder).
namespace skate3::anim {
namespace {

using abin::Error;
using abin::Reader;
using abin::RecordHeader;

[[noreturn]] void fail(const std::string& message) { throw std::runtime_error(message); }

bool finite(std::uint32_t bits) { return std::isfinite(std::bit_cast<float>(bits)); }

std::size_t checked_mul(std::size_t a, std::size_t b, std::size_t at, const char* what) {
    if (a != 0 && b > SIZE_MAX / a) throw Error(at, what);
    return a * b;
}

void validate_name(std::string_view name, std::size_t length) {
    bool ok = !name.empty() && name.size() <= length;
    for (const char c : name) ok = ok && ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_');
    if (!ok) fail("Invalid canonical FastString name \"" + std::string(name) + "\"");
}

// Clip header 827B8AB0 / attribute 82D164F8. Original GetAttribute 82D25CA0
// advances by the record's first word.
ClipMetadata read_clip(Reader r, const RecordHeader& h, const abin::Clip& clip) {
    std::size_t at = clip.attribute_offset;
    ClipMetadata out{h.name, h.offset, clip.fps_bits, clip.frame_count_bits, clip.base_speed_bits, clip.flags, {}};
    out.attributes.reserve(clip.attribute_count);
    for (unsigned i = 0; i < clip.attribute_count; ++i) {
        const std::size_t size = r.u32(at);
        if (size < 48) throw Error(at, "attribute record smaller than header");
        if (size > SIZE_MAX - at) throw Error(at, "attribute size overflow");
        const std::size_t end = at + size;
        const Reader a = r.bounded({at, end});
        if (at > SIZE_MAX - 51) throw Error(at, "attribute alignment overflow");
        const std::size_t data = (at + 51) & ~std::size_t{15};
        if (end < data) throw Error(at, "attribute payload outside record");
        const auto payload = a.take(data, end - data);
        if (payload.size() % 4 != 0) throw Error(at, "unaligned attribute payload");
        ClipAttribute attribute;
        attribute.name = a.name(at + 12, 5);
        attribute.type_id = a.u8(at + 32);
        attribute.begin_bits = a.u32(at + 4);
        attribute.end_bits = a.u32(at + 8);
        attribute.payload_words.reserve(payload.size() / 4);
        for (std::size_t w = 0; w < payload.size(); w += 4)
            attribute.payload_words.push_back(std::uint32_t(payload[w]) << 24 | std::uint32_t(payload[w + 1]) << 16 |
                                              std::uint32_t(payload[w + 2]) << 8 | payload[w + 3]);
        attribute.source_offset = at;
        out.attributes.push_back(std::move(attribute));
        at = end;
    }
    return out;
}

// Type 7 construction 82D1B5B8: count +8, parameter +16, child names +36.
PhaseBlendMetadata read_phase_blend(Reader r, const RecordHeader& h) {
    const std::size_t p = h.payload_offset;
    const std::size_t count = r.u32(p + 8);
    r.take(p + 36, checked_mul(count, 24, p, "PhaseBlend child count overflow"));
    PhaseBlendMetadata out{h.name, h.offset, {}, {}};
    for (std::size_t i = 0; i < count; ++i) out.children.push_back(r.name(p + 36 + 24 * i, 6));
    out.parameter = r.name(p + 16, 5);
    return out;
}

// Type 8 construction 82D1B5B8 keeps the first name as authored default.
// Child/value order matters: runtime chooses the first matching value.
SelectorMetadata read_selector(Reader r, const RecordHeader& h) {
    const std::size_t p = h.payload_offset;
    const std::size_t count = r.u32(p + 28);
    const std::size_t names_size = checked_mul(count == 0 ? 1 : count, 24, p, "Selector child count overflow");
    const std::size_t keys_size = checked_mul(count, 20, p, "Selector key count overflow");
    const std::size_t names = r.relative(p, r.u32(p + 20), names_size).begin;
    const std::size_t keys = r.relative(p, r.u32(p + 24), keys_size).begin;
    SelectorMetadata out;
    out.name = h.name;
    out.source_offset = h.offset;
    out.parameter = r.name(p, 5);
    out.default_child = r.name(names, 6);
    for (std::size_t i = 0; i < count; ++i) out.children.push_back(r.name(names + 24 * i, 6));
    for (std::size_t i = 0; i < count; ++i) out.values.push_back(r.name(keys + 20 * i, 5));
    return out;
}

// Andale type 6: construction 82D1B8D0, layout 82D22DA0, simplex 82D23898.
BlendSpaceMetadata read_blend_space(Reader r, const RecordHeader& h) {
    const std::size_t p = h.payload_offset;
    const std::size_t count = r.u32(p);
    const std::size_t names =
        r.relative(p, r.u32(p + 4), checked_mul(count, 24, p, "BlendSpace count overflow")).begin;
    const std::size_t q = r.relative(p, r.u32(p + 12), 44).begin;
    const Reader space = r.bounded(r.relative(q, 0, r.u32(q)));
    const std::size_t d = space.u32(q + 28);
    if (d == 0 || d > 4 || d > r.u32(p + 16)) throw Error(q + 28, "invalid BlendSpace dimension");
    const std::size_t params = space.relative(q, space.u32(q + 32), d * 20).begin;
    const std::size_t simplex_count = space.u32(q + 36);
    // Every record must at least contain its header; bound the count before allocating.
    space.relative(q, space.u32(q + 40), checked_mul(simplex_count, 20, q, "BlendSpace simplex count overflow"));
    std::size_t at = space.relative(q, space.u32(q + 40), 20).begin;
    BlendSpaceMetadata out;
    out.name = h.name;
    out.source_offset = h.offset;
    for (std::size_t n = 0; n < simplex_count; ++n) {
        const std::size_t size = space.u32(at);
        const Reader s = space.bounded(space.relative(at, 0, size));
        if (s.u32(at + 16) != d + 1) throw Error(at + 16, "BlendSpace matrix dimension mismatch");
        s.take(at + 20, (d + 1) * (d + 1) * 4);
        const std::size_t indices = s.relative(at, s.u32(at + 4), (d + 1) * 4).begin;
        const std::size_t scales = s.relative(at, s.u32(at + 8), (d + 1) * 4).begin;
        const std::size_t normals = s.relative(at, s.u32(at + 12), (d + 1) * (d + 1) * 4).begin;
        BlendSimplexMetadata simplex;
        for (std::size_t i = 0; i <= d; ++i) {
            const std::size_t normal = normals + i * (d + 1) * 4;
            if (s.u32(normal) != d) throw Error(normal, "BlendSpace normal dimension mismatch");
            simplex.children.push_back(s.u32(indices + i * 4));
            simplex.scale_bits.push_back(s.u32(scales + i * 4));
            std::vector<std::uint32_t> vertex, normal_row;
            for (std::size_t j = 0; j < d; ++j) vertex.push_back(s.u32(at + 20 + (i * (d + 1) + j) * 4));
            for (std::size_t j = 0; j < d; ++j) normal_row.push_back(s.u32(normal + 4 + j * 4));
            simplex.vertex_bits.push_back(std::move(vertex));
            simplex.normal_bits.push_back(std::move(normal_row));
        }
        out.simplexes.push_back(std::move(simplex));
        at += size;
    }
    for (std::size_t i = 0; i < d; ++i) out.parameters.push_back(space.name(params + i * 20, 5));
    for (std::size_t i = 0; i < count; ++i) out.children.push_back(r.name(names + i * 24, 6));
    return out;
}

// Type 11 layout from original 82D1BEA0, 82D26CC0 and 82D26FF8.
SelectionSpaceMetadata read_selection_space(Reader r, const RecordHeader& h) {
    const std::size_t p = h.payload_offset;
    const std::size_t count = r.u32(p);
    if (count > 10) throw Error(p, "selection parameter array exceeds native capacity");
    const std::size_t parameters_at = r.relative(p, r.u32(p + 4), count * 40).begin;
    const std::size_t candidates_count = r.u32(p + 8);
    const std::size_t candidates_at = r.relative(p, r.u32(p + 12), 4).begin;
    const std::size_t stride = r.u32(candidates_at);
    r.take(candidates_at, checked_mul(stride, candidates_count, p, "selection candidate size overflow"));
    if (stride < 32) throw Error(candidates_at, "selection candidate header too small");
    SelectionSpaceMetadata out;
    out.name = h.name;
    out.source_offset = h.offset;
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t at = parameters_at + i * 40;
        out.parameters.push_back({r.name(at, 6), r.u32(at + 24), r.u32(at + 28), r.u32(at + 32), r.u32(at + 36)});
    }
    for (std::size_t i = 0; i < candidates_count; ++i) {
        const std::size_t at = candidates_at + i * stride;
        const Reader child = r.bounded({at, at + stride});
        const std::size_t values = child.relative(at, child.u32(at + 28), count * 4).begin;
        SelectionCandidateMetadata candidate{child.name(at + 4, 6), {}};
        for (std::size_t j = 0; j < count; ++j) candidate.value_bits.push_back(child.u32(values + j * 4));
        out.candidates.push_back(std::move(candidate));
    }
    return out;
}

void validate(const BlendSpaceMetadata& t, std::uint64_t bytes) {
    validate_name(t.name, 36);
    const std::size_t d = t.parameters.size();
    if (t.source_offset >= bytes || d == 0 || d > 4 || t.children.size() < d + 1 || t.simplexes.empty())
        fail(t.name + ": invalid BlendSpace dimensions/offset");
    for (const auto& name : t.parameters) validate_name(name, 30);
    for (const auto& name : t.children) validate_name(name, 36);
    for (const auto& s : t.simplexes) {
        bool bad = s.children.size() != d + 1 || s.scale_bits.size() != d + 1 || s.vertex_bits.size() != d + 1 ||
                   s.normal_bits.size() != d + 1;
        for (const std::size_t i : s.children) bad = bad || i >= t.children.size();
        for (const auto* rows : {&s.vertex_bits, &s.normal_bits})
            for (const auto& row : *rows) {
                bad = bad || row.size() != d;
                for (const std::uint32_t v : row) bad = bad || !finite(v);
            }
        for (const std::uint32_t v : s.scale_bits) bad = bad || !finite(v);
        if (bad) fail(t.name + ": invalid BlendSpace simplex");
    }
}

void validate(const SelectionSpaceMetadata& t, std::uint64_t bytes) {
    validate_name(t.name, 36);
    if (t.source_offset >= bytes || t.parameters.size() > 10 || t.candidates.empty())
        fail(t.name + ": invalid selection space dimensions");
    for (const auto& p : t.parameters) {
        validate_name(p.name, 30);
        if (!finite(p.weight_bits) || !finite(p.minimum_bits) || !finite(p.maximum_bits))
            fail(t.name + ": nonfinite selection metric");
    }
    for (const auto& c : t.candidates) {
        validate_name(c.child, 36);
        bool bad = c.value_bits.size() != t.parameters.size();
        for (const std::uint32_t v : c.value_bits) bad = bad || !finite(v);
        if (bad) fail(t.name + ": invalid selection candidate");
    }
}

template <class T>
const std::vector<T>* find(const NamedRecords<T>& map, const std::string& name) {
    const auto it = map.find(name);
    return it == map.end() ? nullptr : &it->second;
}

} // namespace

AnimationMetadata AnimationMetadata::from_bank(const abin::Bank& bank, std::string source_bank,
                                               std::string source_sha256) {
    // Gather in bank order (reference native.rs), then validate (from_file).
    std::vector<ClipMetadata> clips;
    std::vector<PhaseBlendMetadata> phase_blends;
    std::vector<BlendSpaceMetadata> blend_spaces;
    std::vector<SelectorMetadata> selectors;
    std::vector<SelectionSpaceMetadata> selection_spaces;
    std::vector<std::pair<std::string, UnsupportedTree>> unsupported;
    const Reader reader(bank.bytes());
    for (const abin::Record& record : bank.records()) {
        const RecordHeader& h = record.header;
        const Reader r = reader.bounded(h.range());
        if (const auto* clip = std::get_if<abin::Clip>(&record.data)) {
            clips.push_back(read_clip(r, h, *clip));
        } else if (std::holds_alternative<abin::Opaque>(record.data)) {
            switch (h.type_id) {
            case 6: blend_spaces.push_back(read_blend_space(r, h)); break;
            case 7: phase_blends.push_back(read_phase_blend(r, h)); break;
            case 8: selectors.push_back(read_selector(r, h)); break;
            case 11: selection_spaces.push_back(read_selection_space(r, h)); break;
            default: unsupported.push_back({h.name, UnsupportedTree{h.offset, h.type_id}}); break;
            }
        }
    }

    const std::uint64_t source_bytes = bank.bytes().size();
    if (source_bank.empty() || source_sha256.size() != 64 ||
        source_sha256.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos || source_bytes < 48)
        fail("Invalid animation bank source identity");
    AnimationMetadata m;
    for (auto& clip : clips) {
        validate_name(clip.name, 36);
        const float fps = std::bit_cast<float>(clip.fps_bits);
        const float frames = std::bit_cast<float>(clip.frames_bits);
        const float base = std::bit_cast<float>(clip.base_speed_bits);
        if (!std::isfinite(fps) || !(fps > 0.f) || !std::isfinite(frames) || !(frames >= 1.f) ||
            !std::isfinite(base) || !(base > 0.f) || clip.source_offset >= source_bytes)
            fail(clip.name + ": invalid clip header");
        std::uint64_t previous = clip.source_offset;
        for (const auto& attribute : clip.attributes) {
            validate_name(attribute.name, 30);
            if (!finite(attribute.begin_bits) || !finite(attribute.end_bits) || attribute.source_offset <= previous ||
                attribute.source_offset >= source_bytes)
                fail(clip.name + ": invalid attribute record/order");
            const std::size_t minimum = attribute.type_id == 0 ? 1 : attribute.type_id == 1 ? 4
                                                                    : attribute.type_id == 3 ? 6
                                                                                             : 0;
            if (attribute.payload_words.size() < minimum) fail(clip.name + ": truncated " + attribute.name + " payload");
            previous = attribute.source_offset;
        }
        m.clips_[clip.name].push_back(std::move(clip));
    }
    for (auto& tree : phase_blends) {
        validate_name(tree.name, 36);
        validate_name(tree.parameter, 30);
        if (tree.children.size() < 2) fail(tree.name + ": PhaseBlend needs two children");
        if (tree.source_offset >= source_bytes) fail(tree.name + ": tree offset outside bank");
        for (const auto& child : tree.children) validate_name(child, 36);
        m.phase_blends_[tree.name].push_back(std::move(tree));
    }
    for (auto& tree : blend_spaces) {
        validate(tree, source_bytes);
        m.blend_spaces_[tree.name].push_back(std::move(tree));
    }
    for (auto& tree : selectors) {
        validate_name(tree.name, 36);
        validate_name(tree.parameter, 30);
        validate_name(tree.default_child, 36);
        if (tree.children.size() != tree.values.size()) fail(tree.name + ": selector key/child count mismatch");
        if (tree.source_offset >= source_bytes) fail(tree.name + ": tree offset outside bank");
        for (const auto& child : tree.children) validate_name(child, 36);
        for (const auto& value : tree.values) validate_name(value, 30);
        m.selectors_[tree.name].push_back(std::move(tree));
    }
    for (auto& tree : selection_spaces) {
        validate(tree, source_bytes);
        m.selection_spaces_[tree.name].push_back(std::move(tree));
    }
    for (auto& [name, tree] : unsupported) {
        validate_name(name, 36);
        if (tree.source_offset >= source_bytes) fail(name + ": tree offset outside bank");
        m.unsupported_[name].push_back(tree);
    }
    const auto add_origins = [&m](const auto& map) {
        for (const auto& entry : map) m.origins_.emplace(entry.first, 0);
    };
    add_origins(m.clips_);
    add_origins(m.phase_blends_);
    add_origins(m.blend_spaces_);
    add_origins(m.selectors_);
    add_origins(m.selection_spaces_);
    add_origins(m.unsupported_);
    m.sources_.push_back({source_bank, source_sha256, source_bytes});
    m.source_bank = std::move(source_bank);
    m.source_sha256 = std::move(source_sha256);
    return m;
}

void AnimationMetadata::merge(AnimationMetadata other) {
    for (const auto& entry : other.origins_)
        if (origins_.contains(entry.first)) fail("Animation bank merge collides at " + entry.first);
    const std::size_t base = sources_.size();
    for (const auto& [name, index] : other.origins_) origins_.emplace(name, base + index);
    sources_.insert(sources_.end(), other.sources_.begin(), other.sources_.end());
    clips_.merge(other.clips_);
    phase_blends_.merge(other.phase_blends_);
    blend_spaces_.merge(other.blend_spaces_);
    selectors_.merge(other.selectors_);
    selection_spaces_.merge(other.selection_spaces_);
    unsupported_.merge(other.unsupported_);
}

const BankSource* AnimationMetadata::source_for(std::string_view name) const {
    const auto it = origins_.find(abin::to_ascii_upper(name));
    return it == origins_.end() ? nullptr : &sources_[it->second];
}

const ClipMetadata& AnimationMetadata::clip(std::string_view requested) const {
    const std::string name = abin::to_ascii_upper(requested);
    validate_name(name, 36);
    const auto* records = find(clips_, name);
    if (!records || records->empty()) fail("Missing direct clip " + name);
    const ClipMetadata* best = &records->front();
    for (const auto& c : *records)
        if (c.source_offset >= best->source_offset) best = &c; // max_by_key keeps the last maximum
    return *best;
}

TreeMetadata AnimationMetadata::tree(std::string_view requested) const {
    const std::string name = abin::to_ascii_upper(requested);
    validate_name(name, 36);
    std::optional<std::uint64_t> last;
    const auto consider = [&last](std::uint64_t offset) {
        if (!last || offset > *last) last = offset;
    };
    const auto* clips = find(clips_, name);
    const auto* phase_blends = find(phase_blends_, name);
    const auto* blend_spaces = find(blend_spaces_, name);
    const auto* selectors = find(selectors_, name);
    const auto* selection_spaces = find(selection_spaces_, name);
    const auto* trees = find(unsupported_, name);
    if (clips) for (const auto& t : *clips) consider(t.source_offset);
    if (phase_blends) for (const auto& t : *phase_blends) consider(t.source_offset);
    if (blend_spaces) for (const auto& t : *blend_spaces) consider(t.source_offset);
    if (selectors) for (const auto& t : *selectors) consider(t.source_offset);
    if (selection_spaces) for (const auto& t : *selection_spaces) consider(t.source_offset);
    if (trees) for (const auto& t : *trees) consider(t.source_offset);
    if (last) {
        if (clips) for (const auto& t : *clips) if (t.source_offset == *last) return &t;
        if (phase_blends) for (const auto& t : *phase_blends) if (t.source_offset == *last) return &t;
        if (blend_spaces) for (const auto& t : *blend_spaces) if (t.source_offset == *last) return &t;
        if (selectors) for (const auto& t : *selectors) if (t.source_offset == *last) return &t;
        if (selection_spaces) for (const auto& t : *selection_spaces) if (t.source_offset == *last) return &t;
        if (trees)
            for (const auto& t : *trees)
                if (t.source_offset == *last)
                    fail("Animation " + name + " is tree type " + std::to_string(t.type_id) +
                         "; tree evaluation is required");
    }
    fail("Missing animation " + name + " in " + source_bank);
}

std::size_t AnimationMetadata::clip_count() const {
    std::size_t count = 0;
    for (const auto& entry : clips_) count += entry.second.size();
    return count;
}

} // namespace skate3::anim
