#pragma once
// Runtime clip metadata read directly from the stock Andale bank.
// Port of the Rust reference skate-data animation_metadata.rs plus
// animation_metadata/{native,blend_space,selection_space}.rs.
// Clock/attribute evaluation belongs to playback; this loader preserves bits
// and record order and rejects malformed or ambiguous source data
// (std::runtime_error / abin::Error). Layouts RECOVERED per reference:
// clip header 827B8AB0, attribute 82D164F8, tree lookup 82D1B5B8, blend space
// 82D1B8D0/82D22DA0/82D23898, selection space 82D1BEA0/82D26CC0/82D26FF8.
#include "skate3/anim/abin.hpp"
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace skate3::anim {

// Bank-relative record offsets are meaningful only with this source identity.
struct BankSource {
    std::string source_bank, source_sha256;
    std::uint64_t source_bytes{};
    bool operator==(const BankSource&) const = default;
};

struct ClipAttribute {
    std::string name;
    std::uint8_t type_id{};
    std::uint32_t begin_bits{}, end_bits{};
    // Raw aligned payload, including opaque curve data and padding. Consumers
    // select the lanes written by Attribute::Init for this type.
    std::vector<std::uint32_t> payload_words;
    std::uint64_t source_offset{};
};

struct ClipMetadata {
    std::string name;
    std::uint64_t source_offset{};
    std::uint32_t fps_bits{}, frames_bits{}, base_speed_bits{}, flags_word{};
    std::vector<ClipAttribute> attributes;
};

struct PhaseBlendMetadata {
    std::string name;
    std::uint64_t source_offset{};
    std::string parameter;
    std::vector<std::string> children;
};

struct SelectorMetadata {
    std::string name;
    std::uint64_t source_offset{};
    std::string parameter;
    std::string default_child; // Rust `default`: the first authored child name
    std::vector<std::string> children;
    std::vector<std::string> values;
};

// Andale type 6 simplex: construction 82D1B8D0, layout 82D22DA0, simplex 82D23898.
struct BlendSimplexMetadata {
    std::vector<std::size_t> children;
    // Spatial coordinates only; the serialized matrix also has a final column.
    std::vector<std::vector<std::uint32_t>> vertex_bits;
    std::vector<std::vector<std::uint32_t>> normal_bits;
    std::vector<std::uint32_t> scale_bits;
};

struct BlendSpaceMetadata {
    std::string name;
    std::uint64_t source_offset{};
    std::vector<std::string> parameters;
    std::vector<std::string> children;
    std::vector<BlendSimplexMetadata> simplexes;
};

// Andale type 11: 82D1BEA0, 82D26CC0 and 82D26FF8.
struct SelectionParameterMetadata {
    std::string name;
    std::uint32_t mode{}, weight_bits{}, minimum_bits{}, maximum_bits{};
};

struct SelectionCandidateMetadata {
    std::string child;
    std::vector<std::uint32_t> value_bits;
};

struct SelectionSpaceMetadata {
    std::string name;
    std::uint64_t source_offset{};
    std::vector<SelectionParameterMetadata> parameters;
    std::vector<SelectionCandidateMetadata> candidates;
};

// Records of every other Opaque type id, kept so tree() can report them.
struct UnsupportedTree {
    std::uint64_t source_offset{};
    std::uint32_t type_id{};
};

using TreeMetadata = std::variant<const ClipMetadata*, const BlendSpaceMetadata*, const PhaseBlendMetadata*,
                                  const SelectorMetadata*, const SelectionSpaceMetadata*>;

template <class T>
using NamedRecords = std::map<std::string, std::vector<T>, std::less<>>;

class AnimationMetadata {
public:
    // Read the retained bytes without constructing or evaluating animation
    // trees. Caller supplies the independently calculated bank SHA-256.
    static AnimationMetadata from_bank(const abin::Bank& bank, std::string source_bank, std::string source_sha256);

    // Combine disjoint animation namespaces without comparing offsets from
    // different files. Same-bank duplicates still obey native last-record wins.
    // All collision checks precede mutation; the primary rig identity remains.
    void merge(AnimationMetadata other);

    const std::vector<BankSource>& sources() const { return sources_; }
    const BankSource* source_for(std::string_view name) const;
    // Names are FastString's canonical uppercase alphabet; lowercase ASCII is
    // folded, anything else is rejected. SetDBContent 82D1B428..434 updates its
    // clip map on every clip record, so the later bank record wins.
    const ClipMetadata& clip(std::string_view name) const;
    // TU3 82D1B438..45C inserts into the tree map in file order and writes the
    // record pointer even when map[] 82D27320 finds an existing key: the record
    // with the largest bank offset wins. Unsupported tree types throw.
    TreeMetadata tree(std::string_view name) const;
    std::size_t clip_count() const;

    // Read-only enumeration (C++ addition; the Rust maps are private). Each name
    // maps to its records in bank order.
    const NamedRecords<ClipMetadata>& clips() const { return clips_; }
    const NamedRecords<PhaseBlendMetadata>& phase_blends() const { return phase_blends_; }
    const NamedRecords<BlendSpaceMetadata>& blend_spaces() const { return blend_spaces_; }
    const NamedRecords<SelectorMetadata>& selectors() const { return selectors_; }
    const NamedRecords<SelectionSpaceMetadata>& selection_spaces() const { return selection_spaces_; }
    const NamedRecords<UnsupportedTree>& unsupported_trees() const { return unsupported_; }

    std::string source_bank, source_sha256;

private:
    NamedRecords<ClipMetadata> clips_;
    NamedRecords<PhaseBlendMetadata> phase_blends_;
    NamedRecords<BlendSpaceMetadata> blend_spaces_;
    NamedRecords<SelectorMetadata> selectors_;
    NamedRecords<SelectionSpaceMetadata> selection_spaces_;
    NamedRecords<UnsupportedTree> unsupported_;
    std::vector<BankSource> sources_;
    std::map<std::string, std::size_t, std::less<>> origins_;
};

} // namespace skate3::anim
