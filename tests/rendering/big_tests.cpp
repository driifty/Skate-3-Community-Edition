// BIG v3 / RefPack / chunkref reader tests: hand-assembled RefPack streams (verified against the
// Python reference decoder), a synthetic archive, and optional checks against the installed game data.
#include "skate3/assets/big_archive.hpp"
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#include <process.h>
#define SKATE3_GETPID _getpid
#else
#include <unistd.h>
#define SKATE3_GETPID getpid
#endif

using namespace skate3::assets;

namespace {
using Bytes = std::vector<std::uint8_t>;
unsigned checks = 0;
void require(bool condition, const char* label) { ++checks; if (!condition) throw std::runtime_error(label); }
template <class F> void rejects(F action, const char* label) {
    bool rejected = false;
    try { action(); } catch (const std::exception&) { rejected = true; }
    require(rejected, label);
}

Bytes str(const std::string& s) { return Bytes(s.begin(), s.end()); }
Bytes cat(Bytes a, const Bytes& b) { a.insert(a.end(), b.begin(), b.end()); return a; }

// Hand-assembled streams; expected output verified with the Python reference decoder.
const Bytes rp_literal{0x10, 0xFB, 0x00, 0x00, 0x05, 0xE0, 'A', 'B', 'C', 'D', 0xFD, 'E'};                  // "ABCDE"
const Bytes rp_short{0x10, 0xFB, 0x00, 0x00, 0x0A, 0xE0, 'a', 'b', 'c', 'd', 0x0C, 0x03, 0xFC};            // "abcdabcdab"
const Bytes rp_overlap{0x10, 0xFB, 0x00, 0x00, 0x0A, 0xE0, 'w', 'x', 'y', 'z', 0x0C, 0x00, 0xFC};          // "wxyzzzzzzz"
const Bytes rp_medium{0x10, 0xFB, 0x00, 0x00, 0x1C, 0xE1, '0', '1', '2', '3', '4', '5', '6', '7',
                      0x90, 0x00, 0x07, 0xFC};                                                              // 28 bytes
const Bytes rp_long{0x10, 0xFB, 0x00, 0x03, 0x0D, 0xE1, '0', '1', '2', '3', '4', '5', '6', '7',
                    0xCC, 0x00, 0x07, 0x00, 0xFC};                                                          // 781 bytes
const Bytes rp_ext{0x90, 0xFB, 0x00, 0x00, 0x00, 0x05, 0xE0, 'A', 'B', 'C', 'D', 0xFD, 'E'};
const Bytes rp_bare{0xE0, 'A', 'B', 'C', 'D', 0xFD, 'E'};                                                   // no header
const Bytes rp_chunk{0xE0, 'a', 'b', 'c', 'd', 0x04, 0x03, 0xFC};                                           // "abcdabcd"
// zlib.compress(bytes([10, 20, 30, 255])) from Python's zlib.
const Bytes zlib_texel{0x78, 0x9c, 0xe3, 0x12, 0x91, 0xfb, 0x0f, 0x00, 0x01, 0xa3, 0x01, 0x3c};

void put16(Bytes& b, std::uint32_t v) { b.push_back(std::uint8_t(v >> 8)); b.push_back(std::uint8_t(v)); }
void put32(Bytes& b, std::uint32_t v) { put16(b, v >> 16); put16(b, v & 0xFFFF); }
void pad_to(Bytes& b, std::size_t alignment) { while (b.size() % alignment) b.push_back(0); }

void refpack_tests() {
    require(refpack_decompress(rp_literal) == str("ABCDE"), "refpack literal-only");
    require(refpack_decompress(rp_literal, 5) == str("ABCDE"), "refpack literal-only with expected");
    require(refpack_decompress(rp_bare) == str("ABCDE"), "refpack headerless stream");
    require(refpack_decompress(rp_bare, 5) == str("ABCDE"), "refpack headerless with expected");
    require(refpack_decompress(rp_ext) == str("ABCDE"), "refpack 0x90FB extended header");
    require(refpack_decompress(rp_short) == str("abcdabcdab"), "refpack short back-reference");
    require(refpack_decompress(rp_overlap) == str("wxyzzzzzzz"), "refpack overlapping copy (distance 1)");
    Bytes medium = refpack_decompress(rp_medium);
    require(medium.size() == 28, "refpack medium size");
    bool ok = true;
    for (std::size_t i = 0; i < medium.size(); ++i) ok = ok && medium[i] == std::uint8_t('0' + i % 8);
    require(ok, "refpack medium back-reference pattern");
    Bytes big = refpack_decompress(rp_long);
    require(big.size() == 781, "refpack long size");
    ok = true;
    for (std::size_t i = 0; i < big.size(); ++i) ok = ok && big[i] == std::uint8_t('0' + i % 8);
    require(ok, "refpack long back-reference pattern");

    rejects([] { refpack_decompress(rp_literal, 6); }, "refpack header/expected size mismatch");
    rejects([] { refpack_decompress(rp_bare, 4); }, "refpack output exceeds expected");
    rejects([] { refpack_decompress(rp_bare, 6); }, "refpack output short of expected");
    rejects([] { refpack_decompress(Bytes{0x10}); }, "refpack too short");
    rejects([] { refpack_decompress(Bytes{0x10, 0xFB, 0x00, 0x00}); }, "refpack truncated header");
    rejects([] { refpack_decompress(Bytes{0x90, 0xFB, 0x00, 0x00, 0x05}); }, "refpack truncated extended header");
    rejects([] { refpack_decompress(Bytes{0x10, 0xFB, 0x00, 0x00, 0x05, 0xE0, 'A', 'B'}); }, "refpack truncated literal");
    rejects([] { refpack_decompress(Bytes{0x10, 0xFB, 0x00, 0x00, 0x05, 0xE0, 'A', 'B', 'C', 'D', 0x0C}); },
            "refpack truncated two-byte command");
    rejects([] { refpack_decompress(Bytes{0xE0, 'A', 'B', 'C', 'D', 0x90, 0x00}); }, "refpack truncated three-byte command");
    rejects([] { refpack_decompress(Bytes{0xE0, 'A', 'B', 'C', 'D', 0xCC, 0x00, 0x07}); }, "refpack truncated four-byte command");
    rejects([] { refpack_decompress(Bytes{0x10, 0xFB, 0x00, 0x00, 0x0A, 0xE0, 'A', 'B', 'C', 'D', 0x0C, 0x09, 0xFC}); },
            "refpack distance beyond output");
    rejects([] { refpack_decompress(Bytes{0x0C, 0x00, 0xFC}); }, "refpack back-reference with empty output");
}

struct Item { std::string dir, name; std::uint8_t compression; Bytes stored; std::uint32_t unpacked; };

Bytes chunkref_blob() {
    // 3 chunks of 8 bytes (last is 4): raw, RefPack, zlib; alignment 16 exercises the padding.
    Bytes b = str("chunkref");
    put32(b, 2); put32(b, 20); put32(b, 8); put32(b, 3); put32(b, 16);
    auto chunk = [&](std::uint32_t method, const Bytes& payload) {
        while ((b.size() + 8) % 16) b.push_back(0);
        put32(b, static_cast<std::uint32_t>(payload.size()));
        put32(b, method);
        b.insert(b.end(), payload.begin(), payload.end());
    };
    chunk(0, str("RAWCHUNK"));
    chunk(2, rp_chunk);
    chunk(3, zlib_texel);
    return b;
}
const Bytes chunkref_expected = cat(cat(str("RAWCHUNK"), str("abcdabcd")), Bytes{10, 20, 30, 255});

Bytes make_archive(const std::vector<Item>& items, std::uint8_t magic_second = 'B', std::size_t drop_tail = 0) {
    const std::uint32_t count = static_cast<std::uint32_t>(items.size());
    std::vector<std::string> dirs;
    std::vector<std::uint32_t> dir_index;
    for (const Item& it : items) {
        std::size_t k = 0;
        while (k < dirs.size() && dirs[k] != it.dir) ++k;
        if (k == dirs.size()) dirs.push_back(it.dir);
        dir_index.push_back(static_cast<std::uint32_t>(k));
    }
    const std::uint32_t shift = 4, name_rec = 16, dir_rec = 16;
    const std::uint32_t comp_start = 48 + (count * 16 + 15) / 16 * 16;
    const std::uint32_t index_size = comp_start + (count + 15) / 16 * 16;
    const std::uint32_t names_size = (count * name_rec + 15) / 16 * 16 + static_cast<std::uint32_t>(dirs.size()) * dir_rec;
    std::uint32_t payload_pos = (index_size + names_size + 15) / 16 * 16;

    Bytes b;
    put16(b, 0x4500u | magic_second); put16(b, 3); put32(b, count); put16(b, 0); b.push_back(shift); b.push_back(0);
    put32(b, index_size); put32(b, names_size); b.push_back(name_rec); b.push_back(dir_rec);
    while (b.size() < 48) b.push_back(0);
    std::vector<std::uint32_t> offsets;
    for (const Item& it : items) {
        offsets.push_back(payload_pos);
        put32(b, payload_pos >> shift); put32(b, static_cast<std::uint32_t>(it.stored.size())); put32(b, it.unpacked); put32(b, 0);
        payload_pos = (payload_pos + static_cast<std::uint32_t>(it.stored.size()) + 15) / 16 * 16;
    }
    pad_to(b, 16);
    for (const Item& it : items) b.push_back(it.compression);
    while (b.size() < index_size) b.push_back(0);
    for (std::size_t i = 0; i < items.size(); ++i) {
        const std::size_t start = b.size();
        put16(b, dir_index[i]);
        for (char c : items[i].name) b.push_back(std::uint8_t(c));
        while (b.size() < start + name_rec) b.push_back(0);
    }
    pad_to(b, 16);
    for (const std::string& d : dirs) {
        const std::size_t start = b.size();
        for (char c : d) b.push_back(std::uint8_t(c));
        while (b.size() < start + dir_rec) b.push_back(0);
    }
    while (b.size() < offsets.front()) b.push_back(0);
    for (std::size_t i = 0; i < items.size(); ++i) {
        while (b.size() < offsets[i]) b.push_back(0);
        b.insert(b.end(), items[i].stored.begin(), items[i].stored.end());
    }
    b.resize(b.size() - drop_tail);
    return b;
}

struct TempFile {
    std::filesystem::path path;
    explicit TempFile(const Bytes& data, const char* suffix = "") {
        path = std::filesystem::temp_directory_path() / ("skate3_big_test_" + std::to_string(SKATE3_GETPID()) + suffix + ".big");
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    ~TempFile() { std::error_code ec; std::filesystem::remove(path, ec); }
};

void synthetic_archive_tests() {
    const Bytes chunk = chunkref_blob();
    const std::vector<Item> items{
        {"data/a", "raw.bin", 0, str("hello world"), 11},
        {"data/b", "packed.bin", 1, rp_overlap, 10},
        {"data/a", "chunk.bin", 2, chunk, 20},
        {"data/b", "raw.bin", 0, str("second"), 6},
        {".", "root.txt", 0, str("rooted"), 6},
    };
    TempFile file(make_archive(items));
    BigArchive archive(file.path);
    require(archive.path() == file.path, "archive path");
    require(archive.entries().size() == 5, "entry count");
    const auto& e = archive.entries();
    require(e[0].path == "data/a/raw.bin" && e[0].index == 0 && e[0].compression == 0, "entry 0 path/compression");
    require(e[1].path == "data/b/packed.bin" && e[1].compression == 1 && e[1].unpacked_size == 10, "entry 1");
    require(e[2].path == "data/a/chunk.bin" && e[2].compression == 2 && e[2].stored_size == chunk.size(), "entry 2");
    require(e[0].offset % 16 == 0 && e[1].offset > e[0].offset, "offsets honour the alignment shift");
    require(e[4].path == "root.txt", "directory '.' yields bare file name");

    require(archive.find("data/a/raw.bin") == &e[0], "find exact");
    require(archive.find("DATA\\B\\PACKED.BIN") == &e[1], "find case-insensitive with backslashes");
    require(archive.find("packed.bin") == &e[1], "find unique file name");
    require(archive.find("CHUNK.BIN") == &e[2], "find unique file name case-insensitive");
    require(archive.find("raw.bin") == nullptr, "find ambiguous file name");
    require(archive.find("data/b/raw.bin") == &e[3], "find disambiguated by directory");
    require(archive.find("data/missing.bin") == nullptr, "find missing path");
    require(archive.find("missing.bin") == nullptr, "find missing name");

    require(archive.read(e[0]) == str("hello world"), "read raw");
    require(archive.read(e[1]) == str("wxyzzzzzzz"), "read RefPack");
    require(archive.read(e[2]) == chunkref_expected, "read chunkref (raw + RefPack + zlib chunks)");
    require(archive.read(e[3]) == str("second"), "read second raw");
    require(archive.read(e[4]) == str("rooted"), "read root file");

    // Corrupt entries: wrong unpacked size, unknown compression, bad chunkref.
    BigEntry bad = e[0]; bad.unpacked_size = 12;
    rejects([&] { archive.read(bad); }, "raw size mismatch");
    bad = e[1]; bad.unpacked_size = 11;
    rejects([&] { archive.read(bad); }, "RefPack size mismatch");
    bad = e[0]; bad.compression = 9;
    rejects([&] { archive.read(bad); }, "unsupported compression");
    bad = e[2]; bad.unpacked_size = 21;
    rejects([&] { archive.read(bad); }, "chunkref size mismatch");
    bad = e[0]; bad.compression = 2;
    rejects([&] { archive.read(bad); }, "chunkref invalid header");

    {
        TempFile wrong_magic(make_archive(items, 'X'), "_magic");
        rejects([&] { BigArchive a(wrong_magic.path); }, "bad magic rejected");
    }
    {
        TempFile truncated(make_archive(items, 'B', 4), "_trunc");
        rejects([&] { BigArchive a(truncated.path); }, "payload exceeding the file rejected");
    }
    rejects([] { BigArchive a(std::filesystem::temp_directory_path() / "skate3_big_does_not_exist.big"); }, "missing file rejected");
}

void real_data_tests() {
#ifdef SKATE3_GAME_DATA_DIR
    const std::filesystem::path dir{SKATE3_GAME_DATA_DIR};
    std::error_code ec;
    if (std::string(SKATE3_GAME_DATA_DIR).empty() || !std::filesystem::is_directory(dir, ec) ||
        !std::filesystem::exists(dir / "big" / "shaders_final.big", ec) || !std::filesystem::exists(dir / "big" / "db.big", ec)) {
        std::cout << "SKIP BIG real-data checks\n";
        return;
    }
    {
        BigArchive shaders(dir / "big" / "shaders_final.big");
        require(shaders.entries().size() == 392, "shaders_final.big has 392 entries");
        bool raw = true, prefix = true;
        for (const BigEntry& e : shaders.entries()) {
            raw = raw && e.compression == 0;
            prefix = prefix && e.path.rfind("data/render/shaders/final", 0) == 0;
        }
        require(raw, "shaders_final.big entries all uncompressed");
        require(prefix, "shaders_final.big entries under data/render/shaders/final");
        const BigEntry* fpo = shaders.find("baseenvironment_defaultPS.fpo");
        require(fpo != nullptr, "shaders_final.big contains baseenvironment_defaultPS.fpo");
        Bytes data = shaders.read(*fpo);
        require(data.size() == fpo->unpacked_size && data.size() >= 4, "fpo size");
        const std::uint32_t magic = std::uint32_t(data[0]) << 24 | std::uint32_t(data[1]) << 16 | std::uint32_t(data[2]) << 8 | data[3];
        require(magic == 0x102A1100u, "fpo big-endian magic is 0x102A1100");
    }
    {
        BigArchive db(dir / "big" / "db.big");
        require(db.entries().size() == 1530, "db.big has 1530 entries");
        const BigEntry* vlt = db.find("data/db/skatercollections.vlt");
        require(vlt != nullptr, "db.big contains skatercollections.vlt");
        const auto t0 = std::chrono::steady_clock::now();
        Bytes data = db.read(*vlt);
        const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        require(data.size() == vlt->unpacked_size, "skatercollections.vlt decoded size matches");
        std::printf("BIG real-data: shaders_final 392 entries, db 1530 entries, skatercollections.vlt "
                    "compression=%u stored=%u unpacked=%u read in %.2f ms\n",
                    unsigned(vlt->compression), vlt->stored_size, vlt->unpacked_size, ms);
    }
#else
    std::cout << "SKIP BIG real-data checks\n";
#endif
}
} // namespace

unsigned run_big_tests() {
    checks = 0;
    refpack_tests();
    synthetic_archive_tests();
    real_data_tests();
    return checks;
}
