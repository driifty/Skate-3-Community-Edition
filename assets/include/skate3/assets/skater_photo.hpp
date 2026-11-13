#pragma once
// ==== skater photo ==== TU3's skater photo (the Edit Skaters card portrait), research/CAS_SKATER_PHOTO.md.
// RECOVERED: SkaterPresentationPhoto (8278DDC8..82790498) renders a `skater_photo` record (db.big, data/db/skatercollections):
// clear to the record's colour, its background texture drawn into the `photo_effects` crop rect, the skater posed with the record's
// cac_body pose and seen from its eye / look-at, no post effects; PhotoEffects 827E2020 crops the type-1 layer rect (authored in a
// 1280 x 720 frame) and 827E2C48 resizes it bilinearly to the record's size. The `team_profile` photo of teammate N is
// `team_profile_0N` (827CB8E8) and is stored as TeamData slot 2N + 1 (A8R8G8B8, 128 x 256), saved with the profile.
// Everything here reads the retail db.big at run time (no converted copy).
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/save_components.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::assets {

struct SkaterPhotoSpec {
    std::string name;                        // resolved record, e.g. "team_profile_00"
    std::array<float, 3> eye{};              // Hash_C4C58FBAC3110A0A (layout +0): 8278F788 / 827E3838 a2, 8278FB90 eyePosition
    std::array<float, 3> look_at{};          // Hash_4E6809A1F98D140E (layout +16)
    std::array<float, 3> up{0.f, 1.f, 0.f};  // Hash_5E92BA7F92DED45A
    float fov_degrees = 45.f;                // Hash_7D4D6707B0A9DBE0 -> SetPerspectiveMatrixRadians(fov * pi / 180)
    float near_plane = 0.01f, far_plane = 200.f; // Hash_DC0918318BABCF5A / Hash_0D5D86EE00191ACC
    std::array<float, 4> clear_rgba{};       // Hash_A9D0E661C487506C words 1, 2, 3, 0 (82790158 reads 9, 10, 11, 8)
    std::string background;                  // Hash_486F0AA534688275, e.g. "fe/source/images/photo/team_profile_background_0"
    std::uint32_t width = 0, height = 0, mips = 1; // Hash_EF42F81B54671521 / Hash_2A7DB174EAAAF951 / Hash_EE1F29B12374EE72
    std::string render_location;             // Hash_7E23D10785C43717 -> render_locations, e.g. "cas_photo" (empty: unresolved name)
    std::uint64_t render_location_key = 0;
    std::string pose_body;                   // Hash_EE2537852C08E316 (the CAS entity's pose) -> cac_body, e.g. "single_pose_5"
    std::string pose_animation;              // that cac_body's Hash_249D0D4624998D68, e.g. "CAS_Single_Pose_5"
    struct Rect { float x = 0.f, y = 0.f, w = 1280.f, h = 720.f; };
    Rect crop;                               // photo_effects type-1 layer, in the 1280 x 720 frame (827E2020 / 827E35B8)
    // The archive path TU3 loads the background from (82790320: "data\\%s.rx2", forward slashes here).
    std::string background_archive_path() const { return background.empty() ? std::string() : "data/" + background + ".rx2"; }
};

// The `photo` record (e.g. "team_profile") for teammate `member`: its Name + "_%02u" child when that collection exists
// (827CB8E8), else the record itself; fields through the parents; the photo_effects record of the same key. Throws when the
// record or a required field is missing.
SkaterPhotoSpec load_skater_photo(const AttribDatabase&, std::string_view photo, unsigned member);

// 827E2E30: the crop of a w x h target, rect scaled by (w / 1280, h / 720), each value rounded (int)(v + 0.5), clipped.
struct PhotoPixelRect { std::uint32_t x = 0, y = 0, w = 0, h = 0; };
PhotoPixelRect photo_crop_pixels(const SkaterPhotoSpec::Rect&, std::uint32_t target_width, std::uint32_t target_height);
// The crop rect as fractions of the frame (0..1), for drawing the background into it (827E35B8).
std::array<float, 4> photo_crop_fractions(const SkaterPhotoSpec::Rect&);

// 827E2C48: the crop's rows of an RGBA8 image, then ApplyResizeFilter_Bilinear (8280EB18) to out_w x out_h (RGBA8).
std::vector<std::uint8_t> photo_extract(std::span<const std::uint8_t> rgba, std::uint32_t width, std::uint32_t height,
                                        PhotoPixelRect, std::uint32_t out_width, std::uint32_t out_height);
// HOST: a w x h image box-filtered to TU3's 1280 x 720 photo target before the crop (the port renders at its own size).
std::vector<std::uint8_t> photo_to_target_size(std::span<const std::uint8_t> rgba, std::uint32_t width, std::uint32_t height,
                                               std::uint32_t target_width = 1280, std::uint32_t target_height = 720);

// TeamData slot 2N + 1 (the A8R8G8B8 portrait, research/SAVE_CAREER.md): format 0x18280086, 1 mip, big-endian ARGB words.
inline constexpr std::uint32_t kTeamPhotoFormatArgb = 0x18280086u;
SaveTeamData::Slot team_photo_slot(std::span<const std::uint8_t> rgba, std::uint32_t width, std::uint32_t height);
// The slot's RGBA8 when it is in use with that format (width and height non-zero, bytes = 4 w h); nullopt otherwise.
std::optional<std::vector<std::uint8_t>> team_photo_rgba(const SaveTeamData::Slot&);

// The photo camera (8278F788): view = inverse(W) x RotY(pi / 2) x LookAtRH(eye, look_at, up), W = the skater's frame. The port
// uses the posed HIPS bone as W (INFERRED from TU3's own saved photos, research/CAS_SKATER_PHOTO.md 3) and looks from the eye
// along (eye - look_at), towards the skater. `frame` is column-major (axes in columns 0..2, origin in column 3).
struct PhotoCamera {
    std::array<float, 3> position{}, forward{}, up{}; // world; forward and up unit, up = the look-at basis' y
    float host_fov_y = 0.f; // radians: TU3's half extent radians * 2 / pi through the host lens, 2 atan(fov_rad * 2 / pi)
};
PhotoCamera photo_camera(const std::array<float, 16>& frame, const SkaterPhotoSpec&);

} // namespace skate3::assets
