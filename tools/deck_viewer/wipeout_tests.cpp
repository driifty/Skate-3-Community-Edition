// Wipeout owner tests (wipeout.hpp, skeleton_feedback.hpp, wipeout_owner.hpp):
//   (no args)                       unit checks ported from skate-core player/wipeout/tests.rs
//   --stock DB.BIG PROFILE.s3skel   the stock settings load (StockCollections)
//   --vs-rust TRACE DB PROFILE      the private Rust differential trace (wipeout_vs_rust.cpp)
#include "wipeout_owner.hpp"
#include "skate3/skater_profile.hpp"
#include <cstdio>
#include <filesystem>
#include <string>

int wipeout_vs_rust(const std::filesystem::path& trace, const std::filesystem::path& db, const std::filesystem::path& profile);

namespace {
namespace wo = skate3::viewer::reference::wipeout;
namespace wpo = skate3::viewer::wipeout_owner;
int failures = 0;
void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "FAILED: %s\n", what);
        ++failures;
    }
}
wo::Settings settings() {
    wo::Settings s;
    s.ground.max_squash = 0.6f; s.ground.max_squash_coffin = 0.3f; s.ground.max_displacement = 0.4f; s.ground.max_contact = 8.5f;
    s.ground.max_arm_contact = 30.f; s.ground.max_deck_error = 1.1f; s.ground.y_acceleration = 60.f; s.ground.balance_total = 5.f;
    s.ground.balance_min_speed = 0.5f; s.ground.balance_base = 0.06f; s.ground.vehicle_contact = 9.f; s.ground.skitch_contact = 9.f;
    s.air.xz_trick = 0.1f; s.air.y_trick = 0.6f; s.air.xz_acceleration = 3.1f; s.air.y_acceleration = 60.f; s.air.max_squash = 0.3f;
    s.air.max_displacement = 0.1f; s.air.max_contact = 3.5f; s.air.max_arm_contact = 20.f; s.air.max_landing_speed = 11.2f;
    s.air.max_stairs_speed = 5.f; s.air.max_grind_speed = 8.f;
    for (std::size_t i = 0; i < 8; ++i) { s.air.max_landing_angle.x[i] = 9.f + i; s.air.max_landing_angle.y[i] = 1.6f - 0.1f * i; }
    s.lean_contact_y = 0.5f;
    return s;
}
wo::Frame flat_frame() {
    wo::Frame f;
    f.timestep = wo::kDt;
    f.animation_up = {0.f, 1.f, 0.f, 0.f};
    f.deck = f.input_board = f.world_to_animation = skate3::viewer::reference::kIdentity;
    f.board_contact_normal = {0.f, 1.f, 0.f, 0.f};
    return f;
}

// tests.rs: the air landing uses the selected velocity and keeps the impact value.
void air_landing_into_stairs_requests_six_with_its_speed() {
    auto s = settings();
    wo::Mode mode{true, true, 7.1f, 1.f};
    auto f = flat_frame();
    f.board_contact = true;
    f.deck_velocity = {0.f, -5.3f, 4.f, 0.f};
    f.board_material_flags = 1u << 31; // stairs
    wo::Requests q;
    wo::check_air(q, s, mode, f, false);
    check(q.reasons[6] && q.values[6] == 5.3f, "stairs landing at 5.3 m/s requests reason 6 with the into speed");
    const wo::RequestInput ri{0u, 0u, 0u, 0u, 1.f, 200u};
    check(wo::requests_wipeout(q, ri) && !wo::requests_runout(q, ri), "a reason-6 request is a wipeout");
    q = {};
    f.board_material_flags = 0u;
    wo::check_air(q, s, mode, f, false);
    check(!q.reasons[6], "the same landing on flat ground stays under MaxSpeedIntoGround");
}
// requests.rs: one closing-velocity trigger with an upright skater is a runout, two triggers are not.
void a_single_closing_request_runs_out() {
    wo::Requests q;
    q.request(2, 0.f);
    const wo::RequestInput upright{0u, 0u, 0u, 0u, 0.99f, 100u};
    check(wo::requests_runout(q, upright) && !wo::requests_wipeout(q, upright), "a single reason-2 request is a runout");
    q.request(2, 0.f);
    check(!wo::requests_runout(q, upright) && wo::requests_wipeout(q, upright), "the counter counts triggers, not reasons");
}
// tests.rs: the cooldown has the native initial and teleport lifetimes; GroundAnimation checks run during it.
void cooldown_lifetimes_and_ground_animation_extra_checks() {
    wo::Requests q;
    q.initialize_player();
    check(std::bit_cast<std::uint32_t>(q.cooldown) == 0x3D23D70Au, "initial cooldown 0.04");
    q.teleport();
    check(std::bit_cast<std::uint32_t>(q.cooldown) == 0x3ECCCCCDu, "teleport cooldown 0.4");
    auto s = settings();
    wo::Mode mode{false, true, 7.1f, 1.f};
    auto f = flat_frame();
    f.regions_force[0] = 4.f; // over the air body contact, under the ground one
    wo::check_ground_animation(q, s, mode, f, 1.f);
    check(q.reasons[0] && q.mode == 1u, "GroundAnimation's air-contact check runs during the cooldown");
}
// skeleton_controller.rs: a repeated override request is ignored; driven effective 1..2 blocks.
void controller_gate() {
    wo::SkeletonController c;
    check(c.select_request(8) == 7u, "request 8 selects mode 7");
    check(c.select_request(11) == 10u, "request 11 selects mode 10");
    c.override_enabled = true;
    check(c.select_request(4) == 0u && c.select_request(4) == std::nullopt, "override: the same request is ignored");
}
// ragdoll/settings.rs limits: 0.01 floors on swing and twist.
void joint_limit_floors() {
    const auto l = wo::joint_limits(0.f, 0.5f, [](float x) { return skate3::viewer::reference::grind::math::native_cos(x); });
    check(l[0] == 0.01f && l[1] == 0.5f, "swing floored at 0.01");
}
// board_input_output.rs: the travel angle is folded onto the velocity side.
void travel_angle_folds_the_forward_axis() {
    const wo::V up{0.f, 1.f, 0.f, 0.f};
    const float a = wo::travel_angle({0.f, 0.f, -1.f, 0.f}, {0.f, 0.f, 4.f, 0.f}, up, up);
    check(std::fabs(a) < 1e-6f, "a backwards deck along the velocity has no landing angle");
    const float b = wo::travel_angle({1.f, 0.f, 0.f, 0.f}, {0.f, 0.f, 4.f, 0.f}, up, up);
    check(std::fabs(std::fabs(b) - 1.5707964f) < 1e-3f, "a sideways deck lands at a right angle");
}

