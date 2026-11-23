// SPDX-License-Identifier: GPL-3.0-only
// HOST (Community Edition): custom maps from .blend files (custom_map_world.hpp, research/CUSTOM_MAPS.md).
#include "skate3/viewer/custom_map_world.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/game_data.hpp"
#include "skate3/io/long_path.hpp"
#include "skate3/park_collision.hpp"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace fs = std::filesystem;

namespace skate3::viewer {
namespace data {
// tools/blender/skate3_map_tools/export_map.py, one string per line (viewer/cmake/embed_text.cmake writes this at build time).
extern const char* const custom_map_exporter_lines[];
extern const unsigned custom_map_exporter_line_count;
} // namespace data

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    return s;
}
std::uint64_t fnv1a(std::string_view text, std::uint64_t h = 1469598103934665603ull) {
    for (const unsigned char c : text) { h ^= c; h *= 1099511628211ull; }
    return h;
}
std::string hex(std::uint64_t v) {
    char text[17];
    std::snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(v));
    return text;
}
std::string read_text(const fs::path& p) {
    io::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}
// "5.2" of "Blender 5.2" as 5002 (so 4.10 sorts above 4.2); -1 for a folder that is not a Blender version.
int version_rank(const std::string& folder) {
    const auto at = folder.find_first_of("0123456789");
    if (lower(folder).rfind("blender", 0) != 0 || at == std::string::npos) return -1;
    char* end = nullptr;
    const long major = std::strtol(folder.c_str() + at, &end, 10);
    const long minor = end && *end == '.' ? std::strtol(end + 1, nullptr, 10) : 0;
    return static_cast<int>(major * 1000 + minor);
}
std::optional<fs::path> existing_exe(fs::path p) {
    std::error_code ec;
    if (p.empty()) return std::nullopt;
    if (io::is_directory(p, ec)) p /= "blender.exe";
    if (io::is_regular_file(p, ec)) return fs::absolute(p, ec);
    return std::nullopt;
}
std::string env(const char* name) {
    char* value = nullptr;
    std::size_t n = 0;
    std::string out;
    if (_dupenv_s(&value, &n, name) == 0 && value) out = value;
    std::free(value);
    return out;
}
// Runs a command line with no window, its output going to `log`. The exit code, or nullopt when it could not start or ran out of time.
std::optional<DWORD> run_hidden(std::wstring command, const fs::path& log, unsigned timeout_seconds, std::string& error) {
    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    const HANDLE out = CreateFileW(io::long_path(log).c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE) { error = "could not write " + log.string(); return std::nullopt; }
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = out;
    si.hStdError = out;
    si.hStdInput = nullptr;
    PROCESS_INFORMATION pi{};
    const BOOL started = CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(out);
    if (!started) { error = "Blender could not be started (Windows error " + std::to_string(GetLastError()) + ")"; return std::nullopt; }
    const DWORD waited = WaitForSingleObject(pi.hProcess, timeout_seconds * 1000u);
    std::optional<DWORD> code;
    if (waited == WAIT_OBJECT_0) {
        DWORD exit_code = 1;
        GetExitCodeProcess(pi.hProcess, &exit_code);
        code = exit_code;
    } else {
        TerminateProcess(pi.hProcess, 1);
        error = "Blender took longer than " + std::to_string(timeout_seconds / 60) + " minutes and was stopped";
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code;
}
std::wstring quoted(const fs::path& p) { return L"\"" + p.wstring() + L"\""; }

} // namespace

std::string custom_map_exporter_script() {
    std::string text;
    for (unsigned i = 0; i < data::custom_map_exporter_line_count; ++i) { text += data::custom_map_exporter_lines[i]; text += '\n'; }
    return text;
}

std::string custom_map_identity(const fs::path& blend) {
    std::error_code ec;
    const auto path = fs::absolute(blend, ec).lexically_normal();
    const auto size = io::file_size(path, ec);
    if (ec) return {};
    const auto time = io::last_write_time(path, ec);
    if (ec) return {};
    return "blend|" + lower(path.generic_string()) + "|" + std::to_string(size) + "|" + std::to_string(time.time_since_epoch().count());
}

