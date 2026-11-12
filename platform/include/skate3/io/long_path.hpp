#pragma once
// Opening files at any folder depth on Windows.
//
// Windows limits a path to MAX_PATH (260 characters) unless the path is an extended-length "\\?\" path, or the machine
// has the LongPathsEnabled registry switch AND the exe declares longPathAware in its manifest (the deck viewer and the
// controller config app do, tools/long_paths/long_path_aware.manifest; testers cannot be asked to change the registry). A playtest unzipped under
// Downloads\...\... puts its deepest files (the game data's DLC locator textures, the installation's animation graphs)
// over 260 characters, and the plain opens then fail without a message.
//
// skate3::io::long_path() turns any path (relative to the working directory, or absolute) into its absolute "\\?\" form,
// which Windows opens at any length (up to 32,767 characters). The stream types and filesystem functions below are
// drop-in replacements for the std ones that apply it at the open: callers keep their ordinary paths (and log them as
// before), only the call into Windows changes. On other platforms everything forwards unchanged.
//
// Rule for runtime code (checked by the long_paths_runtime_opens test, tools/long_paths_check.py): open, test and list
// files through skate3::io, and pass long_path(p).c_str() to Win32 file calls (CreateFileW, MoveFileExW, ...).
// research/LONG_PATHS.md has the details.
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace skate3::io {

namespace fs = std::filesystem;

// The absolute extended-length form of `path` ("\\?\C:\...", "\\?\UNC\server\share\..."), or `path` unchanged when it
// is empty, already a "\\?\" / "\\.\" device path, or cannot be made absolute. GetFullPathNameW (std::filesystem::
// absolute) resolves the working directory, "." / ".." and '/' separators first: a "\\?\" path is passed to the file
// system as written.
inline fs::path long_path(const fs::path& path) {
#ifdef _WIN32
    const std::wstring& text = path.native();
    if (text.empty()) return path;
    if (text.starts_with(L"\\\\?\\") || text.starts_with(L"\\\\.\\") || text.starts_with(L"\\??\\")) return path;
    std::error_code ec;
    const fs::path full = fs::absolute(path, ec);
    if (ec) return path;
    const std::wstring& f = full.native();
    if (f.size() >= 3 && f[1] == L':' && f[2] == L'\\') return fs::path(L"\\\\?\\" + f);
    if (f.starts_with(L"\\\\") && f.size() > 2 && f[2] != L'?' && f[2] != L'.') return fs::path(L"\\\\?\\UNC\\" + f.substr(2));
    return path;
#else
    return path;
#endif
}

// The ordinary form of a path long_path() made (the "\\?\" prefix removed), e.g. for a log line or for comparing a
// directory listing's entry with a plain path.
inline fs::path plain_path(const fs::path& path) {
#ifdef _WIN32
    const std::wstring& text = path.native();
    if (text.starts_with(L"\\\\?\\UNC\\")) return fs::path(L"\\\\" + text.substr(8));
    if (text.starts_with(L"\\\\?\\") && text.size() >= 6 && text[5] == L':') return fs::path(text.substr(4));
#endif
    return path;
}

// std::ifstream / std::ofstream / std::fstream that open long_path(p).
class ifstream : public std::ifstream {
public:
    ifstream() = default;
    explicit ifstream(const fs::path& p, std::ios_base::openmode mode = std::ios_base::in) : std::ifstream(long_path(p), mode) {}
    void open(const fs::path& p, std::ios_base::openmode mode = std::ios_base::in) { std::ifstream::open(long_path(p), mode); }
};
class ofstream : public std::ofstream {
public:
    ofstream() = default;
    explicit ofstream(const fs::path& p, std::ios_base::openmode mode = std::ios_base::out) : std::ofstream(long_path(p), mode) {}
    void open(const fs::path& p, std::ios_base::openmode mode = std::ios_base::out) { std::ofstream::open(long_path(p), mode); }
};
class fstream : public std::fstream {
public:
    fstream() = default;
    explicit fstream(const fs::path& p, std::ios_base::openmode mode = std::ios_base::in | std::ios_base::out) : std::fstream(long_path(p), mode) {}
    void open(const fs::path& p, std::ios_base::openmode mode = std::ios_base::in | std::ios_base::out) { std::fstream::open(long_path(p), mode); }
};

// Directory listings. The entries carry the "\\?\" form of the listed folder (so they open, list and stat at any
// depth); use plain_path(entry.path()) where the plain form matters.
class directory_iterator : public fs::directory_iterator {
public:
    directory_iterator() noexcept = default;
    directory_iterator(const fs::directory_iterator& other) : fs::directory_iterator(other) {}
    explicit directory_iterator(const fs::path& p) : fs::directory_iterator(long_path(p)) {}
    directory_iterator(const fs::path& p, fs::directory_options options) : fs::directory_iterator(long_path(p), options) {}
    directory_iterator(const fs::path& p, std::error_code& ec) : fs::directory_iterator(long_path(p), ec) {}
    directory_iterator(const fs::path& p, fs::directory_options options, std::error_code& ec) : fs::directory_iterator(long_path(p), options, ec) {}
};
class recursive_directory_iterator : public fs::recursive_directory_iterator {
public:
    recursive_directory_iterator() noexcept = default;
    recursive_directory_iterator(const fs::recursive_directory_iterator& other) : fs::recursive_directory_iterator(other) {}
    explicit recursive_directory_iterator(const fs::path& p) : fs::recursive_directory_iterator(long_path(p)) {}
    recursive_directory_iterator(const fs::path& p, fs::directory_options options) : fs::recursive_directory_iterator(long_path(p), options) {}
    recursive_directory_iterator(const fs::path& p, std::error_code& ec) : fs::recursive_directory_iterator(long_path(p), ec) {}
    recursive_directory_iterator(const fs::path& p, fs::directory_options options, std::error_code& ec) : fs::recursive_directory_iterator(long_path(p), options, ec) {}
};

// The std::filesystem operations that touch the disk, applied to long_path(p). The file_status overloads (no disk
// access) are forwarded so `exists(entry.status())` etc. keep working after the std:: -> skate3::io:: swap.
inline bool exists(fs::file_status s) noexcept { return fs::exists(s); }
inline bool exists(const fs::path& p) { return fs::exists(long_path(p)); }
inline bool exists(const fs::path& p, std::error_code& ec) { return fs::exists(long_path(p), ec); }
inline bool is_regular_file(fs::file_status s) noexcept { return fs::is_regular_file(s); }
inline bool is_regular_file(const fs::path& p) { return fs::is_regular_file(long_path(p)); }
inline bool is_regular_file(const fs::path& p, std::error_code& ec) { return fs::is_regular_file(long_path(p), ec); }
inline bool is_directory(fs::file_status s) noexcept { return fs::is_directory(s); }
inline bool is_directory(const fs::path& p) { return fs::is_directory(long_path(p)); }
inline bool is_directory(const fs::path& p, std::error_code& ec) { return fs::is_directory(long_path(p), ec); }
inline fs::file_status status(const fs::path& p) { return fs::status(long_path(p)); }
inline fs::file_status status(const fs::path& p, std::error_code& ec) { return fs::status(long_path(p), ec); }
inline std::uintmax_t file_size(const fs::path& p) { return fs::file_size(long_path(p)); }
inline std::uintmax_t file_size(const fs::path& p, std::error_code& ec) { return fs::file_size(long_path(p), ec); }
inline fs::file_time_type last_write_time(const fs::path& p) { return fs::last_write_time(long_path(p)); }
inline fs::file_time_type last_write_time(const fs::path& p, std::error_code& ec) { return fs::last_write_time(long_path(p), ec); }
inline void last_write_time(const fs::path& p, fs::file_time_type t) { fs::last_write_time(long_path(p), t); }
inline void last_write_time(const fs::path& p, fs::file_time_type t, std::error_code& ec) { fs::last_write_time(long_path(p), t, ec); }
inline bool create_directory(const fs::path& p) { return fs::create_directory(long_path(p)); }
inline bool create_directory(const fs::path& p, std::error_code& ec) { return fs::create_directory(long_path(p), ec); }
inline bool create_directories(const fs::path& p) { return fs::create_directories(long_path(p)); }
inline bool create_directories(const fs::path& p, std::error_code& ec) { return fs::create_directories(long_path(p), ec); }
inline bool remove(const fs::path& p) { return fs::remove(long_path(p)); }
inline bool remove(const fs::path& p, std::error_code& ec) { return fs::remove(long_path(p), ec); }
inline std::uintmax_t remove_all(const fs::path& p) { return fs::remove_all(long_path(p)); }
inline std::uintmax_t remove_all(const fs::path& p, std::error_code& ec) { return fs::remove_all(long_path(p), ec); }
inline void rename(const fs::path& from, const fs::path& to) { fs::rename(long_path(from), long_path(to)); }
inline void rename(const fs::path& from, const fs::path& to, std::error_code& ec) { fs::rename(long_path(from), long_path(to), ec); }
inline bool copy_file(const fs::path& from, const fs::path& to) { return fs::copy_file(long_path(from), long_path(to)); }
inline bool copy_file(const fs::path& from, const fs::path& to, std::error_code& ec) { return fs::copy_file(long_path(from), long_path(to), ec); }
inline bool copy_file(const fs::path& from, const fs::path& to, fs::copy_options options) { return fs::copy_file(long_path(from), long_path(to), options); }
inline bool copy_file(const fs::path& from, const fs::path& to, fs::copy_options options, std::error_code& ec) { return fs::copy_file(long_path(from), long_path(to), options, ec); }
inline bool equivalent(const fs::path& a, const fs::path& b) { return fs::equivalent(long_path(a), long_path(b)); }
inline bool equivalent(const fs::path& a, const fs::path& b, std::error_code& ec) { return fs::equivalent(long_path(a), long_path(b), ec); }

} // namespace skate3::io
