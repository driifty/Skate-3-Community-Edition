#include "logger.h"

#include <Windows.h>

#include <iomanip>
#include <sstream>

namespace sce {

bool Logger::open(const std::filesystem::path& path) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    stream_.open(path, std::ios::app);
    return stream_.is_open();
}

void Logger::write(const std::string& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    SYSTEMTIME time{};
    GetLocalTime(&time);
    std::ostringstream line;
    line << std::setfill('0') << '[' << std::setw(4) << time.wYear << '-'
         << std::setw(2) << time.wMonth << '-' << std::setw(2) << time.wDay << ' '
         << std::setw(2) << time.wHour << ':' << std::setw(2) << time.wMinute << ':'
         << std::setw(2) << time.wSecond << "] " << message;
    if (stream_) {
        stream_ << line.str() << '\n';
        stream_.flush();
    }
    OutputDebugStringA((line.str() + "\n").c_str());
}

} // namespace sce