std::optional<fs::path> find_blender(const fs::path& configured) {
    if (auto p = existing_exe(configured)) return p;
    if (auto p = existing_exe(env("SKATE3_BLENDER"))) return p;
    std::error_code ec;
    for (const char* root_var : {"ProgramW6432", "ProgramFiles"}) {
        const std::string root = env(root_var);
        if (root.empty()) continue;
        const fs::path foundation = fs::path(root) / "Blender Foundation";
        fs::path best;
        int best_rank = -1;
        for (io::directory_iterator it(foundation, ec), end; !ec && it != end; it.increment(ec)) {
            const int rank = version_rank(it->path().filename().string());
            if (rank > best_rank && io::is_regular_file(it->path() / "blender.exe", ec)) { best = it->path() / "blender.exe"; best_rank = rank; }
        }
        if (best_rank >= 0) return best;
    }
    wchar_t found[MAX_PATH * 4];
    if (SearchPathW(nullptr, L"blender.exe", nullptr, static_cast<DWORD>(std::size(found)), found, nullptr) > 0) return fs::path(found);
    for (const char* root_var : {"ProgramFiles(x86)", "ProgramW6432"})
        if (const std::string root = env(root_var); !root.empty())
            if (auto p = existing_exe(fs::path(root) / "Steam" / "steamapps" / "common" / "Blender" / "blender.exe")) return p;
    return std::nullopt;
}

namespace {
// The export of a .blend as it is saved now: the name carries everything the export depends on (the file as saved, the
// exporter, the file format).
fs::path cache_file(const fs::path& dir, const std::string& name, const std::string& identity) {
    const std::string key = hex(fnv1a(custom_map_exporter_script(), fnv1a(identity + "|v" + std::to_string(assets::custom_map::format_version))));
    return dir / (name + "-" + key + ".s3cm");
}
bool export_of(const std::string& file, const std::string& name) { // "<name>-<16 hex digits>.s3cm"
    return file.size() == name.size() + 1 + 16 + 5 && file.rfind(name + "-", 0) == 0 && file.ends_with(".s3cm");
}
} // namespace

