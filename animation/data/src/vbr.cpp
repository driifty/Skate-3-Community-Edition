#include "skate3/anim/vbr.hpp"
#include <bit>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <utility>

// Port of skate-core animation/vbr. Arithmetic policy (the reference host
// policy, which TU3's own code reproduces word for word under the listing
// interpreter, research/ANIMATION_DECODER.md): IEEE single precision, std::fma
// exactly where the reference calls mul_add, every other operation separately
// rounded in the reference's evaluation order (/fp:strict, no contraction).
// VERIFIED: word-exact against the Rust decoder on every clip and named pose
// of both stock banks (animation/data tests, research/ANIMATION_GRAPH.md).
namespace skate3::anim {
namespace vbr {
namespace {

[[noreturn]] void fail(const std::string& message) { throw std::runtime_error(message); }

float f32(std::uint32_t bits) { return std::bit_cast<float>(bits); }

std::size_t offset(std::size_t base, std::size_t relative) {
    if (relative > SIZE_MAX - base) fail("VBR offset overflow");
    return base + relative;
}

std::span<const std::uint8_t> take(std::span<const std::uint8_t> bytes, std::size_t at, std::size_t count) {
    const std::size_t end = offset(at, count);
    if (end > bytes.size()) {
        char text[96];
        std::snprintf(text, sizeof text, "VBR read 0x%zx+%zu out of bounds", at, count);
        fail(text);
    }
    return bytes.subspan(at, count);
}

std::uint16_t u16_at(std::span<const std::uint8_t> bytes, std::size_t at) {
    const auto b = take(bytes, at, 2);
    return static_cast<std::uint16_t>(b[0] << 8 | b[1]);
}

std::uint32_t u32_at(std::span<const std::uint8_t> bytes, std::size_t at) {
    const auto b = take(bytes, at, 4);
    return std::uint32_t(b[0]) << 24 | std::uint32_t(b[1]) << 16 | std::uint32_t(b[2]) << 8 | b[3];
}

// The native reverse-byte permutation 830CEAD0 (initializer 82F96DF8) makes
// both streams little endian: bit k of the stream is bit k%8 of byte k/8.
struct Bits {
    std::span<const std::uint8_t> bytes;
    std::size_t position{};
    std::uint32_t read(std::uint32_t count) {
        std::uint32_t value = 0;
        for (std::uint32_t bit = 0; bit < count; ++bit) {
            if (position / 8 >= bytes.size()) fail("VBR coefficient bit stream truncated");
            value |= std::uint32_t((bytes[position / 8] >> (position % 8)) & 1u) << bit;
            ++position;
        }
        return value;
    }
};

// Original logarithm polynomial 82E89598..5DC, evaluated only at integers
// 2..9. For this bounded positive domain, exponent extraction supplies exactly
// the integer requested by the original floor(log2-estimate) instruction pair.
float logarithm_for_frequency(std::uint32_t integer) {
    const float input = static_cast<float>(integer);
    const std::uint32_t bits = std::bit_cast<std::uint32_t>(input);
    const std::int32_t exponent = static_cast<std::int32_t>((bits >> 23) & 255) - 127;
    const float mantissa = f32((bits & 0x007fffffu) | 0x3f800000u);
    const float a = mantissa - 1.f;
    const float a2 = a * a;
    const float a3 = a * a2;
    const float a4 = a2 * a2;
    // Original vectors 8230EA70 and 8230EA80.
    static constexpr std::uint32_t c[8] = {0x3fb8aa0e, 0xbf389e52, 0x3ef5162d, 0xbeb1d204,
                                           0x3e77adbd, 0xbe0cd4fb, 0x3d5541c6, 0xbc188b0b};
    float low = std::fma(a, f32(c[1]), f32(c[0]));
    float high = std::fma(a, f32(c[5]), f32(c[4]));
    low = std::fma(a2, f32(c[2]), low);
    high = std::fma(a2, f32(c[6]), high);
    low = std::fma(a3, f32(c[3]), low);
    high = std::fma(a3, f32(c[7]), high);
    const float polynomial = std::fma(a4, high, low);
    return std::fma(a, polynomial, static_cast<float>(exponent)) * f32(0x3f317218); // 82139A70
}

// TU3 Init 82E891D8, IDCT table 82E88C58, DecompressFrameBlock 82E89770.
// All coefficient words were read (reference) from the original TU3 mapped image.
struct Tables {
    std::array<std::array<float, 8>, 256> quantization{};
    std::array<std::array<float, 8>, 8> inverse_dct{};
    Tables() {
        std::array<float, 8> base{};
        for (std::uint32_t i = 0; i < 8; ++i) base[i] = logarithm_for_frequency(i + 2) * f32(0x38000000u);
        float multiplier = 1.f;
        for (auto& row : quantization) {
            for (std::size_t i = 0; i < 8; ++i) row[i] = base[i] * multiplier;
            multiplier += f32(0x3e4ccccdu); // 82099280; accumulated fadds
        }
        // 822F8B48..58 and individual .785398/1.570796 literal loads.
        static constexpr std::uint32_t angles[8] = {0,          0x3ec90fdb, 0x3f490fdb, 0x3f96cbe4,
                                                    0x3fc90fdb, 0x3ffb53d2, 0x4016cbe4, 0x402fede0};
        for (std::size_t frame = 0; frame < 8; ++frame) {
            const float phase = static_cast<float>(frame) + 0.5f;
            auto& row = inverse_dct[frame];
            for (std::size_t i = 0; i < 8; ++i) row[i] = cosine(phase * f32(angles[i])) * 0.25f;
            row[0] *= 0.5f;
        }
    }
};

const Tables& tables() {
    static const Tables instance;
    return instance;
}

// physics::native_arithmetic::dot4 of the reference: ((a0b0 + a1b1) + a2b2) + a3b3.
float dot4(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]; }

} // namespace

float cosine(float angle) {
    // Rust round_ties_even; nearbyint in the default round-to-nearest-even mode.
    const float turns = std::nearbyint(angle * f32(0x3e22f983u));
    const float x = std::fma(-f32(0x40c90fdbu), turns, angle);
    const float x2 = x * x;
    const float x4 = x2 * x2;
    const float x6 = x4 * x2;
    const float x8 = x4 * x4;
    const float x10 = x6 * x4;
    const float x12 = x6 * x6;
    const float x14 = x8 * x6;
    const float x16 = x8 * x8;
    const float x18 = x10 * x8;
    const float x22 = x12 * x10;
    const float x20 = x10 * x10;
    float value = std::fma(-0.5f, x2, 1.f);
    const std::pair<float, std::uint32_t> terms[] = {
        {x4, 0x3d2aaaab},  {x6, 0xbab60b61},  {x8, 0x37d00d01},  {x10, 0xb493f27e}, {x12, 0x310f76c8},
        {x14, 0xad49cba5}, {x16, 0x29573f9f}, {x18, 0xa53413c3}, {x20, 0x20f2a15d}, {x22, 0x9c8671cb}};
    for (const auto& [power, coefficient] : terms) value = std::fma(f32(coefficient), power, value);
    return value;
}

float decode(std::size_t frame, std::uint8_t quantization_index, float scale, const std::array<float, 8>& coefficients,
             float channel_min, float channel_range) {
    const Tables& t = tables();
    const float squared = scale * scale;
    // Literal 820612E0 is 2^-15. This equation was independently recovered
    // (reference) from original vmulfp/vmaddcfp instructions 82E89930..4C.
    const float bias = scale * f32(0x38000000u);
    std::array<float, 8> weights{};
    for (std::size_t i = 0; i < 8; ++i)
        weights[i] = std::fma(t.quantization[quantization_index][i], squared, bias) * t.inverse_dct[frame][i];
    const float first = dot4(coefficients.data(), weights.data());
    const float last = dot4(coefficients.data() + 4, weights.data() + 4);
    // BSS 830CEAF0 initializer 82F96D58 converts integer 1 with scale 1 -> .5.
    return std::fma((first + last) + 0.5f, channel_range, channel_min);
}

std::vector<std::array<float, 8>> unpack(std::span<const std::uint8_t> block, std::span<const std::uint32_t> widths) {
    std::vector<std::array<float, 8>> output;
    if (widths.empty()) return output;
    if (block.empty()) fail("VBR block has no selector length");
    const std::size_t prefix = block[0];
    const std::size_t magnitudes_at = 1 + (prefix + 7) / 8;
    if (magnitudes_at > block.size()) fail("VBR selector length exceeds block");
    Bits selected{block.subspan(1)};
    Bits packed{block.subspan(magnitudes_at)};
    output.reserve(widths.size());
    for (const std::uint32_t descriptor : widths) {
        std::array<float, 8> coefficients{};
        for (std::uint32_t i = 0; i < 8; ++i) {
            const std::uint32_t width = (descriptor >> (4 * i)) & 15u;
            // A zero width consumes neither a selector nor packed data.
            if (width != 0 && selected.read(1) != 0) {
                const bool positive = packed.read(1) != 0;
                const float magnitude = static_cast<float>(packed.read(width));
                // The original complements the sign bit, then shifts it to bit 31
                // and ORs it into the converted unsigned magnitude. Preserve
                // negative zero; this is not two's complement.
                coefficients[i] = f32(std::bit_cast<std::uint32_t>(magnitude) | (positive ? 0u : 0x80000000u));
            }
        }
        output.push_back(coefficients);
    }
    return output;
}

Header Header::read(std::span<const std::uint8_t> bytes, std::size_t part, std::size_t header_relative,
                    std::size_t data_relative) {
    const std::uint32_t header_word = u32_at(bytes, part);
    Header h;
    h.bones = ((header_word >> 6) & 63) + 1;
    const std::size_t header = offset(part, header_relative);
    const std::size_t header_end = offset(header, header_word >> 12);
    const std::size_t data = offset(part, data_relative);
    const std::size_t data_end = offset(data, u32_at(bytes, offset(part, 4)));
    take(bytes, header, header_end - header);
    take(bytes, data, data_end - data);
    h.frames = u16_at(bytes, header + 2);
    const auto count = take(bytes, header + 12, 2);
    if (count[0] != 3 || h.frames == 0) fail("VBR SQT requires three channel types and a nonempty frame range");
    const std::size_t dictionary = header + 16;
    const std::size_t dictionary_count = count[1];
    const std::size_t size_table = offset(dictionary, dictionary_count * 4);
    const std::size_t block_count = (h.frames + 7) / 8;
    const std::size_t types = offset(offset(size_table, block_count * 2), 15) & ~std::size_t{15};
    if (offset(types, 48) > header_end) fail("VBR channel descriptions exceed compression header");
    // 82D20298 registers the S/Q/T channel types at +0/+16/+32 (3, 4, 3 lanes).
    static constexpr std::size_t expected_components[3] = {3, 4, 3};
    for (std::size_t i = 0; i < 3; ++i) {
        const std::size_t at = types + 16 * i;
        Channel channel;
        channel.dynamic = u16_at(bytes, at);
        channel.constant = u16_at(bytes, at + 2);
        channel.components = take(bytes, at + 12, 1)[0];
        channel.min = f32(u32_at(bytes, at + 4));
        const float max = f32(u32_at(bytes, at + 8));
        if (channel.components != expected_components[i] || channel.dynamic + channel.constant != h.bones)
            fail("VBR channel " + std::to_string(i) + " does not match its SQT output descriptor");
        channel.range = max - channel.min;
        h.channels.push_back(channel);
    }
    std::size_t cursor = data;
    for (const Channel& channel : h.channels) {
        for (std::size_t k = 0; k < channel.constant * channel.components; ++k) {
            const std::size_t index = take(bytes, cursor, 1)[0];
            ++cursor;
            if (index >= dictionary_count) fail("VBR constant dictionary index out of bounds");
            const float value = f32(u32_at(bytes, dictionary + index * 4));
            // Original scalar fmadds 82E8A804..878, including constants.
            h.constants.push_back(std::fma(value, channel.range, channel.min));
        }
    }
    const std::size_t runs = u16_at(bytes, header);
    h.constant_flags.reserve(3 * h.bones);
    for (std::size_t run = 0; run < runs; ++run) {
        const std::size_t length = take(bytes, cursor, 1)[0];
        ++cursor;
        if (h.constant_flags.size() + length > 3 * h.bones) fail("VBR constant-channel run exceeds channel count");
        h.constant_flags.insert(h.constant_flags.end(), length, run % 2 == 1);
    }
    if (runs == 0 && h.constants.empty()) h.constant_flags.resize(3 * h.bones, false);
    if (h.constant_flags.size() != 3 * h.bones) fail("VBR constant-channel runs do not cover all channels");
    for (std::size_t i = 0; i < 3; ++i) {
        std::size_t constants = 0;
        for (std::size_t b = 0; b < h.bones; ++b) constants += h.constant_flags[i * h.bones + b] ? 1 : 0;
        if (constants != h.channels[i].constant)
            fail("VBR channel " + std::to_string(i) + " constant count differs from its runs");
    }
    std::size_t dynamic_count = 0;
    for (const Channel& channel : h.channels) dynamic_count += channel.dynamic * channel.components;
    h.widths.reserve(dynamic_count);
    for (std::size_t k = 0; k < dynamic_count; ++k) {
        h.widths.push_back(u32_at(bytes, cursor));
        cursor += 4;
    }
    const std::size_t block_start = cursor;
    h.blocks.reserve(block_count);
    // Vector_ExtractPackedNVBR 82D1E0E4..118 accumulates u16 block sizes.
    std::uint16_t displacement = 0;
    for (std::size_t block = 0; block < block_count; ++block) {
        const std::uint16_t size = u16_at(bytes, size_table + 2 * block);
        const std::size_t start = offset(block_start, displacement);
        const std::size_t end = offset(start, size);
        if (end > data_end || end < start || size < 3)
            fail("VBR block " + std::to_string(block) + " exceeds compressed data");
        h.blocks.push_back({start, end});
        displacement = static_cast<std::uint16_t>(displacement + size); // wrapping_add
    }
    const float low = std::fabs(f32(u32_at(bytes, header + 4)));
    const float high = std::fabs(f32(u32_at(bytes, header + 8)));
    h.dct_scale = std::fmax(low, high); // Rust f32::max (NaN-ignoring)
    return h;
}

} // namespace vbr

