#pragma once
// Evaluated animation pose -> the 24 mapped physical parts that feed the skater
// drives. ProcessData 82BD8BB4..8CAC gathers each named global animation bone
// and right-multiplies its forward physics frame (reference skate-core
// physics/skeleton_animation_record.rs map_animation_parts + transform_point).
// Physics frames come from the TU3 transcription physics_bone_frame (82BD6E24)
// under the caller's arithmetic policy. Output layout matches S3POSE03 PARTS.
#include "skate3/anim/pose_math.hpp"
#include "skate3/skater_profile.hpp"
#include "skate3/skater_spawn.hpp"
#include <algorithm>
#include <bit>
#include <cctype>
#include <cmath>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace skate3::research {

struct AnimationPartMap {
    std::array<std::size_t, 24> bone_indices{};
    std::array<PoseWords, 24> physics_frames{};

    // Native maps names to hierarchy indices in 82BD6CB4..6CE4 (case-insensitive).
    static AnimationPartMap build(const SkaterProfile& profile, std::span<const std::string> bone_names, const SkaterSpawnOps& ops) {
        if (profile.bones.size() != 24) throw std::runtime_error("Physics skeleton must have 24 parts");
        AnimationPartMap map;
        const auto lower = [](std::string s) {
            for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return s;
        };
        for (std::size_t part = 0; part < 24; ++part) {
            const auto wanted = lower(profile.bones[part].name);
            const auto it = std::find_if(bone_names.begin(), bone_names.end(), [&](const std::string& n) { return lower(n) == wanted; });
            if (it == bone_names.end()) throw std::runtime_error("Physics bone " + profile.bones[part].name + " is absent from the animation hierarchy");
            map.bone_indices[part] = static_cast<std::size_t>(it - bone_names.begin());
            map.physics_frames[part] = physics_bone_frame(profile.bones[part], ops);
        }
        return map;
    }

    std::array<PoseWords, 24> map(const std::vector<anim::Matrix>& globals) const {
        const auto f = [](std::uint32_t w) { return std::bit_cast<float>(w); };
        std::array<PoseWords, 24> parts{};
        for (std::size_t part = 0; part < 24; ++part) {
            if (bone_indices[part] >= globals.size()) throw std::runtime_error("Physics bone index outside the animation hierarchy");
            const auto& a = globals[bone_indices[part]];
            const auto& p = physics_frames[part];
            for (std::size_t column = 0; column < 3; ++column)
                for (std::size_t lane = 0; lane < 4; ++lane) {
                    const float x = f(p[column * 4 + 0]) * a[0][lane];
                    const float y = std::fma(f(p[column * 4 + 1]), a[1][lane], x);
                    parts[part][column * 4 + lane] = std::bit_cast<std::uint32_t>(std::fma(f(p[column * 4 + 2]), a[2][lane], y));
                }
            for (std::size_t lane = 0; lane < 4; ++lane) { // transform_point(animation, physics translation)
                const float x = std::fma(a[0][lane], f(p[12]), a[3][lane]);
                const float y = std::fma(a[1][lane], f(p[13]), x);
                parts[part][12 + lane] = std::bit_cast<std::uint32_t>(std::fma(a[2][lane], f(p[14]), y));
            }
        }
        return parts;
    }
};

} // namespace skate3::research
