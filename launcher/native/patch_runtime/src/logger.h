#pragma once

#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>

namespace sce {

class Logger {
public:
    bool open(const std::filesystem::path& path);
    void write(const std::string& message);

private:
    std::mutex mutex_;
    std::ofstream stream_;
};

} // namespace sce