VbrDecoder::VbrDecoder(std::span<const std::uint8_t> bytes, std::size_t part_offset,
                       std::size_t compression_header_relative, std::size_t compressed_data_relative)
    : bytes_(bytes),
      header_(vbr::Header::read(bytes, part_offset, compression_header_relative, compressed_data_relative)) {}

std::vector<SqtWords> VbrDecoder::decode_frame(std::size_t frame) {
    std::vector<SqtWords> output(header_.bones);
    decode_frame(frame, output);
    return output;
}

void VbrDecoder::decode_frame(std::size_t frame, std::span<SqtWords> output) {
    if (frame >= header_.frames) throw std::runtime_error("VBR frame " + std::to_string(frame) + " out of range");
    if (output.size() != header_.bones) throw std::runtime_error("VBR output span differs from channel count");
    const std::size_t block_index = frame / 8;
    const vbr::BlockRange range = header_.blocks[block_index];
    const auto block = bytes_.subspan(range.begin, range.end - range.begin);
    if (cached_index_ != block_index) {
        cached_block_ = vbr::unpack(block.subspan(3), header_.widths);
        cached_index_ = block_index;
    }
    // Frame output 82E89A60 / writer 82E88BA0: channel-major (S, Q, T), then
    // bone, then component; constants and dynamic vectors are consumed in order.
    std::size_t constant = 0, dynamic = 0, component_offset = 0;
    for (std::size_t channel_index = 0; channel_index < header_.channels.size(); ++channel_index) {
        const vbr::Channel& channel = header_.channels[channel_index];
        for (std::size_t bone = 0; bone < header_.bones; ++bone) {
            const bool is_constant = header_.constant_flags[channel_index * header_.bones + bone];
            for (std::size_t component = 0; component < channel.components; ++component) {
                float value;
                if (is_constant) {
                    value = header_.constants[constant++];
                } else {
                    value = vbr::decode(frame % 8, block[channel_index], header_.dct_scale, cached_block_[dynamic++],
                                        channel.min, channel.range);
                }
                output[bone][component_offset + component] = std::bit_cast<std::uint32_t>(value);
            }
        }
        component_offset += channel.components;
    }
}

} // namespace skate3::anim
