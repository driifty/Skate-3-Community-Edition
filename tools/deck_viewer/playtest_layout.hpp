#pragma once
// ==== iso playtest ==== The playtest is one exe next to the player's game files (research/ISO_PLAYTEST.md). User, 2026-11-17:
// "the playtest should literally be just the iso file and pack all the dlls and shi into the exe have the root folder just have
// skate 3.exe", "i dont want a _internal file", "have a gamedata folder ... with the iso in and then in that folder also have a
// /DLC folder".
//
//   skate 3.exe            this program; the files the game cannot read from the ISO yet are packed onto its end (below)
//   config.ini             the testers' settings (playtest_config.hpp; written with the defaults when missing)
//   gamedata\<any>.iso     the player's Skate 3 disc image, read in place (assets::mount_container, nothing extracted)
//   gamedata\<TU package>  ==== xex reader ==== the Title Update 3 package as it comes off the console
//                          (TU_12K2276_000000C000000.00000000000O3) or a bare default.xexp (a package also in DLC\). The
//                          game maps the ISO's default.xex + this default.xexp itself (research/XEX_READER.md).
//   gamedata\DLC\<pkg>     the DLC packages as they come off the console (optional; each one found is mounted)
//   gamedata\profile\      made by the game: the save (SKATER.P) and the career progress
//   gamedata\input_configs RPCS3-style controller settings (F8 in the game opens the controller settings window)
//   gamedata\cache\        made by the game: the packed files (cache\files, the working folder), the retail cache, Vulkan caches
//   gamedata\last_run.log  this run's output, for bug reports
//
// Started without a map argument from a folder that has gamedata\ (a double-click), the exe does what launch.bat did: mounts
// the ISO and DLC, unpacks its packed files into gamedata\cache\files when they changed, works from there, writes the log,
// and starts the game with the playtest's arguments (University, the physical skater, the player's own files) plus any it was
// given. Anything else (a dev build in build\..., a test run with a map argument) runs exactly as before.
//
// The pack (written by tools/make_playtest.py, appended after the PE image, which Windows does not load):
//   [exe][file bytes ...][index text][trailer: "S3PLYPK1" + u64 index offset + u64 index size + u64 0]
//   index text: "S3PACK 1 <build id> <pack id>\n" then one "<offset> <size> <hash> <path>\n" per file ('/' separators,
//   offsets from the start of the exe, hash = BLAKE2b-64 of the bytes in hex: only compared, to skip unchanged files).
#include "skate3/assets/game_volume.hpp"
#include "skate3/game_files.hpp"
#include "skate3/io/long_path.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#endif

namespace playtest_layout {

namespace fs = std::filesystem;

struct PackEntry {
    std::uint64_t offset = 0, size = 0;
    std::string hash, path;
};
struct Pack {
    std::string build_id, pack_id;
    std::vector<PackEntry> files;
};

struct Layout {
    fs::path exe, root, gamedata, iso, dlc, title_update, config, profile, input_configs, cache, files, log;
    std::optional<Pack> pack;
    std::vector<std::string> notes; // what was found, for the log
};

inline fs::path executable_path() {
#ifdef _WIN32
    std::wstring buffer(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    buffer.resize(length);
    return fs::path(buffer);
#else
    return {};
#endif
}

// The pack on the end of `exe`, if it has one.
inline std::optional<Pack> read_pack(const fs::path& exe) {
    skate3::io::ifstream in(exe, std::ios::binary);
    if (!in) return std::nullopt;
    in.seekg(0, std::ios::end);
    const std::int64_t size = static_cast<std::int64_t>(in.tellg());
    if (size < 32) return std::nullopt;
    std::array<char, 32> trailer{};
    in.seekg(size - 32);
    in.read(trailer.data(), 32);
    if (!in || std::memcmp(trailer.data(), "S3PLYPK1", 8) != 0) return std::nullopt;
    std::uint64_t index_offset = 0, index_size = 0;
    std::memcpy(&index_offset, trailer.data() + 8, 8);
    std::memcpy(&index_size, trailer.data() + 16, 8);
    if (index_offset + index_size > static_cast<std::uint64_t>(size) - 32 || index_size > (64u << 20))
        throw std::runtime_error("the files packed into " + exe.filename().string() + " are damaged (bad index)");
    std::string text(static_cast<std::size_t>(index_size), '\0');
    in.seekg(static_cast<std::streamoff>(index_offset));
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    std::istringstream lines(text);
    Pack pack;
    std::string header, version;
    if (!(lines >> header >> version >> pack.build_id >> pack.pack_id) || header != "S3PACK" || version != "1")
        throw std::runtime_error("the files packed into " + exe.filename().string() + " are damaged (bad header)");
    std::string line;
    std::getline(lines, line);
    while (std::getline(lines, line)) {
        if (line.empty()) continue;
        std::istringstream fields(line);
        PackEntry e;
        if (!(fields >> e.offset >> e.size >> e.hash)) throw std::runtime_error("the packed file list is damaged");
        std::getline(fields >> std::ws, e.path);
        if (e.path.empty() || e.path.find("..") != std::string::npos || e.path.front() == '/' || e.path.find(':') != std::string::npos ||
            e.offset + e.size > index_offset)
            throw std::runtime_error("the packed file list is damaged (" + e.path + ")");
        pack.files.push_back(std::move(e));
    }
    return pack;
}

// The previous unpack's list ("<hash> <size> <path>" per file), path -> hash.
inline fs::path from_u8(const std::string& s) { return fs::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()), s.size())); }

