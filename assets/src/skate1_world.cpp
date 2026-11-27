// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/assets/skate1_world.hpp"
#include "skate3/assets/big_archive.hpp"
#include "skate3/io/long_path.hpp"

#include <array>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <unordered_set>

namespace skate3::assets {
namespace {

constexpr std::uint32_t version = 2;
constexpr std::uint32_t slot_header_size = 128;

[[noreturn]] void fail(const char* message) {
    throw std::runtime_error(std::string("Skate 1 BAM: ") + message);
}

std::uint32_t be32(const std::uint8_t* p) {
    return std::uint32_t(p[0]) << 24 | std::uint32_t(p[1]) << 16 |
           std::uint32_t(p[2]) << 8 | p[3];
}

void read_exact(skate3::io::ifstream& stream, std::span<std::uint8_t> bytes) {
    if (!stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
        fail("short read");
}

std::vector<std::uint8_t> read_table(const std::filesystem::path& path) {
    constexpr auto max_table_size = 64u * 1024 * 1024;
    const auto size = skate3::io::file_size(path);
    if (size < 24 || size > max_table_size) fail("invalid table size");
    skate3::io::ifstream in(path, std::ios::binary);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    read_exact(in, bytes);
    return bytes;
}

} // namespace

std::optional<std::filesystem::path> find_skate1_data() {
#ifdef _WIN32
    wchar_t* setting_buffer = nullptr;
    if (_wdupenv_s(&setting_buffer, nullptr, L"SKATE1_DATA") != 0) return std::nullopt;
    const std::unique_ptr<wchar_t, decltype(&std::free)> owned(setting_buffer, &std::free);
    const wchar_t* setting = owned.get();
#else
    const char* setting = std::getenv("SKATE1_DATA");
#endif
    if (!setting || !*setting) return std::nullopt;
    const std::filesystem::path path(setting);
    for (const auto& data : {path, path / "data"}) {
        const auto dir = data / "content" / "world" / "stream";
        std::error_code ec;
        if (skate3::io::is_regular_file(dir / "BAM.xst", ec) &&
            skate3::io::is_regular_file(dir / "BAM.xsm", ec) &&
            skate3::io::is_regular_file(dir / "BAM.xsf", ec))
            return data;
    }
    return std::nullopt;
}

Skate1WorldStats visit_skate1_world(const std::filesystem::path& data_dir,
    const std::function<void(const AtocRecord&, std::span<const std::uint8_t>)>& visit) {
    const auto dir = data_dir / "content" / "world" / "stream";
    const auto atoc = read_table(dir / "BAM.xst");
    const auto table = parse_atoc(atoc);
    if (table.version != version) fail("expected a version 2 ATOC");

    const auto cmap = read_table(dir / "BAM.xsm");
    constexpr std::size_t cmap_header = 32, cmap_entry = 40;
    if (cmap.size() < cmap_header || std::memcmp(cmap.data(), "CMAP", 4) != 0 ||
        be32(cmap.data() + 4) != version || be32(cmap.data() + 12) != table.table_id)
        fail("invalid CMAP header");
    Skate1WorldStats stats;
    stats.bytes_read = atoc.size() + cmap.size() + slot_header_size;
    stats.cells = be32(cmap.data() + 16);
    if (cmap_header + std::uint64_t(stats.cells) * cmap_entry != cmap.size())
        fail("CMAP cell count does not match table size");

    const auto sfil_path = dir / "BAM.xsf";
    const auto sfil_size = skate3::io::file_size(sfil_path);
    skate3::io::ifstream in(sfil_path, std::ios::binary);
    std::array<std::uint8_t, slot_header_size> header{};
    read_exact(in, header);
    if (std::memcmp(header.data(), "SFIL", 4) != 0 || be32(header.data() + 4) != version ||
        be32(header.data() + 12) != table.table_id || be32(header.data() + 16) != slot_header_size ||
        be32(header.data() + 20) != stats.cells)
        fail("invalid SFIL header");

    std::unordered_map<std::uint64_t, const AtocRecord*> records;
    records.reserve(table.records.size());
    for (const auto& record : table.records)
        if (!records.emplace(record.asset_id, &record).second) fail("duplicate ATOC asset ID");

    std::unordered_set<std::uint64_t> seen;
    seen.reserve(records.size());
    std::vector<std::uint8_t> compressed;
    std::uint64_t previous_end = slot_header_size;
    for (std::size_t cell = 0; cell < stats.cells; ++cell) {
        const auto* entry = cmap.data() + cmap_header + cell * cmap_entry;
        std::uint64_t cursor = be32(entry + 16);
        const std::uint64_t end = cursor + be32(entry + 20);
        const auto slots = be32(entry + 24);
        if (cursor < previous_end || end > sfil_size || slots > (end - cursor) / slot_header_size)
            fail("invalid CMAP cell range");
        previous_end = end;
        for (std::uint32_t slot = 0; slot < slots; ++slot) {
            if (end - cursor < header.size()) fail("truncated asset slot");
            in.seekg(static_cast<std::streamoff>(cursor));
            read_exact(in, header);
            stats.bytes_read += header.size();
            const auto asset_id = std::uint64_t(be32(header.data())) << 32 | be32(header.data() + 4);
            const auto stored = be32(header.data() + 8);
            const auto stride = be32(header.data() + 16);
            const auto record = records.find(asset_id);
            if (record == records.end()) fail("SFIL asset ID is absent from ATOC");
            if (be32(header.data() + 12) != slot_header_size || stride % slot_header_size != 0 ||
                stride > end - cursor || stride < slot_header_size || stored > stride - slot_header_size)
                fail("invalid SFIL slot size");
            cursor += stride;
            ++stats.slots;
            if (seen.insert(asset_id).second) {
                const auto& metadata = *record->second;
                compressed.resize(stored);
                read_exact(in, compressed);
                stats.bytes_read += compressed.size();
                const auto compression = be32(metadata.raw.data() + 28);
                if (compression == 1) {
                    const auto bytes = refpack_decompress(compressed, metadata.total_size);
                    visit(metadata, bytes);
                } else if (compression == 0 && stored == metadata.total_size) {
                    visit(metadata, compressed);
                } else {
                    fail("unsupported ATOC compression");
                }
            }
        }
        if (cursor != end) fail("SFIL slots do not cover their CMAP cell");
    }
    stats.unique_assets = seen.size();
    return stats;
}

} // namespace skate3::assets
