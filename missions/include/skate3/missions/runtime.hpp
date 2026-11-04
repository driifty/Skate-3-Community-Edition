// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::missions {
using Point = std::array<float,3>;
struct Volume {
    std::uint64_t id{};
    std::string name, unsupported_reason;
    bool supported{};
    Point center{}, half{};
    std::array<Point,3> axes{};
    bool contains(Point point) const; // HOST point-in-authored-box, not native skater overlap.
};
struct Objective { std::string id, name, label_hint, source, source_record; };
struct Mission {
    std::string id, title, description, family, district;
    std::uint32_t challenge_type=0xffffffffu;
    std::vector<std::string> map_tags;
    struct SpotRequirements { float own{},kill{}; };
    std::optional<SpotRequirements> spot;
    float signup_half_extent{}; // Original global field8022BA64CB8E431D (native bbox generation).
    std::optional<std::array<float,16>> start;
    std::vector<Volume> volumes;
    std::vector<Objective> objectives;
    std::vector<std::uint32_t> owned_objectives;
    // v9: a `teleports` challenge (ChallengeType 45) moves the skater to TeleportExitLocation: a world (collection name, e.g.
    // dist_megapark_full, and its WorldStream) and a locator of that world; entered through the TeleporterTrigger volume.
    struct TeleportExit { std::string world, stream, locator; std::array<float,16> transform{}; std::uint64_t volume{}; };
    std::optional<TeleportExit> teleport;
};
struct MapFilter { std::string id,label,helper,source; };
struct MapLocation { std::string id,title,description,locator; std::array<float,16> transform{}; };
struct MapDistrict { std::string world,title,helper; std::vector<MapLocation> locations; };
struct ProgressionOperation { std::string method,target; };
struct CompletionAction {
    std::string id,mission,source;
    std::vector<ProgressionOperation> operations;
};
class Catalog {
public:
    static Catalog read(const std::filesystem::path&);
    const Mission* find(std::string_view id) const;
    std::string district;
    std::vector<Mission> missions;
    std::vector<MapLocation> locations;
    std::vector<MapFilter> map_filters;
    std::string location_category_title;
    std::vector<MapDistrict> map_districts; // v8: Locations tab districts in the retail listing order
    std::vector<ProgressionOperation> career_start;
    std::vector<CompletionAction> completion_actions;
};
// Original startup calls and the supported single-completion Observatory actions.
// Only an authoritative completion event may advance this state; signup and
// objective-probe booleans are deliberately not completion events.
class CareerProgression {
public:
    explicit CareerProgression(const Catalog&);
    // Value-only session state: never retain pointers into a previous district's catalog.
    struct Snapshot { std::set<std::string> available,completed,actions,fired; };
    Snapshot snapshot() const { return {available_,completed_,actions_,fired_}; }
    void restore(const Snapshot& state) { available_=state.available; completed_=state.completed; actions_=state.actions; fired_=state.fired; }
    bool available(std::string_view) const;
    bool completed(std::string_view) const;
    bool complete(std::string_view);
private:
    const Catalog& catalog_;
    std::set<std::string> available_,completed_,actions_,fired_;
    void apply(const std::vector<ProgressionOperation>&);
};
// Missing telemetry is an explicit gap, not false/success. Producers must supply
// semantic gameplay events, not infer scores/trick groups from controller buttons.
struct Frame {
    Point position{};
    std::optional<bool> in_sequence, sequence_completed, went_off_board, wiping_out, used_session_marker;
    std::optional<std::set<std::string>> trick_groups, trick_groups_this_frame;
};
struct PredicateResult {
    std::string objective;
    std::optional<bool> value;
    std::string error;
};
PredicateResult evaluate_map_filter(const Mission&,const MapFilter&);
class ObjectiveRuntime {
public:
    explicit ObjectiveRuntime(const Mission&);
    ~ObjectiveRuntime();
    ObjectiveRuntime(ObjectiveRuntime&&) noexcept;
    ObjectiveRuntime& operator=(ObjectiveRuntime&&) noexcept;
    ObjectiveRuntime(const ObjectiveRuntime&)=delete;
    ObjectiveRuntime& operator=(const ObjectiveRuntime&)=delete;
    std::vector<PredicateResult> update(const Frame&);
    void reset();
    const Mission& mission() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace skate3::missions
