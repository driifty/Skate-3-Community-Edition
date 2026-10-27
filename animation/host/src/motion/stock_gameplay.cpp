// Stock gameplay family (motion_stock_gameplay.rs, motion_stock_conditions.rs,
// motion_gameplay_conditions.rs; StockGameplay arm of motion_execute_leaf.rs).
#include "skate3/anim/motion/stock_gameplay.hpp"
#include "skate3/anim/core/manual.hpp"
#include "skate3/anim/motion_host.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <filesystem>

namespace skate3::anim::motion::stock {

namespace {
// str::eq_ignore_ascii_case.
bool ascii_equal_ignore_case(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    for (std::size_t i = 0; i < a.size(); ++i)
        if (lower(a[i]) != lower(b[i])) return false;
    return true;
}
std::optional<std::string_view> view(const std::optional<std::string>& value) {
    if (!value) return std::nullopt;
    return std::string_view(*value);
}
// skate-core manual.rs State::update over the MotionHost's riding::manual
// instance and settings (field-for-field the core::manual types).
float manual_update(riding::manual::State& state, std::optional<float> manual, const riding::manual::Settings& settings) {
    core::manual::Settings core_settings;
    core_settings.balance.x = settings.balance.x;
    core_settings.balance.y = settings.balance.y;
    core_settings.velocity_limit = settings.velocity_limit;
    core_settings.acceleration_limit = settings.acceleration_limit;
    core::manual::State core_state;
    core_state.angle = state.angle;
    core_state.velocity = state.velocity;
    const float value = core_state.update(manual, core_settings);
    state.angle = core_state.angle;
    state.velocity = core_state.velocity;
    return value;
}
std::string normalize_path(std::string_view path) {
    std::string normalized(path);
    for (char& c : normalized)
        if (c == '/') c = '\\';
    return normalized;
}
std::uint32_t djb2(std::string_view value) {
    std::uint32_t hash = 5381u;
    for (const char c : value) hash = hash * 33u + static_cast<unsigned char>(c);
    return hash;
}
std::string authored_path(const graph::Attributes& a) {
    if (const auto path = a.text("path")) return std::string(*path);
    if (const auto object = a.text("object")) return std::string(*object);
    return text_attribute(a, "nameToFind", "");
}
std::string debug_option(std::optional<std::string_view> value) {
    return value ? "Some(\"" + std::string(*value) + "\")" : std::string("None");
}
} // namespace

GrabType parse_grab_type(std::string_view value) {
    if (value == "FS") return GrabType::Fs;
    if (value == "BS") return GrabType::Bs;
    if (value == "Nose") return GrabType::Nose;
    if (value == "Tail") return GrabType::Tail;
    throw std::runtime_error("SetGrabType has unknown grab type \"" + std::string(value) + "\"");
}

std::uint32_t MovingObjectRegistry::register_path(std::string_view path) {
    // InitMovingObjects::Begin normalizes the authored path, then DJB2 (5381, *33).
    auto normalized = normalize_path(path);
    const auto hash = djb2(normalized);
    objects_.insert_or_assign(hash, std::move(normalized));
    return hash;
}

void MovingObjectRegistry::begin(std::string_view path) {
    const auto hash = djb2(normalize_path(path));
    if (!objects_.contains(hash)) throw std::runtime_error("MovingObject resource is not registered: " + std::string(path));
    active_ = hash;
}

bool MovingObjectRegistry::update(std::string_view path) {
    const auto hash = djb2(normalize_path(path));
    if (!objects_.contains(hash))
        throw std::runtime_error("MovingObject update references unknown resource: " + std::string(path));
    return active_ == hash;
}

bool recognizes(std::string_view name) {
    static constexpr std::array<std::string_view, 19> names{
        "MatchAirTime",    "UpdateStandingOnCar", "InitMovingObjects",       "MovingObject",
        "SetGrabType",     "JumpInto",            "ScoringHandPlants",       "SetHandPlantAnticLength",
        "ScoringGrabs",    "AirDismounting",      "TweakProject",            "FootPlantAbsorb",
        "FingerFlipOut",   "EnterSkitchingBehaviour", "SkitchingBehaviour",  "SkitchShimmyingBehaviour",
        "SetManualAngle",  "HippyJumpAntic",      "LandOnBoard"};
    for (const auto n : names)
        if (n == name) return true;
    return false;
}

const char* kind_name(Operation::Kind kind) {
    static constexpr const char* names[] = {
        "MatchAirTime",   "UpdateStandingOnCar", "InitMovingObjects",       "MovingObject",
        "SetGrabType",    "JumpInto",            "ScoringHandPlants",       "SetHandPlantAnticLength",
        "ScoringGrabs",   "AirDismounting",      "TweakProject",            "FootPlantAbsorb",
        "FingerFlipOut",  "EnterSkitchingBehaviour", "SkitchingBehaviour",  "SkitchShimmyingBehaviour",
        "SetManualAngle", "HippyJumpAntic",      "LandOnBoard"};
    return names[static_cast<std::size_t>(kind)];
}

Operation parse(const graph::Attributes& a) {
    using Kind = Operation::Kind;
    const auto name = a.text("name").value_or("");
    Operation op;
    if (name == "MatchAirTime") op.kind = Kind::MatchAirTime;
    else if (name == "UpdateStandingOnCar") op.kind = Kind::UpdateStandingOnCar;
    else if (name == "InitMovingObjects") { op.kind = Kind::InitMovingObjects; op.path = authored_path(a); }
    else if (name == "MovingObject") { op.kind = Kind::MovingObject; op.path = authored_path(a); }
    else if (name == "SetGrabType") { op.kind = Kind::SetGrabType; op.grab = text_attribute(a, "grab", ""); }
    else if (name == "JumpInto") {
        op.kind = Kind::JumpInto;
        const auto attribute = a.text("attribute");
        op.attribute = encode_name(attribute ? *attribute : a.text("attr").value_or("JumpInto"));
    } else if (name == "ScoringHandPlants") op.kind = Kind::ScoringHandPlants;
    else if (name == "SetHandPlantAnticLength") op.kind = Kind::SetHandPlantAnticLength;
    else if (name == "ScoringGrabs") {
        op.kind = Kind::ScoringGrabs;
        op.grab_name = text_attribute(a, "grabName", "");
        op.up = optional_text(a, "up");
        op.left = optional_text(a, "left");
        op.down = optional_text(a, "down");
        op.right = optional_text(a, "right");
        const auto intent_x = a.text("intentX");
        op.intent_x = std::string(intent_x ? *intent_x : a.text("angle").value_or(""));
        const auto intent_y = a.text("intentY");
        op.intent_y = std::string(intent_y ? *intent_y : a.text("magnitude").value_or(""));
        op.invert_y = a.boolean_byte("invertY", 0) != 0;
        op.polar = !intent_x.has_value();
    } else if (name == "AirDismounting") op.kind = Kind::AirDismounting;
    else if (name == "TweakProject") {
        // TU3 factory 82BC9510 binds these names directly.
        op.kind = Kind::TweakProject;
        op.intent_x = "TweakX";
        op.intent_y = "TweakY";
        op.attribute_x = encode_name("tweak_x");
        op.attribute_y = encode_name("tweak_y");
    } else if (name == "FootPlantAbsorb") op.kind = Kind::FootPlantAbsorb;
    else if (name == "FingerFlipOut") {
        // Factory 82BC7C18 binds the authored grabintent and the literal Grabbing.
        op.kind = Kind::FingerFlipOut;
        op.grab_intent = text_attribute(a, "grabintent", "");
    } else if (name == "EnterSkitchingBehaviour") op.kind = Kind::EnterSkitchingBehaviour;
    else if (name == "SkitchingBehaviour") op.kind = Kind::SkitchingBehaviour;
    else if (name == "SkitchShimmyingBehaviour") op.kind = Kind::SkitchShimmyingBehaviour;
    else if (name == "SetManualAngle") {
        // Factory 82BC9678/84 uses literal 8231D5C8, no authored override.
        op.kind = Kind::SetManualAngle;
        op.attribute = encode_name("manual_angle");
    } else if (name == "HippyJumpAntic") op.kind = Kind::HippyJumpAntic;
    else if (name == "LandOnBoard") op.kind = Kind::LandOnBoard;
    else throw std::logic_error("unrecognized stock gameplay operation");
    return op;
}

std::string_view select_grab_score(std::string_view base, const std::array<std::optional<std::string_view>, 4>& directions,
                                   float x, float y) {
    // TU3 82BBF180..F2EC, constants at 820DDEA8..DEE4.
    const auto& [up, left, down, right] = directions;
    if (std::sqrt(x * x + y * y) <= 0.5f) return base;
    const float tau = std::bit_cast<float>(0x40c90fdbu); // std::f32::consts::TAU
    const float pi = std::bit_cast<float>(0x40490fdbu);  // std::f32::consts::PI
    // y.atan2(x).rem_euclid(TAU): r = self % rhs; if r < 0 { r + rhs.abs() } else { r }.
    float angle = std::fmod(std::atan2(y, x), tau);
    if (angle < 0.0f) angle = angle + std::fabs(tau);
    struct Window {
        std::optional<std::string_view> name;
        float start, end;
    };
    const std::array<Window, 4> windows{{
        {up, right ? 44.0f : 359.0f, left ? 134.0f : 181.0f},
        {left, up ? 44.0f : 89.0f, down ? 226.0f : 271.0f},
        {down, left ? 224.0f : 179.0f, right ? 316.0f : 1.0f},
        {right, down ? 314.0f : 269.0f, up ? 46.0f : 91.0f},
    }};
    for (const auto& window : windows) {
        const float start = window.start * (pi / 180.0f);
        const float end = window.end * (pi / 180.0f);
        const bool inside = end < start ? (angle >= start || angle <= end) : (angle >= start && angle <= end);
        if (inside && window.name) return *window.name;
    }
    return base;
}

void execute(MotionHost& host, BehaviorId behavior, const Operation& op, const Frame& frame, Phase phase) {
    using Kind = Operation::Kind;
    Instance& slot = host.instance(behavior);
    switch (op.kind) {
    case Kind::AirDismounting: {
        auto* state = std::get_if<air::AirDismountState>(&slot);
        if (!state) throw std::runtime_error("AirDismounting operation/instance mismatch");
        air::execute_air_dismounting(host, *state, phase);
        return;
    }
    case Kind::FingerFlipOut: {
        auto* state = std::get_if<air::FingerFlipState>(&slot);
        if (!state) throw std::runtime_error("FingerFlipOut operation/instance mismatch");
        air::execute_finger_flip(host, op.grab_intent, *state, frame, phase);
        return;
    }
    case Kind::MatchAirTime: {
        auto* state = std::get_if<offboard::MatchAirTimeState>(&slot);
        if (!state) throw std::runtime_error("MatchAirTime operation/instance mismatch");
        offboard::execute_match_air_time(host, *state, phase);
        return;
    }
    case Kind::InitMovingObjects:
        if (phase == begin_phase) host.moving_objects.register_path(op.path);
        return;
    case Kind::MovingObject:
        if (phase == begin_phase) host.moving_objects.begin(op.path);
        else if (phase == update_phase) {
            if (!host.moving_objects.update(op.path)) throw std::runtime_error("MovingObject is not active: " + op.path);
        } else host.moving_objects.end();
        return;
    case Kind::LandOnBoard:
        // 82BB95D8 -> FlipBoardBackwards 82B97150. End/Update are empty.
        if (phase == begin_phase &&
            require(host.gameplay_conditions, "LandOnBoard requires completed physical output").landing_turning)
            require(host.animation.skater_animation_flags, "LandOnBoard requires SkaterAnim orientation") ^= 0x80000000u;
        return;
    case Kind::UpdateStandingOnCar:
        // A consumer of the moving-object publication; the native dispatcher
        // keeps the last valid physical owner state (reference: no effect).
        return;
    case Kind::SetGrabType: {
        const auto grab = parse_grab_type(op.grab);
        if (phase == begin_phase) host.animation.set_grab_type(grab);
        else if (phase == end_phase) host.animation.clear_grab_type();
        return;
    }
    case Kind::ScoringGrabs: {
        if (phase != update_phase) return;
        // TU3 82BBEF60 publishes a score name and vector. It never starts
        // animations or changes channel influence.
        const float first = host.animation.filtered_intent(op.intent_x).value_or(0.0f);
        const float second = host.animation.filtered_intent(op.intent_y).value_or(0.0f);
        float x = first;
        float y = second;
        if (op.polar) {
            x = second * std::sin(first);
            const float polar_y = second * std::cos(first);
            y = op.invert_y ? -polar_y : polar_y;
        }
        const auto selected =
            select_grab_score(op.grab_name, {view(op.up), view(op.left), view(op.down), view(op.right)}, x, y);
        host.score_packet.grab = std::pair{encode_name(selected), std::array<float, 2>{x, y}};
        return;
    }
    case Kind::TweakProject: {
        if (phase != update_phase) return;
        // TU3 82BABFD0/82BABFFC read the filtered map written by
        // FilterMotionGraphIntent at 82BB19D0, not raw AG-produced MG input.
        const auto source_x = host.animation.filtered_intent(op.intent_x);
        const auto source_y = host.animation.filtered_intent(op.intent_y);
        if (!source_x && !source_y) return;
        float x = source_x.value_or(0.f);
        float y = source_y.value_or(0.f);
        const float total = std::fabs(x) + std::fabs(y);
        if (total > 1.f) {
            const float scale = 1.f / total;
            x *= scale;
            y *= scale;
        }
        set_parameter(host.animation, op.attribute_x, x);
        set_parameter(host.animation, op.attribute_y, y);
        return;
    }
    case Kind::JumpInto: {
        auto* state = std::get_if<instance::JumpInto>(&slot);
        if (!state) throw std::runtime_error("JumpInto instance was not allocated");
        // 8231FBDC Begin/End are empty. Update 82BACDC0 consumes the instance
        // latch after the query, including a miss.
        if (phase == update_phase && state->first_update) {
            host.animation.jump_into(op.attribute);
            state->first_update = false;
        }
        return;
    }
    case Kind::SetManualAngle: {
        auto* state = std::get_if<riding::manual::State>(&slot);
        if (!state) throw std::runtime_error("SetManualAngle instance was not allocated");
        if (phase == begin_phase) {
            *state = riding::manual::State{}; // manual.rs State::begin (82BA8C48): *self = Self::default()
        } else if (phase == update_phase) {
            // 82BA8C60; host.manual is the stock anim_motion/manual settings.
            const auto& settings = require(host.settings.manual, "SetManualAngle requires anim_motion manual settings");
            const float value = manual_update(*state, host.animation.motion_intent("Manual"), settings);
            set_parameter(host.animation, op.attribute, value);
        }
        // Vtable 8231F88C End points to the empty 82B61BB8.
        return;
    }
    case Kind::HippyJumpAntic: {
        auto* state = std::get_if<air::HippyJumpState>(&slot);
        if (!state) throw std::runtime_error("HippyJumpAntic instance was not allocated");
        air::execute_hippy_jump(host, *state, phase);
        return;
    }
    case Kind::ScoringHandPlants:
    case Kind::SetHandPlantAnticLength:
    case Kind::FootPlantAbsorb:
    case Kind::EnterSkitchingBehaviour:
    case Kind::SkitchingBehaviour:
    case Kind::SkitchShimmyingBehaviour:
        // Reference behaviour (not a port gap): these producers are not executed.
        throw std::runtime_error(std::string("MotionGraph stock gameplay producer ") + kind_name(op.kind) +
                                 " is not implemented");
    }
}

// ---------------------------------------------------------------- stock conditions
bool recognizes_condition(std::string_view name) {
    return name == "CanLandOnBoard" || name == "DistToEdge" || name == "IsDeckFree" || name == "IsBipedCommittedToMotion" ||
           name == "EnoughDistToObstacle" || name == "CanBipedLand" || name == "IsCrouchedEnoughForBlendToGrabCycle" ||
           name == "TrucksOrDeckInContact" || name == "PhysicsWantsManualExit" || name == "ApexReached";
}

Condition parse_condition(const graph::Attributes& a) {
    using Kind = Condition::Kind;
    const auto name = a.text("name").value_or("");
    Condition c;
    if (name == "CanLandOnBoard") c.kind = Kind::CanLandOnBoard;
    else if (name == "DistToEdge") { c.kind = Kind::DistToEdge; c.numeric = graph::parse_numeric_condition(a); }
    else if (name == "IsDeckFree") c.kind = Kind::IsDeckFree;
    else if (name == "IsBipedCommittedToMotion") c.kind = Kind::IsBipedCommittedToMotion;
    else if (name == "EnoughDistToObstacle") {
        c.kind = Kind::EnoughDistToObstacle;
        c.database = text_attribute(a, "db", "");
        c.animation = text_attribute(a, "anim", "");
    } else if (name == "CanBipedLand") c.kind = Kind::CanBipedLand;
    else if (name == "IsCrouchedEnoughForBlendToGrabCycle") c.kind = Kind::IsCrouchedEnoughForBlendToGrabCycle;
    else if (name == "TrucksOrDeckInContact") c.kind = Kind::TrucksOrDeckInContact;
    else if (name == "PhysicsWantsManualExit") c.kind = Kind::PhysicsWantsManualExit;
    else if (name == "ApexReached") c.kind = Kind::ApexReached;
    else throw std::logic_error("unrecognized stock condition");
    return c;
}

bool evaluate(const Condition& condition, MotionHost& host) {
    using Kind = Condition::Kind;
    const auto& p = require(host.gameplay_conditions, "stock gameplay condition requires physical publication");
    switch (condition.kind) {
    case Kind::CanLandOnBoard: return p.can_land_on_board;
    case Kind::CanBipedLand: return p.offboard_landing_normal[1] > 0.85f; // 82BA8180
    case Kind::IsDeckFree: // 82BA5ED8 reads byte 312 independently of held 311
        return require(host.toggle_board_physical, "IsDeckFree requires completed OffBoard312").free_board;
    case Kind::IsBipedCommittedToMotion: return p.offboard_committed_to_motion; // 82BA80FC
    case Kind::TrucksOrDeckInContact: return p.trucks_or_deck_contact;        // 82BA42E0
    case Kind::ApexReached: return p.reached_apex;
    case Kind::DistToEdge: return condition.numeric.matches(p.offboard_edge_distance); // 82BA8238
    case Kind::EnoughDistToObstacle:
        return enough_distance(p.offboard_obstacle_distance,
                               stock_clip_translation_z(*host.metadata, condition.database, condition.animation));
    case Kind::IsCrouchedEnoughForBlendToGrabCycle: // 82BBDE40, literal 821EE79C
        return require(host.crouching_physical, "Crouch condition requires physical animation height").animation_height_72 <
               std::bit_cast<float>(0x3f19999au);
    case Kind::PhysicsWantsManualExit: // 82BA7930
        return require(host.manual_exit, "PhysicsWantsManualExit requires completed physical animation output");
    }
    throw std::logic_error("invalid stock condition");
}

bool enough_distance(float distance, float translation) {
    // 82BA7FF0 fadds; 7FF4 fcmpu; 7FF8 blt. Preserve unordered behavior.
    return !(distance < translation + std::bit_cast<float>(0x3e99999au));
}

float stock_clip_translation_z(const AnimationMetadata& metadata, std::string_view database, std::string_view animation) {
    // 82BA7FA4/7FDC: missing bank/clip/attribute leaves the scalar zero.
    const BankSource* source = metadata.source_for(animation);
    if (!source) return 0.0f;
    // Path::file_stem of the source bank name (e.g. "OffBoard.abin" -> "OffBoard").
    const std::string bank = std::filesystem::path(source->source_bank).stem().string();
    if (!ascii_equal_ignore_case(bank, database)) return 0.0f;
    const ClipMetadata& clip = metadata.clip(animation);
    const auto attribute = std::find_if(clip.attributes.begin(), clip.attributes.end(),
                                        [](const ClipAttribute& a) { return ascii_equal_ignore_case(a.name, "AnimTransZ"); });
    if (attribute == clip.attributes.end()) return 0.0f;
    // 82D16680 requests Attribute::Init 82D164F8 at time 0, irrespective of the
    // event's authored time range. Curve frame is therefore zero.
    switch (attribute->type_id) {
    case 0:
    case 1:
    case 3:
        if (attribute->payload_words.empty())
            throw std::runtime_error(std::string(database) + "/" + std::string(animation) + ": truncated AnimTransZ");
        return std::bit_cast<float>(attribute->payload_words.front());
    case 2: return sample_curve(attribute->payload_words, 0.0f);
    default: return 0.0f; // 82D1659C: no payload write for other kinds.
    }
}

// ---------------------------------------------------------------- gameplay conditions
namespace {
constexpr std::array<std::pair<std::string_view, GameplayCondition::Kind>, 23> gameplay_names{{
    {"IsRetrievingSkateboard", GameplayCondition::Kind::RetrievingBoard},
    {"IsDroppingSkateboard", GameplayCondition::Kind::DroppingBoard},
    {"IsInBipedAir", GameplayCondition::Kind::InBipedAir},
    {"IsHippyHurdling", GameplayCondition::Kind::HippyHurdling},
    {"PhysicsWantsRunout", GameplayCondition::Kind::WantsRunout},
    {"IsPhysicsWiping", GameplayCondition::Kind::PhysicsWiping},
    {"IsBodyFlipping", GameplayCondition::Kind::BodyFlipping},
    {"PhysicsWantsWipeOut", GameplayCondition::Kind::WantsWipeout},
    {"IsBumped", GameplayCondition::Kind::Bumped},
    {"CanEnterSlide", GameplayCondition::Kind::CanEnterSlide},
    {"IsGrabbingObject", GameplayCondition::Kind::GrabbingObject},
    {"IsDark", GameplayCondition::Kind::Dark},
    {"IsUnderflipRequested", GameplayCondition::Kind::UnderflipRequested},
    {"IsDarkCatchRequested", GameplayCondition::Kind::DarkCatchRequested},
    {"OkToDoTrickOnStairs", GameplayCondition::Kind::OkToDoTrickOnStairs},
    {"IsHandPlanting", GameplayCondition::Kind::HandPlanting},
    {"IsFootPlanting", GameplayCondition::Kind::FootPlanting},
    {"ShouldPrepareOneFootAirForFootplant", GameplayCondition::Kind::PrepareFootplant},
    {"HasNewHandPlantPos", GameplayCondition::Kind::NewHandplantPosition},
    {"ShouldPlayHandPlantAnim", GameplayCondition::Kind::PlayHandplant},
    {"IsEnteringSkitch", GameplayCondition::Kind::EnteringSkitch},
    {"IsSkitching", GameplayCondition::Kind::Skitching},
    {"IsMovingObject", GameplayCondition::Kind::IsMovingObject},
}};
} // namespace

bool recognizes_gameplay(std::string_view name) {
    for (const auto& [n, kind] : gameplay_names)
        if (n == name) return true;
    return false;
}

GameplayCondition parse_gameplay(const graph::Attributes& a) {
    using Kind = GameplayCondition::Kind;
    const auto name = a.text("name").value_or("");
    GameplayCondition c;
    bool found = false;
    for (const auto& [n, kind] : gameplay_names)
        if (n == name) {
            c.kind = kind;
            found = true;
            break;
        }
    if (!found) throw std::runtime_error("Unknown gameplay condition " + std::string(name));
    if (c.kind == Kind::CanEnterSlide) {
        c.right = a.boolean_byte("right", 1) != 0; // 82BC53F0
    } else if (c.kind == Kind::PlayHandplant) {
        const auto anim = a.text("anim");
        if (anim == "antic") c.phase = 2;
        else if (anim == "into") c.phase = 1;
        else if (anim == "out") c.phase = 0;
        else throw std::runtime_error("Unauthored handplant animation phase " + debug_option(anim));
    } else if (c.kind == Kind::HandPlanting) {
        // 82BA54A0 compares these authored strings in this order.
        const auto state = a.text("state").value_or("");
        if (state == "air") c.state = 0;
        else if (state == "ground") c.state = 1;
        else throw std::runtime_error("IsHandPlanting has unauthored state \"" + std::string(state) + "\"");
        const auto dir = a.text("dir").value_or("");
        c.direction = dir == "FS" ? 1 : dir == "BS" ? 0 : 2;
    }
    return c;
}

std::optional<bool> evaluate_physical(const GameplayCondition& condition, const GameplayConditions& p) {
    using Kind = GameplayCondition::Kind;
    switch (condition.kind) {
    case Kind::OkToDoTrickOnStairs: return !p.tricks_blocked_on_stairs;
    case Kind::RetrievingBoard: return p.retrieving_board; // 82BA5EF0: Offboard 323
    case Kind::InBipedAir: return p.in_biped_air;          // 82BA8030: Offboard 328
    case Kind::HippyHurdling: return p.hippy_hurdling;     // 82BA5DA0: Offboard 317
    case Kind::WantsRunout: return p.wants_runout;         // 82BA44B8: State 78
    case Kind::PhysicsWiping: return p.physics_wiping;     // 82BA4390: State 59
    case Kind::BodyFlipping: return p.body_flipping;       // 82BA71E0: Air 441
    case Kind::WantsWipeout: return p.wants_wipeout;       // 82BA4400: State 63 || State 65
    case Kind::Bumped: return p.bumped;                    // 82BA7310
    case Kind::GrabbingObject: return p.grabbing_object;   // 82BA5700: Offboard 304
    case Kind::Skitching: return p.state == 104;           // 82BBBC88: State 16
    case Kind::IsMovingObject: return p.moving_object;
    case Kind::EnteringSkitch: // 82BBBDE0: Ground 276, Globals 400 / layout 96
        return !(p.time_to_skitch < 0.f) && p.time_to_skitch <= p.skitch_transition_time;
    case Kind::HandPlanting: { // 82BA55A8: Air 324, State 16
        const bool active = condition.state == 0 ? p.state == 600 : (p.handplant_flags & 0x80000000u) != 0;
        bool direction = false;
        switch (condition.direction) {
        case 2: direction = true; break;
        case 1: direction = (p.handplant_flags & 0x20000000u) != 0; break;
        case 0: direction = (p.handplant_flags & 0x20000000u) == 0; break;
        default: direction = false; break;
        }
        return active && direction;
    }
    // Factory 82BCB308 -> VT 82321070 slot 48 = 82BBD888 (Air 448 and Air 212).
    case Kind::FootPlanting: return p.footplant_active && p.footplant_duration >= 0.f;
    // 82BBD7F0, literals 820641A8 and 8209975C.
    case Kind::PrepareFootplant: return p.footplant_contact_time >= 0.1f && p.footplant_contact_time <= 0.5f;
    case Kind::NewHandplantPosition: return (p.handplant_flags & 0x40000000u) != 0; // 82BBDB98
    case Kind::PlayHandplant: {
        // 82BBDA98 subtracts one simulation tick before the comparison.
        const float threshold = p.handplant_thresholds[condition.phase];
        return p.handplant_time - std::bit_cast<float>(0x3c888889u) < (condition.phase == 0 ? -threshold : threshold);
    }
    case Kind::DroppingBoard:
    case Kind::Dark:
    case Kind::UnderflipRequested:
    case Kind::DarkCatchRequested:
    case Kind::CanEnterSlide: return std::nullopt;
    }
    throw std::logic_error("invalid gameplay condition");
}

bool evaluate(const GameplayCondition& condition, MotionHost& host) {
    using Kind = GameplayCondition::Kind;
    const auto& p = require(host.gameplay_conditions, "MotionGraph requires the actual physical condition publication");
    if (const auto result = evaluate_physical(condition, p)) return *result;
    switch (condition.kind) {
    case Kind::DroppingBoard: // 82BA5F60: Offboard 322 or the actual RetrieveBoard channel
        return p.dropping_board || host.animation.channels.has("RetrieveBoard");
    case Kind::Dark: return host.riding.dark; // 82BA79A0 -> 8258FB68
    case Kind::UnderflipRequested: return host.trick_requests.underflip;
    case Kind::DarkCatchRequested: return host.trick_requests.dark_catch;
    case Kind::CanEnterSlide: {
        // 82BA6FE0 rejects RevertGround 102, reverses the side for fakie, then
        // reads its start bit in the retained C84 slide packet.
        if (p.state == 102) return false;
        const bool fakie =
            (require(host.animation.skater_animation_flags, "CanEnterSlide requires actual SkaterAnim stance flags") &
             0x20000000u) != 0; // ISkaterAnim virtual 12 = 82B970D8, bit 29
        return condition.right != fakie ? host.slide_latch.start(true) : host.slide_latch.start(false);
    }
    default: break;
    }
    throw std::logic_error("Physical condition handled above");
}

} // namespace skate3::anim::motion::stock
