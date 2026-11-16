// SPDX-License-Identifier: GPL-3.0-only
// ==== online ==== A camera scene on show, display only (research/ONLINE.md "The round intro").
//
// A Skate 2 graph round starts scenes (the spot's intro: NIS.EnterNISUsingDefinition, a presentation's NIS event). The round
// itself only counts the scene's length in simulation ticks and waits for the leader's announcement of its end
// (online_challenge.hpp start_scene / scene_ticks_): what every game's script sees does not depend on any picture. This is the
// picture: the scene's ICE take from scene.big (the camera, the take's colour grade and its overlay channel, as Party Play's
// intro plays them: party_play_host.hpp start_nis / update_nis), run beside that count. It reads the count and never changes
// it, and posts nothing.
//
// The take is read off the simulation thread (the whole of scene.big's ice_000.bin is parsed): the picture is black, as the
// game's NIS load screen is, until it is ready, and then stands where the count is.
//
// HOST: retail's load screen, take and StopNIS fades take longer than the scene's length; the show fits inside the count: black
// lifting over its first half second, black coming in over its last half second (BLACK_FADE), and a half second fading back to
// the game after it. A take shorter than the count holds its last camera; a longer one is cut at the count.
#pragma once

#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/trick_guide.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <future>
#include <optional>
#include <string>
#include <vector>

namespace nis_show {

namespace sa = skate3::assets;

// The take's grade at a moment (ICE contrast / saturate / tint channels where their interval enables them): what main.cpp
// gives DebugViewer::set_replay_look.
struct Grade {
    std::optional<float> contrast_near, contrast_far, saturate;
    float midpoint_near = 0.5f, midpoint_far = 0.5f;
    std::optional<std::array<float, 3>> modulate_near, modulate_far;
};

class Show {
public:
    static constexpr int kFadeTicks = 30;

