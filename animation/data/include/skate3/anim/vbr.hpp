#pragma once
// Direct stock VBR SQT decoding from original Skate 3 TU3.
// Port of the Rust reference skate-core animation/vbr/{mod,header,bits,transform}.rs.
// Source, RECOVERED per reference: 82E88FA8/82E8A780 (header), 82E8A928 (bits),
// 82E89770 (transform), 82E89A60/82E88BA0 (output) and 82D20298 (SQT channel
// descriptors). Arithmetic is the reference's host policy (IEEE single, fused
// multiply-add where the reference uses mul_add, no contraction elsewhere);
// research/ANIMATION_DECODER.md shows TU3's code reproduces that policy word
// for word. It is not a claim of Xenon VMX bit parity. Malformed data throws
// std::runtime_error.
#include "skate3/anim/sqt.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace skate3::anim {

namespace vbr {
struct Channel {
    std::size_t dynamic{}, constant{}, components{};
    float min{}, range{};
};
struct BlockRange {
    std::size_t begin{}, end{};
};
// Original TU3 InitPerAnim 82E88FA8 and UnPackHeaderBits 82E8A780.
struct Header {
    std::size_t frames{}, bones{};
    float dct_scale{};
    std::vector<Channel> channels;
    std::vector<float> constants;
    std::vector<bool> constant_flags;
    std::vector<std::uint32_t> widths;
    std::vector<BlockRange> blocks;
    static Header read(std::span<const std::uint8_t> bytes, std::size_t part, std::size_t header_relative,
                       std::size_t data_relative);
};
// Vector_UnPackFrameBlock 82E8A928 as scalar bit readers (exposed for tests).
std::vector<std::array<float, 8>> unpack(std::span<const std::uint8_t> block, std::span<const std::uint32_t> widths);
// DecompressFrameBlock 82E89770 for one coefficient vector (exposed for tests).
float decode(std::size_t frame, std::uint8_t quantization_index, float scale, const std::array<float, 8>& coefficients,
             float channel_min, float channel_range);
// Standalone TU3 cosine 82473930, as used by the IDCT table 82E88C58.
float cosine(float angle);
} // namespace vbr

class VbrDecoder {
public:
    VbrDecoder(std::span<const std::uint8_t> bytes, std::size_t part_offset, std::size_t compression_header_relative,
               std::size_t compressed_data_relative);
    std::size_t frame_count() const { return header_.frames; }
    std::size_t channel_count() const { return header_.bones; }
    // Each authored bone's scale xyz, quaternion xyzw, translation xyz bits.
    // No quaternion normalization, retargeting, hierarchy changes or weight edits.
    std::vector<SqtWords> decode_frame(std::size_t frame);
    // Same, written into `out` (exactly channel_count() entries).
    void decode_frame(std::size_t frame, std::span<SqtWords> out);

private:
    std::span<const std::uint8_t> bytes_;
    vbr::Header header_;
    std::optional<std::size_t> cached_index_;
    std::vector<std::array<float, 8>> cached_block_;
};

} // namespace skate3::anim
