// MotionHost scaffold check over the owned stock graphs (never committed).
// Loads MotionGraph_OnBoard and ActionGraph_OnBoard, instantiates the
// MotionHost (every authored operation through MotionFactory), prints the
// capability report and cross-checks its Unsupported set against an
// independent table of every name the reference factory recognizes
// (skate-game graph_host motion_nodes.rs / motion_conditions.rs /
// motion_hooks.rs and the family parsers they call, plus the names the C++
// ports from TU3 beyond that reference, each marked). Then runs one graph
// tick with no physical producer published and requires the explicit tick
// diagnostics (absent producers / not-yet-ported families), never silence.
// Usage: skate3_anim_motion_host_scaffold ASSET_ROOT
#include "skate3/anim/animation_banks.hpp"
#include "skate3/anim/motion_host.hpp"
#include <cstdio>
#include <map>
#include <set>

using namespace skate3::anim;
namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAIL %s\n", what.c_str());
        ++failures;
    }
}

// Names the reference MotionFactory maps to a concrete operation, by kind.
const std::set<std::string, std::less<>> recognized_behaviours{
    // motion_grind.rs
    "CreateGrindAttributes", "ControlGrindCrouch", "GrindControlFade",
    // motion_landing.rs
    "IsAnticipating", "IsLanding", "IsManualing", "IsDoingTrick", "SetLandingData", "DisableTricks", "ChooseRandomLanding",
    // motion_hand_services.rs
    "HandBusy", "MaintainShove",
    // pushing.rs
    "InitPush", "ComputeFirstPushStrength", "ComputeTargetCoefsFromSpeedAndStrength", "ComputeRepushDeadline", "SetPushCoefs",
    "PushCycle", "PushOut",
    // motion_riding.rs
    "CreateAttribute", "SetDistComToBoard", "ForcePhysics", "UpdateTimeSinceTeleport", "UpdateTimeSinceKickturn",
    "UpdateManualOutTimer", "SetManualOutTimer",
    // motion_native.rs
    "StoreLandingData", "EndShimmy", "SetScoreAugmentation",
    // motion_sliding.rs
    "PowerSliding", "CreateSlide", "PowerSlideManualAtt", "PowerSlideDecel", "PowerSlideSpin", "InCandidateSlidingState",
    "IsPowerSliding",
    // motion_kickturn.rs, motion_shove.rs
    "ResetTimeSinceKickturn", "KickTurnSteering", "Shove",
    // motion_nodes.rs match
    "SetDeckPitchAndYaw", "ResetSkaterAnimation", "ResetToGivenStance", "MatchTwistAndLean", "Wipeout",
    "EnableWipeoutGestures", "FilterMotionGraphIntent", "ToggleBoard", "AddRunoutAttribs", "PlayAnimation", "PrintText2D",
    "ApplyingBodyTilt", "SettingBodyTilt", "Crouching", "Pumping", "BipedCadence", "MatchCadence", "OffboardBodyTweakBlend",
    "BodySpin", "ControlAirLegExtension", "ClearTrickAttr", "SetTrickHeight", "FootPlantAbsorb", "SetHandPlantAnticLength",
    "ScoringHandPlants", "SetTrickAttr", "MonitorUnderflip", "SetDark", "UpdateIsWeightOnNose", "ScoringTrick",
    "SetBumpCoefficients", "CharacterGesture", "EndGesture", "DisallowPumping", "FakieHeadChannel", "SetSpeed",
    "UpdateRidingFakie", "AttachIntent", "SetTurning",
    // motion_stock_gameplay.rs recognizes
    "MatchAirTime", "UpdateStandingOnCar", "InitMovingObjects", "MovingObject", "SetGrabType", "JumpInto", "ScoringGrabs",
    "AirDismounting", "TweakProject", "FingerFlipOut", "EnterSkitchingBehaviour", "SkitchingBehaviour",
    "SkitchShimmyingBehaviour", "SetManualAngle", "HippyJumpAntic", "LandOnBoard"};
