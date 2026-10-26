#pragma once
#include "skate3/board_records.hpp"
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace skate3::research {
struct AnimationPoseFrame {
    VectorWords com{}; BoardPose board{};
    // S3POSE03: the 24 mapped physical parts in animation space (rows X, Y,
    // Z, translation), i.e. map_animation_parts output after RIG_TPOSE add.
    std::optional<std::array<std::array<std::uint32_t, 16>, 24>> parts;
};
struct AnimationPoseClip { float fps{}; std::vector<AnimationPoseFrame> frames; };
// Private bind-composed stock samples. V1's raw delta poses are refused.
struct AnimationPoseLibrary {
    std::string source_sha256;
    std::map<std::string,AnimationPoseClip> clips;
    static AnimationPoseLibrary read(const std::filesystem::path&);
    // Explicit key-hold sampling for the provisional fixed-step graph host.
    // Does not claim native SQT interpolation or phase-blend evaluation.
    const AnimationPoseFrame& key(const std::string& clip,float seconds)const;
};
// Native affine FMA order, two separate point transforms. Carrier is explicit
// input owned by the caller; this does not implement SkeletonRootFrames.
AnimationPoseFrame animation_pose_to_world(const AnimationPoseFrame&,const BoardPose& carrier,QueryOps);
// Reuse TU3 82C00940 for matrix -> quaternion, rather than a render converter.
VectorWords animation_board_quaternion(const BoardPose&,JointBuildOps);
}