namespace {
// The exports of a .blend in the cache: the current one first, then any other.
std::vector<fs::path> exports_of(const fs::path& blend_in, const fs::path& cache_dir) {
    std::error_code ec;
    const fs::path blend = fs::absolute(blend_in, ec).lexically_normal();
    const fs::path dir = fs::absolute(cache_dir, ec);
    const std::string name = blend.stem().string();
    std::vector<fs::path> out;
    if (const auto identity = custom_map_identity(blend); !identity.empty())
        if (const auto current = cache_file(dir, name, identity); io::is_regular_file(current, ec)) out.push_back(current);
    for (io::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        if (export_of(it->path().filename().string(), name) && std::find(out.begin(), out.end(), it->path()) == out.end()) out.push_back(it->path());
    return out;
}
} // namespace

std::optional<assets::custom_map::Texture> custom_map_picture(const fs::path& blend, const fs::path& cache_dir) {
    for (const auto& file : exports_of(blend, cache_dir))
        if (auto picture = assets::custom_map::load_picture(file)) return picture;
    return std::nullopt;
}

std::optional<assets::custom_map::File> custom_map_last_markers(const fs::path& blend, const fs::path& cache_dir) {
    for (const auto& file : exports_of(blend, cache_dir))
        try { return assets::custom_map::load(file, true); } catch (const std::exception&) {}
    return std::nullopt;
}

std::shared_ptr<const CustomMapWorld> load_custom_map(const fs::path& blend_in, const CustomMapSettings& settings) {
    const auto say = [&](const std::string& line) { if (settings.log) settings.log(line); };
    std::error_code ec;
    const fs::path blend = fs::absolute(blend_in, ec).lexically_normal();
    if (!io::is_regular_file(blend, ec)) throw CustomMapError("The map " + blend_in.filename().string() + " was not found.");
    auto world = std::make_shared<CustomMapWorld>();
    world->name = blend.stem().string();
    world->blend = blend;
    world->identity = custom_map_identity(blend);
    const std::string script = custom_map_exporter_script();
    const fs::path dir = fs::absolute(settings.cache_dir, ec);
    io::create_directories(dir, ec);
    world->cache = cache_file(dir, world->name, world->identity);
    const fs::path log = dir / (world->name + "-export.log");
    if (!io::is_regular_file(world->cache, ec)) {
        const auto blender = find_blender(settings.blender);
        if (!blender)
            throw CustomMapError("Blender was not found. Custom maps are read from their .blend files with Blender: install it from blender.org, or put "
                                 "the path to blender.exe in config.ini (blender = ...).");
        const fs::path script_file = dir / "export_map.py";
        if (read_text(script_file) != script) {
            io::ofstream out(script_file, std::ios::binary | std::ios::trunc);
            out.write(script.data(), static_cast<std::streamsize>(script.size()));
            if (!out) throw CustomMapError("The map exporter could not be written to " + script_file.string() + ".");
        }
        // older exports of this map (another save of the .blend, an older exporter) are of no use any more
        for (io::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            const auto name = it->path().filename().string();
            if (export_of(name, world->name)) io::remove(it->path(), ec);
        }
        say("CUSTOM_MAP exporting " + blend.string() + " with " + io::plain_path(*blender).string());
        const auto began = std::chrono::steady_clock::now();
        std::string error;
        const std::wstring command = quoted(*blender) + L" -b " + quoted(blend) + L" --python " + quoted(script_file) + L" -- " + quoted(world->cache);
        const auto code = run_hidden(command, log, settings.timeout_seconds, error);
        world->export_seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        world->exported = true;
        // The exporter's own lines (S3MAP ...) say what went wrong in words meant for the player.
        std::string reason, last;
        bool exporter_ran = false;
        {
            std::istringstream lines(read_text(log));
            for (std::string line; std::getline(lines, line);) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.rfind("S3MAP", 0) != 0) continue;
                exporter_ran = true;
                say("CUSTOM_MAP " + line);
                if (line.rfind("S3MAP ERROR: ", 0) == 0) reason += (reason.empty() ? "" : " ") + line.substr(13);
                if (line.rfind("S3MAP FAILED: ", 0) == 0) last = line.substr(14);
            }
        }
        if (!code) throw CustomMapError(error, log);
        if (*code != 0 || !io::is_regular_file(world->cache, ec)) {
            // Blender gives up before the exporter runs when it cannot read the file at all.
            if (reason.empty() && !exporter_ran) reason = "Blender could not open the file. It is damaged, or it was saved with a newer Blender than the one installed.";
            if (reason.empty()) reason = !last.empty() && last != "fix the errors above" ? last : "Blender stopped with code " + std::to_string(*code) + ".";
            throw CustomMapError("The map " + world->name + " could not be read from its .blend: " + reason + " (details: " + log.string() + ")", log);
        }
        say("CUSTOM_MAP exported in " + std::to_string(static_cast<int>(world->export_seconds * 1000.0)) + " ms -> " + world->cache.string());
    } else say("CUSTOM_MAP " + world->name + ": the cached export is current (" + world->cache.filename().string() + ")");
    try {
        world->file = assets::custom_map::load(world->cache);
    } catch (const std::exception& e) {
        io::remove(world->cache, ec); // a damaged cache: the next load exports again
        throw CustomMapError("The map " + world->name + " could not be loaded: " + e.what());
    }
    if (world->file.vertices.empty()) throw CustomMapError("The map " + world->name + " has nothing to draw.");
    if (world->file.collision.empty()) throw CustomMapError("The map " + world->name + " has nothing to skate on (no solid mesh).");
    return world;
}

std::vector<fs::path> find_custom_maps(const fs::path& dir) {
    std::vector<fs::path> out;
    std::error_code ec;
    const auto add = [&](const fs::path& p) { if (is_custom_map(p) && io::is_regular_file(p, ec)) out.push_back(io::plain_path(p)); }; // (no \\?\ prefix: Blender is given this path)
    for (io::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->is_directory(ec)) {
            if (lower(it->path().filename().string()) == "backup") continue;
            std::error_code inner;
            for (io::directory_iterator sub(it->path(), inner), sub_end; !inner && sub != sub_end; sub.increment(inner)) add(sub->path());
        } else add(it->path());
    }
    std::sort(out.begin(), out.end(), [](const fs::path& a, const fs::path& b) { return lower(a.stem().string()) < lower(b.stem().string()); });
    return out;
}

