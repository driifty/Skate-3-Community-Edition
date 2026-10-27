#pragma once
// Stock-bank bridge between the data and playback modules: authored tree
// construction (skate-game graph_host/motion_animation/tree_builder.rs) and a
// FrameSource over the lazily decoded bank frames (animation_pose.rs).
#include "skate3/anim/animation_banks.hpp"
#include "skate3/anim/animation_frames.hpp"
#include "skate3/anim/animation_metadata.hpp"
#include "skate3/anim/playback.hpp"
#include "skate3/anim/pose_evaluator.hpp"
#include <filesystem>
#include <memory>
#include <mutex>

namespace skate3::anim {

// Builds the authored tree for `name`. Selector 82D1B9B4..BAD8 resolves the
// first matching construction value at creation; a missing key/value selects
// its first authored child (authored data, not a host default). A top-level
// name held by no bank throws MissingAnimation (GetAnimTree null, VERIFIED).
PlaybackTree build_stock_tree(const AnimationMetadata& metadata, const std::string& name,
                              std::span<const std::pair<AttributeName, AttributeName>> construction);

// Both stock skater banks (OnBoard, OffBoard), their merged metadata and frames.
class StockAnimation : public FrameSource {
public:
    explicit StockAnimation(const std::filesystem::path& asset_root);
    const AnimationMetadata& metadata() const { return metadata_; }
    const AnimationFrames& frames() const { return *frames_; }
    TreeFactory tree_factory() const;

    const ClipSamples& clip(const std::string& name) const override;
    const std::vector<SqtWords>& named_pose(const std::string& name) const override;
    std::span<const std::int32_t> parents() const override { return frames_->parents; }
    std::span<const std::int32_t> mirror_indices() const override { return frames_->mirror_indices; }
    bool has_trajectory() const override { return frames_->has_trajectory; }

private:
    std::unique_ptr<AnimationBanks> banks_;
    std::unique_ptr<AnimationFrames> frames_;
    AnimationMetadata metadata_;
    mutable std::mutex mutex_;
    mutable std::map<std::string, ClipSamples, std::less<>> samples_;
};

} // namespace skate3::anim