    // The round started `scene`, counting `total` simulation ticks. The take loads in the background; `advance` once per
    // simulation tick from here on.
    void start(const std::filesystem::path& big_dir, const std::string& scene, int total) {
        stop();
        scene_ = scene;
        total_ = std::max(total, 1);
        elapsed_ = 0;
        phase_ = Phase::take;
        black_ = 1.f;
        pending_ = std::async(std::launch::async, [big_dir, scene] { return load(big_dir, scene); });
    }
    void stop() {
        if (pending_.valid()) pending_.wait();
        pending_ = {};
        tracks_.clear();
        phase_ = Phase::none;
        black_ = 0.f;
        overlay_ = 0;
        t_ = length_ = 0.0;
        elapsed_ = total_ = 0;
        why_.clear();
    }
    // One simulation tick. Returns a line for the log when something happened (the take is ready, cannot be shown, ended).
    std::string advance() {
        std::string line;
        if (phase_ == Phase::none) return line;
        if (pending_.valid() && pending_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            Loaded got = pending_.get();
            pending_ = {};
            if (got.tracks.empty()) {
                why_ = got.why;
                line = "scene show " + scene_ + ": " + why_ + ", not shown";
            } else {
                tracks_ = std::move(got.tracks);
                length_ = tracks_.front().length > 0 ? tracks_.front().length : got.directory_length;
                t_ = 0.0;
                for (int k = 0; k < elapsed_; ++k) step_take(); // where the count is
                line = "scene show " + scene_ + " (" + std::to_string(length_) + " s take, " + std::to_string(total_) + " ticks, " +
                       std::to_string(tracks_.front().overlays.size()) + " overlay intervals)";
            }
        }
        if (phase_ == Phase::take) {
            ++elapsed_;
            if (!pending_.valid() && tracks_.empty()) { // nothing to show: the game's own view, no black
                black_ = 0.f;
                if (elapsed_ >= total_) phase_ = Phase::none;
                return line;
            }
            if (!tracks_.empty()) step_take();
            const float in = pending_.valid() ? 1.f : 1.f - std::min(1.f, static_cast<float>(elapsed_) / kFadeTicks);
            const float out = 1.f - std::clamp(static_cast<float>(total_ - elapsed_) / kFadeTicks, 0.f, 1.f);
            black_ = std::max(in, out);
            if (elapsed_ >= total_) {
                phase_ = Phase::tail;
                tail_ = kFadeTicks;
                black_ = 1.f;
                overlay_ = 0;
                if (line.empty()) line = "scene show " + scene_ + " ended";
            }
        } else if (phase_ == Phase::tail) {
            black_ = static_cast<float>(tail_) / kFadeTicks;
            if (--tail_ <= 0) { const auto keep = std::move(scene_); stop(); scene_ = keep; }
        }
        return line;
    }
    // The scene's camera while its take is on show (held through the black coming in).
    std::optional<sa::trick_guide::CameraPose> camera() const {
        if (phase_ != Phase::take || tracks_.empty()) return std::nullopt;
        return sa::trick_guide::evaluate(tracks_.front(), param(), {});
    }
    std::optional<Grade> grade() const {
        if (phase_ != Phase::take || tracks_.empty()) return std::nullopt;
        const auto& track = tracks_.front();
        const double p = param();
        Grade g;
        bool any = false;
        if (track.contrast) if (const auto [f, v] = track.contrast->at(p); !f.empty() && f[0] && v.size() >= 4) {
            g.contrast_far = v[0]; g.midpoint_far = v[1]; g.contrast_near = v[2]; g.midpoint_near = v[3]; any = true; }
        if (track.saturate) if (const auto [f, v] = track.saturate->at(p); !f.empty() && f[0] && v.size() >= 2) { g.saturate = v[1]; any = true; }
        if (track.tint) if (const auto [f, v] = track.tint->at(p); f.size() >= 3 && f[2] && v.size() >= 6) {
            g.modulate_near = sa::trick_guide::ice_tint_rgb(v[0], v[1], v[2]);
            g.modulate_far = sa::trick_guide::ice_tint_rgb(v[3], v[4], v[5]);
            any = true;
        }
        if (!any) return std::nullopt;
        return g;
    }
    // The take's bloom (ICE channel; party_play_host.hpp nis_bloom): threshold and intensity where its interval enables it.
    struct Bloom { float threshold = 1.4f, intensity = 0.5f; };
    std::optional<Bloom> bloom() const {
        if (phase_ != Phase::take || tracks_.empty() || !tracks_.front().bloom) return std::nullopt;
        const auto [f, v] = tracks_.front().bloom->at(param());
        if (f.empty() || !f[0] || v.size() < 2) return std::nullopt;
        return Bloom{v[1], v[0]};
    }
    // The take's overlay id (eSk8HUDNISState: 2 / 6 = the SpotFound banner) for as long as the take runs: Party Play's intro
    // keeps it to the end of its take too (its black comes after the take; here the black comes in over the take's last half
    // second and the banner, drawn over it, stays readable as long as there).
    int overlay() const { return phase_ == Phase::take && !tracks_.empty() ? overlay_ : 0; }
    float black() const { return black_; }
    // The in-game HUD is off: the scene's picture (or its load black) is up.
    bool playing() const { return phase_ == Phase::take && (pending_.valid() || !tracks_.empty()); }
    const std::string& scene() const { return scene_; }

private:
    enum class Phase { none, take, tail };
    struct Loaded {
        std::vector<sa::trick_guide::CameraTrack> tracks;
        double directory_length = 0.0;
        std::string why;
    };
    // The scene directory's record (miscboot.big data/scene/scene_000.bin: 'scen', count at +12, 104-byte records: +0 hash,
    // +4 type, +0x20 length in seconds, +0x24 entity count) and the scene's ICE takes (scene.big data/scene/ice_000.bin).
    static Loaded load(const std::filesystem::path& big_dir, const std::string& scene) {
        Loaded out;
        try {
            int entities = 0;
            bool found = false;
            {
                const sa::BigArchive boot(big_dir / "miscboot.big");
                if (const auto* e = boot.find("data/scene/scene_000.bin")) {
                    const auto d = boot.read(*e);
                    const auto be32 = [&](std::size_t o) { return std::uint32_t{d[o]} << 24 | std::uint32_t{d[o + 1]} << 16 | std::uint32_t{d[o + 2]} << 8 | d[o + 3]; };
                    if (d.size() >= 16 && d[0] == 's' && d[1] == 'c' && d[2] == 'e' && d[3] == 'n') {
                        const auto hash = sa::trick_guide::scene_hash(scene);
                        const std::size_t count = be32(12);
                        for (std::size_t k = 0; k < count && 16 + (k + 1) * 104 <= d.size(); ++k) {
                            const std::size_t r = 16 + k * 104;
                            if (be32(r) != hash) continue;
                            found = true;
                            const auto w = be32(r + 0x20);
                            float seconds = 0.f;
                            std::memcpy(&seconds, &w, 4);
                            out.directory_length = seconds;
                            entities = (d[r + 0x24] << 8) | d[r + 0x25];
                            break;
                        }
                    }
                }
            }
            if (found && entities > 0) { out.why = "a scene with characters"; return out; }
            std::vector<std::string> notes;
            out.tracks = sa::trick_guide::load_camera_tracks(big_dir / "scene.big", sa::trick_guide::scene_hash(scene), &notes);
            if (out.tracks.empty()) out.why = notes.empty() ? std::string("no ICE take in scene.big") : notes.front();
        } catch (const std::exception& e) {
            out.tracks.clear();
            out.why = e.what();
        }
        return out;
    }
    double param() const { return length_ > 0 ? std::clamp(t_ / length_, 0.0, 1.0) : 0.0; }
    // One tick of the take: the overlay of the interval at this parameter, then TIME_SCALE runs the take on.
    void step_take() {
        const auto& track = tracks_.front();
        const double p = length_ > 0 ? std::min(t_ / length_, 1.0) : 1.0;
        int id = 0;
        for (const auto& [start, overlay] : track.overlays) if (p >= start) id = overlay;
        overlay_ = id;
        t_ = std::min(length_, t_ + sa::trick_guide::time_scale(track, std::clamp(p, 0.0, 1.0)) / 60.0);
    }

    Phase phase_ = Phase::none;
    std::future<Loaded> pending_;
    std::vector<sa::trick_guide::CameraTrack> tracks_;
    std::string scene_, why_;
    double t_ = 0.0, length_ = 0.0;
    int elapsed_ = 0, total_ = 0, tail_ = 0, overlay_ = 0;
    float black_ = 0.f;
};

} // namespace nis_show
