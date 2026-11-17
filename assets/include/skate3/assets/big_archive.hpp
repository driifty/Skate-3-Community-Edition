// SPDX-License-Identifier: GPL-3.0-only
// EB BIG v3 / RefPack / chunkref reading adapted from MIT-licensed tooling,
// Copyright (c) 2026 Skate 3 Custom Engine Layer contributors (via skate-3-rust-engine tools/owned_game).
#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::assets {

struct BigEntry {
    std::uint32_t index{};
    std::string path;            // "dir/name" with '/' separators, as big.py builds it
    std::uint64_t offset{};
    std::uint32_t stored_size{}, unpacked_size{};
    std::uint8_t compression{};
};

class BigArchive {
public:
    // Reads the header and index only. Throws std::runtime_error("BIG: ...").
    explicit BigArchive(const std::filesystem::path&);
    const std::filesystem::path& path() const { return path_; }
    const std::vector<BigEntry>& entries() const { return entries_; }
    // Exact match first; else case-insensitive match; '\\' is treated as '/'. Also matches when `path`
    // is only a file name and that name (case-insensitive) is unique. nullptr if not found.
    const BigEntry* find(std::string_view path) const;
    // Reads the payload, decompresses it and checks the decoded size.
    std::vector<std::uint8_t> read(const BigEntry&) const;
    // `size` bytes at `offset` inside a stored (compression 0) entry, without reading the rest (world-stream cell slots).
    // Throws for a compressed entry or a range past the entry. Thread-safe (own file handle), like read().
    std::vector<std::uint8_t> read_range(const BigEntry&, std::uint64_t offset, std::uint64_t size) const;

private:
    std::filesystem::path path_;
    std::uint64_t file_size_{};
    std::vector<BigEntry> entries_;
    // ==== skate 2 world ==== Skate 2's BIGF / BIG4 named table (the constructor takes either container).
    void read_named_table(std::istream&);
};

// Decodes an EA RefPack stream (optional 0x10FB / 0x90FB header). expected: required output size if
// known (a header size must agree). Throws std::runtime_error("RefPack: ...").
std::vector<std::uint8_t> refpack_decompress(std::span<const std::uint8_t>,
                                             std::optional<std::size_t> expected = std::nullopt);

} // namespace skate3::assets
