// Data-backed ActionGraph host checks (owned stock data, never committed).
//
//   --stock ROOT                      stock ActionGraph: every authored operation
//                                     supported (8 behaviour / 23 condition types),
//                                     bound CurrentState/InParentStateForTime targets
//                                     and the reference test
//                                     board_adjust_stock_constructor_defaults_and_overrides.
//   --write-scenarios FILE            the differential scenarios (generated below).
//   --trace ROOT SCENARIOS OUT DB_BIG run the scenarios through ActionHost on the stock
//                                     ActionGraph and write the per-tick trace.
//   --rust-parity ROOT REFDIR DB_BIG  REFDIR/scenarios.txt must equal the generated
//                                     scenarios; trace them and compare line by line with
//                                     REFDIR/rust-trace.txt from the private staged Rust
//                                     driver (research/private/anim-action-reference).
//
// The Rust driver runs the reference ActionHost (skate-game graph_host/action.rs)
// on the same stock graph and scenarios. The anim_motion/body_flip settings come
// from each side's own loader (Rust: Collections over the converted JSON; C++:
// StockCollections over the game's db.big) and both print them first ("S").
//
// Trace format (identical in both drivers), per scenario "N <name>", per tick:
//   T <tick> <state path root/../leaf | ->
//   A <behaviour:instance ...>            active behaviours after the tick
//   M <count> <k0.k1.k2.k3.k4.k5=bits>... MG intents (ActionGraphOutput motion effects)
//   C <wipeout> <tweakX,tweakY> <gestureX,gestureY|-> <drop throw retrieve> <turn,raw,hard> <AG count>
//   E <diagnostic>                        one line per tick diagnostic
#include "skate3/anim/action/host.hpp"
#include <algorithm>
#include <bit>
#include <charconv>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace skate3::anim;
using namespace skate3::anim::action;

std::string hex32(std::uint32_t word) {
    char buffer[16];
    std::snprintf(buffer, sizeof buffer, "%08x", word);
    return buffer;
}
std::string bits(float value) { return hex32(std::bit_cast<std::uint32_t>(value)); }
std::string word(float value) { return "0x" + bits(value); }

std::string read_text(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read " + path.string());
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}
std::vector<std::string> lines_of(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}

graph::LoadedGraph load_action_graph(const std::filesystem::path& root) {
    return graph::load_graph(root / "private/stock/data/state/ActionGraph_OnBoard.stategraph");
}

// ---------------------------------------------------------------- scenario generator
class Script {
public:
    std::string text() const { return out_.str(); }
    Script& line(const std::string& text) {
        out_ << text << '\n';
        return *this;
    }
    Script& scenario(const std::string& name) { return line("scenario " + name); }
    Script& ag(const std::string& name, float value) { return line("ag " + name + ' ' + word(value)); }
    Script& agdel(const std::string& name) { return line("agdel " + name); }
    Script& pulse(const std::string& name, float value) { return line("pulse " + name + ' ' + word(value)); }
    Script& mg(const std::string& name, float value) { return line("mg " + name + ' ' + word(value)); }
    Script& phys(std::uint32_t category, bool grinding = false, const std::string& grind = "-") {
        return line("phys " + std::to_string(category) + ' ' + (grinding ? "1 " : "0 ") + grind);
    }
    Script& speeds(float speed, float forward, float slope) {
        return line("speeds " + word(speed) + ' ' + word(forward) + ' ' + word(slope));
    }
    Script& mirrored(bool m) {
        mirrored_ = m;
        line(std::string("mirrored ") + (m ? "1" : "0"));
        return line(std::string("stance ") + (fakie_ ? "1 " : "0 ") + (m ? "1" : "0"));
    }
    Script& fakie(bool f) {
        fakie_ = f;
        line(std::string("fakie ") + (f ? "1" : "0"));
        return line(std::string("stance ") + (f ? "1 " : "0 ") + (mirrored_ ? "1" : "0"));
    }
    Script& gp(const std::string& field, const std::string& value) { return line("gp " + field + ' ' + value); }
    Script& step(int n = 1) { return line("step " + std::to_string(n)); }
    // On-board riding baseline with every producer published.
    Script& ride(bool mirrored = false, bool fakie = false) {
        fakie_ = fakie;
        mirrored_ = mirrored;
        line("dt " + word(std::bit_cast<float>(0x3c888889u)));
        speeds(4.0f, 4.0f, 2.0f);
        phys(1);
        line("tsli " + word(0.5f));
        line(std::string("mirrored ") + (mirrored ? "1" : "0"));
        line(std::string("fakie ") + (fakie ? "1" : "0"));
        line(std::string("stance ") + (fakie ? "1 " : "0 ") + (mirrored ? "1" : "0"));
        line("pushbrake " + word(1.0f) + " 0 " + word(45.0f));
        line("tricking 0");
        line("droppingin 0");
        line("physcond 0 100");
        line("gameplay on");
        return gp("state", "100");
    }

private:
    std::ostringstream out_;
    bool fakie_{}, mirrored_{};
};

std::vector<std::string> gesture_names(input::GestureGroup group) {
    std::vector<std::string> names;
    for (const auto& row : input::gesture_mapping_table(group))
        if (std::find(names.begin(), names.end(), row.gesture) == names.end()) names.emplace_back(row.gesture);
    return names;
}

// One flick trick after `enter` placed the graph in a state with a Trick
// transition: Trick + the gesture for one tick, held pattern while airborne,
// then the landing.
void flick(Script& s, const std::string& gesture, bool underflip, bool dont_mirror, bool dark_catch) {
    s.pulse("Trick", 1.0f).pulse(gesture, 1.0f).pulse("GestureSpeed", 0.75f).pulse("TrickHeight", 0.5f);
    if (underflip) s.pulse("Underflip", 1.0f);
    if (dont_mirror) s.pulse("DontMirrorTrick", 1.0f);
    if (dark_catch) s.pulse("DarkCatch", 1.0f);
    s.ag("HoldPattern", 1.0f).step();
    s.phys(2).line("tricking 1").step(3);
    s.agdel("HoldPattern").step(3);
    s.phys(1).line("tricking 0").step(3);
}

