#pragma once
// ==== skater photo ==== the photo's pose (research/CAS_SKATER_PHOTO.md 3): TU3 8278F528 sets the CAS entity's body state to the
// photo's cac_body (CAS_Single_Pose_<n>) and runs it with Update(100000), i.e. the clip at its end. The clip is read here from the
// retail bank the CAS loads (data/anim/cac_edit_male.abin / cac_edit_female.abin, LoadBaseAnims 82532E58) with the port's ABIN
// reader, at run time, and composed like the CAS waiting loop (tools/cas/bake_cas_clip.py, cas_animation.hpp): the clip's
// samples are deltas over the bank's CAC_MALE / CAC_FEMALE pose; the trajectory bone keeps the bind (the host places the skater).
#include "skate3/anim/abin.hpp"
#include "skate3/anim/animation_banks.hpp"
#include "skate3/anim/animation_frames.hpp"
#include "skate3/anim/pose_math.hpp"
#include "skate3/anim/sqt.hpp"
#include <cctype>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace skate3::viewer::host {

struct CasPhotoPose {
    std::vector<anim::Sqt> locals; // per name of the request, in that order
    std::size_t frames = 0;        // the clip's frame count (the end frame is frames - 1)
    bool looping = false;
    bool prefix_parts = false;     // decoded with the leading part coverage (always for the edit banks)
};

// `names`: the CAS clip's bones (CasAnimation::names, uppercase). Throws when the bank, clip, pose or a bone is missing.
inline CasPhotoPose cas_photo_pose(const std::filesystem::path& bank_path, const std::string& clip_name, const std::string& bind_pose,
                                   const std::vector<std::string>& names) {
    auto bank = std::make_shared<anim::abin::Bank>(anim::abin::Bank::load(bank_path));
    CasPhotoPose out;
    if (const auto clip = bank->clip(clip_name)) out.looping = clip.data->looping();
    else throw std::runtime_error(bank_path.string() + ": no clip " + clip_name);
    anim::AnimationBanks banks{{bank}, {bank_path.filename().string()}};
    // The edit bank's body / board / finger parts (bones 0..65) follow the hierarchy's positional order, its later (helper /
    // face) parts do not (research/CREATE_A_CHARACTER_POSES_AND_FINGER_ANIMATION.md): the leading parts, as the CAS clip bake.
    auto frames = std::make_unique<anim::AnimationFrames>(anim::AnimationFrames::from_banks(banks, anim::PartCoverage::leading));
    out.prefix_parts = true;
    const auto& clip = frames->clip(clip_name);
    if (clip.frames.empty()) throw std::runtime_error(clip_name + " has no frames");
    out.frames = clip.frames.size();
    const auto& last = clip.frames.back();
    const auto& bind = frames->named_pose(bind_pose).samples;
    const auto upper = [](std::string s) { for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); return s; };
    out.locals.reserve(names.size());
    for (std::size_t k = 0; k < names.size(); ++k) {
        std::size_t h = frames->bone_names.size();
        for (std::size_t b = 0; b < frames->bone_names.size(); ++b)
            if (upper(frames->bone_names[b]) == upper(names[k])) { h = b; break; }
        if (h == frames->bone_names.size() || h >= bind.size() || h >= last.size())
            throw std::runtime_error(bank_path.filename().string() + ": no bone " + names[k]);
        const auto b = anim::sqt_from_words(bind[h]);
        const bool animated = clip.animated.empty() || clip.animated[h];
        out.locals.push_back(k == 0 || !animated ? b : anim::add(anim::sqt_from_words(last[h]), b, true));
    }
    return out;
}

} // namespace skate3::viewer::host
