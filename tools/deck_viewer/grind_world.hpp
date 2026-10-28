#pragma once
// Static grind edge provider of a .skate map, ported for the deck viewer from
// the Rust reference (read only):
//   skate-game grind_world/spline.rs    Pegasus spline blob (82C1E568 / 82C1E6C0 /
//                                       82C1EEF0 / 82C1F098): native cubic payloads
//                                       or authored polylines, contact chord D -> (A+B)+(C+D)
//   skate-game grind_world/octree.rs    loose octree insertion / query (82AD6830 /
//                                       82476158, split 82AD65D8, child 82AD6450 / 82AD6530)
//   skate-game grind_world/provider.rs  StaticProvider (WMET source-identity grouping,
//                                       static query 82C1EAD8, at most 40 indices)
//   skate-core physics/grind_contact.rs Primitive
// Every vector keeps four lanes like the Rust [f32; 4] (the W lanes of the
// cubic coefficients survive into the chord endpoints). Errors are the Rust
// Err strings, thrown as std::runtime_error. Moving providers are not queried
// (the Rust reference has none either).
#include "grind_types.hpp"
#include "skate3/assets/skate_map.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace skate3::viewer::reference::grind {

// spline.rs PrimitiveMetadata.
struct PrimitiveMetadata {
    std::array<std::uint64_t, 2> spline_guids{}; // header +0 and +8
    std::uint32_t segment_index{};
    std::uint32_t flags{}; // 0x80000000: near-vertical chord (82C1E568)
};

// octree.rs Bounds.
struct OctBounds {
    std::array<float, 3> min{}, max{};
    OctBounds identity_transformed() const;
    bool overlaps(const OctBounds& b) const;
    OctBounds unite(const OctBounds& b) const;
    OctBounds padded() const;
    OctBounds cube() const;
    OctBounds inner() const;
    OctBounds child(std::size_t index) const;
    std::optional<std::pair<std::size_t, OctBounds>> containing_child(const OctBounds& entry) const;
    bool movable(const OctBounds& entry) const;
};

class Octree {
public:
    Octree(const OctBounds& asset_bounds, std::vector<OctBounds> bounds);
    std::vector<std::size_t> query(const OctBounds& query, std::size_t limit) const;
private:
    struct Bucket {
        std::vector<std::pair<std::size_t, bool>> entries;
        std::optional<std::size_t> child;
    };
    struct Node {
        OctBounds bounds;
        std::vector<std::size_t> resident;
        std::array<Bucket, 8> buckets;
    };
    void insert(std::size_t entry);
    void split(std::size_t parent, std::size_t slot, const OctBounds& bounds);
    std::vector<Node> nodes_;
    std::vector<OctBounds> bounds_;
    std::size_t node_capacity_{};
};

// spline.rs build_rails / decoded_from_blob.
std::vector<std::uint8_t> build_spline_blob(const std::vector<assets::SkateRail>& rails);
void decode_spline_blob(const std::vector<std::uint8_t>& bytes, std::vector<Primitive>& primitives,
                        std::vector<PrimitiveMetadata>& metadata);

class StaticProvider {
public:
    StaticProvider() = default;
    // provider.rs StaticProvider::new(Some(map)): the package rails and its
    // extensions (only WMET is read). No rails: empty; no native rails: authored().
    static StaticProvider from_map(const std::vector<assets::SkateRail>& rails,
                                   const std::vector<assets::SkateExtension>& extensions);
    static StaticProvider authored(const std::vector<assets::SkateRail>& rails);
    const std::vector<Primitive>& primitives() const { return primitives_; }
    const PrimitiveMetadata* metadata(std::size_t primitive) const {
        return primitive < metadata_.size() ? &metadata_[primitive] : nullptr;
    }
    // 82C1EAD8 static pass: query gate, ordered asset overlap, per-asset octree
    // traversal, at most forty indices.
    std::vector<std::size_t> query(const std::array<float, 3>& min, const std::array<float, 3>& max) const;
    std::size_t asset_count() const { return assets_.size(); }
private:
    struct Asset {
        OctBounds bounds;
        std::vector<std::size_t> indices;
        std::optional<Octree> tree;
    };
    std::vector<Primitive> primitives_;
    std::vector<PrimitiveMetadata> metadata_;
    std::vector<Asset> assets_;
};

} // namespace skate3::viewer::reference::grind
