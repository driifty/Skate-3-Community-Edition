// SPDX-License-Identifier: GPL-3.0-only
// ==== replay studio ==== One edit of a recording in the reworked Replay Editor (HOST, Community Edition): the trim, the camera,
// shake, speed and look tracks, the FX clips; what the frame at a time of the recording is; undo / redo; the project file.
#pragma once

#include "skate3/replay/studio/camera_rig.hpp"
#include "skate3/replay/studio/fx.hpp"
#include "skate3/replay/studio/graphics.hpp"
#include "skate3/replay/studio/json.hpp"
#include "skate3/replay/studio/keys.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::replay::studio {

constexpr float kSpeedMin = 5.f, kSpeedMax = 400.f; // playback speed, percent of real time

struct Project {
    double length = 0.0;          // the recording's seconds
    double in = 0.0, out = 0.0;   // the trim (out <= in: the end of the recording)
    CameraTrack camera;
    ShakeTrack shake;
    FloatTrack speed;             // percent (100 = real time)
    LookTrack look;
    std::vector<FxClip> fx;
    Graphics graphics;            // the Graphics Overhaul for the edit and Render Video's quality (not keyed)
    std::uint32_t next_id = 0;    // the last id handed to a key or clip

    double out_point() const { return out > in ? std::min(out, length) : length; }
    double in_point() const { return std::clamp(in, 0.0, length); }
    std::uint32_t new_id() { return ++next_id; }
    FxClip* clip(std::uint32_t id) {
        for (auto& c : fx) if (c.id == id) return &c;
        return nullptr;
    }
};

// What one moment of the recording looks like through the edit.
struct Frame {
    CameraPose camera;
    Look look;
    float speed = 100.f;
};
using PresetLookup = std::function<const FxPreset*(std::string_view id)>;
Frame evaluate(const Project&, double t, const SubjectSource&, const PresetLookup&);
float speed_at(const Project&, double t);
// The recording time after `seconds` of playback from t at the speed track's rate (sub-stepped so a ramp is followed).
double advance(const Project&, double t, double seconds);
// How long the trimmed edit plays (seconds), the speed track applied.
double play_length(const Project&);

// Undo / redo: whole copies of the project (they are small), at most `limit` kept.
class History {
public:
    explicit History(std::size_t limit = 200) : limit_(limit) {}
    // Before a change: the project as it was.
    void push(const Project& before) {
        undo_.push_back(before);
        if (undo_.size() > limit_) undo_.erase(undo_.begin());
        redo_.clear();
    }
    bool undo(Project& p) { return step(undo_, redo_, p); }
    bool redo(Project& p) { return step(redo_, undo_, p); }
    bool can_undo() const { return !undo_.empty(); }
    bool can_redo() const { return !redo_.empty(); }
    void clear() { undo_.clear(); redo_.clear(); }

private:
    static bool step(std::vector<Project>& from, std::vector<Project>& to, Project& p) {
        if (from.empty()) return false;
        to.push_back(p);
        p = std::move(from.back());
        from.pop_back();
        return true;
    }
    std::vector<Project> undo_, redo_;
    std::size_t limit_;
};

// The project file (JSON). `project_from_json` throws std::runtime_error with the reason.
json::Value project_json(const Project&);
Project project_from_json(const json::Value&);
std::string ease_id(Ease);
std::optional<Ease> ease_from_id(std::string_view);

} // namespace skate3::replay::studio