int stock_settings(const std::filesystem::path& db, const std::filesystem::path& profile) {
    if (!std::filesystem::exists(db) || !std::filesystem::exists(profile)) {
        std::printf("SKIP: db.big or the skater profile absent\n");
        return 0;
    }
    const auto data = skate3::anim::StockCollections::load(db);
    const auto skater = skate3::research::SkaterProfile::read(profile);
    wpo::BoneInputs bones;
    for (std::size_t i = 0; i < 24; ++i) {
        bones.names[i] = skater.bones[i].name;
        bones.limit_words[i] = {skater.bones[i].words[21], skater.bones[i].words[20]};
    }
    const auto s = wpo::StockSettings::load(data, bones);
    std::printf("physics_wipeout: MaxSpeedIntoGround %g, MaxSpeedIntoStairs %g, AirXZAcceleration %g, GroundMaxAngularDeckError %g, "
                "TeleportMinTimeForAutoReset %g, WipeoutOverSpeed %g, TimeToRemoveDrives %g; profiles %g/%g/%g/%g/%g torque\n",
                s.requests.air.max_landing_speed, s.requests.air.max_stairs_speed, s.requests.air.xz_acceleration,
                s.requests.ground.max_deck_error, s.recovery.minimum_time, s.recovery.over_speed, s.weights.remove_drives_time,
                s.profiles[0].torque_velocity, s.profiles[1].torque_velocity, s.profiles[2].torque_velocity, s.profiles[3].torque_velocity,
                s.profiles[4].torque_velocity);
    bool finite = true;
    for (const auto& b : s.drives.bone) for (float v : b) finite = finite && std::isfinite(v);
    for (const auto& l : s.ragdoll_limits) for (float v : l) finite = finite && std::isfinite(v);
    check(finite, "stock drive coefficients and ragdoll limits are finite");
    check(s.requests.air.max_stairs_speed < s.requests.air.max_landing_speed, "stairs are stricter than flat ground");
    if (failures) return 1;
    std::printf("wipeout stock settings loaded\n");
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc >= 4 && std::string(argv[1]) == "--stock") return stock_settings(argv[2], argv[3]);
        if (argc >= 3 && std::string(argv[1]) == "--vs-rust")
            return wipeout_vs_rust(argv[2], argc >= 4 ? argv[3] : "", argc >= 5 ? argv[4] : "");
        air_landing_into_stairs_requests_six_with_its_speed();
        a_single_closing_request_runs_out();
        cooldown_lifetimes_and_ground_animation_extra_checks();
        controller_gate();
        joint_limit_floors();
        travel_angle_folds_the_forward_axis();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ERROR: %s\n", e.what());
        return 1;
    }
    if (failures) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::printf("wipeout tests passed\n");
    return 0;
}
