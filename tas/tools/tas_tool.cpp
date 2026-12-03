// SPDX-License-Identifier: GPL-3.0-only
// ==== TAS ==== skate3_tas_tool: the lock's tools (seal.hpp). Never prints a key.
//   skate3_tas_tool keygen OUT.key              a new random key file (refuses to overwrite one)
//   skate3_tas_tool seal KEY CORE.dll OUT       CORE.dll sealed with KEY (written to OUT.part, then renamed; unchanged bytes: not rewritten)
//   skate3_tas_tool check KEY SEALED            does KEY open SEALED (exit 0 yes, 2 no)
//   skate3_tas_tool id KEY_OR_SEALED            the key id (16 hex digits) of a key file or a sealed file
#include "skate3/tas/core_abi.h"
#include "skate3/tas/seal.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

namespace {

std::optional<std::vector<std::uint8_t>> read_file(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return std::nullopt;
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {});
}

bool write_file(const std::filesystem::path& p, const void* data, std::size_t size) {
    auto part = p;
    part += ".part";
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
        if (!out) return false;
    }
    std::error_code ec;
    std::filesystem::rename(part, p, ec);
    return !ec;
}

std::optional<skate3::tas::Key> read_key(const std::filesystem::path& p) {
    const auto bytes = read_file(p);
    if (!bytes) return std::nullopt;
    return skate3::tas::parse_key_file(std::string(bytes->begin(), bytes->end()));
}

int usage() {
    std::cerr << "usage: skate3_tas_tool keygen OUT.key | seal KEY CORE.dll OUT | check KEY SEALED | id KEY_OR_SEALED\n";
    return 1;
}

} // namespace

int main(int argc, char** argv) {
    using namespace skate3::tas;
    if (argc < 3) return usage();
    const std::string command = argv[1];
    if (command == "keygen" && argc == 3) {
        const std::filesystem::path out = argv[2];
        if (std::filesystem::exists(out)) { std::cerr << "TAS key: " << out.string() << " exists already (not replaced)\n"; return 2; }
        Key key{};
        if (!random_key(key)) { std::cerr << "TAS key: no random numbers\n"; return 2; }
        const auto text = key_file_text(key);
        if (!write_file(out, text.data(), text.size())) { std::cerr << "TAS key: cannot write " << out.string() << "\n"; return 2; }
        std::cout << "TAS key written, id " << key_id_text(key_id(key)) << "\n";
        return 0;
    }
    if (command == "seal" && argc == 5) {
        const auto key = read_key(argv[2]);
        if (!key) { std::cerr << "TAS seal: " << argv[2] << " is not a key file\n"; return 2; }
        const auto plain = read_file(argv[3]);
        if (!plain || plain->empty()) { std::cerr << "TAS seal: cannot read " << argv[3] << "\n"; return 2; }
        const auto sealed = seal(*key, *plain, S3TAS_ABI_VERSION);
        if (sealed.empty()) { std::cerr << "TAS seal: sealing failed\n"; return 2; }
        const std::filesystem::path out = argv[4];
        if (const auto old = read_file(out); old && *old == sealed) { std::cout << "TAS seal: " << out.filename().string() << " unchanged\n"; return 0; }
        std::error_code ec;
        if (out.has_parent_path()) std::filesystem::create_directories(out.parent_path(), ec);
        if (!write_file(out, sealed.data(), sealed.size())) { std::cerr << "TAS seal: cannot write " << out.string() << "\n"; return 2; }
        std::cout << "TAS seal: " << out.filename().string() << " (" << sealed.size() << " bytes, key " << key_id_text(key_id(*key)) << ")\n";
        return 0;
    }
    if (command == "check" && argc == 4) {
        const auto key = read_key(argv[2]);
        const auto sealed = read_file(argv[3]);
        if (!key || !sealed) { std::cerr << "TAS check: cannot read the key or the sealed file\n"; return 2; }
        std::vector<std::uint8_t> plain;
        const auto r = open_sealed(*key, *sealed, plain);
        std::cout << "TAS check: " << describe(r) << "\n";
        return r == OpenResult::ok ? 0 : 2;
    }
    if (command == "id" && argc == 3) {
        const auto bytes = read_file(argv[2]);
        if (!bytes) { std::cerr << "TAS id: cannot read " << argv[2] << "\n"; return 2; }
        if (const auto h = read_sealed_header(*bytes)) { std::cout << key_id_text(h->key_id) << "\n"; return 0; }
        if (const auto key = parse_key_file(std::string(bytes->begin(), bytes->end()))) { std::cout << key_id_text(key_id(*key)) << "\n"; return 0; }
        std::cerr << "TAS id: neither a key nor a sealed file\n";
        return 2;
    }
    return usage();
}
