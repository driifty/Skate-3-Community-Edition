// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>
namespace skate3::assets {
// ProfileBackEnd::Settings v13 component, not a complete profile/container.
struct NativeProfileSettingsChunk {
    static constexpr std::uint32_t tag=0xB769659Du,version=13;
    std::uint32_t reserved_header{};
    std::array<std::uint32_t,3> float_words_80_88{}; // Raw float bits; meanings unknown.
    std::uint64_t opaque_word_90{};
    std::uint32_t float_word_98{}; // Raw float bits; meaning unknown.
    // Native serialization order: +9D,+9E,+9F,+A0,+A1,+A4,+A2,+A3.
    std::array<std::uint8_t,8> bool_bytes_9d_a3{};
    std::uint32_t opaque_word_a8{};
    std::uint8_t bool_byte_ac{};
    std::uint32_t opaque_word_b0{};
    std::int32_t difficulty{}; // ProfileBackEnd+0xB4; native welcome choice 0..2.
    std::uint32_t opaque_word_b8{};
    std::int32_t camera_height{}; // ProfileBackEnd+0xBC; native welcome choice 0/1.
    // Native serialization order: +C0..+C7,+A5,+A6,+C8.
    std::array<std::uint8_t,11> bool_bytes_c0_c8{};
    bool operator==(const NativeProfileSettingsChunk&) const = default;
};
NativeProfileSettingsChunk decode_native_profile_settings_chunk(std::span<const std::uint8_t>);
std::vector<std::uint8_t> encode_native_profile_settings_chunk(const NativeProfileSettingsChunk&);
}
