#include "skate3/anim/stock_animation.hpp"
#include <algorithm>
#include <bit>
#include <cctype>
#include <stdexcept>

namespace skate3::anim {
namespace {
float as_float(std::uint32_t w) { return std::bit_cast<float>(w); }

std::string upper(std::string_view text) {
    std::string out(text);
    for (auto& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

PlaybackTree build(const AnimationMetadata& metadata, const std::string& name,
                   std::span<const std::pair<AttributeName, AttributeName>> construction, std::vector<std::string>& parents) {
    const auto key = upper(name);
    if (std::find(parents.begin(), parents.end(), key) != parents.end()) throw std::runtime_error("Cyclic authored animation tree " + key);
    parents.push_back(key);
    const auto children_of = [&](const std::vector<std::string>& names) {
        std::vector<PlaybackTree> children;
        for (const auto& child : names) children.push_back(build(metadata, child, construction, parents));
        return children;
    };
    const auto record = metadata.tree(name);
    PlaybackTree result;
    if (const auto* clip = std::get_if<const ClipMetadata*>(&record)) {
        const auto& source = **clip;
        std::vector<PlaybackClipAttribute> attributes;
        for (const auto& a : source.attributes)
            attributes.push_back({encode_name(a.name), a.type_id, as_float(a.begin_bits), as_float(a.end_bits), a.payload_words});
        result = PlaybackTree{ClipNode{source.name, PlaybackClip(as_float(source.frames_bits), as_float(source.fps_bits),
                                                                  as_float(source.base_speed_bits), source.flags_word, std::move(attributes))}};
    } else if (const auto* space = std::get_if<const BlendSpaceMetadata*>(&record)) {
        const auto& source = **space;
        std::vector<AttributeName> parameters;
        for (const auto& p : source.parameters) parameters.push_back(encode_name(p));
        std::vector<Simplex> simplexes;
        for (const auto& s : source.simplexes) {
            Simplex simplex;
            simplex.children = s.children;
            for (const auto& v : s.vertex_bits) {
                auto& row = simplex.vertices.emplace_back();
                for (const auto w : v) row.push_back(as_float(w));
            }
            for (const auto& v : s.normal_bits) {
                auto& row = simplex.normals.emplace_back();
                for (const auto w : v) row.push_back(as_float(w));
            }
            for (const auto w : s.scale_bits) simplex.scales.push_back(as_float(w));
            simplexes.push_back(std::move(simplex));
        }
        result = PlaybackTree{BlendSpace(std::move(parameters), children_of(source.children), std::move(simplexes))};
    } else if (const auto* phase = std::get_if<const PhaseBlendMetadata*>(&record)) {
        result = PlaybackTree{PhaseBlend(encode_name((*phase)->parameter), children_of((*phase)->children))};
    } else if (const auto* selection = std::get_if<const SelectionSpaceMetadata*>(&record)) {
        const auto& source = **selection;
        std::vector<SelectionParameter> parameters;
        for (const auto& p : source.parameters)
            parameters.push_back({encode_name(p.name), p.mode, as_float(p.weight_bits), as_float(p.minimum_bits), as_float(p.maximum_bits)});
        std::vector<SelectionCandidate> candidates;
        for (const auto& c : source.candidates) {
            std::vector<float> values;
            for (const auto w : c.value_bits) values.push_back(as_float(w));
            candidates.push_back({c.child, std::move(values), build(metadata, c.child, construction, parents)});
        }
        result = PlaybackTree{SelectionSpace(std::move(parameters), std::move(candidates))};
    } else {
        // 82D1B9B4..BAD8: first matching construction value at creation; a
        // missing key/value selects the first authored child.
        const auto& source = *std::get<const SelectorMetadata*>(record);
        const auto parameter = encode_name(source.parameter);
        std::optional<AttributeName> value;
        for (const auto& [n, v] : construction)
            if (n == parameter) {
                value = v;
                break;
            }
        std::string child = source.default_child;
        if (value)
            for (std::size_t i = 0; i < source.values.size(); ++i)
                if (encode_name(source.values[i]) == *value) {
                    child = source.children.at(i);
                    break;
                }
        result = build(metadata, child, construction, parents);
    }
    parents.pop_back();
    return result;
}
} // namespace

PlaybackTree build_stock_tree(const AnimationMetadata& metadata, const std::string& name,
                              std::span<const std::pair<AttributeName, AttributeName>> construction) {
    // GetAnimTree 82B980A0 -> 82D19648: tree lookup 82D1B5B8 misses in every
    // bank -> null tree (VERIFIED), which MotionAnimation::play reports as a
    // false play. Names beyond the 36-byte FastString keep the metadata
    // validation error (truncation could alias); nested children are not
    // covered by this null path and keep their ordinary errors.
    if (name.size() <= 36 && metadata.source_for(name) == nullptr)
        throw MissingAnimation("Missing animation " + name + " in every stock bank");
    std::vector<std::string> parents;
    return build(metadata, name, construction, parents);
}

StockAnimation::StockAnimation(const std::filesystem::path& asset_root)
    : banks_(std::make_unique<AnimationBanks>(AnimationBanks::load(asset_root))),
      frames_(std::make_unique<AnimationFrames>(AnimationFrames::from_banks(*banks_))), metadata_(banks_->metadata()) {}

TreeFactory StockAnimation::tree_factory() const {
    return [this](const std::string& name, std::span<const std::pair<AttributeName, AttributeName>> construction) {
        return build_stock_tree(metadata_, name, construction);
    };
}

const ClipSamples& StockAnimation::clip(const std::string& name) const {
    std::lock_guard lock(mutex_);
    if (const auto it = samples_.find(name); it != samples_.end()) return it->second;
    const auto& frames = frames_->clip(name);
    ClipSamples samples;
    samples.fps_bits = frames.fps_bits;
    samples.frames = frames.frames;
    samples.channel_weights = frames.channel_weights;
    samples.loop_rotation_bits = frames.loop_rotation_bits;
    samples.loop_translation_bits = frames.loop_translation_bits;
    return samples_.emplace(name, std::move(samples)).first->second;
}

const std::vector<BlendPoseTrack>& StockAnimation::blend_pose_tracks(const std::string& name) const {
    std::lock_guard lock(mutex_);
    if (const auto it = tracks_.find(name); it != tracks_.end()) return it->second;
    std::vector<BlendPoseTrack> tracks;
    for (const auto& bank : banks_->banks) // clip names are disjoint across the two banks
        if (const auto clip = bank->clip(name)) {
            for (const auto& stream : clip.data->blend_pose_streams) {
                BlendPoseTrack track{stream.name_words, stream.mirror_words, {}};
                for (const auto& key : stream.keys) track.keys.push_back({key.time, key.pose});
                tracks.push_back(std::move(track));
            }
            break;
        }
    return tracks_.emplace(name, std::move(tracks)).first->second;
}

const std::vector<SqtWords>& StockAnimation::named_pose(const std::string& name) const { return frames_->named_pose(name).samples; }

} // namespace skate3::anim
