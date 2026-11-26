// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== replay ==== The Replay Editor in a running game (research/REPLAY_EDITOR.md): the recording (replay/capture: one sample of
// the presentation per sim tick, TU3 DataSysMan's 5400 frames), the editor's screens (editor_screen.hpp) and each rendered frame
// with the editor open: the pad, then the take (replay/take) at the playhead drawn through the editor's camera. The game's host
// (viewer/examples/pause_menu_host.hpp) loads the movies, owns its pause stack and decides when Back opens the editor; this is the
// rest of what it did for the editor.
#include "skate3/replay/capture.hpp"
#include "skate3/replay/editor_screen.hpp"

#include "skate3/assets/create_skater.hpp" // ConfirmPopup
#include "skate3/camera_sweep.hpp"
#include "skate3/viewer/debug_viewer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace skate3::replay {

// The ICE camera of the editor for one rendered frame: the take's eye / look / lens, the shake of the clip, as the
// FreeFlyCamera the renderer draws (User_ICELITECamera::SetCameraMatrix 0x82682170 -> CameraPresentation::SetICEMatrix).
inline render::FreeFlyCamera editor_camera(const CameraPose& pose, V3 eye_ice, const Take& take,
                                           const std::vector<ShakeTake>& shakes) {
    using namespace math;
    const float fov_deg = lens_fov_degrees(pose.lens);
    // CreateWorldCameraMatrix 0x82C8C210: forward = look - eye, up reference = world up, side = forward x up, dutch about forward.
    Vec3 eye = skate(eye_ice);
    const Vec3 look = skate(pose.look);
    Vec3 fwd = unit({look.x - eye.x, look.y - eye.y, look.z - eye.z});
    if (dot3(fwd, fwd) < 1e-8f) fwd = {0.f, 0.f, 1.f};
    Vec3 side = unit(cross3(fwd, {0.f, 1.f, 0.f}));
    if (dot3(side, side) < 1e-8f) side = {1.f, 0.f, 0.f};
    Vec3 up = cross3(side, fwd);
    if (pose.dutch != 0.f) {
        const float r = pose.dutch * 6.2831853f, c = std::cos(r), s = std::sin(r);
        const Vec3 u2{up.x * c + side.x * s, up.y * c + side.y * s, up.z * c + side.z * s};
        side = unit(cross3(fwd, u2));
        up = u2;
    }
    // UpdateShake 0x82C8AF50: the clip's recorded shake take (type 1..13), frames at 30 per second of take time x frequency,
    // scaled by amplitude * sin(fov / 2) / sin(30 deg), applied in camera axes (ICE x forward, y side, z up).
    const auto sh = take.shake.value(take.param);
    const int type = static_cast<int>(sh.type);
    if (type > 0 && type < static_cast<int>(shakes.size()) && !shakes[static_cast<std::size_t>(type)].frames.empty() && sh.amplitude > 0.f) {
        const auto& frames = shakes[static_cast<std::size_t>(type)].frames;
        const double x = take.param * take.length * sh.frequency * 30.0;
        const auto idx = static_cast<long long>(std::floor(x));
        const float frac = static_cast<float>(x - static_cast<double>(idx));
        const auto n = static_cast<long long>(frames.size());
        const auto& f0 = frames[static_cast<std::size_t>(((idx % n) + n) % n)];
        const auto& f1 = frames[static_cast<std::size_t>((((idx + 1) % n) + n) % n)];
        std::array<float, 6> v{};
        for (std::size_t k = 0; k < 6; ++k) v[k] = f0[k] + (f1[k] - f0[k]) * frac;
        const float scale = sh.amplitude * std::sin(fov_deg * 0.5f * 0.017453292f) / 0.5f;
        const float qx = v[0] * scale, qy = v[1] * scale, qz = v[2] * scale, qw = std::sqrt(std::max(0.f, 1.f - qx * qx - qy * qy - qz * qz));
        // rotated local axes (ICE camera frame): columns of R(q)
        const auto rot = [&](float lx, float ly, float lz) {
            const float rx = (1 - 2 * (qy * qy + qz * qz)) * lx + (2 * (qx * qy - qz * qw)) * ly + (2 * (qx * qz + qy * qw)) * lz;
            const float ry = (2 * (qx * qy + qz * qw)) * lx + (1 - 2 * (qx * qx + qz * qz)) * ly + (2 * (qy * qz - qx * qw)) * lz;
            const float rz = (2 * (qx * qz - qy * qw)) * lx + (2 * (qy * qz + qx * qw)) * ly + (1 - 2 * (qx * qx + qy * qy)) * lz;
            return Vec3{fwd.x * rx + side.x * ry + up.x * rz, fwd.y * rx + side.y * ry + up.y * rz, fwd.z * rx + side.z * ry + up.z * rz};
        };
        const Vec3 nf = rot(1.f, 0.f, 0.f), nu = rot(0.f, 0.f, 1.f);
        const float tx = v[3] * scale, ty = v[4] * scale, tz = v[5] * scale;
        eye = {eye.x + fwd.x * tx + side.x * ty + up.x * tz, eye.y + fwd.y * tx + side.y * ty + up.y * tz, eye.z + fwd.z * tx + side.z * ty + up.z * tz};
        fwd = unit(nf);
        up = unit(nu);
    }
    render::FreeFlyCamera cam;
    cam.position = eye;
    cam.yaw = std::atan2(fwd.x, fwd.z);
    cam.pitch = std::asin(std::clamp(fwd.y, -1.f, 1.f));
    const Vec3 world_up{0.f, 1.f, 0.f};
    const Vec3 u0 = unit({world_up.x - fwd.x * fwd.y, world_up.y - fwd.y * fwd.y, world_up.z - fwd.z * fwd.y});
    cam.roll = std::atan2(dot3(up, cross3(fwd, u0)), dot3(up, u0));
    if (std::abs(cam.roll) < 1e-6f) cam.roll = 0.f;
    cam.fov_y = fov_deg * 0.017453292f;
    cam.near_plane = 0.1f; // CLIPPING_NEAR 0.1 (UpdateCameraZoom 0x82C80B48)
    return cam;
}


