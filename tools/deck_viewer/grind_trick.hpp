#pragma once
// ==== grind trick ==== PhysState 202 (the selector's PhysicsAirSecondary), ported for the deck viewer
// from the TU3 listing only (no Rust reference: the reference has no 202 state either).
//
// The state object (RECOVERED): PhysicalPlayerHiLOD::PhysicalPlayerHiLOD 82DB18A0 builds it inline at
// 82DB2760..2824 (80 bytes; the allocation name is the second "PhysState_PhysicsAir" string 820804BC, a
// copy-paste in the game), vtable 82327174, stored at Player+1716 between PhysicsAir (+1712, 82D341D0)
// and KnownAir (+1720). GetId 82D33160 returns 202, GetName 82D33168 "PHYSICS_STATE_GRIND_TRICK"
// (82326F54). Its fields are the PhysicsState base (+4 Skateboard, +8 Skeleton, +12 Wipeout,
// +16 ProcessedPhysIn, +20 Reckoning, +32 the physics settings shared with GroundAnimation) and:
//   +48 V4    animation velocity (the motion trajectory's step, world, x 60)
//   +64 int   ticks without any board contact (Processed2468 bit 14 clear)
//   +68 byte  the airborne latch (set once that count passes 3; never cleared until Enter)
// Vtable slots: Enter 82D335F8, Exit 82D33678, Update 82D336F8 (UpdateSkateboard 82D33928),
// UpdatePostPhysics 82D33A70; FillPhysOut and GetSyncLog are the empty 82B61BB8 (no PhysOut fill).
//
//   Enter 82D335F8      +48 / +64 / +68 = 0; Skeleton16505 = 1 (no viewer consumer); Skateboard
//                       EnableAngularDriveOnly 82C05658 (the hook angular-only, lab.enter_air); Wipeout
//                       mode (+208) 1 with balance (+204) 0 unless already 1 (requests.enter_ground).
//                       Identical to GroundAnimation Enter 82D33BF8 apart from the state fields.
//   Update 82D336F8     count_contact (82D3370C..3758); AngleBetweenVectors 8296EC98 on Skeleton12048
//                       Z vs +Z (82D33808, the result is never read); animation_velocity (82D3380C..387C);
//                       Reckoning1136 = Processed528 (82D33898..38A0; 82D8C8F0 overwrites it from the
//                       same input, so no effect); Reckoning1200 (heading) = normalize(Skeleton12048
//                       rotation x heading) (82D33884..38E4, rotate_heading); 82D8E5C0 + Reckoning::
//                       UpdateGroundStatesFixedHeading 82D8C8F0 (the GroundAnimation reckoning);
//                       Skeleton::UpdateAnimatedSkateboard 82BDDA10 with the FAST blend; Skeleton16388 = 1;
//                       UpdateSkateboard 82D33928.
//   UpdateSkateboard    82C040F0(0) (the truck targets with a zero tilt); the four wheel materials =
//     82D33928          Processed2552 (the surface wheel material, as GroundAnimation 82D33E64..3EA0);
//                       82D944E8 collision response on Reckoning1216 -> AddSkateboardForce type 15 when it
//                       applies, else Body::SetLinearDrag(82D94A20 on Reckoning1216.y). No foot forces,
//                       no brake, no slide friction, no jump (the differences from 82D33E30).
//   UpdatePostPhysics   82D8F918 (the GroundAnimation wipeout check) with the opposing-contact scale
//     82D33A70          0.5 (8209975C) once airborne, else 2.0 (82060C50); then, unless Processed2472
//                       bit 15 (DangerZone), the deck body's velocity (Body+24 -> +8 -> +652 -> +32, part 6)
//                       is steered along the animation velocity: post_physics_velocity.
//   Exit 82D33678       Body::SetLinearDrag(0, all parts); the four wheel materials back to Body+8280
//                       (the standard wheel material). No jump re-apply (GroundAnimation's Exit has one).
//
// Skeleton12048 (the motion trajectory, SkeletonMotion::process_trajectory in ProcessData 82BD89D0..8AC4)
// = pose global [Skeleton11716] x Skeleton12176; every skeleton update ends by resetting 12176 to identity
// (82BDDA10 at 82BDDC38, the ground finish 82BDF778, the Biped 82BDE2C0), so here 12048 is this tick's
// trajectory bone (pose_globals[0], the viewer's trajectory bone index; see main.cpp).
#include "riding_reference.hpp"
#include <array>
#include <cmath>
#include <cstdint>