std::string generate_scenarios() {
    Script s;
    s.line("# ActionGraph host differential scenarios, generated by animation/host/tests/action_reference_tests.cpp");
    s.line("# Floats are IEEE-754 binary32 words. See that file for the command set.");

    // ---- riding, turning, crouch, slides
    s.scenario("ride_turn_crouch").ride().step(4);
    s.ag("Turn", 0.5f).step(3).ag("Turn", -0.75f).ag("HardTurn", -0.9f).step(3).ag("HardTurnCrouch", 1.0f).step(2);
    s.agdel("Turn").agdel("HardTurn").agdel("HardTurnCrouch").ag("Crouch", 1.0f).step(3).agdel("Crouch");
    s.fakie(true).ag("Turn", 0.25f).ag("HardTurn", 0.5f).step(3).ag("Sliding", 1.0f).step(2).agdel("Sliding");
    s.pulse("RightSlideStart", 1.0f).ag("RightSlide", 0.6f).step(3).agdel("RightSlide").pulse("LeftSlideStart", 1.0f).ag("LeftSlide", 0.4f).step(3);
    s.agdel("LeftSlide").ag("AutoPumpAngle", 0.3f).ag("AutoPumpMag", 0.7f).ag("SlideFs180", 1.0f).step(2).ag("SlideBs180", 1.0f).step(2);
    s.agdel("Turn").agdel("HardTurn").agdel("AutoPumpAngle").agdel("AutoPumpMag").agdel("SlideFs180").agdel("SlideBs180").step(2);
    s.ag("GestureDownStart", 1.0f).ag("GestureLeftHeld", 1.0f).ag("NoInput", 1.0f).ag("GrabWorld", 1.0f).ag("PhysBodySpin", 0.2f).step(2);
    s.ag("PhysGrindTranslation", 0.1f).ag("PhysGrindStabilityNudge", 0.2f).ag("PhysGrindUpDown", 0.3f).pulse("NewToggleOffBoardState", 1.0f);
    s.gp("grabbing_object", "1").step(2).gp("grabbing_object", "0").step(2);

    // ---- push, brake, kick turn
    s.scenario("push_brake_kickturn").ride().step(2);
    s.pulse("NewPush", 1.0f).ag("RightPush", 1.0f).ag("Pushing", 1.0f).step(5).agdel("RightPush").ag("LeftPush", 1.0f).step(3);
    s.line("pushbrake " + word(0.5f) + " 0 " + word(45.0f)).step(2).line("pushbrake " + word(1.0f) + " 1 " + word(45.0f)).step(2);
    s.line("pushbrake " + word(1.0f) + " 0 " + word(45.0f)).agdel("LeftPush").agdel("Pushing").step(2);
    s.ag("Brake", 1.0f).step(4).agdel("Brake").ag("ForceBrake", 1.0f).step(3).agdel("ForceBrake").step(2);
    s.speeds(1.0f, 1.0f, 0.05f).ag("KickTurn", 0.5f).step(4).fakie(true).ag("KickTurn", -0.6f).step(3);
    s.speeds(1.0f, -1.0f, 0.05f).step(2).agdel("KickTurn").fakie(false).speeds(4.0f, 4.0f, 2.0f).step(2);
    // HippyJumping: both pushes, push brake allowed.
    s.pulse("NewPush", 1.0f).ag("RightPush", 1.0f).ag("LeftPush", 1.0f).ag("Pushing", 1.0f).step(4);
    s.agdel("RightPush").agdel("LeftPush").agdel("Pushing").step(2);

    // ---- no-input brake: StartBrake -> WaitBrake -> InParentStateForTime > 10 -> OnBoard
    s.scenario("no_input_brake").ride().line("dt " + word(0.5f)).speeds(6.0f, 6.0f, 2.0f).step(2);
    s.line("tsli " + word(11.0f)).step(3).speeds(0.25f, 0.25f, 0.1f).step(4);
    for (int i = 0; i < 6; ++i) s.step(5);
    s.line("tsli " + word(0.0f)).step(3);

    // ---- flick tricks of every Square gesture from ground anticipation
    for (const bool mirrored : {false, true}) {
        s.scenario(std::string("square_tricks_") + (mirrored ? "mirrored" : "regular")).ride(mirrored).step(2);
        int index = 0;
        for (const auto& gesture : gesture_names(input::GestureGroup::Square)) {
            const float angle = index % 5 == 0 ? 0.0f : index % 5 == 1 ? -0.8f : index % 5 == 2 ? 0.8f : index % 5 == 3 ? -1.4f : 1.4f;
            s.ag("AnticMag", 1.0f).ag("AnticAngle", angle).step(2).agdel("AnticMag").agdel("AnticAngle");
            flick(s, gesture, index % 7 == 3, index % 4 == 1, index % 6 == 2);
            ++index;
        }
        // Gesture without a mapped trick and the Kickflip hold successor.
        s.ag("AnticMag", 1.0f).ag("AnticAngle", 0.0f).step(2).agdel("AnticMag").agdel("AnticAngle");
        s.pulse("Trick", 1.0f).ag("HoldPattern", 1.0f).step(1).phys(2).step(4).agdel("HoldPattern").phys(1).step(2);
    }

    // ---- grind tricks: Square, Tail, Nose, 90 / N90 tip and slash grinds
    struct GrindCase {
        const char* name;
        const char* grind;
        bool mirrored;
        input::GestureGroup group;
    };
    const GrindCase grinds[] = {
        {"grind_square", "FS_50_50", false, input::GestureGroup::Square},
        {"grind_square_mirrored", "BS_50_50", true, input::GestureGroup::Square},
        {"grind_tail", "FS_5_O", false, input::GestureGroup::Tail},
        {"grind_tail_mirrored", "BS_SMITH", true, input::GestureGroup::Tail},
        {"grind_nose", "FS_NOSEGRIND", false, input::GestureGroup::Nose},
        {"grind_nose_mirrored", "BS_OVERCROOK", true, input::GestureGroup::Nose},
        {"grind_90_tail", "BS_TAILSLIDE", false, input::GestureGroup::Tail90},
        {"grind_n90_tail", "BS_TAILSLIDE", true, input::GestureGroup::TailN90},
        {"grind_90_nose", "FS_NOSESLIDE", false, input::GestureGroup::Nose90},
        {"grind_n90_nose", "FS_NOSESLIDE", true, input::GestureGroup::NoseN90},
    };
    for (const auto& grind : grinds) {
        s.scenario(grind.name).ride(grind.mirrored).step(2);
        int index = 0;
        for (const auto& gesture : gesture_names(grind.group)) {
            s.phys(3, true, grind.grind).ag("GrindBalanceX", 0.25f).ag("Crouch", 0.5f).step(2);
            if (index % 3 == 0) s.ag("LeftGroundGrab", 1.0f).step(2).ag("RightGroundGrab", 1.0f).step(2).agdel("LeftGroundGrab").step(2).agdel("RightGroundGrab");
            s.agdel("GrindBalanceX").agdel("Crouch");
            flick(s, gesture, index % 5 == 4, false, false);
            ++index;
        }
        // Dropping in from a tail grind (IsDroppingIn transition) and ExitGrind.
        s.phys(3, true, grind.grind).line("droppingin 1").step(2).pulse("Trick", 1.0f).pulse("Ollie", 1.0f).step(2);
        s.line("droppingin 0").pulse("ExitGrind", 1.0f).phys(2).step(2).phys(1).step(2);
    }

    // ---- late flips and underflips in the air
    for (const bool mirrored : {false, true}) {
        s.scenario(std::string("late_flips_") + (mirrored ? "mirrored" : "regular")).ride(mirrored).step(2);
        const char* late[] = {"L_F_Kickflip", "L_F_Heelflip", "L_B_Kickflip", "L_B_Heelflip", "L_F_Kickflip2",
                              "L_F_Heelflip2", "L_F_Kickflip3", "L_B_Kickflip3", "L_FS_Shuvit", "L_BS_Shuvit"};
        int index = 0;
        for (const char* trick : late) {
            s.phys(2).step(3).pulse("Trick", 1.0f).ag(trick, 1.0f).pulse("GestureSpeed", 0.5f).ag("TrickHeight", 0.25f);
            if (index % 3 == 1) s.pulse("DontMirrorTrick", 1.0f);
            s.step(3).agdel(trick).agdel("TrickHeight").step(2).phys(1).step(2);
            ++index;
        }
        // Underflips: Trick while the MotionGraph reports a trick in progress.
        const char* under[] = {"Kickflip", "Heelflip", "N_Kickflip", "N_Heelflip", "Fingerflip", "Nollie", "L_F_Kickflip"};
        for (const char* trick : under) {
            s.phys(2).line("tricking 1").step(2).pulse("Trick", 1.0f).ag(trick, 1.0f).ag("GestureSpeed", 0.9f).ag("TrickHeight", 0.6f).step(3);
            s.agdel(trick).agdel("GestureSpeed").agdel("TrickHeight").line("tricking 0").step(2).phys(1).step(2);
        }
    }

    // ---- air grabs, tweaks, one-foot, finger flips, board adjust, body flip, hand/foot plants
    for (const bool mirrored : {false, true}) {
        s.scenario(std::string("air_grabs_") + (mirrored ? "mirrored" : "regular")).ride(mirrored).step(2).phys(2).step(2);
        s.ag("LeftAirGrab", 1.0f).ag("TweakX", 0.5f).ag("TweakY", -0.25f).step(4).ag("Dismount", 1.0f).step(3).agdel("Dismount");
        s.pulse("NewPush", 1.0f).ag("RightPush", 1.0f).step(3).agdel("RightPush").pulse("NewPush", 1.0f).ag("LeftPush", 1.0f).step(3).agdel("LeftPush");
        s.gp("footplant_active", "1").gp("footplant_duration", word(0.1f)).step(2).gp("footplant_active", "0");
        s.pulse("Fingerflip", 1.0f).pulse("Trick", 1.0f).step(2).pulse("FingerFlip", 1.0f).step(2).agdel("TweakX").agdel("TweakY");
        s.ag("RightAirGrab", 1.0f).step(3).agdel("LeftAirGrab").step(3);
        s.ag("Dismount", 1.0f).ag("LeftAirGrab", 1.0f).step(3).agdel("Dismount").ag("LeftPush", 1.0f).ag("RightPush", 1.0f).step(3);
        s.agdel("LeftPush").agdel("RightPush").agdel("LeftAirGrab").agdel("RightAirGrab").step(2);
        // Board adjust in each direction, crossing the seam.
        const float angles[] = {3.0f, -3.0f, -2.9f, 2.9f, 0.2f, -0.3f, -1.5f, 1.5f, 2.5f, -2.5f, 0.5f};
        s.ag("BoardAdjustMag", 0.9f);
        for (const float angle : angles) s.ag("BoardAdjustAngle", angle).step(2);
        s.ag("LeftAirGrab", 1.0f).ag("BoardAdjustAngle", 3.0f).step(3).ag("BoardAdjustAngle", 0.1f).step(3).agdel("LeftAirGrab");
        s.ag("RightAirGrab", 1.0f).pulse("NewPush", 1.0f).ag("RightPush", 1.0f).step(3).agdel("RightPush").agdel("RightAirGrab");
        s.agdel("BoardAdjustMag").step(2).agdel("BoardAdjustAngle").step(2);
        // Body flip: BodyFlippingSignal runs while OnBoard; air entry after ground.
        s.phys(1).step(2).phys(2).pulse("FrontFlip", 1.0f).step(3).pulse("BackFlip", 1.0f).step(2);
        for (int i = 0; i < 12; ++i) s.step();
        // Hand plant in the air (State16 600) and its intents.
        s.gp("state", "600").ag("HandPlantTweakX", 0.3f).ag("HandPlantTweakY", 0.2f).ag("HandPlantDismount", 1.0f).step(3);
        s.ag("HandPlantOneFootRight", 1.0f).ag("HandPlantOneFootLeft", 1.0f).step(2).gp("state", "200");
        s.agdel("HandPlantTweakX").agdel("HandPlantTweakY").agdel("HandPlantDismount").agdel("HandPlantOneFootRight").agdel("HandPlantOneFootLeft");
        // Transition to off-board air (NewToggleOffBoardState with TimeToLand > 0.3).
        s.gp("time_to_land_valid", "1").gp("time_to_land", word(0.5f)).pulse("NewToggleOffBoardState", 1.0f).step(2);
        s.phys(7).step(3).phys(1).gp("time_to_land_valid", "0").step(3);
    }

    // ---- ground grabs, boneless, coffin
    for (const bool mirrored : {false, true}) {
        s.scenario(std::string("ground_grabs_") + (mirrored ? "mirrored" : "regular")).ride(mirrored).step(2);
        s.ag("LeftGroundGrab", 1.0f).step(3).pulse("NewPush", 1.0f).ag("RightPush", 1.0f).step(3).agdel("RightPush").pulse("NewPush", 1.0f).ag("LeftPush", 1.0f).step(3);
        s.agdel("LeftPush").agdel("LeftGroundGrab").ag("RightGroundGrab", 1.0f).step(3).pulse("NewPush", 1.0f).ag("LeftPush", 1.0f).step(3);
        s.ag("LeftGroundGrab", 1.0f).step(3).ag("RightPush", 1.0f).ag("Turn", 0.4f).step(4);
        s.phys(2).ag("LeftAirGrab", 1.0f).ag("RightAirGrab", 1.0f).step(3).phys(1).step(2);
        s.agdel("LeftPush").agdel("RightPush").agdel("LeftGroundGrab").agdel("RightGroundGrab").agdel("LeftAirGrab").agdel("RightAirGrab").agdel("Turn").step(3);
    }

    // ---- manual
    s.scenario("manual").ride().step(2);
    s.ag("Manual", 0.6f).step(5).ag("ManualBrake", 1.0f).step(3).agdel("ManualBrake").ag("Manual", -0.6f).step(4).agdel("Manual").step(2);
    s.ag("Manual", 0.8f).step(3).phys(2).step(2).phys(1).step(3).agdel("Manual").step(2);
    s.ag("BodySpin", 0.5f).pulse("DarkCatch", 1.0f).pulse("NewDarkCatch", 1.0f).ag("OB_OBJECTMVX", 0.1f).ag("OB_ObjectMvZ", -0.1f).step(3);
    s.pulse("WipeOutRecover", 1.0f).pulse("WipeOutRequest", 1.0f).step(2);

    // ---- off-board: dismount, walking, jumping, hippy jump, remount
    s.scenario("offboard_cycle").ride().step(2);
    s.pulse("NewToggleOffBoardState", 1.0f).ag("ToggleOffBoardState", 1.0f).step(3).agdel("ToggleOffBoardState");
    s.line("attr IdleDismounting -1 0 none").step(3).line("attrclear").phys(6).step(3);
    s.ag("OB_Steer", 0.2f).ag("OB_BipedWorldX", 0.5f).ag("OB_BipedWorldZ", -0.5f).ag("OB_Mag", 0.8f).ag("OB_BipedStickMag", 0.7f).step(3);
    s.ag("OB_Sprint", 1.0f).ag("OB_MOMag", 0.4f).ag("OB_MOSteer", -0.4f).ag("OB_ObjectMvZ", 0.3f).ag("OB_ObjectMvX", 0.2f).ag("OB_ObjectMvRot", 0.1f).step(2);
    s.ag("OB_LookAtX", 0.3f).ag("OB_LookAtY", -0.3f).ag("OB_HoldBoard", 1.0f).pulse("OB_DropBoard", 1.0f).step(2);
    s.pulse("OB_ThrowBoard", 1.0f).step(1).pulse("OB_RetrieveBoard", 1.0f).pulse("WipeOutRequest", 1.0f).step(2);
    s.pulse("OB_Jump", 1.0f).step(1).phys(7).ag("OB_Air", 1.0f).ag("OB_DoAirBodyTweak", 1.0f).ag("OB_AirBodyTweakX", 0.5f).ag("OB_AirBodyTweakY", -0.5f).step(4);
    s.agdel("OB_Air").agdel("OB_DoAirBodyTweak").phys(6).step(3);
    s.line("physcond 0 503").step(3).ag("BodySpin", 0.2f).step(2).phys(7).step(2).phys(6).line("physcond 0 500").step(2);
    s.agdel("OB_AirBodyTweakX").agdel("OB_AirBodyTweakY").agdel("BodySpin");
    s.pulse("NewToggleOffBoardState", 1.0f).ag("ToggleOffBoardState", 1.0f).step(2).line("attr OB_Mounting -1 0 none").step(3);
    s.agdel("ToggleOffBoardState").phys(1).step(2).line("attrclear").step(3);
    s.agdel("OB_Steer").agdel("OB_BipedWorldX").agdel("OB_BipedWorldZ").agdel("OB_Mag").agdel("OB_BipedStickMag").agdel("OB_Sprint");
    s.agdel("OB_MOMag").agdel("OB_MOSteer").agdel("OB_ObjectMvZ").agdel("OB_ObjectMvX").agdel("OB_ObjectMvRot").agdel("OB_LookAtX").agdel("OB_LookAtY").agdel("OB_HoldBoard").step(3);
    // Mirrored remount (TransitioningToOnBoard.Mirrored).
    s.mirrored(true).pulse("NewToggleOffBoardState", 1.0f).step(3).line("attr IdleDismounting -1 0 none").step(2).line("attrclear").phys(6).step(2);
    s.pulse("NewToggleOffBoardState", 1.0f).ag("LeftAirGrab", 1.0f).ag("RightAirGrab", 1.0f).step(2).line("attr OB_Mounting -1 0 none").step(3);
    s.phys(1).line("attrclear").step(3);

    // ---- teleport dismount, wipeout, teleport
    s.scenario("teleport_wipeout").ride().step(2);
    s.line("physcond 1 100").step(2).line("physcond 0 100").step(2).phys(6).step(2).phys(1).step(2);
    s.line("physcond 1 100").step(1).line("physcond 0 100").line("dt " + word(0.25f)).step(4).line("dt " + word(std::bit_cast<float>(0x3c888889u)));
    s.phys(4).ag("WipeoutGestureX", 0.5f).ag("WipeoutGestureY", -0.5f).ag("WipeoutControlX", 0.2f).ag("WipeoutControlY", 0.1f).ag("WipeoutPushOff", 1.0f).step(4);
    s.ag("WipeOutRequest", 1.0f).ag("OB_AirBodyTweakX", 0.25f).step(2).agdel("WipeOutRequest").phys(5).step(3).phys(1).step(3);
    s.agdel("WipeoutGestureX").agdel("WipeoutGestureY").agdel("WipeoutControlX").agdel("WipeoutControlY").agdel("WipeoutPushOff").agdel("OB_AirBodyTweakX").step(2);
    s.line("pushbrake " + word(0.5f) + " 0 " + word(45.0f)).pulse("NewToggleOffBoardState", 1.0f).step(2).line("physcond 1 100").step(2);

    // ---- MotionGraph-side MG writes carried into the next tick
    s.scenario("carried_motion_intents").ride().step(2).mg("Turn", 0.5f).mg("RawTurn", -0.25f).mg("HardTurn", 1.0f).step(2);
    s.line("mgdel Turn").mg("NewKickTurn", 1.0f).mg("", 1.0f).step(2);

    // ---- absent producers: the reference diagnostics
    s.scenario("absent_inputs").line("dt " + word(std::bit_cast<float>(0x3c888889u))).step(2);
    s.line("stance 0 0").phys(2).step(2).ag("LeftAirGrab", 1.0f).step(2).phys(1).ag("Trick", 1.0f).ag("Kickflip", 1.0f).step(2);
    s.speeds(4.0f, 4.0f, 2.0f).line("tsli " + word(12.0f)).step(2).line("mirrored 0").line("fakie 0").step(2);

    // ---- anticipation sweep (every Antic sub-state), ground underflips, late flips by gesture name
    for (const bool mirrored : {false, true}) {
        s.scenario(std::string("antic_underflip_sweep_") + (mirrored ? "mirrored" : "regular")).ride(mirrored).step(2);
        for (int i = 0; i <= 20; ++i) {
            const float angle = -3.1f + 0.31f * static_cast<float>(i);
            s.ag("AnticMag", 0.95f).ag("AnticAngle", angle).step(2).ag("AnticMag", 0.5f).step(1).agdel("AnticMag").agdel("AnticAngle").step(1);
        }
        for (const char* trick : {"Kickflip", "Heelflip", "N_Kickflip", "N_Heelflip", "Nollie", "Fingerflip", "L_B_Heelflip"}) {
            s.line("tricking 1").pulse("Trick", 1.0f).ag(trick, 1.0f).ag("GestureSpeed", 0.4f).ag("TrickHeight", 0.3f).step(3);
            s.agdel(trick).agdel("GestureSpeed").agdel("TrickHeight").line("tricking 0").step(2);
        }
        for (const char* trick : {"Ollie", "L_F_Heelflip", "L_F_Kickflip2", "L_B_Kickflip3", "Kickflip", "Heelflip"}) {
            for (const bool dont_mirror : {false, true}) {
                s.phys(2).step(2).pulse("Trick", 1.0f).ag(trick, 1.0f);
                if (dont_mirror) s.ag("DontMirrorTrick", 1.0f);
                s.step(3).agdel(trick).agdel("DontMirrorTrick").step(1).phys(1).step(2);
            }
        }
    }

    // ---- air sweep: board adjust direction x grab x one-foot x finger flips
    for (const bool mirrored : {false, true}) {
        s.scenario(std::string("air_sweep_") + (mirrored ? "mirrored" : "regular")).ride(mirrored).step(1).phys(2).step(2);
        const float angles[] = {0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.6f, -1.6f, 2.2f, -2.2f, 2.6f, -2.6f, 3.1f};
        const char* grabs[] = {nullptr, "LeftAirGrab", "RightAirGrab"};
        const char* feet[] = {nullptr, "RightPush", "LeftPush", "both"};
        const char* fingers[] = {"FingerFlip", "FS_Varial", "BS_Varial", "FingerFlipShuv", "FingerFlipVar", "L_F_Kickflip"};
        int index = 0;
        // First pass grabs together with the board adjust (Grabbing wins the
        // descent); the second grabs from BoardAdjusting/<direction>/Idle.
        for (const bool grab_later : {false, true})
            for (const float angle : angles)
                for (const char* grab : grabs)
                    for (const char* foot : feet) {
                        s.ag("BoardAdjustMag", 0.8f).ag("BoardAdjustAngle", angle);
                        if (grab && !grab_later) s.ag(grab, 1.0f);
                        s.step(2);
                        if (grab && grab_later) s.ag(grab, 1.0f).step(2);
                        if (foot) {
                            s.pulse("NewPush", 1.0f);
                            if (std::string_view(foot) == "both") s.ag("LeftPush", 1.0f).ag("RightPush", 1.0f);
                            else s.ag(foot, 1.0f);
                            s.step(2);
                        }
                        s.gp("footplant_active", "1").gp("footplant_duration", word(0.1f)).step(1).gp("footplant_active", "0");
                        s.agdel("LeftPush").agdel("RightPush").step(1);
                        s.ag(fingers[index % std::size(fingers)], 1.0f).step(2).agdel(fingers[index % std::size(fingers)]).step(1);
                        s.ag("BoardAdjustAngle", -angle).step(1);
                        s.agdel("BoardAdjustMag").agdel("BoardAdjustAngle");
                        if (grab) s.agdel(grab);
                        s.step(1);
                        ++index;
                    }
        // Stale/mute grabs: from BoardAdjusting Left/Right (or a finger-flip
        // shuv) into Grabbing.StaleMute, then switch and release the grabs.
        for (const float angle : {1.5f, -1.5f}) {
            for (const char* grab : {"RightAirGrab", "LeftAirGrab"}) {
                s.ag("BoardAdjustMag", 0.8f).ag("BoardAdjustAngle", angle).step(2).ag(grab, 1.0f).step(2);
                s.ag("L_F_Kickflip", 1.0f).step(2).agdel("L_F_Kickflip").step(2).ag("FingerFlipShuv", 1.0f).step(2).agdel("FingerFlipShuv");
                s.agdel("BoardAdjustMag").step(2).agdel("BoardAdjustAngle").agdel(grab).step(2);
            }
        }
        for (const char* first : {"LeftAirGrab", "RightAirGrab"}) {
            const char* second = std::string_view(first) == "LeftAirGrab" ? "RightAirGrab" : "LeftAirGrab";
            s.ag(first, 1.0f).step(2).ag("FS_Varial", 1.0f).step(2).agdel("FS_Varial").ag("BS_Varial", 1.0f).step(2).agdel("BS_Varial");
            s.ag(second, 1.0f).step(1).agdel(first).step(2).ag("L_F_Heelflip", 1.0f).step(2).agdel("L_F_Heelflip").step(2);
            s.agdel(second).step(2);
        }
        // Rocket air (both grabs from a nose grab) and the plain one-foot airs.
        const char* nose = mirrored ? "LeftAirGrab" : "RightAirGrab";
        const char* other = mirrored ? "RightAirGrab" : "LeftAirGrab";
        s.ag("BoardAdjustMag", 0.8f).ag("BoardAdjustAngle", 0.3f).step(2).ag(nose, 1.0f).step(2).ag(other, 1.0f).step(3);
        s.agdel(other).step(2).agdel(nose).agdel("BoardAdjustMag").agdel("BoardAdjustAngle").step(2);
        for (const char* foot : {"LeftPush", "RightPush"}) s.pulse("NewPush", 1.0f).ag(foot, 1.0f).step(3).agdel(foot).step(2);
        s.phys(1).step(2);
    }

    // ---- seeded random walks over the AG vocabulary and physical publications
    const char* vocabulary[] = {"Trick", "HoldPattern", "Kickflip", "Heelflip", "360Flip", "Ollie", "Nollie", "N_Kickflip",
                                "90_Ollie", "N90_Kickflip", "90_N_Heelflip", "N90_N_Hardflip", "L_F_Kickflip", "L_BS_Shuvit",
                                "Underflip", "DontMirrorTrick", "DarkCatch", "LeftAirGrab", "RightAirGrab", "LeftGroundGrab",
                                "RightGroundGrab", "LeftPush", "RightPush", "NewPush", "Pushing", "Brake", "ForceBrake",
                                "KickTurn", "HardTurn", "Turn", "Crouch", "Manual", "ManualBrake", "AnticMag", "AnticAngle",
                                "BoardAdjustMag", "BoardAdjustAngle", "Dismount", "NewToggleOffBoardState",
                                "ToggleOffBoardState", "TweakX", "TweakY", "FrontFlip", "BackFlip", "GestureSpeed",
                                "TrickHeight", "Fingerflip", "Sliding", "OB_Jump", "OB_Air", "OB_Mag", "WipeoutGestureX",
                                "WipeoutGestureY", "WipeOutRequest", "GrindBalanceX", "BodySpin"};
    const char* grinds_pool[] = {"FS_5_O", "BS_TAILSLIDE", "FS_NOSESLIDE", "FS_NOSEGRIND", "BS_BLUNT", "FS_50_50"};
    std::uint32_t seed = 0x5EED1234u;
    const auto next = [&]() {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 8;
    };
    for (int walk = 0; walk < 8; ++walk) {
        s.scenario("random_walk_" + std::to_string(walk)).ride(walk % 2 == 1, walk % 4 >= 2).step();
        for (int tick = 0; tick < 300; ++tick) {
            const std::uint32_t actions = 1 + next() % 3;
            for (std::uint32_t a = 0; a < actions; ++a) {
                const std::string name = vocabulary[next() % std::size(vocabulary)];
                const float value = static_cast<float>(static_cast<int>(next() % 2001) - 1000) / 400.0f;
                switch (next() % 4) {
                case 0: s.ag(name, value); break;
                case 1: s.agdel(name); break;
                default: s.pulse(name, value); break;
                }
            }
            switch (next() % 24) {
            case 0: s.phys(1); break;
            case 1: s.phys(2); break;
            case 2: s.phys(3, true, grinds_pool[next() % std::size(grinds_pool)]); break;
            case 3: s.phys(next() % 8); break;
            case 4: s.mirrored(next() % 2 == 1); break;
            case 5: s.line(std::string("tricking ") + (next() % 2 ? "1" : "0")); break;
            case 6: s.speeds(static_cast<float>(next() % 80) / 10.0f, static_cast<float>(static_cast<int>(next() % 80) - 40) / 10.0f, static_cast<float>(next() % 10) / 20.0f); break;
            case 7: s.line("physcond " + std::to_string(next() % 2) + (next() % 2 ? " 503" : " 100")); break;
            case 8: s.line("attr " + std::string(next() % 2 ? "OB_Mounting" : "IdleDismounting") + " -1 0 none"); break;
            case 9: s.line("attrclear"); break;
            case 10: s.line("tsli " + word(static_cast<float>(next() % 120) / 10.0f)); break;
            case 11: s.line("droppingin " + std::string(next() % 2 ? "1" : "0")); break;
            case 12: s.gp("state", next() % 2 ? "600" : "100").gp("handplant_flags", next() % 2 ? "0xa0000000" : "0"); break;
            case 13: s.gp("time_to_land_valid", next() % 2 ? "1" : "0").gp("time_to_land", word(static_cast<float>(next() % 10) / 10.0f)); break;
            case 14: s.line("pushbrake " + word(static_cast<float>(next() % 11) / 10.0f) + (next() % 4 ? " 0 " : " 1 ") + word(45.0f)); break;
            case 15: s.fakie(next() % 2 == 1); break;
            default: break;
            }
            s.step();
        }
    }
    return s.text();
}