inline std::map<std::string, std::string> read_manifest(const fs::path& manifest, std::string& pack_id) {
    std::map<std::string, std::string> out;
    skate3::io::ifstream in(manifest, std::ios::binary);
    std::string line;
    if (!std::getline(in, line)) return out;
    pack_id = line;
    while (std::getline(in, line)) {
        std::istringstream fields(line);
        std::string hash, size, path;
        if (fields >> hash >> size && std::getline(fields >> std::ws, path)) out[path] = hash;
    }
    return out;
}

// Unpacks the pack into layout.files where it changed: files of an earlier pack that are gone are removed, files the game
// wrote itself (not in any pack) are left alone. Returns how many files were written.
inline std::size_t sync_pack(const Layout& layout) {
    const Pack& pack = *layout.pack;
    const fs::path manifest = layout.cache / "files.manifest";
    std::string previous_id;
    const auto previous = read_manifest(manifest, previous_id);
    std::error_code ec;
    if (previous_id == pack.pack_id && skate3::io::is_directory(layout.files, ec)) return 0;
    skate3::io::create_directories(layout.files);
    skate3::io::ifstream in(layout.exe, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read " + layout.exe.string());
    std::vector<char> buffer(4 << 20);
    std::size_t written = 0;
    std::map<std::string, bool> now;
    for (const PackEntry& e : pack.files) {
        now[e.path] = true;
        const fs::path dest = layout.files / from_u8(e.path);
        const auto old = previous.find(e.path);
        if (old != previous.end() && old->second == e.hash && skate3::io::exists(dest, ec) && skate3::io::file_size(dest, ec) == e.size) continue;
        skate3::io::create_directories(dest.parent_path(), ec);
        fs::path part = dest;
        part += ".part";
        {
            skate3::io::ofstream out(part, std::ios::binary | std::ios::trunc);
            if (!out) throw std::runtime_error("cannot write " + dest.string() + " (is the game folder read-only?)");
            in.seekg(static_cast<std::streamoff>(e.offset));
            for (std::uint64_t left = e.size; left;) {
                const std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(left, buffer.size()));
                in.read(buffer.data(), static_cast<std::streamsize>(n));
                if (!in) throw std::runtime_error("the files packed into " + layout.exe.filename().string() + " are damaged");
                out.write(buffer.data(), static_cast<std::streamsize>(n));
                left -= n;
            }
            if (!out) throw std::runtime_error("cannot write " + dest.string() + " (is the disk full?)");
        }
        skate3::io::remove(dest, ec);
        skate3::io::rename(part, dest);
        ++written;
    }
    for (const auto& [path, hash] : previous)
        if (!now.count(path)) skate3::io::remove(layout.files / from_u8(path), ec);
    {
        skate3::io::ofstream out(manifest, std::ios::binary | std::ios::trunc);
        out << pack.pack_id << '\n';
        for (const PackEntry& e : pack.files) out << e.hash << ' ' << e.size << ' ' << e.path << '\n';
    }
    return written;
}

