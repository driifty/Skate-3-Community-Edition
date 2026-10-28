#pragma once
// The skater's retail hand animation (research/HAND_ANIMATION.md):
// Simulation::InitAnimation 82858810 loads data/anim/SkaterLeftHand.abin and
// SkaterRightHand.abin (17-bone finger hierarchies whose roots hang off the body's
// LeftHand / RightHand bones), builds one deferred ACS per hand and registers the
// clip "Poses" frame by frame as fixed SQTs 0..61 (82858E..8E9C / 82859388..9434).
// Every frame Sk8::Actor::DispatchHandsFaceAnim 82593318 lets the body's animation
// tree write the blend-pose buffer and runs SetUpBlendPoseStream 82592C90 for
// Skeleton::szLeftHand / szRightHand with Names::szSkaterLeftHandPlaybackData /
// szSkaterRightHandPlaybackData, writing each hand's SQTs (SkaterAnim +0x3A7C /
// +0x3A84, read back through ISubmittableSkater 82590A50 / 82590A78).
#include "skate3/anim/blend_pose.hpp"
#include "skate3/anim/pose_math.hpp"
#include <array>
#include <filesystem>
#include <string>
#include <vector>

namespace skate3::anim {

class HandAnimation {
public:
    struct Hand {
        BlendPoseName stream{};               // Skeleton::szLeftHand / szRightHand
        std::vector<std::string> bone_names;  // bank hierarchy order (LEFTHANDTHUMB1, ...)
        std::vector<std::int32_t> parents;    // -1: child of the body's hand bone
        Pose rig_tpose;                       // the bank's RIG_TPOSE (FetchPose "rig_TPose")
        std::vector<Pose> fixed;              // registered POSES SQTs, id order
        std::vector<std::size_t> fixed_frames;// POSES frame each id was fetched from
        Pose pose;                            // this frame's SQTs (kept when a command set fails)
        std::uint32_t poses{};                // pose words the stream pushed this frame
        bool failed{};                        // this frame's command set failed (previous pose kept)
        std::vector<Matrix> locals;           // SQTtoLocal 828D3800 of `pose`
    };

    // <asset_root>/private/stock/data/anim/Skater{Left,Right}Hand.abin.
    static HandAnimation load(const std::filesystem::path& asset_root);

    // DispatchHandsFaceAnim's hand path for the local player (LOD 0: no pose
    // limit beyond 10000, both hands every frame).
    void dispatch(const MotionAnimation& animation, const BlendPoseSource& source);

    const Hand& left() const { return hands_[0]; }
    const Hand& right() const { return hands_[1]; }
    const BlendPoseBuffer& buffer() const { return buffer_; }

private:
    std::array<Hand, 2> hands_;
    BlendPoseBuffer buffer_;
};

} // namespace skate3::anim
