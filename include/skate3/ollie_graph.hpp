#pragma once
#include "skate3/animation_clip.hpp"
#include <map>
#include <optional>
#include <string>

// Pieces that run the stock T_Ollie graph path (research/OLLIE_PATH.md).
//   height_op           Graph "SetTrickHeight" operation 82BAEE90 (RECOVERED structure).
//   finalize_jump       Jump subset of ProcessAnimAttributes 82BDA0D0: the `jump`
//                       flag 82BDB7E4 (RECOVERED) plus the TrickHeight / MinJump /
//                       JumpHeightOverride finalization (per the Rust reference;
//                       not yet instruction-reviewed). Other attributes are not ported.
//   OllieRunner         Host sequencing of T_Ollie's FromAntic path driven by the
//                       authored data (PROVISIONAL: the general graph runtime,
//                       its transition timing and blend weights are not ported).
// Nothing here is hardware-verified Xbox arithmetic.
namespace skate3::research {

// Settings the Height op and finalization read from the collection in slot 292
// of the settings global 830BFDA4. INFERRED to be anim_motion/"jumping": the
// only db class whose layout matches every native load type here (lbz +1636,
// +1876, +1884; lfs +1872, +1880). Slot 292's getter 823C6338 is not yet
// mapped to the class name in code. Load with trick_height_settings().
struct TrickHeightSettings {
    bool shape_by_gesture{};       // +1636 (lbz 82BAF004)
    bool gesture_is_upper_bound{}; // +1884 (lbz 82BAF010): min(height, max(gesture,0)) instead of gesture
    bool select_jump_extremes{};   // +1876 (lbz 82BDC4FC)
    float low_jump_threshold{};    // +1872 (lfs 82BDC508)
    float high_jump_threshold{};   // +1880 (lfs 82BDC51C)
    // Not slot 292: physics_mode layout byte +76 (82BDC548), gates JumpHeightOverride.
    bool allow_height_override{};
};
using AnimMotionLayout = std::array<std::uint32_t, 490>; // 1960 bytes
TrickHeightSettings trick_height_settings(const AnimMotionLayout&);
struct HeightNode {
    std::optional<float> set_to_value; // node +68 / +72
    AttributeName from{};              // node +28 (e.g. AnticStrength)
    bool manual{}, grind{};            // node +76 / +77
};
struct HeightResult { float height{}, jump_height_override{}; };
// intents: graph intent values (GestureSpeed, TrickHeight); from_value: the
// last animation attribute named node.from, if any.
HeightResult height_op(const HeightNode&, const std::map<std::string, float>& intents, std::optional<float> from_value,
                       const TrickHeightSettings&);

struct JumpAttributes {
    bool jump{};                  // +2468 bit 0x00400000
    bool prepare_jump{};          // +2468 bit 0x00200000
    float jump_strength{};        // +2624
    // ==== pulldowns ==== +2628 / +2632 jump controls (the ProcessAnimAttributes 82BDA0D0 suffix, 82BDC5B0..C620):
    // physics_jump AdjustOnPrepare -> the PrepareJump cache Skeleton16488 / 16492 (cInputMap 64 / 65 when
    // PrepareJump ran, 82BDB7A4..B7D8), otherwise cInputMap 64 / 68 of this tick; each clamped to [-1, 1].
    // Toolkit_CalcGroundJump 82D93618 adds side x -(c0 * JumpAdjustXFactor * pop) + forward x (c1 *
    // JumpAdjustZFactor * pop). Filled by the graph skater (finalize_jump / process_jump_attributes leave 0).
    float jump_control_x{};       // +2628
    float jump_control_z{};       // +2632
};
// Attributes of the current tick (already evaluated from the playing clips),
// plus the cached JumpHeightOverride from the Height op. hippy_jumping: this
// tick's Processed2480 bit 12 (the HippyJumping attribute, extended dispatch
// 82BDBEBC); the 82BDA0D0 suffix then replaces jump_strength with the last
// scalar TrickHeight (0 without one), after the JumpHeightOverride step
// (skate-core attribute_finalization.rs finish; the LandingOnDeck 503 Enter
// reads it as the hippy jump strength).
JumpAttributes finalize_jump(const std::vector<AnimationAttribute>&, std::optional<float> height_override,
                             bool allow_height_override, const TrickHeightSettings&, bool hippy_jumping = false);
// One ProcessAnimAttributes 82BDA0D0 jump pass with the Skeleton16496 / 16511 JumpHeightOverride
// cache (`height_override`, retained by the caller): JumpHeightOverride refreshes it during the
// scan, finalize_jump (settings.allow_height_override), then the suffix clears it unless this
// tick carries a TrickHeight and the override is allowed.
JumpAttributes process_jump_attributes(const std::vector<AnimationAttribute>&, std::optional<float>& height_override,
                                       const TrickHeightSettings&, bool hippy_jumping);

// --- stock clip data (private export, tools/ollie_clip_export) ---
struct ClipRecord { std::string name; float fps{}, frames{}, base_speed{}; std::uint32_t flags{}; std::vector<ClipAttribute> attributes; };
struct PhaseBlendRecord { std::string name, parameter; std::vector<std::string> children; };
struct ClipLibrary {
    std::map<std::string, ClipRecord> clips;
    std::map<std::string, PhaseBlendRecord> blends;
    static ClipLibrary read(const std::string& path);
};

// Host sequencing of Ollie.Takeoff.FromAntic -> LeftGround (B_OLLIE_G, then
// B_OLLIE_A on WillExpire InTime 0.05), one 60 Hz graph tick at a time.
// PhaseBlend children are selected at the end of TRICKHEIGHT (0 low / 1 high)
// rather than blended: PROVISIONAL until the blend runtime is ported.
class OllieRunner {
public:
    OllieRunner(const ClipLibrary&, TrickHeightSettings);
    void start(const std::map<std::string, float>& intents, float antic_strength);
    // Advances one tick; returns this tick's jump attributes.
    JumpAttributes tick(float dt);
    std::string state() const { return state_; }
    float trick_height() const { return height_.height; }
    std::string clip_name()const { return clip_?clip_->name:std::string{}; }
    float clip_time()const { return clock_.time; }
private:
    const ClipRecord& select(const std::string& tree) const;
    const ClipLibrary& library_;
    TrickHeightSettings settings_;
    std::string state_{"Idle"};
    HeightResult height_{};
    const ClipRecord* clip_{};
    ClipClock clock_{};
};
}
