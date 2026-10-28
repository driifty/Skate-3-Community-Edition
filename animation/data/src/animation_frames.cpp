#include "skate3/anim/animation_frames.hpp"
#include "skate3/anim/animation_banks.hpp"
#include "skate3/anim/vbr.hpp"
#include <bit>
#include <cmath>
#include <cstdio>
#include <span>
#include <stdexcept>

// Port of skate-data animation_frames.rs (native path) and
// animation_frames/native.rs. Each clip is decoded once on first request;
// registration indexes every record without allocating any decoded frame.
namespace skate3::anim {
namespace {

[[noreturn]] void fail(const std::string& message) { throw std::runtime_error(message); }

using Frames = std::vector<std::vector<SqtWords>>;

void validate_samples(const std::vector<SqtWords>& samples, std::size_t bones) {
    bool ok = samples.size() == bones;
    for (const SqtWords& sample : samples)
        for (const std::uint32_t word : sample) ok = ok && std::isfinite(std::bit_cast<float>(word));
    if (!ok) fail("Decoded stock frame is incomplete or nonfinite");
}

void require_vbr(std::uint32_t codec_word) {
    switch (abin::codec_from_word(codec_word)) {
    case abin::Codec::vbr: return;
    case abin::Codec::raw: fail("Unsupported native animation codec Raw");
    default: fail("Unsupported native animation codec Other(" + std::to_string(codec_word) + ")");
    }
}

// Rust `f32 as usize` for a finite value >= 1 (saturating).
std::size_t saturating_size(float count) {
    if (count >= 18446744073709551616.f) return SIZE_MAX; // 2^64
    return static_cast<std::size_t>(count);
}

// Every part is checked (codec frame/channel counts, coverage) before any frame
// storage is allocated; the reference interleaves checks with decoding, so only
// the reported error can differ, and only for data that is malformed twice.
Frames decode_parts(const abin::Bank& bank, const std::vector<abin::PartEntry>& parts, std::size_t count) {
    const abin::Hierarchy* hierarchy = bank.hierarchy();
    if (!hierarchy) fail("Missing stock hierarchy");
    const std::size_t bones = hierarchy->bone_count;
    if (parts.size() != hierarchy->parts.size()) fail("Animation part count differs from hierarchy");
    struct Pending {
        VbrDecoder decoder;
        std::size_t start, end;
    };
    std::vector<Pending> pending;
    std::vector<bool> assigned(bones, false);
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const abin::HierarchyPart& layout = hierarchy->parts[i];
        const auto& part = parts[i].part;
        if (!part) fail("Required stock animation part is absent");
        VbrDecoder decoder(bank.bytes(), part->offset, part->compression_header_relative,
                           part->compressed_data_relative);
        if (decoder.frame_count() != count || decoder.channel_count() != layout.bone_count)
            fail(layout.name + ": codec frame/channel count disagrees with bank header");
        if (layout.sqt_offset < 0) fail("Negative animation part offset");
        const std::size_t start = static_cast<std::size_t>(layout.sqt_offset);
        const std::size_t end = start + layout.bone_count;
        bool overlap = end > bones;
        for (std::size_t b = start; !overlap && b < end; ++b) overlap = assigned[b];
        if (overlap) fail("Overlapping animation parts");
        for (std::size_t b = start; b < end; ++b) assigned[b] = true;
        pending.push_back({std::move(decoder), start, end});
    }
    for (const bool b : assigned)
        if (!b) fail("Incomplete animation hierarchy channels");
    Frames frames(count, std::vector<SqtWords>(bones, SqtWords{}));
    for (Pending& p : pending)
        for (std::size_t index = 0; index < count; ++index)
            p.decoder.decode_frame(index, std::span<SqtWords>(frames[index]).subspan(p.start, p.end - p.start));
    for (const auto& frame : frames) validate_samples(frame, bones);
    return frames;
}

ClipFrames decode_clip(const abin::Bank& bank, std::size_t offset) {
    const abin::Record* record = bank.record_at(offset);
    if (!record) fail("Missing clip source record");
    const auto* clip = std::get_if<abin::Clip>(&record->data);
    if (!clip) fail("Source record is not a clip");
    require_vbr(record->header.codec_word);
    const std::string& name = record->header.name;
    const float count = std::bit_cast<float>(clip->frame_count_bits);
    if (!std::isfinite(count) || count < 1.f || count != std::trunc(count)) fail(name + ": invalid frame count");
    ClipFrames out;
    try {
        out.frames = decode_parts(bank, clip->parts, saturating_size(count));
    } catch (const std::exception& e) {
        fail(name + ": " + e.what());
    }
    const abin::Hierarchy* hierarchy = bank.hierarchy();
    if (!hierarchy) fail("No bank hierarchy");
    out.channel_weights.assign(hierarchy->bone_count, std::bit_cast<std::uint32_t>(1.f));
    if (clip->channel_animation()) {
        const abin::Reader reader(bank.bytes());
        for (std::size_t i = 0; i < clip->parts.size() && i < hierarchy->parts.size(); ++i) {
            const abin::HierarchyPart& layout = hierarchy->parts[i];
            const auto& part = clip->parts[i].part;
            if (!part) fail("Channel animation part is absent");
            if (!part->channel_weights) fail("Channel animation weights are absent");
            for (std::size_t lane = 0; lane < layout.bone_count; ++lane) {
                const std::uint32_t word = reader.u32(part->channel_weights->begin + lane * 4);
                if (!std::isfinite(std::bit_cast<float>(word))) fail("Nonfinite channel weight");
                out.channel_weights[static_cast<std::size_t>(layout.sqt_offset) + lane] = word;
            }
        }
    }
    out.name = name;
    out.source_offset = offset;
    out.fps_bits = clip->fps_bits;
    for (std::size_t i = 0; i < 3; ++i) out.loop_translation_bits[i] = clip->loop_translation_words[i];
    out.loop_rotation_bits = clip->loop_rotation_words;
    out.channel_animation = clip->channel_animation();
    return out;
}

ReferencePose decode_pose(const abin::Bank& bank, std::size_t offset) {
    const abin::Record* record = bank.record_at(offset);
    if (!record) fail("Missing pose source record");
    const auto* pose = std::get_if<abin::Pose>(&record->data);
    if (!pose) fail("Source record is not a pose");
    require_vbr(record->header.codec_word);
    Frames frames;
    try {
        frames = decode_parts(bank, pose->parts, 1);
    } catch (const std::exception& e) {
        fail(record->header.name + ": " + e.what());
    }
    return {record->header.name, offset, std::move(frames.front())};
}

// Decode once (std::call_once); a failure is cached and rethrown like the
// reference's OnceLock<Result<..>>.
template <class T, class Decode>
const T& resolve(detail::LazyRecord<T>& entry, Decode&& decode) {
    std::call_once(entry.once, [&] {
        try {
            entry.value.emplace(decode());
        } catch (const std::exception& e) {
            entry.error = e.what();
        }
    });
    if (!entry.value) fail(entry.error);
    return *entry.value;
}

std::string hex(std::uint64_t value) {
    char text[32];
    std::snprintf(text, sizeof text, "0x%llx", static_cast<unsigned long long>(value));
    return text;
}

} // namespace