const std::set<std::string, std::less<>> recognized_conditions{
    // motion_grind/conditions.rs, motion_landing.rs, motion_wipeout.rs, push_off.rs, dismount.rs
    "IsGrindBluntingBackslash", "IsGrindApproach", "GrindTrickOutTypeAllowed", "IsLandingIntoGrind", "IsDroppingIn",
    "HasLandingType", "HasTiltToLargeForPreland", "AllowedToTrick", "IsDoneWipingOut", "WipeoutTimeToLand",
    "WipeoutTimeSinceContact", "GestureType", "IsInWater", "IsPushOffEnabled", "DisableDismount",
    // motion_conditions.rs match
    "HasTweak", "CurrentGrabType", "ManualOutTimerIsActive", "HasGestureIntent", "HasIntent", "HasFilteredMotionGraphIntent",
    "HasAnimAttribute", "ExpireInTime", "WillExpire", "InTimeWindow", "InStateForTime", "InParentStateForTime",
    "IsProSkater", "BreakOutOfPush", "ShouldLeaveSlide", "IsRidingGoofy", "IsRidingSwitch", "MongoPushFootToFar",
    "LastState", "TimeToLand", "OBTimeToLand", "OBTrajTime", "LocoState", "GroundSlopeType", "IsBipedGroundThin",
    "IsHoldingSkateboard", "IsStandingOnMovingObject", "IsInDebugAnimationsMode",
    // Beyond the Skate 3 Rust reference (it has no MovingObject family): TU3's MotionFactory registers it
    // (factory 0x82BC6398 reads MaxDeltaAngle, Activation 0x82BA7598); the Skate 2 port's skate3 graph_host
    // motion_conditions.rs recognizes it too. The C++ parses it since the 2026-11-04 object-pushing work.
    "AngleAdjustByAnimationEndLessThan",
    // Beyond the Rust reference too (2026-11-09 drop-ins): the off-board drop in's IntoDropIn.Cycle.TryToLeave / OutOfDropIn
    // conditions, TU3 factories 82F87750 (IsArmChannelPlaying, Activation 82BA84F0) and 82F86C78 (IsDropInWithoutTransition,
    // Activation 82BA4268). Unsupported, the graph stopped on releasing Y at a drop in.
    "IsArmChannelPlaying", "IsDropInWithoutTransition",
    // motion_gameplay_conditions.rs recognizes
    "IsRetrievingSkateboard", "IsDroppingSkateboard", "IsInBipedAir", "IsHippyHurdling", "PhysicsWantsRunout",
    "IsPhysicsWiping", "IsBodyFlipping", "PhysicsWantsWipeOut", "IsBumped", "CanEnterSlide", "IsGrabbingObject", "IsDark",
    "IsUnderflipRequested", "IsDarkCatchRequested", "OkToDoTrickOnStairs", "IsHandPlanting", "IsFootPlanting",
    "ShouldPrepareOneFootAirForFootplant", "HasNewHandPlantPos", "ShouldPlayHandPlantAnim", "IsEnteringSkitch",
    "IsSkitching", "IsMovingObject",
    // motion_riding_conditions.rs recognizes
    "RandomCond", "ComVelCompare", "SkateSlope", "SurfaceSlope",
    // motion_stock_conditions.rs recognizes
    "CanLandOnBoard", "DistToEdge", "IsDeckFree", "IsBipedCommittedToMotion", "EnoughDistToObstacle", "CanBipedLand",
    "IsCrouchedEnoughForBlendToGrabCycle", "TrucksOrDeckInContact", "PhysicsWantsManualExit", "ApexReached",
    // condition_nodes.rs parse (Shared)
    "HasAGIntent", "TimeSinceLastInput", "PhysicsSpeedCompare", "PhysicsSpeedAndSlopeCompare", "PhysFilteredState",
    "IsGrinding", "IsMirrored", "IsRidingFakie", "DisablePushBrake", "CurrentState"};
const std::set<std::string, std::less<>> recognized_hooks{"GrabSlide", "OverideNextAnimTransitionHook", "MongoPushToAntic"};

