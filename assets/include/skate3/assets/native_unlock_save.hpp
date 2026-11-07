// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <string_view>
#include <span>
#include <vector>

namespace skate3::assets {
// Uncompressed EA memcard component chunk, NOT an Xbox save/STFS container.
// Recovered from TU3 UnlockablesBackEnd SaveData82505150/LoadData82505000
// and IMemcardSavable tuple/chunk methods8251A310..8251A770.
struct NativeUnlockRecord {
    std::uint32_t category{}, name_hash{};
    std::uint8_t flag=1; // Preserve the original opaque per-item byte.
    bool operator==(const NativeUnlockRecord&) const = default;
};
struct NativeUnlockChunk {
    static constexpr std::uint32_t tag=0xDC90B828u, version=1, capacity=500;
    std::uint32_t active_count{}, reserved_header{};
    std::array<NativeUnlockRecord,capacity> records{};
    bool contains(std::uint32_t category,std::uint32_t name_hash) const;
    bool unlock(std::uint32_t category,std::uint32_t name_hash);
    // The per-record byte is UnlockableItem::mIsNew (TU3 82503B60 reads it, LoadData 82505000 restores it, SaveData 82505150
    // writes it; Unlock 82503C30 sets 1 for a profile grant, 0 for a DLC grant). is_new = the profile record's byte (false when absent).
    bool is_new(std::uint32_t category,std::uint32_t name_hash) const;
    // 82511688 (park backend reset, run by the world-unload handler 828A2A08 when the unloaded world is a skate park): every
    // profile record of `category` gets mIsNew = 0. Returns the records changed.
    std::size_t clear_new(std::uint32_t category);
};
std::uint32_t native_unlock_name_hash(std::string_view);
// Raw SKATER.P payload support preserves all unknown components. Xbox platform
// containers/signatures are outside this API.
std::uint32_t native_profile_crc(std::span<const std::uint8_t>);
NativeUnlockChunk decode_native_profile_unlocks(std::span<const std::uint8_t>);
std::vector<std::uint8_t> replace_native_profile_unlocks(std::span<const std::uint8_t>,const NativeUnlockChunk&);
NativeUnlockChunk read_native_unlock_chunk(const std::filesystem::path&);
void write_native_unlock_chunk(const std::filesystem::path&,const NativeUnlockChunk&);
NativeUnlockChunk decode_native_unlock_chunk(std::span<const std::uint8_t>);
std::vector<std::uint8_t> encode_native_unlock_chunk(const NativeUnlockChunk&);
}