// ---------------------------------------------------------------- scenario runner
float parse_float(const std::string& token) {
    if (token.rfind("0x", 0) == 0) return std::bit_cast<float>(static_cast<std::uint32_t>(std::stoul(token.substr(2), nullptr, 16)));
    float value{};
    const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), value);
    if (error != std::errc{} || end != token.data() + token.size()) throw std::runtime_error("bad float `" + token + "`");
    return value;
}
std::uint32_t parse_u32(const std::string& token) {
    if (token.rfind("0x", 0) == 0) return static_cast<std::uint32_t>(std::stoul(token.substr(2), nullptr, 16));
    return static_cast<std::uint32_t>(std::stoul(token));
}
std::optional<bool> parse_flag(const std::string& token) {
    if (token == "none") return std::nullopt;
    return token == "1";
}

struct Inputs {
    float dt{};
    std::vector<std::pair<std::string, float>> ag;     // persistent, insertion order
    std::vector<std::pair<std::string, float>> pulses; // next tick only
    std::vector<std::pair<std::string, std::optional<float>>> mg_ops;
    motion::ConditionInputs conditions;
    std::optional<std::pair<bool, bool>> stance;
    std::optional<bool> tricking, dropping_in;
    std::optional<PhysicalConditions> physical;
    std::optional<motion::stock::GameplayConditions> gameplay;
    std::vector<AnimationAttribute> attributes;
};