namespace skate3::viewer::reference::grind_trick {

struct State {
    V4 animation_velocity_48{};
    std::int32_t airborne_frames_64{};
    bool airborne_68{};
};

// Enter 82D33604..362C.
inline void enter(State& s) { s = State{}; }

// Update 82D3370C..3758: Processed2468 bit 14 is Collision3477 (82DB4C74..4C80), published by the board motion
// output 82C03438..3468 as wheel count > 0 || Collision3472 (trucks) || Collision3475 (deck).
inline void count_contact(State& s, bool anything_in_contact_2468_bit14) {
    if (s.airborne_68) return;
    if (anything_in_contact_2468_bit14) s.airborne_frames_64 = 0;
    else s.airborne_frames_64 = s.airborne_frames_64 + 1;
    if (s.airborne_frames_64 > 3) s.airborne_68 = true;
}

// 82D3380C..387C: (Skeleton12048 translation x 60 (821FF080), lanes splatted) through the rotation of
// Skeleton11920 (animation to world, BEFORE this update's 82BDDA10 root update): X*x, + Y*y, + Z*z (fused).
inline V4 animation_velocity(const Frame& animation_to_world_11920, const Frame& trajectory_12048) {
    const float k = bits(0x42700000u); // 60.0, a literal (not the update frequency)
    const V4 t{trajectory_12048[3][0] * k, trajectory_12048[3][1] * k, trajectory_12048[3][2] * k, trajectory_12048[3][3] * k};
    return rotate(animation_to_world_11920, t);
}

// 82D33884..38E4: heading = rotation(Skeleton12048) x heading, normalized (vrsqrtefp + two refinements,
// no epsilon), written back to Reckoning1200 before the reckoning call.
inline V4 rotate_heading(const Frame& trajectory_12048, const V4& heading_1200) {
    return normalize(rotate(trajectory_12048, heading_1200));
}

// 82D8F918's opposing-contact scale (physics_wipeout +172 x scale).
inline float wipeout_scale(const State& s) { return s.airborne_68 ? bits(0x3F000000u) /* 8209975C */ : bits(0x40000000u) /* 82060C50 */; }

// 82D33AC0..3BC4: d = NormalizeSafe(animation velocity) (830BD350, 1e-6; zero when shorter), p = d (d . v);
// v' = (v - p) + a x (0.9 x 1.4) + p x (1 - 0.9), W of v kept. 0.9 = 82098F70, 1.4 = 8208EA90 via the stack.
inline V4 post_physics_velocity(const V4& animation_velocity_48, const V4& deck_velocity) {
    const V4 direction = normalize_safe(animation_velocity_48, V4{});
    const float along = dot3(direction, deck_velocity);
    const float blend = bits(0x3F666666u);                       // 0.9
    const float animation_gain = blend * bits(0x3FB33333u);      // 0.9 x 1.4 (vmulfp128 v12,v56,v52)
    const float retained = 1.f - blend;                          // VECFLOAT_ONE - 0.9 (vsubfp128 v7,v63,v56)
    V4 out = deck_velocity;
    for (std::size_t i = 0; i < 3; ++i) {
        const float projection = direction[i] * along;
        float r = deck_velocity[i] - projection;
        r = std::fma(animation_velocity_48[i], animation_gain, r);
        out[i] = std::fma(projection, retained, r);
    }
    return out;
}

} // namespace skate3::viewer::reference::grind_trick