AnimationFrames AnimationFrames::from_banks(const AnimationBanks& banks) {
    if (banks.banks.empty() || banks.identities.empty()) fail("Missing animation banks");
    const abin::Hierarchy* hierarchy = banks.banks[0]->hierarchy();
    if (!hierarchy) fail("Missing animation hierarchy");
    AnimationFrames out;
    out.source_sha256 = banks.identities[0];
    out.parents = hierarchy->parents;
    out.bone_names = hierarchy->bone_names;
    out.mirror_indices = hierarchy->mirrors;
    out.has_trajectory = hierarchy->has_trajectory;
    out.banks_ = banks.banks;
    for (std::size_t bank_index = 0; bank_index < banks.banks.size(); ++bank_index) {
        for (const abin::Record& record : banks.banks[bank_index]->records()) {
            const std::string& name = record.header.name;
            const std::size_t at = record.header.offset;
            if (std::holds_alternative<abin::Clip>(record.data)) {
                const auto it = out.clips_.find(name);
                if (it != out.clips_.end() && it->second->bank != bank_index)
                    fail("Ambiguous clip " + name + " in multiple animation banks");
                auto entry = std::make_unique<detail::LazyRecord<ClipFrames>>();
                entry->bank = bank_index;
                entry->offset = at;
                out.clips_[name] = std::move(entry); // later same-bank record wins
            } else if (std::holds_alternative<abin::Pose>(record.data)) {
                auto entry = std::make_unique<detail::LazyRecord<ReferencePose>>();
                entry->bank = bank_index;
                entry->offset = at;
                out.poses_[{bank_index, at}] = std::move(entry);
                out.pose_names_[{bank_index, name}] = at;
            }
        }
    }
    return out;
}

const ClipFrames& AnimationFrames::clip(std::string_view name) const {
    const auto it = clips_.find(abin::to_ascii_upper(name));
    if (it == clips_.end()) fail("Missing stock animation clip " + std::string(name));
    detail::LazyRecord<ClipFrames>& entry = *it->second;
    return resolve(entry, [&] { return decode_clip(*banks_[entry.bank], entry.offset); });
}

const ReferencePose& AnimationFrames::reference_pose(std::uint64_t source_offset) const {
    return reference_pose_in(0, source_offset);
}

const ReferencePose& AnimationFrames::reference_pose_in(std::size_t bank, std::uint64_t source_offset) const {
    const auto it = poses_.find({bank, source_offset});
    if (it == poses_.end()) fail("Missing reference pose " + std::to_string(bank) + ":" + hex(source_offset));
    detail::LazyRecord<ReferencePose>& entry = *it->second;
    return resolve(entry, [&] { return decode_pose(*banks_[entry.bank], entry.offset); });
}

const ReferencePose& AnimationFrames::named_pose(std::string_view name) const { return named_pose_in(0, name); }

const ReferencePose& AnimationFrames::named_pose_in(std::size_t bank, std::string_view name) const {
    const auto it = pose_names_.find({bank, abin::to_ascii_upper(name)});
    if (it == pose_names_.end())
        fail("Missing reference pose " + std::string(name) + " in bank " + std::to_string(bank));
    return reference_pose_in(bank, it->second);
}

std::vector<std::string_view> AnimationFrames::clip_names() const {
    std::vector<std::string_view> names;
    names.reserve(clips_.size());
    for (const auto& entry : clips_) names.push_back(entry.first);
    return names;
}

std::size_t AnimationFrames::clip_bank(std::string_view name) const {
    const auto it = clips_.find(abin::to_ascii_upper(name));
    if (it == clips_.end()) fail("Missing stock animation clip " + std::string(name));
    return it->second->bank;
}

} // namespace skate3::anim
