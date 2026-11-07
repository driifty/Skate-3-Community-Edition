// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== skate.Park editor: snapping ==== TU3 (Xbox 360, title update 3). The pieces' snap points (model locators of type 8, built
// per terrain piece by sub_82865230 / sub_82871330), the item providers' Snap To lists (terrain provider vt+72 0x8287D118), the
// UCC::SnappingBatch matcher (job set-up 0x82870F68, kernel 0x8286F2E0 and its point / edge tests 0x8286E880 / 0x8286EA48 /
// 0x8286F018, reduction 0x8286FC40), the procedural (ray cast) targets 0x82870388 / 0x828709E8 and the snapped transform
// 0x828710B8 / 0x82870208 / 0x825C5710, as a pure library. The GodHand (park_godhand.hpp) owns the pass (0x8288A5E0 / 0x82889F58);
// its `snap` callback answers with park_snap_match below. Spec, addresses and labels: research/park_editor/snapping.md.
// Labels: RECOVERED (read in TU3 code / data), INFERRED (deduced), PROVISIONAL (host stand-in). Arithmetic is float in the TU3
// operation order; VMX fused multiply-adds and the estimate instructions (vrsqrtefp / vrefp + Newton steps, XMVectorACos /
// XMVectorATan) are not reproduced bit for bit (INFERRED <= a few ulp; they only move results at exact threshold ties).
#include "skate3/assets/park.hpp"
#include "skate3/assets/park_godhand.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace skate3::assets {

class BigArchive;

// ---- TU3 constants (RECOVERED, image tu3-mapped.bin) ----
inline constexpr std::uint32_t kRx2LocatorList = 0x00EB001Bu;   // the model's locator list (modelData+0x88; INFERRED link, layout RECOVERED)
inline constexpr std::uint32_t kRx2LocatorArray = 0x00EB001Eu;  // the 0x70-byte locators its handles point into
inline constexpr std::uint32_t kParkLocatorSnap = 8;            // locator +0x60 type 8 = snap point (sub_82865230)
inline constexpr float kParkSnapGrid = 0.75f;                   // 0x821814A0: edge grid / AdvanceSnap slide step (sub_8286E720)
inline constexpr float kParkSnapEdgePad = 0.005f;               // 0x82099920: edge grid box padding (sub_82871330)
inline constexpr float kParkSnapSideFacingY = 0.1f;             // 0x820641A8: |local z.y| above it = not side-facing (sub_8286E7F8)
inline constexpr float kParkSnapMismatchWeight = 1.0f;          // 0x8231A844: score weight when the AdvanceSnap flags differ
inline constexpr float kParkSnapAngleMinLengthSq = 1.0e-4f;     // 0x8209BE90: Math::AngleBetweenVectors 0x8296EBB0 (else angle 0)
inline constexpr float kParkSnapRefineUpY = 0.01f;              // 0x820D71E8: target normal y below it = wall (0x828709E8)
inline constexpr float kParkSnapNormalEpsilon = 1.5258789e-05f; // 0x821810F8: same-normal test of the refinement hits
inline constexpr float kParkSnapAcceptThreshold = 0.2f;         // 0x82181C4C: 0x8288AC90 row delta
inline constexpr std::size_t kParkSnapEdgeMaxLocators = 4;      // sub_82871330 uses the first 4 locators of a group
inline constexpr std::size_t kParkSnapListCapacity = 256;       // "UCC::Cursor - Snap To List" (0x414-byte fixed vector) cap
inline constexpr std::size_t kParkSnapFromCapacity = 256;       // SnappingBatch from points / from edges (0x8286FCC0)
inline constexpr std::size_t kParkSnapSubjobCapacity = 64;      // to points / to edges per sub-job (0x8286FF10)
inline constexpr int kParkSnapSubjobs = 4;                      // cursor+496 SnappingBatch (0x828871B8)
inline constexpr int kParkSnapProceduralSubjobs = 6;            // cursor+500 SnappingBatch (procedural targets)
inline constexpr int kParkSnapRefinePasses = 2;                 // 0x82889F58 loop

