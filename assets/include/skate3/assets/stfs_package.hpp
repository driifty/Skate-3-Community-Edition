// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== saves ==== Reading the Xbox 360 STFS package (CON / LIVE / PIRS) a Skate 3 Xbox save comes in (ALIAS_SKATER holds
// SKATER.P; SPARK_SKATER, the photo and replay saves hold their own files; research/SAVE_FORMAT.md). Read only: a package is
// console-signed, so writing one back is out of scope (the port saves the bare files).
//
// Layout used: header size (u32 BE at 0x340) -> the first hash table at align 0x1000; volume descriptor at 0x379
// {size 0x24, reserved, block separation, file-table block count (u16 LE), file-table block (u24 LE), top hash (20),
// allocated / unallocated block counts (u32 BE)}; data block n sits at first + (backing(n) << 12), backing() stepping over the
// hash tables (one or two blocks per table by the separation); file-table entries are 0x40 bytes {name[0x28], flags
// (name length & 0x3F, 0x40 contiguous, 0x80 folder), blocks (u24 LE), copy (u24 LE), first block (u24 LE), parent (s16 BE),
// size (u32 BE), times}.
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace skate3::assets {

struct StfsFile {
    std::string name;            // as stored (no folder path)
    std::int16_t parent = -1;    // index of the folder entry, -1 = root
    bool folder = false, contiguous = false;
    std::uint32_t first_block = 0, blocks = 0, size = 0;
};

class StfsPackage {
public:
    explicit StfsPackage(std::vector<std::uint8_t> bytes); // throws std::runtime_error when it is not an STFS package
    static bool looks_like(std::span<const std::uint8_t> bytes); // "CON " / "LIVE" / "PIRS"
    const std::vector<StfsFile>& files() const { return files_; }
    const StfsFile* find(std::string_view name) const;    // case-insensitive, any folder
    // A file's bytes. Files stored out of order (no contiguous flag) are followed through the hash tables' next-block links.
    std::vector<std::uint8_t> read(const StfsFile&) const;
    std::uint32_t content_type() const { return content_type_; } // 1 = saved game
private:
    std::uint64_t block_offset(std::uint32_t block) const;
    std::uint32_t next_block(std::uint32_t block) const;
    std::vector<std::uint8_t> bytes_;
    std::vector<StfsFile> files_;
    std::uint64_t first_table_ = 0;
    std::uint32_t shift_ = 0, content_type_ = 0;
};

// The SKATER.P inside an Xbox save package, or the file itself when it already is one (any non-STFS bytes are returned unchanged).
std::vector<std::uint8_t> unwrap_xbox_save(std::vector<std::uint8_t> bytes, std::string_view inner_name = "SKATER.P");

} // namespace skate3::assets
