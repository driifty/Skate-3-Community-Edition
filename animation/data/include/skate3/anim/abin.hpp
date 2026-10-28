#pragma once
// Direct stock Andale bank (.abin) storage and format descriptions.
// Port of the Skate 3 Rust reference skate-data abin/{mod,reader,bank}.rs
// (read-only reference; research/ANIMATION_GRAPH.md module 1).
// Source, RECOVERED per reference: TU3 DataBase::SetDBContent 82D1B340,
// Clip::Init 827B8AB0, FetchSys::BatchFetch 82D20560/82D20788 and the codec
// identifier 82D17A60. This module owns bytes and bounds checks; codec
// arithmetic lives in vbr.hpp. Malformed data throws abin::Error.
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace skate3::anim::abin {

// "ABIN at 0x<offset>: <message>" with the absolute file offset retained.
class Error : public std::runtime_error {
public:
    Error(std::size_t offset, const std::string& message);
    std::size_t offset() const noexcept { return offset_; }
    const std::string& message() const noexcept { return message_; }

private:
    std::size_t offset_;
    std::string message_;
};

// Half-open absolute byte range [begin, end) into the bank file.
struct ByteRange {
    std::size_t begin{}, end{};
    std::size_t size() const { return end - begin; }
    bool operator==(const ByteRange&) const = default;
};

enum class Codec { raw, vbr, other };
// 82D17A60 reverses the disk word and compares RD\0\0 and VBR\0.
Codec codec_from_word(std::uint32_t word);

// Checked big-endian reads with absolute offsets retained through subrecords.
class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> bytes);
    // A reader limited to `range`; every later read must lie inside it.
    Reader bounded(ByteRange range) const;
    std::span<const std::uint8_t> take(std::size_t offset, std::size_t size) const;
    std::uint8_t u8(std::size_t offset) const;
    std::uint16_t u16(std::size_t offset) const;
    std::uint32_t u32(std::size_t offset) const;
    std::int32_t i32(std::size_t offset) const;
    template <std::size_t N>
    std::array<std::uint32_t, N> words(std::size_t offset) const {
        const auto raw = take(offset, N * 4);
        std::array<std::uint32_t, N> out{};
        for (std::size_t i = 0; i < N; ++i)
            out[i] = std::uint32_t(raw[4 * i]) << 24 | std::uint32_t(raw[4 * i + 1]) << 16 |
                     std::uint32_t(raw[4 * i + 2]) << 8 | raw[4 * i + 3];
        return out;
    }
    // Five words encode FastString30, six encode FastString36 (base-38 digits,
    // six per word). Names stay uppercase as authored; padding stays word-local.
    std::string name(std::size_t offset, std::size_t words) const;
    // [base + offset, base + offset + size), checked against this reader.
    ByteRange relative(std::size_t base, std::uint32_t offset, std::size_t size) const;

private:
    Reader(std::span<const std::uint8_t> bytes, std::size_t begin, std::size_t end);
    std::span<const std::uint8_t> bytes_;
    std::size_t begin_{}, end_{};
};

struct RecordHeader {
    std::string name;
    std::array<std::uint32_t, 6> name_words{};
    std::size_t offset{}, size{}, payload_offset{};
    std::uint32_t type_id{}, codec_word{}, guid{};
    Codec codec() const { return codec_from_word(codec_word); }
    ByteRange range() const { return {offset, offset + size}; }
};

// Common original AnimationPart header for RAW and VBR. Relative words and
// absolute byte ranges coexist so consumers never accidentally mix bases.
struct AnimationPart {
    std::size_t offset{};
    std::uint32_t header_word{}, compressed_size{};
    std::uint32_t compression_header_relative{}, compressed_data_relative{};
    // Header bits 6..11 plus 1, verified (reference) against all stock hierarchy parts.
    std::uint16_t channel_count{};
    // Packed header bits 12..31 give the byte count at compression_header_relative.
    ByteRange compression_header, compressed_data;
    // Original channel-animation weight words begin at part + 16.
    std::optional<ByteRange> channel_weights;
};