// ---- model data: the snap points of one piece model (RX2 data/content/{static,dynamic}/model/.../<arena id>.rx2) ----
using ParkSnapVec2 = std::array<float, 2>;
// A type-8 locator with group id 0: the 96-byte point object (vtable 0x823153E4; byte +4 AdvanceSnap, local matrix +0x10..+0x4F).
struct ParkSnapLocalPoint {
    ParkRows frame{};                  // model-space matrix (locator +0x00..+0x3F)
};
// The type-8 locators sharing one group id: the 272-byte edge object (vtable 0x82315410), built by sub_82871330.
struct ParkSnapLocalEdge {
    std::uint32_t group_id = 0;        // locator +0x64
    std::uint32_t locators = 0;        // locators in the group (only the first 4 enter the edge)
    ParkRows frame{};                  // +0x10..+0x4F: the group's first locator (model order) = the edge frame
    std::vector<ParkSnapVec2> points;  // +0x60.. (count +0xA0): the 0.75-grid points in the frame's (x, y), convex-hull order
    GodHandVec3 box_min{}, box_max{};  // +0xB0 / +0xC0: model-space AABB of the locator positions (max starts at FLT_MIN, as TU3)
    ParkSnapVec2 grid_max{}, grid_min{}; // +0xD0 / +0xE0: the grid points' 2D box +- 0.005
    ParkSnapVec2 grid_start{};         // +0xF0: the grid walk start (the unpadded 2D minimum)
    float grid_y_start = 0.f;          // +0x100: the y every grid column restarts at
};
struct ParkSnapPoints {
    std::uint64_t arena_id = 0;
    std::vector<ParkSnapLocalPoint> points; // piece+0xF8 (model order)
    std::vector<ParkSnapLocalEdge> edges;   // piece+0x108 (EASTL hash_map<group id> iteration order, as TU3 builds it)
};
// One model RX2 (as stored in the BIG). Throws std::runtime_error on a malformed locator list.
ParkSnapPoints parse_park_snap_points(std::span<const std::uint8_t> rx2, std::uint64_t arena_id = 0);
// `0x<arena id>.rx2` from the first archive that holds it (content/parkassets.big first, then the DLC packs); nullopt if none does.
std::optional<ParkSnapPoints> load_park_snap_points(std::span<const BigArchive* const> archives, std::uint64_t arena_id);
// sub_82871330 for one group's locators in model order.
ParkSnapLocalEdge park_snap_build_edge(std::uint32_t group_id, std::span<const ParkRows> locators);

// ---- snap objects in the world (what SnappingBatch copies: 80-byte point / 224-byte edge records) ----
struct ParkSnapObject {
    bool edge = false;                 // vt+4: 0 point, 1 edge
    bool advance = false;              // vt+32 = the piece recipe's AdvanceSnap (row slot 2: set and != 0xFF)
    bool side = false;                 // point record +65: advance && |local z.y| <= 0.1 (sub_8286E7F8); false for edges
    ParkRows frame{};                  // vt+16: local frame * piece matrix (piece+0x00, the base, not the snapped pose)
    GodHandVec3 box_min{}, box_max{};  // vt+28: the position (point) / the transformed model-space box (edge, 0x8258C1E0)
    std::vector<ParkSnapVec2> points;  // edge record +0x60.. / +0xD4
    ParkSnapVec2 grid_min{}, grid_max{}, grid_start{}; // edge record +0xA0 / +0xB0 / +0xC0
    float grid_y_start = 0.f;          // edge record +0xD0
    GodHandVec3 position() const { return frame[3]; }
    std::size_t count() const { return edge ? points.size() : 1; } // vt+36
    GodHandVec3 point(std::size_t i) const;                        // vt+40: world point i (edge: frame * (x, y, 0, 1))
};
// The piece's objects at `piece` (its base matrix): every point, then every edge (vt+52/+56, vt+60/+64 of SelectableTerrain).
std::vector<ParkSnapObject> park_snap_objects(const ParkSnapPoints&, const ParkRows& piece, bool advance_snap);
// vt+24: point position inside the box / edge world AABB overlapping it (both inclusive).
bool park_snap_object_in_box(const ParkSnapObject&, const GodHandVec3& box_min, const GodHandVec3& box_max);
// Terrain provider vt+72 (0x8287D118) for one committed piece: append its objects (points first) that touch the box, stopping
// once the list holds kParkSnapListCapacity. The piece prefilter (world model bounds overlap, ghost pieces skipped, terrain hash
// order) is the host's. The object and group providers add nothing (vt+72 = 0x82B61BB8, an empty function).
void park_snap_append_targets(std::vector<ParkSnapObject>& list, std::span<const ParkSnapObject> piece_objects,
                              const GodHandVec3& box_min, const GodHandVec3& box_max);

