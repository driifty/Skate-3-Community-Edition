// SPDX-License-Identifier: GPL-3.0-only
// ==== saves ==== Xbox 360 STFS package reading (skate3/assets/stfs_package.hpp). Block arithmetic as the public STFS
// descriptions give it (the console's own XContent code is not part of TU3).
#include "skate3/assets/stfs_package.hpp"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <stdexcept>

namespace skate3::assets {
namespace {
std::uint32_t be32(std::span<const std::uint8_t> b, std::size_t at) {
    if (at + 4 > b.size()) throw std::runtime_error("STFS: truncated");
    return std::uint32_t(b[at]) << 24 | std::uint32_t(b[at + 1]) << 16 | std::uint32_t(b[at + 2]) << 8 | b[at + 3];
}
std::uint32_t le24(std::span<const std::uint8_t> b, std::size_t at) {
    if (at + 3 > b.size()) throw std::runtime_error("STFS: truncated");
    return std::uint32_t(b[at]) | std::uint32_t(b[at + 1]) << 8 | std::uint32_t(b[at + 2]) << 16;
}
std::uint32_t be24(std::span<const std::uint8_t> b, std::size_t at) {
    if (at + 3 > b.size()) throw std::runtime_error("STFS: truncated");
    return std::uint32_t(b[at]) << 16 | std::uint32_t(b[at + 1]) << 8 | b[at + 2];
}
constexpr std::uint32_t kPerTable = 0xAA, kPerLevel1 = 0x70E4;
} // namespace

bool StfsPackage::looks_like(std::span<const std::uint8_t> b) {
    return b.size() >= 0x1000 && (std::memcmp(b.data(), "CON ", 4) == 0 || std::memcmp(b.data(), "LIVE", 4) == 0 || std::memcmp(b.data(), "PIRS", 4) == 0);
}

StfsPackage::StfsPackage(std::vector<std::uint8_t> bytes) : bytes_(std::move(bytes)) {
    if (!looks_like(bytes_)) throw std::runtime_error("STFS: not a CON / LIVE / PIRS package");
    const std::span<const std::uint8_t> b(bytes_);
    const auto header_size = be32(b, 0x340);
    content_type_ = be32(b, 0x344);
    first_table_ = (std::uint64_t(header_size) + 0xFFF) & ~std::uint64_t(0xFFF);
    if (b[0x379] != 0x24) throw std::runtime_error("STFS: not an STFS volume (descriptor size)");
    const std::uint8_t separation = b[0x37B];
    shift_ = (~separation) & 1u; // hash tables take two blocks when bit 0 is clear
    const std::uint32_t table_blocks = std::uint32_t(b[0x37C]) | std::uint32_t(b[0x37D]) << 8;
    std::uint32_t table_block = le24(b, 0x37E);
    for (std::uint32_t t = 0; t < table_blocks; ++t) {
        const auto at = block_offset(table_block);
        for (std::uint32_t e = 0; e < 0x40; ++e) {
            const auto entry = at + e * 0x40;
            if (entry + 0x40 > b.size()) throw std::runtime_error("STFS: file table outside the package");
            const std::uint8_t flags = b[entry + 0x28];
            const std::size_t length = flags & 0x3F;
            if (!length) continue;
            StfsFile f;
            f.name.assign(reinterpret_cast<const char*>(b.data() + entry), length);
            f.folder = (flags & 0x80) != 0;
            f.contiguous = (flags & 0x40) != 0;
            f.blocks = le24(b, entry + 0x29);
            f.first_block = le24(b, entry + 0x2F);
            f.parent = static_cast<std::int16_t>(std::uint16_t(b[entry + 0x32]) << 8 | b[entry + 0x33]);
            f.size = be32(b, entry + 0x34);
            files_.push_back(std::move(f));
        }
        if (t + 1 < table_blocks) table_block = next_block(table_block);
    }
}

std::uint64_t StfsPackage::block_offset(std::uint32_t block) const {
    std::uint64_t backing = (std::uint64_t((block + kPerTable) / kPerTable) << shift_) + block;
    if (block >= kPerTable) {
        backing += std::uint64_t((block + kPerLevel1) / kPerLevel1) << shift_;
        if (block >= kPerLevel1) backing += std::uint64_t(1) << shift_;
    }
    return first_table_ + (backing << 12);
}

std::uint32_t StfsPackage::next_block(std::uint32_t block) const {
    // the level-0 hash table holding this block's entry {sha1[20], status, next block (u24 BE)}
    const std::span<const std::uint8_t> b(bytes_);
    const std::uint32_t step = shift_ ? 0xACu : 0xABu;
    std::uint64_t table = 0;
    if (block >= kPerTable) {
        table = std::uint64_t(block / kPerTable) * step + (std::uint64_t(block / kPerLevel1 + 1) << shift_);
        if (block >= kPerLevel1) table += std::uint64_t(1) << shift_;
    }
    std::uint64_t at = first_table_ + (table << 12) + std::uint64_t(block % kPerTable) * 0x18;
    // which copy of the table is current: the descriptor's bit 1 at the top level, the level-1 entry's status bit 0x40 below it
    const std::uint32_t allocated = be32(b, 0x395);
    if (allocated <= kPerTable) at += std::uint64_t(b[0x37B] & 2) << 0xB;
    else {
        const std::uint64_t level1 = first_table_ + (std::uint64_t(step) << 12) + (std::uint64_t(b[0x37B] & 2) << 0xB);
        const std::uint64_t status_at = level1 + std::uint64_t(block / kPerTable) * 0x18 + 0x14;
        if (status_at >= b.size()) throw std::runtime_error("STFS: hash table outside the package");
        const auto status = b[status_at];
        at += std::uint64_t(status & 0x40) << 6;
    }
    return be24(b, at + 0x15);
}

const StfsFile* StfsPackage::find(std::string_view name) const {
    const auto same = [&](const std::string& a) {
        return a.size() == name.size() && std::equal(a.begin(), a.end(), name.begin(), [](char x, char y) {
                   return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
               });
    };
    for (const auto& f : files_)
        if (!f.folder && same(f.name)) return &f;
    return nullptr;
}

std::vector<std::uint8_t> StfsPackage::read(const StfsFile& f) const {
    std::vector<std::uint8_t> out;
    out.reserve(std::min<std::size_t>(f.size, bytes_.size())); // the size is the file's claim: never reserve past the package
    std::uint32_t block = f.first_block;
    for (std::uint32_t n = 0; out.size() < f.size; ++n) {
        if (n > f.blocks + 1) throw std::runtime_error("STFS: " + f.name + " runs past its block count");
        const auto at = block_offset(block);
        const std::size_t take = std::min<std::size_t>(0x1000, f.size - out.size());
        if (at + take > bytes_.size()) throw std::runtime_error("STFS: " + f.name + " block outside the package");
        out.insert(out.end(), bytes_.begin() + static_cast<std::ptrdiff_t>(at), bytes_.begin() + static_cast<std::ptrdiff_t>(at + take));
        block = f.contiguous ? block + 1 : next_block(block);
    }
    return out;
}

std::vector<std::uint8_t> unwrap_xbox_save(std::vector<std::uint8_t> bytes, std::string_view inner_name) {
    if (!StfsPackage::looks_like(bytes)) return bytes;
    const StfsPackage package(std::move(bytes));
    const auto* f = package.find(inner_name);
    if (!f) throw std::runtime_error("STFS: the package holds no " + std::string(inner_name));
    return package.read(*f);
}

} // namespace skate3::assets
