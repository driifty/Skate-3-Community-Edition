// TU3 MovingObject family (motion_family_moving_object): MovingObject Begin / Update, InitMovingObjects,
// AngleAdjustByAnimationEndLessThan and IsMovingObject (moving_object.hpp).
// Usage: skate3_anim_motion_family_moving_object ASSET_ROOT GAME_DATA_DIR
//
// The Skate 3 Rust reference has no MovingObject family, so these are C++-only checks. Expected values follow the TU3
// listings named in moving_object.hpp (by hand, 2026-11-06), cross-checked against the Skate 2 port's Skate 3 mode.
// Data-gated (stock graph, banks and db.big): the authored nodes parse with the TU3 defaults, the strength curve is the
// layout +0xA0 field of its class, and Begin / Update run on stock MovingObject nodes through the host.
// Proprietary data is only read at runtime, never embedded.
#include "skate3/anim/animation_banks.hpp"
#include "skate3/anim/motion_host.hpp"
#include "skate3/anim/stock_collections.hpp"
#include <bit>
#include <cmath>
#include <cstdio>

using namespace skate3::anim;
namespace mo = skate3::anim::motion::moving_object;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAIL %s\n", what.c_str());
        ++failures;
    }
}
float bits(std::uint32_t w) { return std::bit_cast<float>(w); }
bool near(float a, float b, float tolerance = 1e-5f) { return std::fabs(a - b) <= tolerance; }
const float pi = bits(0x40490FDBu), half_pi = bits(0x3FC90FDBu), degrees = bits(0x3C8EFA35u);

void math_tests() {
    // Floor-based wrap: fraction > 0.5 wraps down, exactly 0.5 stays +pi.
    check(near(std::fabs(mo::angle_wrap(3.f * pi)), pi, 1e-5f), "wrap 3pi");
    check(near(mo::angle_wrap(-0.5f * pi), -0.5f * pi), "wrap -pi/2");
    check(near(mo::angle_wrap(1.5f * pi), -0.5f * pi), "wrap 3pi/2");
    // ClampAngle 82BB79D8: inside keeps, outside takes the circularly nearer end (a tie the end), wrapping arcs.
    check(mo::clamp_angle(-0.5f, -half_pi, 0.f) == -0.5f, "clamp inside");
    check(mo::clamp_angle(0.3f, -half_pi, 0.f) == 0.f, "clamp past end");
    check(mo::clamp_angle(-2.f, -half_pi, 0.f) == -half_pi, "clamp past start");
    check(mo::clamp_angle(3.f, pi, -half_pi) == pi, "clamp wrapping arc outside -> the nearer start");
    check(mo::clamp_angle(-1.f, pi, -half_pi) == -half_pi, "clamp wrapping arc outside -> the nearer end");
    check(mo::clamp_angle(-3.f, pi, -half_pi) == -3.f, "clamp wrapping arc inside");
    check(mo::clamp_angle(1.f, half_pi, pi) == half_pi, "clamp pull-right arc");
    // heading = atan2(-x, z) with the native quadrant selection.
    check(near(mo::heading(0.f, 1.f), 0.f), "heading forward");
    check(near(mo::heading(-1.f, 0.f), half_pi), "heading z == 0, -x > 0");
    check(near(mo::heading(1.f, 0.f), -half_pi), "heading z == 0, -x < 0");
    check(near(mo::heading(-1.f, -1.f), 0.75f * pi), "heading second quadrant");
    check(near(mo::heading(1.f, -1.f), -0.75f * pi), "heading third quadrant");
    check(near(mo::heading(-1.f, 1.f), 0.25f * pi), "heading first quadrant");
    // IsMovingObject 82BA6038: length > 0.1, inclusive arcs, start >= end wraps.
    check(!mo::in_sector(0.f, 0.09f, -pi, pi), "sector needs movement above 0.1");
    check(mo::in_sector(0.f, 0.11f, -pi, pi), "sector full circle");
    check(mo::in_sector(-1.f, 0.f, 0.f, 110.f * degrees), "sector push-right arc holds +90");
    check(!mo::in_sector(1.f, 0.f, 0.f, 110.f * degrees), "sector push-right arc rejects -90");
    check(mo::in_sector(0.f, -1.f, 180.f * degrees, -110.f * degrees) || mo::in_sector(-1e-6f, -1.f, 180.f * degrees, -110.f * degrees),
          "sector pull-left wrapping arc holds pi");
    check(mo::in_sector(1.f, -1.f, 180.f * degrees, -110.f * degrees), "sector pull-left wrapping arc holds -135");
    check(!mo::in_sector(1.f, -0.3f, 180.f * degrees, -110.f * degrees), "sector pull-left wrapping arc rejects -107");
    check(!mo::in_sector(1.f, 0.f, 180.f * degrees, -110.f * degrees), "sector pull-left wrapping arc rejects -90");
    // AngleAdjustByAnimationEndLessThan 82BA7598: per-frame turn (at least one frame) below MaxDeltaAngle degrees.
    mo::Coefficients c;
    c.blend_target_angle = pi;
    check(!mo::angle_adjust_by_animation_end_less_than(c, 0.5f, 2.f), "pi over 30 frames is above 2 degrees");
    check(mo::angle_adjust_by_animation_end_less_than(c, 2.f, 2.f), "pi over 120 frames is below 2 degrees");
    check(!mo::angle_adjust_by_animation_end_less_than(c, 0.f, 2.f), "no time left counts one frame");
    check(!mo::angle_adjust_by_animation_end_less_than(mo::Coefficients{}, 1.f, 0.f), "0 degrees never passes");
    check(mo::angle_adjust_by_animation_end_less_than(mo::Coefficients{}, 1.f, 2.f), "nothing left to turn passes");
    // InitMovingObjects::Begin 82BB63D8 keeps only the low seven flag bits.
    c.last_full_angle = 1.f;
    c.current_direction = mo::PullRight;
    c.flags = 0xFF;
    c.reset();
    check(c.last_full_angle == 0.f && c.blend_target_angle == 0.f && c.current_direction == 0 && c.flags == 0x7F, "reset");
}