void set_gameplay_field(motion::stock::GameplayConditions& g, const std::string& field, const std::string& value) {
    if (field == "state") g.state = parse_u32(value);
    else if (field == "grabbing_object") g.grabbing_object = value == "1";
    else if (field == "handplant_flags") g.handplant_flags = parse_u32(value);
    else if (field == "footplant_active") g.footplant_active = value == "1";
    else if (field == "footplant_duration") g.footplant_duration = parse_float(value);
    else if (field == "time_to_land") g.time_to_land = parse_float(value);
    else if (field == "time_to_land_valid") g.time_to_land_valid = value == "1";
    else throw std::runtime_error("unknown gameplay field " + field);
}

std::string state_path(const graph::LoadedGraph& graph, std::optional<std::size_t> current) {
    const auto path = graph::state_path(graph.runtime.program.topology, current);
    if (path.empty()) return "-";
    std::string text;
    for (std::size_t i = 0; i < path.size(); ++i) {
        if (i) text += '/';
        text += graph.binding.states.at(path[i]).name;
    }
    return text;
}

std::string intent_line(const IntentMap& map) {
    std::string line = "M " + std::to_string(map.size());
    for (const auto& [key, value] : map.values()) {
        line += ' ';
        for (std::size_t i = 0; i < key.size(); ++i) line += (i ? "." : "") + hex32(key[i]);
        line += '=' + bits(value);
    }
    return line;
}

