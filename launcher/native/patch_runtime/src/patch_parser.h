#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace sce {

constexpr std::size_t kMaxPatchFileBytes = 1024 * 1024;
constexpr std::size_t kMaxWriteBytes = 4096;

struct PatchAddress {
    std::wstring module;
    std::uint64_t offset = 0;
};

struct Assertion {
    PatchAddress address;
    std::vector<std::uint8_t> expected;
    std::size_t line = 0;
};

struct PatchWrite {
    PatchAddress address;
    std::vector<std::uint8_t> bytes;
    std::size_t line = 0;
};

struct PatchSection {
    std::vector<Assertion> assertions;
    std::vector<PatchWrite> writes;
};

struct PatchScript {
    PatchSection enable;
    PatchSection disable;
};

struct ParseResult {
    bool ok = false;
    PatchScript script;
    std::string error;
};

ParseResult parse_patch_text(const std::string& text, const std::string& source);
ParseResult parse_patch_file(const std::filesystem::path& path);

} // namespace sce
