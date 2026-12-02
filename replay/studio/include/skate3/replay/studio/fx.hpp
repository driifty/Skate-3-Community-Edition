// SPDX-License-Identifier: GPL-3.0-only
// ==== replay studio ==== The look of the reworked Replay Editor and its FX packs (HOST, Community Edition; user: "custom camera
// support like the mod for skater xl has where you can add custom effects loaded from fx packs as a mod"). A Look is every value
// the frame's effects take (colour, lens, film); it is keyed on its own track and FX presets from packs are laid over it as clips
// on the timeline (each with an intensity and fades). A pack is a folder (or an installed .sce mod of type "replay_fx") with an
// info.json naming its presets and cameras; docs/MODDING.md "Replay FX packs" has the format.
#pragma once

#include "skate3/replay/studio/camera_rig.hpp"
#include "skate3/replay/studio/keys.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::replay::studio {

// Every effect value of one frame. Neutral values change nothing.
struct Look {
    float exposure = 0.f;     // stops (EV), -3..3
    float contrast = 1.f;     // 0.5..2
    float saturation = 1.f;   // 0 (black and white) .. 2
    float temperature = 0.f;  // -1 cool .. 1 warm
    float tint = 0.f;         // -1 green .. 1 magenta
    float vignette = 0.f;     // 0..1 how dark the corners get
    float grain = 0.f;        // 0..1 film grain
    float chromatic = 0.f;    // 0..1 colour fringes towards the edges
    float fisheye = 0.f;      // 0..1 barrel distortion (a fisheye lens)
    float letterbox = 0.f;    // the frame's shape: 0 = the screen's, else width / height (1.333 = 4:3, 2.39 = scope)
    float sharpen = 0.f;      // 0..1
    float scanlines = 0.f;    // 0..1 (a camcorder / VHS look)
    float bloom = 1.f;        // 0..3 times the game's bloom
    float lut_strength = 0.f; // 0..1 how much of `lut` shows
    float overlay_opacity = 0.f; // 0..1 how much of `overlay` shows
    std::string lut;          // "<pack>/<file>" of a colour LUT, "" = none
    std::string overlay;      // "<pack>/<file>" of a picture drawn over the frame (a camcorder's REC frame, a lens hood), "" = none
};

// The numbers of a Look by name (for the inspector, packs and files).
struct LookField {
    std::string_view id, name;
    float Look::*member;
    float neutral, min, max, step;
};
inline constexpr std::array<LookField, 15> kLookFields{{
    {"exposure", "Exposure", &Look::exposure, 0.f, -3.f, 3.f, .05f},
    {"contrast", "Contrast", &Look::contrast, 1.f, .5f, 2.f, .02f},
    {"saturation", "Saturation", &Look::saturation, 1.f, 0.f, 2.f, .02f},
    {"temperature", "Temperature", &Look::temperature, 0.f, -1.f, 1.f, .02f},
    {"tint", "Tint", &Look::tint, 0.f, -1.f, 1.f, .02f},
    {"vignette", "Vignette", &Look::vignette, 0.f, 0.f, 1.f, .02f},
    {"grain", "Grain", &Look::grain, 0.f, 0.f, 1.f, .02f},
    {"chromatic", "Chromatic", &Look::chromatic, 0.f, 0.f, 1.f, .02f},
    {"fisheye", "Fisheye", &Look::fisheye, 0.f, 0.f, 1.f, .02f},
    {"letterbox", "Frame Shape", &Look::letterbox, 0.f, 0.f, 3.f, .01f},
    {"sharpen", "Sharpen", &Look::sharpen, 0.f, 0.f, 1.f, .02f},
    {"scanlines", "Scanlines", &Look::scanlines, 0.f, 0.f, 1.f, .02f},
    {"bloom", "Bloom", &Look::bloom, 1.f, 0.f, 3.f, .05f},
    {"lut_strength", "LUT Strength", &Look::lut_strength, 0.f, 0.f, 1.f, .02f},
    {"overlay_opacity", "Overlay", &Look::overlay_opacity, 0.f, 0.f, 1.f, .02f},
}};
const LookField* look_field(std::string_view id);
Look lerp(const Look& a, const Look& b, float t); // the numbers blended; the files of `b` once t >= 0.5 (or where `a` has none)

using LookTrack = Track<Look>;
Look evaluate_look(const LookTrack&, double t); // the neutral look with no keys

// ------------------------------------------------------------------ packs
// One preset of a pack: the Look values it sets (the others are left as they are), its files.
struct FxPreset {
    std::string id;       // "<pack>/<preset>" (unique across packs)
    std::string name;
    std::string category; // "Lens", "Colour", "Film", ... (free text; the editor groups by it)
    std::string description;
    std::vector<std::pair<const LookField*, float>> values; // the numbers it sets
    std::string lut, overlay;   // "<pack>/<file>" or ""
    std::optional<float> lut_strength, overlay_opacity;
};
// One camera of a pack (or a built-in one): a camera key's settings and, optionally, a preset it brings along.
struct CameraPreset {
    std::string id, name, description;
    CameraValue camera;
    std::optional<ShakeValue> shake;
    std::string fx; // an FxPreset id laid over the shot, "" = none
};
struct FxPack {
    std::string id, name, author, version, description;
    std::filesystem::path folder;
    std::vector<FxPreset> presets;
    std::vector<CameraPreset> cameras;
};
// Reads one pack folder (its info.json). Throws std::runtime_error with a reason a player can act on.
FxPack load_fx_pack(const std::filesystem::path& folder);
// Every pack in these folders (each sub-folder with an info.json of type "replay_fx"); a broken pack is skipped and its reason
// added to `problems`.
std::vector<FxPack> load_fx_packs(const std::vector<std::filesystem::path>& roots, std::vector<std::string>* problems = nullptr);
// The built-in presets and cameras (pack id "builtin"), always there.
FxPack builtin_fx_pack();
// A file a preset names ("<pack>/<file>"), resolved inside that pack's folder (never outside it); nullopt when it is not there.
std::optional<std::filesystem::path> pack_file(const std::vector<FxPack>&, std::string_view ref);

// The preset applied over a look at a strength 0..1.
Look apply_preset(const Look& base, const FxPreset&, float strength);

// ------------------------------------------------------------------ FX clips on the timeline
struct FxClip {
    std::uint32_t id = 0;
    std::string preset; // FxPreset id
    double start = 0.0, end = 1.0; // seconds of the recording
    float intensity = 1.f;
    float fade_in = 0.f, fade_out = 0.f; // seconds
    int lane = 0; // the row it is drawn in (clips in one lane never overlap; lower lanes are applied first)
    bool shot = false; // brought by a camera preset: it lasts its shot (the next camera preset's cut ends it)
    // switched off (M, the FX tab, its menu): kept on the timeline, adds nothing (user, 2026-11-30: "you cant disable a effect once
    // youve turned it on")
    bool enabled = true;
};
// The strength of a clip at t (0 outside it, and while it is switched off).
float clip_weight(const FxClip&, double t);

} // namespace skate3::replay::studio