// ---- the matcher ----
// The job parameter block (0x8288A5E0 stack +0x80: the held base matrix, then +0x40 ..).
struct ParkSnapParams {
    ParkRows held{};                   // item vt+8 at job set-up (sub-job +0x4C10, result +128)
    float distance = 1.5f;             // +0x40 editor_cursor B0C05776CE3E2630
    float angle = 0.7853982f;          // +0x44 editor_cursor 31255295B85ECC39 * 0.0174532924
    float weight = 0.025f;             // +0x48 0x8208E9D8: score weight when the AdvanceSnap flags match
    float ray_length = 0.75f;          // +0x4C 0x821814A0: procedural ray length / refinement ray length
    float lift = 0.3f;                 // +0x50 0x820D06C0: procedural ray back-off / refinement lift
    float offset = 0.f;                // +0x54 0x82165A10: procedural point offset along its normal
    bool discrete = true;              // +0x60: cursor+15 (LT not held) && !held vt+68 (AdvanceSnap); false = slide on the grid
};
ParkSnapParams park_snap_params(const GodHandSnapQuery&); // tolerance_a/b/c/d = weight / ray_length / offset / lift

// The 204-byte job result (job+0x133D0, sub_8286E680 / sub_8286F7E8).
struct ParkSnapResult {
    ParkRows from{};                   // +0x00 the snap-from frame at the snap location
    ParkRows to{};                     // +0x40 the target frame (an edge's frame moved to the chosen point)
    ParkRows held{};                   // +0x80 the held frame of the job
    float distance = 0.f;              // +0xC0
    float score = 0.f;                 // +0xC4 weight * distance^2 (lower wins; starts at the snap distance, not its square)
    bool found = false;                // +0xC8
};
// One SnappingBatch run: from objects (points / edges, <= 256 each) against `to` split into sub-jobs of 64 points + 64 edges,
// each sub-job matched by 0x8286F2E0, the lowest score kept (0x8286FC40, ties: the earlier sub-job).
ParkSnapResult park_snap_job(const ParkSnapParams&, std::span<const ParkSnapObject> from, std::span<const ParkSnapObject> to,
                             int subjobs = kParkSnapSubjobs);

// The collision ray the procedural targets need (TU3: (Simulation+0xBC) vt+60 batch, vt+28 cast with mask -1, radius 0).
struct ParkSnapRayHit {
    GodHandVec3 position{}, normal{};
    float t = 1.f;                     // hit record +96 (INFERRED: hit fraction / distance); the refinement drops t <= 0
};
using ParkSnapRaycast = std::function<std::optional<ParkSnapRayHit>(const GodHandVec3& from, const GodHandVec3& to)>;
// "Procedural Snap To List" 0x82870388: one ray per from point, from p - z*lift to p + z*ray_length (z = the object's facing).
std::vector<ParkSnapObject> park_snap_procedural_targets(std::span<const ParkSnapObject> from, const ParkSnapParams&,
                                                         const ParkSnapRaycast&);
// 0x828709E8: side rays from a found target (+-x, and +-y when `second_pass` is false) for walls next to it.
std::vector<ParkSnapObject> park_snap_procedural_refine(const ParkRows& target, const ParkSnapParams&, const ParkSnapRaycast&,
                                                        bool second_pass);
ParkRows park_snap_target_frame(const ParkRows& from, const ParkRows& to); // 0x82870208 (offset 0)
ParkRows park_snap_orthonormalize(const ParkRows&);                        // Math::OrthoNormalizeRotation 0x825C5710
ParkRows park_snap_transform(const ParkSnapResult&);                      // 0x828710B8: the held object's snapped transform
// 0x8288AC90: does the new snap count as a change (cursor+510)?
bool park_snap_changed(const ParkRows& old_frame, const ParkRows& new_frame, int old_set, int new_set);

// The whole pass as the GodHand's `snap` callback runs it: job 1 (`from` against `to`, set 0); if it finds nothing, job 2 against
// the procedural targets (set 1) and up to two refinement passes (sets 2, 3); then the snapped transform. TestPlacement and the
// accept rule stay in the GodHand (0x82889F58). `from`: the held item's objects at query.frame (all points, then all edges; a
// group holds its members' objects, <= 256 + 256); `to`: the Snap To list. No raycast = no procedural targets.
std::optional<GodHandSnapResult> park_snap_match(const GodHandSnapQuery&, std::span<const ParkSnapObject> from,
                                                 std::span<const ParkSnapObject> to, const ParkSnapRaycast& raycast = {});

} // namespace skate3::assets
