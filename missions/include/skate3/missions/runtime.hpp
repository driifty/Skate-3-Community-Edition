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
    struct SpotRequirements { float own{},kill{}; };
    std::optional<SpotRequirements> spot;
    float signup_half_extent{}; // Original global field8022BA64CB8E431D (native bbox generation).
    std::optional<std::array<float,16>> start;
    std::vector<Volume> volumes;
    std::vector<Objective> objectives;
    std::vector<std::uint32_t> owned_objectives;
};
class Catalog {
public:
    static Catalog read(const std::filesystem::path&);
    const Mission* find(std::string_view id) const;
    std::string district;
    std::vector<Mission> missions;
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