const motion::stock::Operation* stock_operation(const motion::MotionOperation& op) {
    return std::get_if<motion::stock::Operation>(&op);
}

void stock_tests(const std::filesystem::path& root, const std::filesystem::path& game_data) {
    const auto graph_path = root / "private" / "stock" / "data" / "state" / "MotionGraph_OnBoard.stategraph";
    const auto db = game_data / "big" / "db.big";
    if (!std::filesystem::exists(graph_path) || !std::filesystem::exists(root / "private" / "stock" / "data" / "anim" / "OnBoard.abin") ||
        !std::filesystem::exists(db)) {
        std::printf("skip: stock MovingObject checks need the stock graph, banks and db.big\n");
        return;
    }
    const auto data = StockCollections::load(db);
    // The strength curve: Update reads the class's layout +0xA0 (x at +16, y at +48).
    const auto* cls = data.database().find_class(numeric_name("0x97B0272A2A7E54F8"));
    const auto* field = cls ? cls->field(numeric_name("0xC3A15E5DE438066F")) : nullptr;
    check(field && field->in_layout() && field->offset == 0xA0, "strength curve is the layout +0xA0 field");
    if (cls)
        for (const auto& f : cls->fields)
            std::printf("  class 97B0272A2A7E54F8 field %016llX offset 0x%X size %u layout %d\n",
                        static_cast<unsigned long long>(f.key), f.offset, f.size, f.in_layout() ? 1 : 0);
    const auto settings = mo::load_settings(data);
    check(settings.strength.x[0] == 0.f && settings.strength.y[7] == 1.f, "strength curve knots");

    const auto motion_graph = graph::load_graph(graph_path);
    auto metadata = std::make_shared<const AnimationMetadata>(AnimationBanks::load(root).metadata());
    motion::MotionSettings motion_settings;
    motion_settings.moving_object = settings;
    PlaybackContext context;
    context.is_switch = false;
    context.is_mirrored = false;
    context.board_available = true;
    context.pro_skater = encode_name("");
    auto host = motion::MotionHost::from_graph(motion_graph, std::move(motion_settings), metadata, context);

    // Parsing: the 2.0 default, the arcs in radians, the directions.
    std::size_t angle_adjust = 0, sectors = 0, nodes = 0, still = 0, blend_out = 0;
    for (const auto& op : host.operations) {
        if (const auto* c = std::get_if<motion::op::Condition>(&op)) {
            if (const auto* a = std::get_if<motion::cond::AngleAdjustByAnimationEndLessThan>(&c->condition)) {
                ++angle_adjust;
                check(a->max_delta_degrees == 2.f, "AngleAdjustByAnimationEndLessThan defaults MaxDeltaAngle to 2");
            }
            if (const auto* g = std::get_if<motion::stock::GameplayCondition>(&c->condition);
                g && g->kind == motion::stock::GameplayCondition::Kind::IsMovingObject) {
                ++sectors;
                check(g->angle_start >= -pi - 1e-5f && g->angle_start <= pi + 1e-5f && g->angle_end >= -pi - 1e-5f &&
                          g->angle_end <= pi + 1e-5f,
                      "IsMovingObject arcs are radians");
            }
        }
        if (const auto* s = stock_operation(op); s && s->kind == motion::stock::Operation::Kind::MovingObject) {
            ++nodes;
            still += s->moving_object.direction == mo::Still;
            blend_out += s->moving_object.blend_out_over_next_cycle;
        }
    }
    std::printf("stock MovingObjectNew: %zu AngleAdjust, %zu IsMovingObject, %zu MovingObject (%zu still, %zu blend-out)\n",
                angle_adjust, sectors, nodes, still, blend_out);
    check(angle_adjust == 32, "32 authored AngleAdjustByAnimationEndLessThan");
    check(sectors == 26, "26 authored IsMovingObject");
    check(nodes > 0 && still == 2, "the two still MovingObject nodes");

    // Begin / Update on a stock PUSHLEFT node (non-transition: the heading branch).
    const auto& behaviors = motion_graph.runtime.operations.behaviors;
    std::optional<std::size_t> push_left;
    for (std::size_t b = 0; b < behaviors.size() && !push_left; ++b)
        if (const auto* s = stock_operation(host.operations[host.remap.behaviors[b]]);
            s && s->kind == motion::stock::Operation::Kind::MovingObject && s->moving_object.direction == mo::PushLeft)
            push_left = b;
    check(push_left.has_value(), "a stock PUSHLEFT MovingObject");
    if (!push_left) return;
    const graph::Frame frame{1.f / 60.f, std::nullopt, std::nullopt, {}};
    host.animation.skater_animation_flags = 0u;
    host.animation.natural_stance = 1;
    host.animation.relative_stance = 0; // FootForward false: a left direction does not mirror
    host.moving_object_coefficients.reset();
    host.moving_object_coefficients.current_direction = mo::Still;
    host.allocate(*push_left, frame);
    host.execute(*push_left, frame, motion::begin_phase);
    check(*host.animation.skater_animation_flags == 0u, "PUSHLEFT with the right foot forward does not mirror");
    host.animation.relative_stance = 1; // FootForward true: left mirrors
    host.execute(*push_left, frame, motion::begin_phase);
    check(*host.animation.skater_animation_flags == 0x00600000u, "PUSHLEFT with the left foot forward mirrors (bits 22, 21)");

    motion::stock::GameplayConditions physical;
    physical.moving_object_record = {0.f, 1.f, 0.f, 20.f, 0.4f}; // moving along -X of the hands (heading -90 degrees)
    host.gameplay_conditions = physical;
    for (int i = 0; i < 5; ++i) host.execute(*push_left, frame, motion::update_phase);
    const auto& published = host.moving_object_coefficients;
    // Heading -pi/2, approached at kMOAngleMaxDelta (2 degrees) per update inside the push-left arc [-pi/2, 0].
    check(near(published.last_full_angle, -5.f * 2.f * degrees, 1e-5f), "five updates turn 10 degrees");
    check(near(published.last_angle, 10.f / 90.f, 1e-4f), "push-left coefficient = -angle / (pi/2)");
    // Begin does not publish, so the second Begin saw the same history: last still, current push-left.
    check(published.current_direction == mo::PushLeft && published.last_direction == mo::Still, "directions published");
    check(near(published.last_crouch, 0.15f, 1e-5f), "crouch rises 0.03 per update");
    check(near(published.last_speed, 0.15f, 1e-5f), "speed rises 0.03 per update towards 1 * 0.4");
    const auto angle = host.animation.pending_parameter(encode_name("angle"));
    const auto crouch = host.animation.pending_parameter(encode_name("Crouch"));
    check(angle && near(*angle, published.last_angle), "\"angle\" attribute queued");
    check(crouch && *crouch == 0.4f, "\"Crouch\" attribute is the raw crouch");
}
} // namespace

int main(int argc, char** argv) {
    try {
        math_tests();
        const std::filesystem::path root = argc > 1 ? argv[1] : "";
        const std::filesystem::path game_data = argc > 2 ? argv[2] : "";
        stock_tests(root, game_data);
    } catch (const std::exception& error) {
        std::printf("FAIL exception: %s\n", error.what());
        return 1;
    }
    if (failures) {
        std::printf("%d failures\n", failures);
        return 1;
    }
    std::printf("anim motion family moving_object: all passed\n");
    return 0;
}
