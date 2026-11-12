// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "skate3/assets/big_archive.hpp"
#include <memory>
#include <unordered_map>

namespace skate3::assets {
// Original frontend files, read from the user's BIG archives on demand. Parsers
// consume the original bytes; this class never extracts or converts game data.
class RetailFrontendFiles {
public:
    explicit RetailFrontendFiles(const std::filesystem::path& big_directory);
    bool contains(std::string_view path) const;
    std::vector<std::uint8_t> read(std::string_view path) const;
    std::pair<std::vector<std::uint8_t>,std::vector<std::uint8_t>> language(std::string_view name) const;
private:
    struct Entry {std::size_t archive, entry;};
    std::vector<std::unique_ptr<BigArchive>> archives_;
    std::unordered_map<std::string,Entry> entries_;
};
}