const std::set<std::string, std::less<>>& recognized(graph::OperationKind kind) {
    switch (kind) {
    case graph::OperationKind::Behavior: return recognized_behaviours;
    case graph::OperationKind::Condition: return recognized_conditions;
    case graph::OperationKind::Hook: return recognized_hooks;
    }
    throw std::logic_error("kind");
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 2) throw std::runtime_error("usage: ASSET_ROOT");
        const std::filesystem::path root = argv[1];
        const auto state_dir = root / "private" / "stock" / "data" / "state";
        const auto motion_graph = graph::load_graph(state_dir / "MotionGraph_OnBoard.stategraph");
        const auto action_graph = graph::load_graph(state_dir / "ActionGraph_OnBoard.stategraph");
        std::printf("ActionGraph_OnBoard: %zu elements, %zu operations (ActionHost is ported separately)\n",
                    action_graph.source.elements.size(), action_graph.binding.operations.size());
        std::printf("MotionGraph_OnBoard: %zu elements, %zu states, %zu operations; runtime behaviours %zu, conditions %zu, hooks %zu\n",
                    motion_graph.source.elements.size(), motion_graph.binding.states.size(),
                    motion_graph.binding.operations.size(), motion_graph.runtime.operations.behaviors.size(),
                    motion_graph.runtime.operations.conditions.size(), motion_graph.runtime.operations.hooks.size());

        auto metadata = std::make_shared<const AnimationMetadata>(AnimationBanks::load(root).metadata());
        PlaybackContext context;
        context.is_switch = false;
        context.is_mirrored = false;
        auto host = motion::MotionHost::from_graph(motion_graph, motion::MotionSettings{}, metadata, context);

        // ---- construction invariants
        check(host.operations.size() == motion_graph.binding.operations.size(), "every authored operation constructed");
        check(host.instances.size() == motion_graph.runtime.operations.behaviors.size(), "one instance per runtime behaviour");
        const auto& report = host.capabilities;
        check(report.supported_operations + report.unsupported_operations.size() == host.operations.size(),
              "supported + unsupported == operations");

        // ---- variant histogram
        std::map<std::string, std::size_t> variants;
        for (const auto& op : host.operations) ++variants[motion::operation_name(op)];
        std::printf("Operation variants:");
        for (const auto& [name, count] : variants) std::printf(" %s=%zu", name.c_str(), count);
        std::printf("\n");

        // ---- capability report, per name
        std::map<std::string, std::size_t> unsupported;
        for (const auto& entry : report.unsupported_operations) ++unsupported[entry];
        std::printf("Capability report: supported %zu, unsupported %zu (%zu distinct), unsupported conditions %zu, hooks %zu\n",
                    report.supported_operations, report.unsupported_operations.size(), unsupported.size(),
                    report.unsupported_conditions.size(), report.unsupported_hooks.size());
        for (const auto& [name, count] : unsupported) std::printf("  Unsupported %s x%zu\n", name.c_str(), count);

        // ---- independent cross-check against the reference factory's name table
        std::size_t expected_unsupported = 0;
        for (std::size_t id = 0; id < host.operations.size(); ++id) {
            const auto& bound = motion_graph.binding.operations[id];
            const auto& authored = motion_graph.source.elements[bound.element];
            const graph::Attributes attributes(authored.attributes);
            const auto name = std::string(motion::trim_name(attributes.text("name").value_or("")));
            const bool known = recognized(bound.kind).contains(name);
            if (!known) ++expected_unsupported;
            check(motion::is_unsupported(host.operations[id]) == !known,
                  "factory/unsupported table agree for " + std::string(graph::operation_kind_debug_name(bound.kind)) + " `" + name + "`");
        }
        check(expected_unsupported == report.unsupported_operations.size(), "unsupported count matches the reference name table");

        // ---- implemented leaves and an explicit stub, on stock operations
        host.animation.skater_animation_flags = 0u;
        const graph::Frame frame{1.f / 60.f, std::nullopt, std::nullopt, {}};
        const auto find_behaviour = [&](auto predicate) -> std::optional<std::size_t> {
            for (std::size_t b = 0; b < motion_graph.runtime.operations.behaviors.size(); ++b)
                if (predicate(host.operations[motion_graph.runtime.operations.behaviors[b]])) return b;
            return std::nullopt;
        };
        if (const auto b = find_behaviour([](const auto& op) { return std::holds_alternative<PlayAnimation>(op); })) {
            const auto& play = std::get<PlayAnimation>(host.operations[motion_graph.runtime.operations.behaviors[*b]]);
            host.allocate(*b, frame);
            host.execute(*b, frame, motion::begin_phase);
            check(host.animation.current_name().has_value(), "PlayAnimation Begin plays " + play.animation);
            std::printf("PlayAnimation Begin %s -> current %s\n", play.animation.c_str(), host.animation.current_name()->c_str());
            host.execute(*b, frame, motion::update_phase);
            host.execute(*b, frame, motion::end_phase);
        }
        if (const auto b = find_behaviour([](const auto& op) { return std::holds_alternative<motion::op::AttachIntent>(op); })) {
            const auto& attach = std::get<motion::op::AttachIntent>(host.operations[motion_graph.runtime.operations.behaviors[*b]]);
            host.animation.begin_graph_update();
            host.animation.motion_intents.insert(attach.intent, 0.75f);
            host.execute(*b, frame, motion::update_phase);
            check(host.animation.motion_attributes.size() == 1 && host.animation.motion_attributes[0].name == attach.attribute &&
                      host.animation.motion_attributes[0].value == 0.75f,
                  "AttachIntent Update publishes the MG attribute record");
            host.animation.motion_intents.clear();
            host.animation.begin_graph_update();
        }
        if (const auto b = find_behaviour([](const auto& op) {
                const auto* r = std::get_if<motion::riding::RidingOperation>(&op);
                return r && r->kind == motion::riding::RidingOperation::Kind::CreateAttribute && r->values[1];
            })) {
            const auto& create = std::get<motion::riding::RidingOperation>(host.operations[motion_graph.runtime.operations.behaviors[*b]]);
            host.execute(*b, frame, motion::update_phase);
            check(!host.animation.motion_attributes.empty() && host.animation.motion_attributes.back().value == *create.values[1],
                  "CreateAttribute Update emits its authored value");
            host.animation.begin_graph_update();
        }
        if (const auto b = find_behaviour([](const auto& op) { return std::holds_alternative<motion::tricks::Operation>(op); })) {
            std::string message;
            try {
                host.execute(*b, frame, motion::begin_phase);
            } catch (const std::runtime_error& error) {
                message = error.what();
            }
            // Wave 2 ported every family: no body may report itself as unported.
            check(message.find("not yet ported") == std::string::npos, "tricks family is ported: " + message);
        }

        // ---- one tick without physical producers: explicit diagnostics, never silence
        host.animation.skater_animation_flags = 0u;
        graph::Controller controller(motion_graph.runtime.program.topology.states.size(), graph::ControllerSemantics::Reference);
        motion::MotionGraphInput input;
        bool threw = false;
        try {
            host.update_graph(controller, motion_graph.runtime.program, 1.f / 60.f, input, 0.f);
        } catch (const std::runtime_error& error) {
            threw = true;
            const std::string text = error.what();
            check(!text.empty(), "tick diagnostics are not empty");
            std::printf("First tick diagnostics (%zu entries):\n", host.errors.messages().size());
            for (const auto& message : host.errors.messages()) std::printf("  %s\n", message.c_str());
        }
        check(threw, "a tick without physical producers reports its gaps");
        std::printf("Current state after tick: %s, current animation: %s\n",
                    controller.frame.current ? motion_graph.binding.states[*controller.frame.current].name.c_str() : "(none)",
                    host.animation.current_name() ? host.animation.current_name()->c_str() : "(none)");
    } catch (const std::exception& error) {
        std::printf("FAIL exception: %s\n", error.what());
        return 1;
    }
    if (failures) std::printf("%d failures\n", failures);
    else std::printf("anim motion host scaffold: all passed\n");
    return failures ? 1 : 0;
}
