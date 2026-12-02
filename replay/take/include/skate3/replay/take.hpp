// SPDX-License-Identifier: GPL-3.0-only
// ==== replay ==== THE TAKE: the Replay Editor's keyframe model (TU3's ICELITE take: channels of intervals between keys over the
// take parameter 0..1, hard cuts, the camera / speed / shake / colour keys, the camera a key describes). Evidence:
// research/REPLAY_EDITOR.md (addresses, RECOVERED / INFERRED labels). No game, movie or renderer code: the editor (replay/editor)
// edits a take, the trick guide (assets/trick_guide) reads the retail game's own takes into the same channels.
// Community Edition: this is where proper keyframing goes (research/REPLAY_EDITOR.md "The replay folder").
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::replay {


// ICE axes (RECOVERED, ConvertMatrix4ToSkate 0x8267FCB0): ICE (x, y, z) = skate (z, x, y); z is up.
struct V3 {
    float x{}, y{}, z{};
};
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float length(V3);
inline V3 ice_from_skate(float x, float y, float z) { return {z, x, y}; }
inline std::array<float, 3> skate_from_ice(V3 v) { return {v.y, v.z, v.x}; }

// The scene avatars the camera elements refer to, at one take parameter (GetAvatarPosition 0x82681870, ICE world):
// 1 ReplayCamera = the recorded game camera, 2 ReplayLookat = 3 m along its forward, 3 FocusPlayer = the skater's hips.
struct Avatars {
    V3 replay_camera, replay_lookat, hips;
};

// Element values of one key per channel (ICELITE RegisterElements 0x82C8FAD8; channel 0 camera, 4 shake, 5 time).
// CE replay camera lens range (mm): 10 mm ultra-wide (~116 deg FOV) up to an effectively unlimited telephoto.
inline constexpr float kReplayLensMin = 10.f;
inline constexpr float kReplayLensMax = 100000.f;

struct CameraKey {
    V3 eye{};          // 0..2 EYE_X/Y/Z
    V3 look{};         // 3..5 LOOK_X/Y/Z
    float dutch = 0.f; // 6 DUTCH (turns)
    float lens = 24.f; // 9 LENS_LENGTH (mm)
};
// Per-interval camera selectors (ICEElementDesc::SetValue(ElementData[id], interval)): 86 SPACE_EYE, 87 SPACE_LOOK
// (0 player, 1 world), 88 AVATAR_EYE, 89 AVATAR_LOOK, 90 AVATAR_ORBIT, 92 AVOID_STATIC_OBJECTS. Default = the game camera.
struct CameraSelectors {
    int eye_space = 0, look_space = 0, eye_avatar = 2, look_avatar = 3, orbit_avatar = 2, avoid_static = 0;
};
struct NoSelectors {};
struct TimeKey {
    float scale = 100.f; // 25 TIME_SCALE (percent)
};
struct ShakeKey {
    float type = 0.f, amplitude = 0.f, frequency = 0.f; // 102 SHAKE_TYPE, 23 SHAKE_AMPLITUDE, 24 SHAKE_FREQUENCY
};
// ==== replay-camera-menu ==== the colour channels only the Skate.Create ("CCF0007") editor edits. Element ids, channel numbers
// and defaults from RegisterElements 0x82C8FAD8 (RECOVERED); the setters 0x82C81750 / 0x82C810A8 / 0x82C813B0 / 0x82C81AC8 write
// the near and far element alike and set the interval's *_OVERRIDE element (113 / 114 / 116 / 119) to 1.
struct BrightnessKey {
    float near_value = 0.f, far_value = 0.f; // 56 BRIGHTNESS_NEAR, 55 BRIGHTNESS_FAR (channel 18, default 0, -1..1)
};
struct ContrastKey {
    float near_value = 1.f, far_value = 1.f; // 59 CONTRAST_NEAR, 57 CONTRAST_FAR (channel 19, default 1, 0..50; the midpoints 60 / 58 stay 0.5)
};
struct SaturateKey {
    float near_value = 0.f, far_value = 0.f; // 64 SATURATE_NEAR, 63 SATURATE_FAR (channel 21, default 0, 0..1)
};
struct TintKey {
    float near_x = 0.f, near_y = 0.f, far_x = 0.f, far_y = 0.f; // 65 / 66 / 68 / 69 TINT_* (channel 22, default 0, -1..1)
};
struct OverrideSelector {
    int on = 0; // the interval's *_OVERRIDE element (default 0)
};

// ICELITEChannel: intervals over the take parameter 0..1 (ends stored as u16 / 65535, GetIntervalParameter 0x82C87B28),
// each between two keys; a hard cut (clip marker) is a boundary where the neighbours do not share a key (IsHardCut
// 0x82C879D8), a soft marker (key) is a shared one.
template <class Key, class Selectors = NoSelectors>
struct Channel {
    struct Interval {
        std::uint16_t end = 65535;
        int key0 = 0, key1 = 1;
        Selectors selectors{};
    };
    std::vector<Key> keys{Key{}, Key{}};
    std::vector<Interval> intervals{Interval{}};

    int count() const { return static_cast<int>(intervals.size()); }
    double start(int i) const { return i <= 0 ? 0.0 : intervals[static_cast<std::size_t>(i - 1)].end / 65535.0; }
    double end(int i) const { return intervals[static_cast<std::size_t>(i)].end / 65535.0; }
    int at(double param) const;                 // the interval holding param (a boundary belongs to the next interval)
    bool hard_cut_after(int i) const;           // boundary between i and i + 1
    Key value(double param) const { return value_in(at(param), param); } // ICELITETake::SetParameter (channel) 0x82C89A50
    Key value_in(int interval, double param) const;
    bool can_insert(double param, double frame_delta) const;
    bool insert(double param, bool hard, double frame_delta); // ICELITETake::Insert 0x82C892D8
    void harden(int i);                         // ICELITETake::Harden 0x82C89698: interval i shares no key
    void remove_boundary(int i);                // the boundary between i and i + 1
    void reset(const Key& k);                   // one interval
    // TU3's key count (nKeys): ICELITETake::Delete 0x82C89528 removes a deleted boundary's keys with it (ChangeSize new_keys -1 /
    // -2, RECOVERED); remove_boundary leaves them in `keys` unused, so the count is the keys the intervals still use.
    int live_keys() const {
        std::vector<bool> used(keys.size());
        int n = 0;
        for (const auto& in : intervals)
            for (const int k : {in.key0, in.key1})
                if (k >= 0 && k < static_cast<int>(keys.size()) && !used[static_cast<std::size_t>(k)]) { used[static_cast<std::size_t>(k)] = true; ++n; }
        return n;
    }
};

struct Take {
    double length = 0.0;                       // seconds (pTakeData->Length)
    double param = 0.0;                        // playhead fParameter 0..1
    double start_head = 0.0, end_head = 1.0;   // mStartHeadFrame / mEndHeadFrame (LoadCurrentTake 0x82C84130 defaults)
    Channel<CameraKey, CameraSelectors> camera;
    Channel<TimeKey> time;
    Channel<ShakeKey> shake;
    // Skate.Create only (each channel has its own clips there: Insert 0x825083E0 cuts the current channel alone).
    Channel<BrightnessKey, OverrideSelector> brightness; // ICE channel 18
    Channel<ContrastKey, OverrideSelector> contrast;     // 19
    Channel<SaturateKey, OverrideSelector> saturation;   // 21
    Channel<TintKey, OverrideSelector> tint;             // 22
};

enum class CameraType { follow = 0, tripod = 1, free = 2, game = 3 }; // eReplayCameraType
CameraType camera_type(const CameraSelectors&);                      // GetCamera 0x82508CE8

struct CameraPose {
    V3 eye, look; // ICE world
    float dutch = 0.f, lens = 24.f;
    bool avoid_static = false;
};
// GetAvatarPosition 0x82681870 for an AVATAR_* value (0 the camera anchor and 1 CenterOfBoard: the hips, INFERRED; 2 the replay
// camera; 3 its look-at point), and a key's value between a SPACE_* (0 about that avatar, 1 world) and the world
// (TransformToWorld 0x82C8C470).
V3 avatar_position(int avatar, const Avatars&);
V3 to_world(int space, int avatar, V3 value, const Avatars&);
V3 to_space(int space, int avatar, V3 world, const Avatars&);
// The mover's UpdateTransformationMatrix 0x82C8B9F8 (interval >= 0: that interval, the one being edited).
CameraPose evaluate_camera(const Take&, double param, const Avatars&, int interval = -1);
float lens_fov_degrees(float lens);                                   // 2 atan(15.960001 / lens) (0x82684C68)

// HOST (Community Edition): a take as text and back (every key, interval and selector of every channel, floats to the bit), so
// another copy of the game renders a demo through the editor's take (research/DEMO_FILES.md). nullopt: not a take.
std::string take_text(const Take&);
std::optional<Take> take_from_text(std::string_view);

} // namespace skate3::replay