std::vector<std::array<std::int32_t, 18>> audio_surface_rows(const fs::path& db_big) {
    // the AudioSurfaceMap material table (viewer/src/grain_audio_assets.hpp reads the same rows for the wheels' sound)
    constexpr std::uint64_t kClass = 0xC1831BDB6CB1B1EAull, kCollection = 0xC489459A0C07D154ull, kField = 0x4CA607558B1CF440ull;
    std::vector<std::array<std::int32_t, 18>> out;
    try {
        const auto db = assets::shared_attrib_database(db_big);
        const auto* map = db->find_collection(kClass, kCollection);
        const auto field = map ? db->resolve_field(*map, kField) : std::nullopt;
        if (!field || !field->value || !field->value->array) return out;
        for (const auto row : field->value->array->items) {
            if (row.size() != 72) return {};
            std::array<std::int32_t, 18> words{};
            for (std::size_t i = 0; i < words.size(); ++i)
                words[i] = static_cast<std::int32_t>((std::uint32_t(row[i * 4]) << 24) | (std::uint32_t(row[i * 4 + 1]) << 16) | (std::uint32_t(row[i * 4 + 2]) << 8) | row[i * 4 + 3]);
            out.push_back(words);
        }
    } catch (const std::exception&) { return {}; }
    return out;
}

std::uint16_t custom_map_surface_word(std::string_view name, const std::vector<std::array<std::int32_t, 18>>& rows) {
    const auto& surface = assets::custom_map::surface(name);
    // the audio tag is the material row + 1 (seven bits; 0 = no material)
    std::uint32_t tag = 0;
    for (std::size_t row = 0; row < rows.size() && row < 126; ++row)
        if (rows[row][1] == surface.rolling) { tag = static_cast<std::uint32_t>(row) + 1; break; }
    return static_cast<std::uint16_t>((surface.physics << 7) | tag);
}

std::vector<Triangle> custom_map_collision(const CustomMapWorld& world, const fs::path& db_big, const std::function<void(const std::string&)>& log) {
    const auto say = [&](const std::string& line) { if (log) log(line); };
    const auto rows = audio_surface_rows(db_big);
    if (rows.empty()) say("CUSTOM_MAP the game's AudioSurfaceMap was not read from " + db_big.string() + ": surfaces have no sound");
    std::vector<std::uint16_t> words(world.file.materials.size());
    std::vector<std::size_t> used(world.file.materials.size());
    for (std::size_t m = 0; m < words.size(); ++m) words[m] = custom_map_surface_word(world.file.materials[m].surface, rows);
    std::vector<WorldBakeTriangle> in;
    in.reserve(world.file.collision.size());
    for (const auto& t : world.file.collision) {
        WorldBakeTriangle out;
        for (std::size_t k = 0; k < 3; ++k) out.points[k] = Vec3{t.points[k][0], t.points[k][1], t.points[k][2]};
        out.surface = (t.flags & 1u) ? static_cast<std::uint16_t>(6u << 7) : words[t.material]; // 1 = out of bounds: the respawn floor
        out.mesh = t.object;
        if (!(t.flags & 1u)) ++used[t.material];
        in.push_back(out);
    }
    ParkFuseStats stats;
    auto triangles = bake_world_collision(in, 0.02f, &stats);
    std::size_t out_of_bounds = 0;
    for (const auto& t : world.file.collision) out_of_bounds += t.flags & 1u;
    if (out_of_bounds) say("CUSTOM_MAP out of bounds: " + std::to_string(out_of_bounds) + " triangles of physics type 6 (touching them respawns the skater)");
    for (std::size_t m = 0; m < words.size(); ++m)
        if (used[m])
            say("CUSTOM_MAP surface " + world.file.materials[m].name + " = " + world.file.materials[m].surface + ": physics type " +
                std::to_string((words[m] >> 7) & 31) + ", audio tag " + std::to_string(words[m] & 127) + ", " + std::to_string(used[m]) + " triangles");
    say("CUSTOM_MAP collision: " + std::to_string(stats.triangles) + " triangles from " + std::to_string(in.size()) + " (" + std::to_string(stats.welded) +
        " vertices welded, " + std::to_string(stats.degenerate) + " degenerate, " + std::to_string(stats.coincident) + " coincident faces removed), edges " +
        std::to_string(stats.matched_edges) + " matched (" + std::to_string(stats.resting_edges) + " resting on a face) / " + std::to_string(stats.unmatched_edges) + " open");
    return triangles;
}

} // namespace skate3::viewer