struct PartEntry {
    std::size_t table_index{}, table_offset{};
    std::uint32_t raw_word{};
    std::uint8_t encoded_id{};
    // An authored zero offset remains an empty entry; no table compaction.
    std::optional<AnimationPart> part;
};

// One authored blend-pose stream of a clip (hand / face pose keys), read as
// Clip::EvalBlendPose 82D26010 does: the stream name, its mirror partner (the
// pair BlendPoseBuffer::CreateStream 82D167F8 registers) and the keys.
struct BlendPoseKey {
    std::int16_t time{};   // fraction of the clip length in 1/8191 steps
    std::uint16_t pose{};  // frame of the stream's POSES clip
};
struct BlendPoseStream {
    std::array<std::uint32_t, 6> name_words{}, mirror_words{}; // FastString36 words
    std::string name, mirror_name;                             // decoded, uppercase
    std::vector<BlendPoseKey> keys;
};

struct Clip {
    std::uint32_t fps_bits{}, frame_count_bits{}, base_speed_bits{}, flags{};
    std::array<std::uint32_t, 4> loop_translation_words{}, loop_rotation_words{};
    std::size_t attribute_offset{};
    std::uint8_t attribute_count{};
    std::vector<PartEntry> parts;
    std::vector<BlendPoseStream> blend_pose_streams; // flags bits 13..17 (82D26064)
    bool looping() const { return (flags & 0x10000000u) != 0; }
    bool channel_animation() const { return (flags & 0x20000000u) != 0; }
    bool phase_controlled() const { return (flags & 0x40000000u) != 0; }
};

struct Pose {
    std::vector<PartEntry> parts;
};

struct PhysicsPose {
    std::uint32_t bone_count{};
    // 24 authored 112-byte PhysicsParamBoneData records in the stock banks.
    ByteRange records;
};

struct HierarchyPart {
    std::string name;
    std::uint32_t bone_count{};
    std::int32_t sqt_offset{};
    // Retained original words; no runtime part-id rewriting is performed.
    std::uint16_t flags{}, encoded_id{};
    bool operator==(const HierarchyPart&) const = default;
};

struct Hierarchy {
    std::size_t offset{};
    std::uint16_t bone_count{};
    bool has_trajectory{};
    std::vector<std::int32_t> parents, mirrors;
    std::vector<std::string> bone_names;
    std::vector<HierarchyPart> parts;
    // Equal in every field except the record offset.
    bool compatible_with(const Hierarchy& other) const;
};

struct Opaque {};
using RecordData = std::variant<Clip, Pose, Hierarchy, PhysicsPose, Opaque>;

struct Record {
    RecordHeader header;
    RecordData data;
};

template <class T>
struct RecordView {
    const RecordHeader* header{};
    const T* data{};
    explicit operator bool() const { return data != nullptr; }
};

// Ordered bank index and lossless header decoding. Codec math is separate.
class Bank {
public:
    static Bank load(const std::filesystem::path& path);
    static Bank parse(std::vector<std::uint8_t> bytes);

    std::span<const std::uint8_t> bytes() const { return bytes_; }
    const std::vector<Record>& records() const { return records_; }
    const Record* record_at(std::size_t offset) const;
    // Name lookups are ASCII case-insensitive (stored names are uppercase).
    const Record* animation(std::string_view name) const;
    RecordView<Clip> clip(std::string_view name) const;
    RecordView<Pose> pose(std::string_view name) const;
    const Hierarchy* hierarchy() const;
    // The stock OnBoard/OffBoard VBR banks carry all eight parts in hierarchy
    // order. Their encoded ids are all zero; source 82D20608/82D20924 advances
    // its equal-id cursor one entry at a time, preserving this ordinal mapping.
    // Call before using positional part association; partial banks may require
    // the original named/id association and are not silently treated as full.
    void validate_positional_parts() const;

    std::size_t wrapper_bytes{};
    ByteRange trailer;

private:
    std::vector<std::uint8_t> bytes_;
    std::vector<Record> records_;
    std::map<std::size_t, std::size_t> offsets_;
    std::map<std::string, std::size_t, std::less<>> animations_, clips_, poses_;
    std::optional<std::size_t> hierarchy_;
};

std::string to_ascii_upper(std::string_view text);

} // namespace skate3::anim::abin