std::vector<std::string> run_trace(const graph::LoadedGraph& graph, const std::string& scenarios,
                                   input::BodyFlipSettings settings) {
    std::vector<std::string> trace{"S " + bits(settings.gesture_window) + ' ' + bits(settings.takeoff_window)};
    std::optional<ActionHost> host;
    std::optional<graph::Controller> controller;
    Inputs in;
    IntentMap carried;
    std::uint64_t tick = 0;
    for (const auto& raw : lines_of(scenarios)) {
        std::istringstream words(raw);
        std::vector<std::string> t;
        for (std::string w; words >> w;) t.push_back(w);
        if (t.empty() || t[0][0] == '#') continue;
        const auto& c = t[0];
        const auto arg = [&](std::size_t i) -> const std::string& {
            if (i >= t.size()) throw std::runtime_error("missing argument in `" + raw + "`");
            return t[i];
        };
        if (c == "scenario") {
            host.emplace(ActionHost::from_graph(graph, settings));
            controller.emplace(graph.runtime.program.topology.states.size(), graph::ControllerSemantics::Reference);
            in = Inputs{};
            carried.clear();
            tick = 0;
            trace.push_back("N " + arg(1));
        } else if (c == "dt") in.dt = parse_float(arg(1));
        else if (c == "ag") {
            const auto it = std::find_if(in.ag.begin(), in.ag.end(), [&](const auto& e) { return e.first == arg(1); });
            if (it != in.ag.end()) it->second = parse_float(arg(2));
            else in.ag.emplace_back(arg(1), parse_float(arg(2)));
        } else if (c == "agdel") {
            std::erase_if(in.ag, [&](const auto& e) { return e.first == arg(1); });
        } else if (c == "pulse") in.pulses.emplace_back(arg(1), parse_float(arg(2)));
        else if (c == "mg") in.mg_ops.emplace_back(t.size() == 2 ? std::string() : arg(1), parse_float(t.back()));
        else if (c == "mgdel") in.mg_ops.emplace_back(t.size() == 1 ? std::string() : arg(1), std::nullopt);
        else if (c == "speeds") {
            if (arg(1) == "none") in.conditions.speeds.reset();
            else in.conditions.speeds = motion::SpeedInputs{parse_float(arg(1)), parse_float(arg(2)), parse_float(arg(3))};
        } else if (c == "phys") {
            if (arg(1) == "none") in.conditions.physical_state.reset();
            else in.conditions.physical_state = motion::PhysicalStateInputs{parse_u32(arg(1)), arg(2) == "1", arg(3) == "-" ? "" : arg(3)};
        } else if (c == "tsli") {
            if (arg(1) == "none") in.conditions.time_since_last_input.reset();
            else in.conditions.time_since_last_input = parse_float(arg(1));
        } else if (c == "mirrored") in.conditions.mirrored = parse_flag(arg(1));
        else if (c == "fakie") in.conditions.riding_fakie = parse_flag(arg(1));
        else if (c == "stance") {
            if (arg(1) == "none") in.stance.reset();
            else in.stance = std::pair{arg(1) == "1", arg(2) == "1"};
        } else if (c == "pushbrake") {
            if (arg(1) == "none") in.conditions.push_brake.reset();
            else in.conditions.push_brake = motion::PushBrakeInputs{parse_float(arg(1)), arg(2) == "1", parse_float(arg(3))};
        } else if (c == "tricking") in.tricking = parse_flag(arg(1));
        else if (c == "droppingin") in.dropping_in = parse_flag(arg(1));
        else if (c == "physcond") {
            if (arg(1) == "none") in.physical.reset();
            else in.physical = PhysicalConditions{arg(1) == "1", parse_u32(arg(2))};
        } else if (c == "gameplay") {
            if (arg(1) == "none") in.gameplay.reset();
            else in.gameplay = motion::stock::GameplayConditions{};
        } else if (c == "gp") {
            if (!in.gameplay) throw std::runtime_error("gp before gameplay on");
            set_gameplay_field(*in.gameplay, arg(1), arg(2));
        } else if (c == "attr") {
            AnimationAttribute attribute;
            attribute.name = encode_name(arg(1));
            attribute.sequence_id = static_cast<std::int32_t>(std::stol(arg(2)));
            attribute.kind = static_cast<std::uint8_t>(std::stoul(arg(3)));
            if (arg(4) != "none") attribute.payload[0] = std::bit_cast<std::uint32_t>(parse_float(arg(4)));
            in.attributes.push_back(attribute);
        } else if (c == "attrclear") in.attributes.clear();
        else if (c == "step") {
            if (!host) throw std::runtime_error("step before scenario");
            const int count = std::stoi(arg(1));
            for (int i = 0; i < count; ++i) {
                input::IntentMap controls;
                for (const auto& [name, value] : in.ag) controls.insert(name, value);
                for (const auto& [name, value] : in.pulses) controls.insert(name, value);
                in.pulses.clear();
                for (const auto& [name, value] : in.mg_ops) {
                    if (value) carried.insert(name, *value);
                    else carried.remove(name);
                }
                in.mg_ops.clear();
                host->stance = in.stance;
                host->condition_inputs = in.conditions;
                host->physical_conditions = in.physical;
                host->gameplay_conditions = in.gameplay;
                host->dropping_in = in.dropping_in;
                host->prepare_input(ActionHostInput{tick, std::move(controls), carried, in.attributes});
                host->is_tricking = in.tricking;
                controller->update(graph.runtime.program, in.dt, *host);
                const auto output = host->output();
                trace.push_back("T " + std::to_string(tick) + ' ' + state_path(graph, controller->frame.current));
                std::string active = "A";
                for (const auto& a : controller->active) active += ' ' + std::to_string(a.behavior) + ':' + std::to_string(a.instance);
                trace.push_back(active);
                IntentMap motion;
                output.motion_effects.apply_to(motion);
                trace.push_back(intent_line(motion));
                const auto& w = output.controls.wipeout;
                const auto& b = output.controls.board;
                trace.push_back(std::string("C ") + (w.request ? "1" : "0") + ' ' + bits(w.air_body_tweak[0]) + ',' +
                                bits(w.air_body_tweak[1]) + ' ' +
                                (w.gesture ? bits((*w.gesture)[0]) + ',' + bits((*w.gesture)[1]) : std::string("-")) + ' ' +
                                (b.drop_requested ? "1" : "0") + (b.throw_requested ? "1" : "0") +
                                (b.retrieve_requested ? "1" : "0") + ' ' + bits(output.turning.turn) + ',' +
                                bits(output.turning.raw_turn) + ',' + bits(output.turning.hard_turn) + ' ' +
                                std::to_string(output.controls.authored_intents().size()));
                if (!host->errors.is_empty())
                    for (const auto& message : lines_of(host->errors.join("\n"))) trace.push_back("E " + message);
                carried = motion;
                ++tick;
            }
        } else {
            throw std::runtime_error("unknown scenario command `" + raw + "`");
        }
    }
    return trace;
}

