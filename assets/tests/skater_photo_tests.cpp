// ==== skater photo ==== skater_photo.hpp (research/CAS_SKATER_PHOTO.md). Always: the crop rounding (827E2E30), the bilinear
// extract, the TeamData A8R8G8B8 slot round trip and the photo camera. With the game's data folder (argv[1]): the skater_photo
// records read from db.big at run time against the values recovered in the research, and each background read from
// fedynamic.big and decoded.
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/rx2_ui_textures.hpp"
#include "skate3/assets/skater_photo.hpp"
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <memory>
#include <string>

using namespace skate3::assets;
namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    if (!ok) { ++failures; std::printf("FAIL %s\n", what.c_str()); }
}
bool close_to(float a, float b, float e = 1e-4f) { return std::fabs(a - b) <= e; }
} // namespace

int main(int argc, char** argv) {
    try {
        { // 827E2E30 rounding at TU3's own target size and at the port's 2560 x 1440
            const SkaterPhotoSpec::Rect crop{460.f, 0.f, 360.f, 720.f};
            const auto a = photo_crop_pixels(crop, 1280, 720);
            check(a.x == 460 && a.y == 0 && a.w == 360 && a.h == 720, "crop at 1280 x 720");
            const auto b = photo_crop_pixels(crop, 2560, 1440);
            check(b.x == 920 && b.w == 720 && b.h == 1440, "crop at 2560 x 1440");
            const auto f = photo_crop_fractions(crop);
            check(close_to(f[0], 460.f / 1280.f) && close_to(f[2], 820.f / 1280.f) && close_to(f[3], 1.f), "crop fractions");
        }
        { // bilinear extract: a flat crop stays flat, a 2:1 horizontal ramp keeps its ends
            std::vector<std::uint8_t> img(64 * 32 * 4);
            for (std::uint32_t y = 0; y < 32; ++y)
                for (std::uint32_t x = 0; x < 64; ++x) {
                    auto* p = &img[(y * 64 + x) * 4];
                    p[0] = static_cast<std::uint8_t>(x * 4); p[1] = 100; p[2] = static_cast<std::uint8_t>(y); p[3] = 255;
                }
            const auto out = photo_extract(img, 64, 32, {16, 0, 32, 32}, 16, 16);
            check(out.size() == 16 * 16 * 4, "extract size");
            check(out[1] == 100 && out[3] == 255, "extract keeps a flat channel");
            check(out[0] > 64 && out[(15) * 4] < 192 && out[0] < out[15 * 4], "extract ramp inside the crop");
            const auto same = photo_to_target_size(img, 64, 32, 64, 32);
            check(same == img, "target size identity");
            const auto half = photo_to_target_size(img, 64, 32, 32, 16);
            check(half.size() == 32 * 16 * 4 && half[1] == 100, "target size box filter");
        }
        { // TeamData slot: A8R8G8B8 big-endian words
            std::vector<std::uint8_t> rgba(128 * 256 * 4);
            for (std::size_t i = 0; i < rgba.size(); ++i) rgba[i] = static_cast<std::uint8_t>(i * 7 + 3);
            const auto slot = team_photo_slot(rgba, 128, 256);
            check(slot.width == 128 && slot.height == 256 && slot.format == 0x18280086u && slot.mips == 1 && slot.bytes.size() == 131072,
                  "slot geometry");
            check(slot.bytes[0] == rgba[3] && slot.bytes[1] == rgba[0] && slot.bytes[2] == rgba[1] && slot.bytes[3] == rgba[2], "slot ARGB order");
            const auto back = team_photo_rgba(slot);
            check(back && *back == rgba, "slot round trip");
            SaveTeamData::Slot unused;
            check(!team_photo_rgba(unused), "unused slot");
        }
        { // camera: the HIPS frame of the cac_edit bind (X up, Y forward = +Z world, Z = +X world) at 0.92 m
            const std::array<float, 16> hips{0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0.92f, 0, 1};
            SkaterPhotoSpec s;
            s.eye = {-0.06f, 2.1f, 0.16f}; s.look_at = {-0.062f, 2.8f, 0.2f}; s.fov_degrees = 45.f;
            const auto c = photo_camera(hips, s);
            // eye: 2.1 m along hips Y (world +Z), 0.16 m below the hips (hips -X = world -Y), -0.06 along hips Z (world -X)
            check(close_to(c.position[2], 2.1f) && close_to(c.position[1], 0.92f - 0.16f) && close_to(c.position[0], -0.06f), "camera position");
            check(c.forward[2] < -0.99f && c.forward[1] > 0.f, "camera looks back at the skater, slightly up");
            check(c.up[1] > 0.99f, "camera up = world up");
            check(close_to(c.host_fov_y, 2.f * std::atan(0.5f)), "host lens 2 atan(fov * 2 / pi)");
        }
        if (argc > 1 && argv[1][0]) {
            const std::filesystem::path data = argv[1];
            if (std::filesystem::exists(data / "big" / "db.big")) {
                const auto db = load_attrib_database(data / "big" / "db.big");
                const char* poses[5] = {"CAS_Single_Pose_5", "CAS_Single_Pose_2", "CAS_Single_Pose_3", "CAS_Single_Pose_7", "CAS_Single_Pose_8"};
                const float look_y[5] = {2.8f, 2.7f, 3.0f, 2.8f, 2.6f};
                std::unique_ptr<BigArchive> fe;
                if (std::filesystem::exists(data / "big" / "fedynamic.big")) fe = std::make_unique<BigArchive>(data / "big" / "fedynamic.big");
                for (unsigned m = 0; m < 5; ++m) {
                    const auto s = load_skater_photo(db, "team_profile", m);
                    const std::string tag = "team_profile member " + std::to_string(m) + " (" + s.name + ")";
                    check(s.name == "team_profile_0" + std::to_string(m), tag + " child record");
                    check(s.width == 128 && s.height == 256 && s.mips == 1, tag + " size");
                    check(close_to(s.fov_degrees, 45.f) && close_to(s.near_plane, 0.01f) && close_to(s.far_plane, 200.f), tag + " lens");
                    check(close_to(s.look_at[1], look_y[m]), tag + " look-at");
                    check(close_to(s.clear_rgba[0], 0.18431f, 1e-4f) && close_to(s.clear_rgba[3], 1.f), tag + " clear colour");
                    check(s.background == "fe/source/images/photo/team_profile_background_" + std::to_string(m), tag + " background " + s.background);
                    check(s.pose_animation == poses[m], tag + " pose " + s.pose_animation);
                    check(s.render_location_key == 0x6B240F01502FF99Dull, tag + " render location " + s.render_location);
                    check(close_to(s.crop.x, 460.f) && close_to(s.crop.w, 360.f) && close_to(s.crop.h, 720.f), tag + " crop");
                    if (fe) {
                        const auto* e = fe->find(s.background_archive_path());
                        check(e != nullptr, tag + " background in fedynamic.big");
                        if (e) {
                            const auto tex = decode_rx2_ui_textures(fe->read(*e), s.background);
                            check(!tex.empty() && tex.front().width > 0 && tex.front().height > 0, tag + " background decodes");
                            if (!tex.empty()) std::printf("%s: %s %ux%u\n", tag.c_str(), s.background.c_str(), tex.front().width, tex.front().height);
                        }
                    }
                }
                const auto banner = load_skater_photo(db, "team_banner", 1);
                check(banner.name == "team_banner_01" && banner.mips == 8 && banner.pose_animation == "CAS_Single_Pose_4", "team_banner member 1");
            } else std::printf("skater_photo_tests: no db.big under %s, data checks skipped\n", data.string().c_str());
        }
    } catch (const std::exception& e) {
        std::printf("FAIL exception: %s\n", e.what());
        return 1;
    }
    std::printf(failures ? "skater_photo_tests: %d failure(s)\n" : "skater_photo_tests: all passed\n", failures);
    return failures ? 1 : 0;
}
