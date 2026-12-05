#pragma once
// skate-core animation/grind_control.rs (+ grind_control/facing.rs): S3 TU3
// GrindControlFade 82BB0D40 and ControlGrindCrouch 82BB10F8, and the
// CreateGrindAttributes 82BAF3C8..444 facing reduction. Animation selection,
// physical observations and tuning remain external inputs.
// Provenance: RECOVERED per reference (adapted there from the authorized ZIP
// after independent original-image comparison). Arithmetic follows the
// reference: std::fma exactly where it uses mul_add, binary32 throughout.
#include <array>
#include <optional>

namespace skate3::anim::core::grind_control {

struct FadeSettings {
    // anim_motion/grind_twist: offsets 1640/1644/1648/1652.
    float response{};
    float input_scale{};
    float acceleration{};
    float maximum_step{};
    // ==== Realistic Mod ==== HOST (Krinsher's "FS / BS Grind Spin speed", the player's settings only): x maximum_step for a step of
    // the twist's positive (frontside) / negative (backside) sign. 1 / 1 = TU3.
    float host_positive_step = 1.f, host_negative_step = 1.f;
};

struct Fade {
    bool just_began{};
    float elapsed{};
    float value{};
    float target{};
    float step{};
    float minimum{};
    float maximum{};

    // Begin 82BB0A30 supplies the actual queried endpoints and mirrored twist.
    float begin(float minimum, float maximum, float twist);
    // First Update only clears the latch. dt affects elapsed, NOT twist speed.
    std::optional<float> update(float dt, float intent, const FadeSettings& settings);
};

// S3 always includes physical crouch; S2's optional enable switch is absent.
// anim_motion/grind_height: min 1760 / max 1792 / rate 1816; previous starts at Anim+72.
float crouch(float previous, float intent, float grind_crouch, float minimum, float maximum, float rate, float dt);

// Begin 82BB0CBC..CE4: mirror the Skeleton+504 angle exactly once.
float mirrored_twist(float twist, bool mirrored);

namespace facing {
// CreateGrindAttributes 82BAF3C8..444: original VMX reduction.
// Let P(x,y,z,w)=(y,z,x,w). The instructions compute P(n*P(b)-P(n)*b), then
// read lane1: n.z*b.x-n.x*b.z. Raw vnmsubfp word 1180636F has VA=0, VB=12,
// VC=13: VB-VA*VC. No normalization, epsilon or grind-name classification.
// n is Motion+80 deck velocity, b is Basic+128 effective board forward.
// ground_flag is the historical API name for Motion273 (processed bit20);
// mirrored is LIVE ISkaterAnim virtual28. Ground80 is a different vector.
bool backwards(const std::array<float, 3>& n, const std::array<float, 3>& b, bool ground_flag, bool mirrored);
} // namespace facing

} // namespace skate3::anim::core::grind_control
