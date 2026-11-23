#pragma once

#include "logger.h"
#include "patch_parser.h"

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace sce {

class PatchEngine {
public:
    explicit PatchEngine(Logger& logger);
    bool apply_file(const std::filesystem::path& path);
    bool disable_all();

private:
    struct ResolvedWrite {
        std::uintptr_t address = 0;
        std::vector<std::uint8_t> enabled;
        std::vector<std::uint8_t> disabled;
        std::string source;
    };

    bool resolve(const PatchAddress& address, std::size_t size, std::uintptr_t& output, std::string& error) const;
    bool read(std::uintptr_t address, std::size_t size, std::vector<std::uint8_t>& output) const;
    bool write(std::uintptr_t address, const std::vector<std::uint8_t>& bytes, std::string& error) const;
    bool overlaps_existing(std::uintptr_t address, std::size_t size) const;

    Logger& logger_;
    std::mutex mutex_;
    std::vector<ResolvedWrite> applied_;
};

} // namespace sce