// ---------------------------------------------------------------- stock checks
int stock(const std::filesystem::path& root) {
    const auto graph = load_action_graph(root);
    const auto host = ActionHost::from_graph(graph, std::nullopt);
    unsigned checks = 0;
    const auto require = [&](bool ok, const std::string& why) {
        ++checks;
        if (!ok) throw std::runtime_error(why);
    };
    require(host.capabilities == motion::GraphCapabilityReport{graph.binding.operations.size(), {}, {}, {}},
            "every authored ActionGraph operation is supported");
    require(host.instances.size() == 876, "876 operations");
    std::map<std::string, std::size_t> behaviours, conditions;
    for (std::size_t i = 0; i < graph.binding.operations.size(); ++i) {
        const auto& operation = graph.binding.operations[i];
        if (operation.kind == graph::OperationKind::Behavior) ++behaviours[operation.name];
        if (operation.kind == graph::OperationKind::Condition) ++conditions[operation.name];
    }
    require(behaviours.size() == 8 && conditions.size() == 23, "8 behaviour / 23 condition types");
    // Every CurrentState and InParentStateForTime leaf bound to a state.
    std::size_t current_states = 0, parent_times = 0;
    for (const std::size_t operation : graph.runtime.operations.conditions) {
        const auto& instance = host.instances.at(operation);
        if (const auto* core = std::get_if<op::Condition>(&instance.operation))
            if (const auto* current = std::get_if<leaf::CurrentState>(&core->condition)) {
                require(current->target.has_value(), "CurrentState `" + current->name + "` resolves");
                ++current_states;
            }
        if (const auto* extra = std::get_if<op::ExtraCondition>(&instance.operation))
            if (const auto* parent = std::get_if<leaf::InParentStateForTime>(&extra->condition)) {
                require(parent->target.has_value(), "InParentStateForTime bound");
                ++parent_times;
            }
    }
    require(current_states == 4 && parent_times == 9, "4 CurrentState / 9 InParentStateForTime");
    // action_host.rs board_adjust_stock_constructor_defaults_and_overrides.
    std::vector<const ActionInstance*> nodes;
    for (const auto& instance : host.instances)
        if (instance.is<op::BoardAdjust>()) nodes.push_back(&instance);
    require(!nodes.empty(), "BoardAdjust nodes");
    for (const std::string direction : {"Left", "Right", "Up", "Down"})
        require(std::any_of(nodes.begin(), nodes.end(), [&](const auto* n) { return n->config.mg_intent_mag == direction + "BoardAdjustMag"; }),
                direction + "BoardAdjustMag");
    require(std::any_of(nodes.begin(), nodes.end(), [](const auto* n) { return n->config.negate_on_mirror; }), "some negate");
    require(std::any_of(nodes.begin(), nodes.end(), [](const auto* n) { return !n->config.negate_on_mirror; }), "some do not");
    // Right.Regular omits negateOnMirror; Right.Switch explicitly disables it.
    require(std::any_of(nodes.begin(), nodes.end(), [](const auto* n) {
                return n->config.angle_filter == 6 && n->config.mg_intent_mag == "RightBoardAdjustMag" && n->config.negate_on_mirror;
            }),
            "Right.Regular");
    require(std::any_of(nodes.begin(), nodes.end(), [](const auto* n) {
                return n->config.angle_filter == 6 && n->config.mg_intent_mag == "LeftBoardAdjustMag" && !n->config.negate_on_mirror;
            }),
            "Right.Switch");
    // Per-tick entry: advance() fails the tick on diagnostics (absent
    // publications) and otherwise returns the ActionGraphOutput.
    {
        auto riding = ActionHost::from_graph(graph, input::BodyFlipSettings{0.25f, 0.25f});
        graph::Controller controller(graph.runtime.program.topology.states.size(), graph::ControllerSemantics::Reference);
        bool failed = false;
        try {
            riding.advance(controller, graph.runtime.program, std::bit_cast<float>(0x3c888889u), ActionHostInput{});
        } catch (const std::runtime_error& error) {
            failed = std::string(error.what()).find("needs") != std::string::npos;
        }
        require(failed, "absent publications fail the tick");
        riding.stance = std::pair{false, false};
        riding.condition_inputs = {motion::SpeedInputs{4.0f, 4.0f, 2.0f}, motion::PhysicalStateInputs{1, false, ""}, 0.5f,
                                   false, false, motion::PushBrakeInputs{1.0f, false, 45.0f}};
        riding.physical_conditions = PhysicalConditions{false, 100};
        riding.gameplay_conditions = motion::stock::GameplayConditions{};
        riding.dropping_in = false;
        riding.is_tricking = false;
        input::IntentMap controls;
        controls.insert("Turn", 0.5f);
        graph::Controller fresh(graph.runtime.program.topology.states.size(), graph::ControllerSemantics::Reference);
        const auto output = riding.advance(fresh, graph.runtime.program, std::bit_cast<float>(0x3c888889u),
                                           ActionHostInput{7, controls, {}, {}});
        require(output.tick == 7 && output.turning.turn == 0.5f && output.controls.has("Turn"), "advance output");
        require(state_path(graph, fresh.frame.current) == "Action/OnBoardGeneral/OnBoard/OnGround/IdleTurning/IdleTurning",
                "riding state");
    }
    std::cout << "stock ActionGraph: " << graph.binding.operations.size() << " operations supported, " << behaviours.size()
              << " behaviour / " << conditions.size() << " condition types, " << checks << " checks\n";
    return 0;
}

