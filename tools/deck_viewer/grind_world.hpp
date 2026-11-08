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
// Err strings, thrown as std::runtime_error. The placed providers that 82C1EAD8
// queries after the static records (the Rust reference has none) are ported from
// TU3: dynamic objects 82C4C4E0 and skate.Park pieces 82868860 (set_placed,
// research/PARK_GRINDS.md); vehicles are not.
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

// ==== park grinds ==== one placed model's grind splines: a committed skate.Park terrain piece (the terrain manager's query
// 82868860) or a dynamic object (LWDynamicObjectMan's query 82C4C4E0: the park's DMOs and the object dropper's props).
// research/PARK_GRINDS.md.
struct PlacedSplines {
    std::uint64_t model{};                           // the model (arena) id: TU3 hands out the model's tSplineHeader pointer, so a
                                                     // spline's identity is shared by every instance of the model
    std::array<std::array<float, 4>, 4> rows{};      // model -> world, row vectors: world = x r0 + y r1 + z r2 + r3 (w 0, 0, 0, 1)
    std::array<float, 3> bounds_min{}, bounds_max{}; // the model's local AABB (modelData +0x40 / +0x50; tested for pieces only)
    const std::vector<assets::SkateRail>* rails{};   // the model's tSplineData rails in model space (native representation 1)
};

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
    // GrindData::Implementation::BoxTest 82C1EAD8 then, under the same gate and while fewer than forty: the living-world
    // provider (dword_8308469C vt+4: the placed objects) and the skate.Park terrain manager (dword_830846A0 vt+4 82868860: the
    // placed pieces). Placed primitives follow the static ones in primitives().
    std::vector<std::size_t> query(const std::array<float, 3>& min, const std::array<float, 3>& max) const;
    std::size_t asset_count() const { return assets_.size(); }
    // ==== park grinds ==== replaces the placed layer (the static primitives are kept). Each segment's world primitive is computed
    // here as TU3 computes it per query (the host calls move_object when an object's matrix changes).
    void set_placed(std::vector<PlacedSplines> objects, std::vector<PlacedSplines> pieces);
    // A placed object's new matrix: its primitives are recomputed in place (indices are kept, as an active grind needs).
    void move_object(std::size_t object, const std::array<std::array<float, 4>, 4>& rows);
    std::size_t static_count() const { return static_count_; }
    std::size_t placed_object_count() const { return objects_.size(); }
    std::size_t placed_piece_count() const { return pieces_.size(); }
    const PlacedSplines& placed_object(std::size_t i) const { return objects_[i].source; }
    // A placed piece's range in primitives(): {first, count}.
    std::pair<std::size_t, std::size_t> placed_piece_range(std::size_t i) const { return {pieces_[i].first, pieces_[i].count}; }
    std::pair<std::size_t, std::size_t> placed_object_range(std::size_t i) const { return {objects_[i].first, objects_[i].count}; }
private:
    struct Asset {
        OctBounds bounds;
        std::vector<std::size_t> indices;
        std::optional<Octree> tree;
    };
    struct Placed {
        PlacedSplines source;
        bool vertical_flag{};                  // pieces: 82C1F098 sets the near-vertical bit; objects: 82C4C4E0 does not
        OctBounds bounds;                      // the model AABB through the rows (82868860 piece test)
        std::size_t first{}, count{};          // its range in primitives_
        std::vector<OctBounds> segment_bounds; // each segment's AABB (segment +0x50) through the rows
    };
    void place(Placed& p);
    std::vector<Primitive> primitives_;
    std::vector<PrimitiveMetadata> metadata_;
    std::vector<Asset> assets_;
    std::size_t static_count_{};
    std::vector<Placed> objects_, pieces_;
    std::vector<std::pair<std::pair<std::uint64_t, std::size_t>, std::uint64_t>> placed_owners_; // (model, rail) -> owner
};

} // namespace skate3::viewer::reference::grind
