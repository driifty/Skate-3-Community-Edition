// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace skate3::assets {
// ProfileBackEnd::ProfileData v5 component. This is one native component
// chunk, not a complete profile or Xbox STFS container.
struct NativeProfileDataChunk {
    static constexpr std::uint32_t tag=0x900625f7u,version=5;
    std::uint32_t reserved_header{};
    std::array<std::uint8_t,32> profile_name{}; // ProfileBackEnd+0x28, fixed-width bytes.
    std::array<std::uint8_t,32> opaque_48{}; // ProfileBackEnd+0x48; meaning unknown.
    std::array<std::uint32_t,4> opaque_words_68_74{}; // +0x68,+0x6c,+0x70,+0x74.
    std::array<std::uint8_t,8> opaque_bytes_78{}; // +0x78; meaning unknown.
    bool operator==(const NativeProfileDataChunk&) const = default;
};

NativeProfileDataChunk decode_native_profile_data_chunk(std::span<const std::uint8_t>);
std::vector<std::uint8_t> encode_native_profile_data_chunk(const NativeProfileDataChunk&);
}