// The playtest layout when the exe should start as the playtest: a gamedata folder beside it and no map argument (the first
// argument is not a file / profile name: nothing, or only --flags). nullopt = run as before.
inline std::optional<Layout> detect(int argc, char** argv) {
    if (argc > 1 && argv[1][0] != '-') return std::nullopt;
    Layout l;
    l.exe = executable_path();
    if (l.exe.empty()) return std::nullopt;
    l.root = l.exe.parent_path();
    l.gamedata = l.root / "gamedata";
    std::error_code ec;
    if (!skate3::io::is_directory(l.gamedata, ec)) return std::nullopt;
    l.dlc = l.gamedata / "DLC";
    l.config = l.root / "config.ini";
    l.profile = l.gamedata / "profile";
    l.input_configs = l.gamedata / "input_configs";
    l.cache = l.gamedata / "cache";
    l.files = l.cache / "files";
    l.log = l.gamedata / "last_run.log";
    return l;
}

// The disc image in gamedata (an .iso first; any file that is a Skate 3 disc image otherwise).
inline fs::path find_iso(const fs::path& gamedata) {
    std::vector<fs::path> candidates;
    std::error_code ec;
    for (skate3::io::directory_iterator it(gamedata, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file()) candidates.push_back(it->path());
    std::stable_sort(candidates.begin(), candidates.end(), [](const fs::path& a, const fs::path& b) {
        auto iso = [](const fs::path& p) { auto e = p.extension().string(); for (auto& c : e) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return e == ".iso"; };
        return iso(a) && !iso(b);
    });
    for (const fs::path& p : candidates)
        if (skate3::assets::identify_container(p) == skate3::assets::ContainerKind::disc_image) return skate3::io::plain_path(p);
    return {};
}

// ==== xex reader ==== `p` as the Skate 3 title update: a bare default.xexp -> p; a Skate 3 title-update package (mounted
// here) -> <p>\default.xexp. "" for anything else.
inline fs::path title_update_xexp(const fs::path& p, std::vector<std::string>& notes) {
    auto name = p.filename().string();
    for (auto& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    std::error_code ec;
    if (name == "default.xexp") {
        if (!skate3::io::is_regular_file(p, ec)) return {};
        notes.push_back("title update " + p.filename().string());
        return p;
    }
    if (skate3::assets::identify_container(p) != skate3::assets::ContainerKind::package) return {};
    try {
        const auto m = skate3::assets::mount_container(p);
        if (m.content_type != 0xB0000 || m.title_id != 0x454108E6 || !skate3::io::is_regular_file(p / "default.xexp", ec)) return {};
        notes.push_back("title update " + m.display_name + " (" + p.filename().string() + ")");
        return p / "default.xexp";
    } catch (const std::exception& e) {
        notes.push_back("package " + p.filename().string() + " skipped: " + e.what());
        return {};
    }
}

// Mounts the game files and unpacks the pack; throws with a message for the player.
inline void prepare(Layout& l) {
    l.iso = find_iso(l.gamedata);
    if (l.iso.empty())
        throw std::runtime_error("No Skate 3 disc image in the gamedata folder.\n\nPut your Skate 3 (Xbox 360) ISO in\n" +
                                 l.gamedata.string() + "\nand start the game again.");
    const auto disc = skate3::assets::mount_container(l.iso);
    l.notes.push_back("disc image " + l.iso.filename().string() + " (" + std::to_string(disc.files) + " files)");
    std::error_code ec;
    if (!skate3::io::is_regular_file(l.iso / "data" / "big" / "db.big", ec))
        throw std::runtime_error(l.iso.filename().string() + " is an Xbox 360 disc image, but not Skate 3 (it has no data\\big\\db.big).");
    // ==== xex reader ==== the title update next to the ISO (where make_playtest.py puts it); one in DLC\ is taken below.
    for (skate3::io::directory_iterator it(l.gamedata, ec), end; !ec && it != end && l.title_update.empty(); it.increment(ec))
        if (it->is_regular_file()) l.title_update = title_update_xexp(skate3::io::plain_path(it->path()), l.notes);
    ec.clear();
    std::size_t packs = 0;
    if (skate3::io::is_directory(l.dlc, ec))
        for (skate3::io::directory_iterator it(l.dlc, ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file() && !it->is_directory()) continue;
            const fs::path p = skate3::io::plain_path(it->path());
            if (skate3::assets::identify_container(p) != skate3::assets::ContainerKind::package) continue;
            try {
                const auto m = skate3::assets::mount_container(p);
                if (m.content_type == 0xB0000) { // ==== xex reader ==== a title update, not DLC
                    if (l.title_update.empty()) l.title_update = title_update_xexp(p, l.notes);
                    continue;
                }
                ++packs;
                l.notes.push_back("DLC " + m.display_name + " (" + p.filename().string() + ")" +
                                  (m.title_id != 0x454108E6 ? " - not a Skate 3 package, ignored by the game" : ""));
            } catch (const std::exception& e) {
                l.notes.push_back("DLC " + p.filename().string() + " skipped: " + e.what());
            }
        }
    l.notes.push_back(std::to_string(packs) + " DLC package(s) in " + l.dlc.string());
    if (l.title_update.empty())
        throw std::runtime_error("No Skate 3 title update in the gamedata folder.\n\nPut your Title Update 3 package "
                                 "(TU_12K2276_000000C000000.00000000000O3) or its default.xexp in\n" + l.gamedata.string() +
                                 "\nnext to the ISO and start the game again.");
    skate3::game_files::set_disc(l.iso, l.dlc, l.title_update);
    skate3::io::create_directories(l.profile, ec);
    skate3::io::create_directories(l.input_configs, ec);
    skate3::io::create_directories(l.files, ec);
    l.pack = read_pack(l.exe);
    if (l.pack) {
        const std::size_t written = sync_pack(l);
        l.notes.push_back("packed files: " + std::to_string(l.pack->files.size()) + " (" + std::to_string(written) + " unpacked now)");
    } else {
        l.notes.push_back("no packed files on this exe (a dev build): the working folder has only what the game makes");
    }
    fs::current_path(l.files); // the packed files' private\..., work\... and the game's own local\... resolve here
}

// The game's own arguments for the playtest (what launch.bat passed), then the ones the exe was given.
inline std::vector<std::string> arguments(const Layout& l, int argc, char** argv) {
    // The game reads its arguments in the code page Windows gives a console program (as launch.bat passed them).
    const auto u8 = [](const fs::path& p) {
        try { return p.string(); } catch (const std::exception&) { const auto s = p.u8string(); return std::string(s.begin(), s.end()); }
    };
    std::vector<std::string> args{u8(l.exe), "retail", "University.skate", "--physical-skater",
                                  "--game-data", u8(l.iso / "data" / "big"),
                                  "--dlc-dir", u8(l.dlc),
                                  "--profile-dir", u8(l.profile),
                                  "--career-progress-save", u8(l.profile / "career-progress.s3host"),
                                  "--input-configs", u8(l.input_configs)};
    // config.ini next to the exe, unless the start names its own (a .TESTING BUILDS launcher passes the shared one).
    bool own_config = false;
    for (int i = 1; i < argc; ++i) own_config = own_config || std::string_view(argv[i]) == "--config";
    if (!own_config) { args.push_back("--config"); args.push_back(u8(l.config)); }
    if (l.pack && l.pack->build_id != "0") { args.push_back("--build-id"); args.push_back(l.pack->build_id); }
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
    return args;
}

// stdout / stderr -> gamedata\last_run.log (overwritten each run), unless the caller already redirected them.
inline void redirect_output(const Layout& l) {
#ifdef _WIN32
    const DWORD type = GetFileType(GetStdHandle(STD_OUTPUT_HANDLE));
    if (type == FILE_TYPE_DISK || type == FILE_TYPE_PIPE) return; // a test run that captures the output itself
    FILE* out = nullptr;
    if (_wfreopen_s(&out, skate3::io::long_path(l.log).c_str(), L"w", stdout) != 0 || !out) return;
    _dup2(_fileno(stdout), _fileno(stderr));
    std::setvbuf(stdout, nullptr, _IOLBF, 1 << 16);
    std::cout.clear();
    std::cerr.clear();
#endif
}

inline void message_box(const std::string& text, bool error) {
#ifdef _WIN32
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), n);
    MessageBoxW(nullptr, wide.c_str(), L"Skate 3", MB_OK | (error ? MB_ICONERROR : MB_ICONINFORMATION) | MB_SETFOREGROUND);
#else
    std::cerr << text << '\n';
#endif
}

// The graphics driver's Vulkan loader (linked delay-loaded in the playtest build, so a PC without it gets this message
// instead of Windows' missing-DLL box).
inline bool vulkan_available() {
#ifdef _WIN32
    if (HMODULE m = LoadLibraryW(L"vulkan-1.dll")) { FreeLibrary(m); return true; }
    return false;
#else
    return true;
#endif
}

} // namespace playtest_layout