class EditorHost {
public:
    Recorder recorder;                           // the game's recording (DataSysMan)
    EditorModel model;                           // what the editor screen asks of the game (wire())
    EditorScreen* screen = nullptr;              // the editor movie (the host's screen list owns it)
    std::unique_ptr<HelpScreen> help;            // replay2/replay_help (FE state 13)
    std::unique_ptr<assets::ConfirmPopup> popup; // popup/sk8popup
    // The host draws the other recorded presentation systems for the editor's frame: the sample at the playhead and its camera.
    std::function<void(viewer::DebugViewer&, const Sample&, const render::FreeFlyCamera&)> extras;

    bool active() const { return screen && screen->is_open(); }
    // HOST (the controller cam): the history tick of the frame the editor showed last (Recorder::stamp; 0 when never stamped).
    std::uint64_t shown_tick() const { return shown_tick_; }
    // One sample of the presentation (Recorder::capture); the take's length follows the recording.
    void capture(double time, bool cut, const render::TransformSnapshot& snapshot, const std::vector<render::Mat4>& joints,
                 const std::optional<render::FreeFlyCamera>& camera, Vec3 hips, const viewer::DebugViewer* actors_from,
                 const std::function<ExtraPtr(bool)>& extra) {
        recorder.capture(time, cut, snapshot, joints, camera, hips, actors_from, extra);
        model.seconds = recorder.seconds();
    }
    // After the screens are made: the editor's view of the recording (the avatars at a take parameter), the world collision of
    // its cameras (User_ICELITEWorldManager: HandleCollision 0x82682D80 line tests, the TU3 camera fat-line query) and Flow
    // message 145 (leave the editor).
    void wire() {
        model.avatars = [this](double param) { return recorder.avatars(recorder.sample(recorder.first() + param * recorder.seconds())); };
        model.sweep = [this](V3 from, V3 to, float radius) -> std::optional<SweepHit> {
            if (!viewer_) return std::nullopt;
            const auto hit = research::fat_line_query(viewer_->collision(), math::skate(from), math::skate(to), radius);
            if (!hit) return std::nullopt;
            return SweepHit{hit->fraction, math::ice(hit->normal)};
        };
        model.exit_editor = [this] { exit_ = true; };
    }
    // While the editor is closed: the next opening hands it the pad it opened with.
    void closed() { pad_seeded_ = false; }
    // One rendered frame with the editor open: the pad (FE ReceiveInput + OnUpdate, BE updates) then the take at the playhead,
    // presented at display rate between the two recorded samples around it, through the editor's ICE camera. True when the
    // editor left (Flow 145: the recording is cleared, DataSysMan::ResetSystem; the host closes its pause stack).
    // `trace` (--replay-trace): one line per presented editor frame.
    bool frame(viewer::DebugViewer& viewer, const Pad& pad, double seconds, bool trace) {
        if (!active()) return false;
        viewer_ = &viewer;
        if (!pad_seeded_) { screen->hold_buttons(pad); pad_seeded_ = true; } // the button that opened it (Back / A) is still down
        screen->pad(pad, seconds);
        if (exit_) { exit_ = false; recorder.clear(); model.seconds = 0.0; return true; }
        if (recorder.empty()) return false;
        const auto& take = screen->take();
        const auto s = recorder.sample(recorder.first() + take.param * take.length);
        shown_tick_ = s.tick;
        viewer.publish(s.snapshot);
        viewer.set_character_joint_poses(s.joints);
        Recorder::apply_actors(viewer, s.actors); // ==== living world in replays ==== the recorded pedestrians / traffic / AI skaters
        const auto av = recorder.avatars(s);
        const auto pose = screen->camera_pose(av);
        const auto eye = screen->resolve_collision(pose, av);
        const auto c = editor_camera(pose, eye, take, screen->shake_takes);
        viewer.set_gameplay_camera(c);
        viewer.set_replay_stream_focus(std::array<Vec3, 2>{c.position, s.hips}); // stream around the camera and the recorded skater
        if (extras) extras(viewer, s, c); // the living world from its recording (UpdateLivingWorldPresentationEntities 827BADD8)
        { // ==== replay-camera-menu ==== the editor's look: the ICELITE user channels' UpdateFrameEnd at the playhead (a value counts only
          // while its interval's *_OVERRIDE is on: 0x82686DF0 / 0x82687FD8 / 0x826888B8 / 0x82688E78) and the Replay Mode flags
            viewer::DebugViewer::ReplayLook look;
            const double p = take.param;
            const auto on = [&](const auto& ch) { return ch.intervals[static_cast<std::size_t>(ch.at(p))].selectors.on != 0; };
            if (on(take.brightness)) { const auto k = take.brightness.value(p); look.brightness_near = k.near_value; look.brightness_far = k.far_value; }
            if (on(take.contrast)) { const auto k = take.contrast.value(p); look.contrast_near = k.near_value; look.contrast_far = k.far_value; }
            if (on(take.saturation)) look.saturate = take.saturation.value(p).near_value;
            if (on(take.tint)) { const auto k = take.tint.value(p); look.tint = std::array<float, 4>{k.near_x, k.near_y, k.far_y, k.far_x}; } // 65 66 69 68
            const auto& mode = screen->replay_mode_flags();
            look.green_screen = mode[0]; look.player_visible = mode[1]; // [2] skaters visible: the recorded AI skaters are drawn whatever it says (MISSING: not wired)
            viewer.set_replay_look(look);
        }
        ++frames_;
        if (trace && frames_ == 1)
            std::cout << "REPLAY_RECORDING " << recorder.size() << " frames, " << recorder.seconds() << " s, actors " << (recorder.actor_bytes() >> 10)
                      << " KB, in time order " << (recorder.ordered() ? "yes" : "NO") << '\n';
        if (trace) {
            std::cout << "REPLAY_FRAME " << frames_ << " dt " << seconds << " param " << take.param << " t " << (s.time - recorder.first()) << " actors "
                      << s.actors.shown.size() << " mode " << screen->mode() << " clips " << take.camera.count() << " cam "
                      << static_cast<int>(camera_type(take.camera.intervals[static_cast<std::size_t>(take.camera.at(take.param))].selectors))
                      << " scale " << take.time.value(take.param).scale << " shake " << take.shake.value(take.param).type << " heads " << take.start_head << ','
                      << take.end_head << " popup " << (popup && popup->is_open()) << " help " << (help && help->is_open()) << " edit "
                      << screen->camera_edit_active() << " eye " << c.position.x << ',' << c.position.y << ',' << c.position.z << " yaw " << c.yaw
                      << " pitch " << c.pitch << " roll " << c.roll << " fov " << c.fov_y << " hips " << s.hips.x << ',' << s.hips.y << ',' << s.hips.z;
            const auto still = editor_camera(pose, eye, take, {}); // the same frame without the clip's shake
            const Vec3 fa = c.forward(), fb = still.forward();
            std::cout << " shake_deg " << std::acos(std::clamp(fa.x * fb.x + fa.y * fb.y + fa.z * fb.z, -1.f, 1.f)) * 57.29578f << " shake_m "
                      << std::sqrt((c.position.x - still.position.x) * (c.position.x - still.position.x) + (c.position.y - still.position.y) * (c.position.y - still.position.y)
                                   + (c.position.z - still.position.z) * (c.position.z - still.position.z)) << '\n';
        }
        // Test hook (scripted runs): SKATE3_REPLAY_SHOTS="DIR|N,N,..." saves a screenshot at those editor frames (counted from 1 per run).
        if (frames_ == 1) {
            shots_.clear();
            char* e = nullptr;
            std::size_t n = 0;
            if (_dupenv_s(&e, &n, "SKATE3_REPLAY_SHOTS") == 0 && e) {
                const std::string v = e;
                const auto bar = v.find('|');
                if (bar != std::string::npos) {
                    shot_dir_ = v.substr(0, bar);
                    std::istringstream in(v.substr(bar + 1));
                    std::string f;
                    while (std::getline(in, f, ',')) if (!f.empty()) shots_.push_back(std::stoull(f));
                }
            }
            std::free(e);
        }
        if (std::find(shots_.begin(), shots_.end(), frames_) != shots_.end()) {
            char name[48];
            std::snprintf(name, sizeof name, "replay_%05llu.png", static_cast<unsigned long long>(frames_));
            viewer.request_screenshot(std::filesystem::path(shot_dir_) / name);
            std::cout << "REPLAY_SHOT " << name << '\n';
        }
        return false;
    }

private:
    viewer::DebugViewer* viewer_ = nullptr; // the viewer of the last editor frame (the cameras' collision)
    bool exit_ = false;                     // Flow message 145 asked
    bool pad_seeded_ = false;               // frame() has handed the editor the pad it opened with
    std::uint64_t frames_ = 0;
    std::uint64_t shown_tick_ = 0;
    std::vector<std::uint64_t> shots_;
    std::string shot_dir_;
};

} // namespace skate3::replay