input::BodyFlipSettings settings_from(const std::filesystem::path& db_big) {
    return ActionHost::body_flip_settings_from(StockCollections::load(db_big));
}

int rust_parity(const std::filesystem::path& root, const std::filesystem::path& reference, const std::filesystem::path& db_big) {
    const std::string scenarios = generate_scenarios();
    if (read_text(reference / "scenarios.txt") != scenarios)
        throw std::runtime_error("stale reference: " + (reference / "scenarios.txt").string() +
                                 " differs from the generated scenarios; regenerate the Rust trace");
    const auto expected = lines_of(read_text(reference / "rust-trace.txt"));
    const auto actual = run_trace(load_action_graph(root), scenarios, settings_from(db_big));
    std::size_t matched = 0, ticks = 0, first = SIZE_MAX;
    const std::size_t count = std::max(actual.size(), expected.size());
    for (std::size_t i = 0; i < count; ++i) {
        const bool same = i < actual.size() && i < expected.size() && actual[i] == expected[i];
        if (same) ++matched;
        else if (first == SIZE_MAX) first = i;
        if (i < actual.size() && actual[i].rfind("T ", 0) == 0) ++ticks;
    }
    std::size_t scenarios_count = 0;
    for (const auto& line : actual) scenarios_count += line.rfind("N ", 0) == 0;
    std::cout << "ActionGraph Rust parity: " << matched << " / " << count << " trace lines identical over "
              << scenarios_count << " scenarios (" << ticks << " ticks)\n";
    if (first != SIZE_MAX) {
        std::cout << "first difference at line " << first + 1 << ":\n  rust: "
                  << (first < expected.size() ? expected[first] : "<end>") << "\n  c++:  "
                  << (first < actual.size() ? actual[first] : "<end>") << '\n';
        return 1;
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    try {
        const std::vector<std::string> args(argv + 1, argv + argc);
        if (args.size() == 2 && args[0] == "--stock") return stock(args[1]);
        if (args.size() == 2 && args[0] == "--write-scenarios") {
            std::ofstream(args[1], std::ios::binary) << generate_scenarios();
            return 0;
        }
        if (args.size() == 5 && args[0] == "--trace") {
            const auto trace = run_trace(load_action_graph(args[1]), read_text(args[2]), settings_from(args[4]));
            std::ofstream out(args[3], std::ios::binary);
            for (const auto& line : trace) out << line << '\n';
            return 0;
        }
        if (args.size() == 4 && args[0] == "--rust-parity") return rust_parity(args[1], args[2], args[3]);
        std::cerr << "usage: --stock ROOT | --write-scenarios FILE | --trace ROOT SCENARIOS OUT DB_BIG"
                     " | --rust-parity ROOT REFDIR DB_BIG\n";
        return 2;
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }
}
