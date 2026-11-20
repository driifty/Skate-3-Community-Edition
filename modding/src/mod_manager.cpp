// SPDX-License-Identifier: GPL-3.0-only
// The mod system: discovery, sandboxed Lua states, the `game` API (docs/MODDING.md), zip install, Game Settings > Mods.
#include "skate3/modding/mod_manager.hpp"
#include "skate3/assets/apt_renderer.hpp"
#include "skate3/assets/host_graphics.hpp"
#include "skate3/assets/host_settings.hpp"
#include "skate3/assets/local_cas_graphics.hpp"
#include "skate3/assets/zlib_inflate.hpp"
#include "skate3/render/host_sky.hpp"
extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <utility>

namespace fs = std::filesystem;

namespace skate3::modding {
namespace {

constexpr long kBudget = 20000;                      // x 1000 instructions per call into a mod (20 million)
constexpr std::uint64_t kMaxZipBytes = 512ull << 20; // a mod's unpacked size
constexpr std::size_t kMaxZipEntries = 5000;
constexpr const char* kRegistryKey = "skate3.mod";

// UTF-8 strings <-> paths (std::filesystem::u8path is deprecated in C++20 and u8string() returns std::u8string).
fs::path from_utf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string to_utf8(const fs::path& p) { const auto u = p.u8string(); return std::string(u.begin(), u.end()); }
std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
bool valid_id(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    for (const char c : id)
        if (!(std::islower(static_cast<unsigned char>(c)) || std::isdigit(static_cast<unsigned char>(c)) || c == '-' || c == '_')) return false;
    return true;
}
std::string read_text(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}
// A relative path inside a mod (or its data folder): no root, no drive, no "..".
bool safe_relative(const std::string& rel) {
    if (rel.empty()) return true;
    const fs::path p = from_utf8(rel);
    if (p.has_root_name() || p.has_root_directory()) return false;
    for (const auto& part : p) if (part == "..") return false;
    return true;
}

// ---- mod.json: an object of string / number / boolean / null values (nested arrays and objects are skipped)
struct Json {
    const std::string& s;
    std::size_t i = 0;
    void ws() { while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i; }
    bool lit(const char* w) { const auto n = std::strlen(w); if (s.compare(i, n, w) == 0) { i += n; return true; } return false; }
    bool string(std::string& out) {
        if (i >= s.size() || s[i] != '"') return false;
        ++i;
        while (i < s.size() && s[i] != '"') {
            char c = s[i++];
            if (c == '\\' && i < s.size()) {
                const char e = s[i++];
                switch (e) {
                case 'n': c = '\n'; break;
                case 't': c = '\t'; break;
                case 'r': c = '\r'; break;
                case 'b': c = '\b'; break;
                case 'f': c = '\f'; break;
                case 'u': {
                    if (i + 4 > s.size()) return false;
                    const unsigned cp = static_cast<unsigned>(std::stoul(s.substr(i, 4), nullptr, 16));
                    i += 4;
                    if (cp < 0x80) out += static_cast<char>(cp);
                    else if (cp < 0x800) { out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
                    else { out += static_cast<char>(0xE0 | (cp >> 12)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
                    continue;
                }
                default: c = e; break;
                }
            }
            out += c;
        }
        if (i >= s.size()) return false;
        ++i;
        return true;
    }
    bool skip() { // any value
        ws();
        if (i >= s.size()) return false;
        if (s[i] == '"') { std::string t; return string(t); }
        if (s[i] == '{' || s[i] == '[') {
            const char open = s[i], close = open == '{' ? '}' : ']';
            int depth = 0;
            for (; i < s.size(); ++i) {
                if (s[i] == '"') { std::string t; if (!string(t)) return false; --i; continue; }
                if (s[i] == open) ++depth;
                else if (s[i] == close && --depth == 0) { ++i; return true; }
            }
            return false;
        }
        const auto start = i;
        while (i < s.size() && s[i] != ',' && s[i] != '}' && s[i] != ']' && !std::isspace(static_cast<unsigned char>(s[i]))) ++i;
        return i > start;
    }
    bool object(std::map<std::string, std::string>& out, std::string& error) {
        ws();
        if (i >= s.size() || s[i] != '{') { error = "mod.json is not a JSON object"; return false; }
        ++i;
        for (;;) {
            ws();
            if (i < s.size() && s[i] == '}') { ++i; return true; }
            std::string key, value;
            if (!string(key)) { error = "mod.json: expected a \"key\""; return false; }
            ws();
            if (i >= s.size() || s[i] != ':') { error = "mod.json: expected ':' after \"" + key + "\""; return false; }
            ++i;
            ws();
            if (i < s.size() && s[i] == '"') { if (!string(value)) { error = "mod.json: bad string for \"" + key + "\""; return false; } out[key] = value; }
            else if (lit("true")) out[key] = "true";
            else if (lit("false")) out[key] = "false";
            else if (lit("null")) {}
            else if (i < s.size() && (s[i] == '{' || s[i] == '[')) { if (!skip()) { error = "mod.json: bad value for \"" + key + "\""; return false; } }
            else {
                const auto start = i;
                while (i < s.size() && (std::isdigit(static_cast<unsigned char>(s[i])) || s[i] == '-' || s[i] == '+' || s[i] == '.' || s[i] == 'e' || s[i] == 'E')) ++i;
                if (i == start) { error = "mod.json: bad value for \"" + key + "\""; return false; }
                out[key] = s.substr(start, i - start);
            }
            ws();
            if (i < s.size() && s[i] == ',') { ++i; continue; }
            if (i < s.size() && s[i] == '}') { ++i; return true; }
            error = "mod.json: expected ',' or '}'";
            return false;
        }
    }
};
bool read_manifest(const std::string& text, ModInfo& info, std::string& error) {
    std::map<std::string, std::string> m;
    Json json{text};
    if (!json.object(m, error)) return false;
    info.id = m["id"];
    info.name = m.contains("name") ? m["name"] : info.id;
    info.version = m["version"];
    info.author = m["author"];
    info.description = m["description"];
    if (m.contains("main")) info.main = m["main"];
    try { info.api = m.contains("api") ? std::stoi(m["api"]) : 1; } catch (const std::exception&) { error = "mod.json: \"api\" is not a number"; return false; }
    if (!valid_id(info.id)) { error = "mod.json: \"id\" must be 1..64 lower-case letters, digits, '-' or '_'"; return false; }
    if (!safe_relative(info.main) || from_utf8(info.main).extension() != ".lua") { error = "mod.json: \"main\" must be a .lua file inside the mod"; return false; }
    return true;
}

// ---- zip (stored / deflate entries, the central directory)
struct ZipEntry { std::string name; std::uint16_t method = 0; std::uint32_t packed = 0, size = 0, local = 0; };
std::uint16_t u16(const std::vector<std::uint8_t>& d, std::size_t at) { return static_cast<std::uint16_t>(d[at] | (d[at + 1] << 8)); }
std::uint32_t u32(const std::vector<std::uint8_t>& d, std::size_t at) {
    return static_cast<std::uint32_t>(d[at]) | (static_cast<std::uint32_t>(d[at + 1]) << 8) | (static_cast<std::uint32_t>(d[at + 2]) << 16) |
           (static_cast<std::uint32_t>(d[at + 3]) << 24);
}
std::vector<ZipEntry> zip_entries(const std::vector<std::uint8_t>& d) {
    if (d.size() < 22) throw std::runtime_error("not a zip file");
    std::size_t eocd = std::string::npos;
    for (std::size_t k = d.size() - 22 + 1; k-- > 0 && d.size() - k <= 65557;)
        if (u32(d, k) == 0x06054b50u) { eocd = k; break; }
    if (eocd == std::string::npos) throw std::runtime_error("not a zip file (no end of central directory)");
    const std::size_t count = u16(d, eocd + 10);
    std::size_t at = u32(d, eocd + 16);
    if (count > kMaxZipEntries) throw std::runtime_error("the zip has too many files");
    std::vector<ZipEntry> out;
    for (std::size_t n = 0; n < count; ++n) {
        if (at + 46 > d.size() || u32(d, at) != 0x02014b50u) throw std::runtime_error("damaged zip (central directory)");
        ZipEntry e;
        if (u16(d, at + 8) & 1u) throw std::runtime_error("encrypted zips are not supported");
        e.method = u16(d, at + 10);
        e.packed = u32(d, at + 20);
        e.size = u32(d, at + 24);
        const std::size_t name_len = u16(d, at + 28), extra = u16(d, at + 30), comment = u16(d, at + 32);
        e.local = u32(d, at + 42);
        if (at + 46 + name_len > d.size()) throw std::runtime_error("damaged zip (name)");
        e.name.assign(reinterpret_cast<const char*>(&d[at + 46]), name_len);
        std::replace(e.name.begin(), e.name.end(), '\\', '/');
        out.push_back(std::move(e));
        at += 46 + name_len + extra + comment;
    }
    return out;
}
std::vector<std::uint8_t> zip_read(const std::vector<std::uint8_t>& d, const ZipEntry& e) {
    if (static_cast<std::size_t>(e.local) + 30 > d.size() || u32(d, e.local) != 0x04034b50u) throw std::runtime_error("damaged zip (" + e.name + ")");
    const std::size_t data = e.local + 30 + u16(d, e.local + 26) + u16(d, e.local + 28);
    if (data + e.packed > d.size()) throw std::runtime_error("damaged zip (" + e.name + ")");
    const std::span<const std::uint8_t> packed(&d[data], e.packed);
    if (e.method == 0) {
        if (e.packed != e.size) throw std::runtime_error("damaged zip (" + e.name + ")");
        return {packed.begin(), packed.end()};
    }
    if (e.method == 8) return assets::inflate_raw(packed, e.size);
    throw std::runtime_error(e.name + " uses an unsupported zip compression (save the zip with Deflate or Store)");
}

// ---- Lua: the instruction budget
thread_local long g_budget = 0;
void budget_hook(lua_State* L, lua_Debug*) {
    if (--g_budget <= 0) luaL_error(L, "the script ran too long (over %d million instructions in one call)", static_cast<int>(kBudget / 1000));
}

struct Button { const char* name; std::uint16_t bit; };
constexpr Button kButtons[] = {{"dpad_up", 0x0001}, {"dpad_down", 0x0002}, {"dpad_left", 0x0004}, {"dpad_right", 0x0008}, {"start", 0x0010},
                               {"back", 0x0020}, {"ls", 0x0040}, {"rs", 0x0080}, {"lb", 0x0100}, {"rb", 0x0200}, {"a", 0x1000},
                               {"b", 0x2000}, {"x", 0x4000}, {"y", 0x8000}};

} // namespace

// One running mod.
struct LoadedMod {
    ModManager::Impl* owner = nullptr;
    std::string id;
    fs::path folder, data_dir;
    lua_State* L = nullptr;
    std::map<std::string, std::vector<int>> handlers; // event -> registry refs
    std::map<std::string, std::string> storage;       // key -> "s:text" / "n:number" / "b:0|1"
    std::set<std::string> loaded_modules;
    bool touched_hud = false, touched_renderer = false, touched_cas = false, touched_camera = false, touched_mouse = false;
    bool touched_lamps = false; // game.renderer.set_lamps / set_lamp_cursor
    bool regular_board_catch_aim_required = false;
    bool failed = false;
    std::vector<assets::HostSettingsScreen> screens;  // game.settings.add_screen: shown under Game Settings > Mods > this mod
    std::vector<assets::HostSettingRow> control_rows; // game.settings.add_rows("controls")
};

struct ModManager::Impl {
    fs::path mods_dir, private_dir;
    ModHost host;
    std::vector<ModInfo> mods;
    std::vector<std::unique_ptr<LoadedMod>> loaded;
    std::vector<std::string> log;
    ModPad pad, previous_pad;
    std::set<std::string> dropped; // paths the game handed to mods (game.files.import / game.cas.import_logo accept only these)
    std::vector<std::pair<std::string, bool>> pending; // set_enabled requests, applied at the next frame
    std::set<std::string> tried; // mods load_all has already tried to start (a broken one is retried only when switched on again)
    bool dirty = false;          // a mod added a screen / rows: the registry is rebuilt at the next frame

    ModInfo* info(const std::string& id) {
        for (auto& m : mods) if (m.id == id) return &m;
        return nullptr;
    }
    LoadedMod* running(const std::string& id) {
        for (auto& m : loaded) if (m->id == id) return m.get();
        return nullptr;
    }
    void say(const std::string& s) { log.push_back(s); }

    // ---- choices
    fs::path choices_file() const { return private_dir / "mods.txt"; }
    std::set<std::string> switched_off() const {
        std::set<std::string> off;
        std::ifstream f(choices_file());
        for (std::string line; std::getline(f, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("off ", 0) == 0) off.insert(line.substr(4));
        }
        return off;
    }
    void save_choices() {
        std::error_code ec;
        fs::create_directories(private_dir, ec);
        std::ofstream f(choices_file());
        f << "# Mods switched off in Game Settings > Mods (one per line). Every other installed mod is on.\n";
        for (const auto& m : mods) if (!m.enabled) f << "off " << m.id << '\n';
    }

    // ---- discovery
    void discover() {
        const auto off = switched_off();
        std::vector<ModInfo> found;
        std::error_code ec;
        for (fs::directory_iterator it(mods_dir, ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_directory(ec)) continue;
            const auto folder = it->path();
            const std::string name = folder.filename().string();
            if (name.empty() || name[0] == '.') continue;
            ModInfo m;
            m.folder = folder;
            m.id = name;
            if (!fs::is_regular_file(folder / "mod.json", ec)) { m.error = "no mod.json"; m.enabled = false; found.push_back(m); continue; }
            std::string error;
            if (!read_manifest(read_text(folder / "mod.json"), m, error)) { m.id = name; m.error = error; m.enabled = false; }
            else if (m.id != name) { m.error = "mod.json \"id\" (" + m.id + ") does not match the folder name (" + name + ")"; m.id = name; m.enabled = false; }
            else if (m.api > api_version) { m.error = "needs a newer game (mod API " + std::to_string(m.api) + ", this game has " + std::to_string(api_version) + ")"; m.enabled = false; }
            else m.enabled = !off.contains(m.id);
            if (const auto* old = info(m.id)) m.loaded = old->loaded;
            found.push_back(m);
        }
        std::sort(found.begin(), found.end(), [](const ModInfo& a, const ModInfo& b) { return a.id < b.id; });
        mods = std::move(found);
    }

    // ---- loading
    bool call(LoadedMod& m, int args, int results, const std::string& what) {
        g_budget = kBudget;
        lua_sethook(m.L, budget_hook, LUA_MASKCOUNT, 1000);
        const int status = lua_pcall(m.L, args, results, 0);
        lua_sethook(m.L, nullptr, 0, 0);
        if (status == 0) return true;
        const char* message = lua_tostring(m.L, -1);
        say("MOD " + m.id + ": " + what + " failed: " + (message ? message : "error"));
        lua_pop(m.L, 1);
        m.failed = true;
        if (auto* i = info(m.id)) i->error = std::string(what) + ": " + (message ? message : "error");
        return false;
    }
    bool load(ModInfo& info);
    void unload(const std::string& id, bool reset_engine = true);
    void register_mods_screen(); // rebuilds assets::host_settings() from the mods (never call it from inside a row callback)
    std::string state(const ModInfo& m) const;
    void load_storage(LoadedMod& m);
    void save_storage(const LoadedMod& m);
};

namespace {
LoadedMod& mod_of(lua_State* L) {
    lua_getfield(L, LUA_REGISTRYINDEX, kRegistryKey);
    auto* m = static_cast<LoadedMod*>(lua_touserdata(L, -1));
    lua_pop(L, 1);
    return *m;
}
bool field_bool(lua_State* L, int table, const char* key, bool& out) {
    lua_getfield(L, table, key);
    const bool present = !lua_isnil(L, -1);
    if (present) out = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    return present;
}
bool field_number(lua_State* L, int table, const char* key, double& out) {
    lua_getfield(L, table, key);
    const bool present = lua_isnumber(L, -1) != 0;
    if (present) out = lua_tonumber(L, -1);
    lua_pop(L, 1);
    return present;
}
std::string field_string(lua_State* L, int table, const char* key) {
    lua_getfield(L, table, key);
    std::string out = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
    lua_pop(L, 1);
    return out;
}
// "data:sub/name" -> the mod's data folder, else relative to the mod folder. Empty on a path that leaves them.
fs::path resolve(LoadedMod& m, const std::string& where) {
    if (where.rfind("data:", 0) == 0) {
        const auto rel = where.substr(5);
        return safe_relative(rel) ? m.data_dir / from_utf8(rel) : fs::path{};
    }
    return safe_relative(where) ? m.folder / from_utf8(where) : fs::path{};
}
std::string args_text(lua_State* L, int from) {
    std::string out;
    for (int k = from; k <= lua_gettop(L); ++k) {
        if (k > from) out += ' ';
        if (lua_isstring(L, k)) out += lua_tostring(L, k);
        else if (lua_isboolean(L, k)) out += lua_toboolean(L, k) ? "true" : "false";
        else if (lua_isnil(L, k)) out += "nil";
        else out += luaL_typename(L, k);
    }
    return out;
}

// ---- game.*
int l_log(lua_State* L) { auto& m = mod_of(L); m.owner->say("MOD " + m.id + ": " + args_text(L, 1)); return 0; }

int l_storage_get(lua_State* L) {
    auto& m = mod_of(L);
    const std::string key = luaL_checkstring(L, 1);
    const auto it = m.storage.find(key);
    if (it == m.storage.end() || it->second.size() < 2) { lua_settop(L, 2); return 1; }
    const auto& v = it->second;
    if (v[0] == 's') lua_pushstring(L, v.c_str() + 2);
    else if (v[0] == 'n') lua_pushnumber(L, std::strtod(v.c_str() + 2, nullptr));
    else lua_pushboolean(L, v[2] == '1');
    return 1;
}
int l_storage_set(lua_State* L) {
    auto& m = mod_of(L);
    const std::string key = luaL_checkstring(L, 1);
    if (key.find_first_of("\t\n\r") != std::string::npos) return luaL_error(L, "storage keys cannot contain tabs or line breaks");
    if (lua_isnil(L, 2)) m.storage.erase(key);
    else if (lua_isboolean(L, 2)) m.storage[key] = std::string("b:") + (lua_toboolean(L, 2) ? "1" : "0");
    else if (lua_type(L, 2) == LUA_TNUMBER) { std::ostringstream o; o.precision(17); o << lua_tonumber(L, 2); m.storage[key] = "n:" + o.str(); }
    else if (lua_type(L, 2) == LUA_TSTRING) {
        std::string v = lua_tostring(L, 2);
        if (v.find_first_of("\n\r") != std::string::npos) return luaL_error(L, "stored strings cannot contain line breaks");
        m.storage[key] = "s:" + v;
    } else return luaL_error(L, "storage values are strings, numbers or booleans");
    m.owner->save_storage(m);
    return 0;
}

int l_files_list(lua_State* L) {
    auto& m = mod_of(L);
    const fs::path dir = resolve(m, luaL_optstring(L, 1, ""));
    std::set<std::string> exts;
    if (lua_istable(L, 2))
        for (int k = 1; ; ++k) { lua_rawgeti(L, 2, k); if (!lua_isstring(L, -1)) { lua_pop(L, 1); break; } exts.insert(lower(lua_tostring(L, -1))); lua_pop(L, 1); }
    std::vector<std::string> names;
    std::error_code ec;
    if (!dir.empty())
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const auto ext = lower(it->path().extension().string());
            if (!exts.empty() && !exts.contains(ext) && !exts.contains(ext.empty() ? ext : ext.substr(1))) continue;
            names.push_back(to_utf8(it->path().filename()));
        }
    std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) { return lower(a) < lower(b); });
    lua_createtable(L, static_cast<int>(names.size()), 0);
    for (std::size_t k = 0; k < names.size(); ++k) { lua_pushstring(L, names[k].c_str()); lua_rawseti(L, -2, static_cast<int>(k + 1)); }
    return 1;
}
int l_files_import(lua_State* L) {
    auto& m = mod_of(L);
    const std::string source = luaL_checkstring(L, 1);
    const std::string where = luaL_optstring(L, 2, "data:");
    if (!m.owner->dropped.contains(source)) { lua_pushnil(L); lua_pushstring(L, "only files dropped on the game window can be imported"); return 2; }
    if (where.rfind("data:", 0) != 0) { lua_pushnil(L); lua_pushstring(L, "imports go to the mod's data folder (\"data:...\")"); return 2; }
    const fs::path dir = resolve(m, where);
    if (dir.empty()) { lua_pushnil(L); lua_pushstring(L, "bad folder"); return 2; }
    const fs::path src = from_utf8(source);
    std::error_code ec;
    if (!fs::is_regular_file(src, ec) || fs::file_size(src, ec) > (1ull << 30)) { lua_pushnil(L); lua_pushstring(L, "not a file (or over 1 GiB)"); return 2; }
    fs::create_directories(dir, ec);
    std::string stem;
    for (const char c : to_utf8(src.stem())) stem += (std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '-' || c == '_' || c == '.' || c == '(' || c == ')' || static_cast<unsigned char>(c) >= 0x80) ? c : '_';
    if (stem.empty()) stem = "file";
    const std::string ext = lower(to_utf8(src.extension()));
    std::string name = stem + ext;
    for (int k = 2; fs::exists(dir / from_utf8(name), ec); ++k) {
        if (fs::file_size(dir / from_utf8(name), ec) == fs::file_size(src, ec) && read_text(dir / from_utf8(name)) == read_text(src)) break; // already there
        name = stem + " (" + std::to_string(k) + ")" + ext;
        if (k > 999) { lua_pushnil(L); lua_pushstring(L, "no free name"); return 2; }
    }
    if (!fs::exists(dir / from_utf8(name), ec)) fs::copy_file(src, dir / from_utf8(name), ec);
    if (ec) { lua_pushnil(L); lua_pushstring(L, ec.message().c_str()); return 2; }
    lua_pushstring(L, name.c_str());
    return 1;
}

int l_events_on(lua_State* L) {
    auto& m = mod_of(L);
    const std::string name = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    if (name != "frame" && name != "file_drop" && name != "unload") return luaL_error(L, "unknown event '%s' (frame, file_drop, unload)", name.c_str());
    lua_pushvalue(L, 2);
    m.handlers[name].push_back(luaL_ref(L, LUA_REGISTRYINDEX));
    return 0;
}

std::uint16_t button_bit(lua_State* L, int index) {
    const std::string name = lower(luaL_checkstring(L, index));
    for (const auto& b : kButtons) if (name == b.name) return b.bit;
    if (name == "lt" || name == "rt") return 0;
    luaL_error(L, "unknown button '%s'", name.c_str());
    return 0;
}
bool button_down(const ModPad& pad, lua_State* L, int index) {
    const std::string name = lower(luaL_checkstring(L, index));
    if (name == "lt") return pad.left_trigger > 30;
    if (name == "rt") return pad.right_trigger > 30;
    return (pad.buttons & button_bit(L, index)) != 0;
}
int l_input_down(lua_State* L) { lua_pushboolean(L, button_down(mod_of(L).owner->pad, L, 1)); return 1; }
int l_input_pressed(lua_State* L) {
    auto* o = mod_of(L).owner;
    lua_pushboolean(L, button_down(o->pad, L, 1) && !button_down(o->previous_pad, L, 1));
    return 1;
}
int l_input_trigger(lua_State* L) {
    auto* o = mod_of(L).owner;
    const std::string name = lower(luaL_checkstring(L, 1));
    if (name != "lt" && name != "rt") return luaL_error(L, "trigger is 'lt' or 'rt'");
    lua_pushnumber(L, (name == "lt" ? o->pad.left_trigger : o->pad.right_trigger) / 255.0);
    return 1;
}

int l_hud_set_colours(lua_State* L) {
    auto& m = mod_of(L);
    luaL_checktype(L, 1, LUA_TTABLE);
    assets::AptHudPalette p;
    double v = 0;
    p.text = field_number(L, 1, "text", v) ? static_cast<std::int64_t>(v) : -1;
    p.glow = field_number(L, 1, "glow", v) ? static_cast<std::int64_t>(v) : -1;
    p.glow_strength = field_number(L, 1, "glow_strength", v) ? static_cast<int>(v) : 10; // absent = the game's own strength
    assets::set_apt_hud_palette(p);
    m.touched_hud = true;
    return 0;
}

int l_renderer_set_lighting(lua_State* L) {
    auto& m = mod_of(L);
    luaL_checktype(L, 1, LUA_TTABLE);
    auto g = assets::host_graphics();
    field_bool(L, 1, "dynamic_lighting", g.dynamic_lighting);
    field_bool(L, 1, "dynamic_shadows", g.dynamic_shadows);
    field_bool(L, 1, "sky_lighting", g.sky_lighting);
    field_bool(L, 1, "live_reflections", g.live_reflections);
    lua_getfield(L, 1, "light_bloom"); // true / false (1 / 0) or a strength 0..2
    if (lua_isboolean(L, -1)) g.light_bloom = lua_toboolean(L, -1) ? 1.f : 0.f;
    else if (lua_type(L, -1) == LUA_TNUMBER) g.light_bloom = static_cast<float>(std::clamp(lua_tonumber(L, -1), 0.0, 2.0));
    lua_pop(L, 1);
    const auto pick = [&](const char* key, std::initializer_list<const char*> names, int& out) {
        lua_getfield(L, 1, key);
        if (lua_isstring(L, -1)) {
            const std::string v = lua_tostring(L, -1);
            int i = 0;
            for (const char* n : names) { if (v == n) { out = i; lua_pop(L, 1); return true; } ++i; }
            lua_pop(L, 1);
            return false;
        }
        lua_pop(L, 1);
        return true;
    };
    if (!pick("fog", {"off", "light", "medium", "heavy"}, g.fog)) return luaL_error(L, "fog must be \"off\", \"light\", \"medium\" or \"heavy\"");
    lua_getfield(L, 1, "street_lamps"); // "off" / "auto" / "on"
    if (lua_isstring(L, -1)) {
        const std::string mode = lua_tostring(L, -1);
        if (mode == "off") g.street_lamps = 0;
        else if (mode == "auto") g.street_lamps = 1;
        else if (mode == "on") g.street_lamps = 2;
        else { lua_pop(L, 1); return luaL_error(L, "street_lamps must be \"off\", \"auto\" or \"on\""); }
    }
    lua_pop(L, 1);
    double brightness = 0;
    if (field_number(L, 1, "lamp_brightness", brightness)) g.lamp_brightness = static_cast<float>(std::clamp(brightness, 0.0, 4.0));
    assets::set_host_graphics(g);
    m.touched_renderer = true;
    return 0;
}
int l_renderer_set_sky(lua_State* L) {
    auto& m = mod_of(L);
    luaL_checktype(L, 1, LUA_TTABLE);
    auto g = assets::host_graphics();
    const std::string file = field_string(L, 1, "file");
    if (!file.empty()) {
        const fs::path p = resolve(m, file);
        if (p.empty() || !assets::is_custom_sky_file(p)) return luaL_error(L, "set_sky: file must be an .hdr or .exr inside the mod or \"data:...\"");
        g.sky = to_utf8(p);
    }
    double v = 0;
    if (field_number(L, 1, "rotation", v)) g.sky_rotation = static_cast<int>(std::lround(v));
    if (field_number(L, 1, "brightness", v)) g.sky_brightness = std::clamp(static_cast<int>(std::lround(v)), -10, 4);
    assets::set_host_graphics(g);
    m.touched_renderer = true;
    return 0;
}
int l_renderer_clear_sky(lua_State* L) {
    auto& m = mod_of(L);
    auto g = assets::host_graphics();
    g.sky.clear();
    assets::set_host_graphics(g);
    m.touched_renderer = true;
    return 0;
}
int l_renderer_sky_status(lua_State* L) { lua_pushstring(L, assets::host_sky_status().c_str()); return 1; }

int l_camera_set_debug(lua_State* L) {
    auto& m = mod_of(L);
    auto g = assets::host_graphics();
    g.debug_camera = lua_toboolean(L, 1) != 0;
    assets::set_host_graphics(g);
    m.touched_camera = true;
    return 0;
}
int l_camera_toggle_debug(lua_State* L) { mod_of(L).touched_camera = true; assets::request_debug_camera_toggle(); return 0; }

int l_window_mouse_lock(lua_State* L) {
    auto& m = mod_of(L);
    auto g = assets::host_graphics();
    g.mouse_lock = lua_toboolean(L, 1) != 0;
    assets::set_host_graphics(g);
    m.touched_mouse = true;
    return 0;
}

int l_skater_require_regular_board_catch_aim(lua_State* L) {
    luaL_checktype(L, 1, LUA_TBOOLEAN);
    mod_of(L).regular_board_catch_aim_required = lua_toboolean(L, 1) != 0;
    return 0;
}

int l_cas_set_custom_logos(lua_State* L) {
    auto& m = mod_of(L);
    luaL_checktype(L, 1, LUA_TTABLE);
    bool on = assets::local_cas_graphics_enabled();
    field_bool(L, 1, "enabled", on);
    assets::set_local_cas_graphics_enabled(on);
    bool unlimited = false;
    if (field_bool(L, 1, "unlimited_scaling", unlimited)) assets::write_local_cas_unlimited_scaling(unlimited);
    m.touched_cas = true;
    return 0;
}
// ---- game.files.read / write
int l_files_read(lua_State* L) {
    auto& m = mod_of(L);
    const fs::path file = resolve(m, luaL_checkstring(L, 1));
    std::error_code ec;
    if (file.empty() || !fs::is_regular_file(file, ec)) { lua_pushnil(L); lua_pushstring(L, "no such file"); return 2; }
    if (fs::file_size(file, ec) > (4u << 20)) { lua_pushnil(L); lua_pushstring(L, "over 4 MiB"); return 2; }
    const std::string text = read_text(file);
    lua_pushlstring(L, text.data(), text.size());
    return 1;
}
int l_files_write(lua_State* L) {
    auto& m = mod_of(L);
    const std::string where = luaL_checkstring(L, 1);
    std::size_t n = 0;
    const char* text = luaL_checklstring(L, 2, &n);
    if (where.rfind("data:", 0) != 0) { lua_pushnil(L); lua_pushstring(L, "files are written to the mod's data folder (\"data:...\")"); return 2; }
    if (n > (4u << 20)) { lua_pushnil(L); lua_pushstring(L, "over 4 MiB"); return 2; }
    const fs::path file = resolve(m, where);
    if (file.empty() || where.size() <= 5) { lua_pushnil(L); lua_pushstring(L, "bad path"); return 2; }
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(text, static_cast<std::streamsize>(n));
    if (!out) { lua_pushnil(L); lua_pushstring(L, "could not write"); return 2; }
    lua_pushboolean(L, 1);
    return 1;
}

// ---- game.world / game.camera.view / lamps
int l_world_district(lua_State* L) {
    const auto lamps = render::host_detected_lamps();
    lua_pushstring(L, lamps ? lamps->district.c_str() : "");
    return 1;
}
int l_world_raycast(lua_State* L) {
    auto& h = mod_of(L).owner->host;
    std::array<float, 3> o{}, d{};
    for (int k = 0; k < 3; ++k) { o[k] = static_cast<float>(luaL_checknumber(L, k + 1)); d[k] = static_cast<float>(luaL_checknumber(L, k + 4)); }
    const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    const float max = static_cast<float>(luaL_optnumber(L, 7, 100.0));
    if (!h.raycast || len < 1e-6f || !(max > 0.f)) { lua_pushnil(L); return 1; }
    for (float& c : d) c /= len;
    const auto hit = h.raycast(o, d, std::min(max, 1000.f));
    if (!hit) { lua_pushnil(L); return 1; }
    for (const float v : *hit) lua_pushnumber(L, v);
    return 6;
}
int l_camera_debug_active(lua_State* L) { lua_pushboolean(L, assets::debug_camera_active()); return 1; }
int l_camera_view(lua_State* L) {
    auto& h = mod_of(L).owner->host;
    const auto v = h.camera_view ? h.camera_view() : std::nullopt;
    if (!v) { lua_pushnil(L); return 1; }
    for (const float c : *v) lua_pushnumber(L, c);
    return 6;
}
// The lamp heads in use ("active", the default) or found by the game ("detected"): a list of {x, y, z}.
int l_renderer_lamps(lua_State* L) {
    const std::string which = luaL_optstring(L, 1, "active");
    const auto lamps = which == "detected" ? render::host_detected_lamps() : render::host_lamps();
    const std::size_t n = lamps ? lamps->heads.size() : 0;
    lua_createtable(L, static_cast<int>(n), 0);
    for (std::size_t i = 0; i < n; ++i) { // {x, y, z} or, sized, {x, y, z, size}
        const float size = i < lamps->head_sizes.size() ? lamps->head_sizes[i] : 1.f;
        lua_createtable(L, 4, 0);
        for (int k = 0; k < 3; ++k) { lua_pushnumber(L, lamps->heads[i][static_cast<std::size_t>(k)]); lua_rawseti(L, -2, k + 1); }
        if (size != 1.f) { lua_pushnumber(L, size); lua_rawseti(L, -2, 4); }
        lua_rawseti(L, -2, static_cast<int>(i + 1));
    }
    const std::size_t spots = lamps ? lamps->spots.size() : 0; // then the spotlights: {x, y, z, dx, dy, dz} or {..., size}
    for (std::size_t i = 0; i < spots; ++i) {
        lua_createtable(L, 7, 0);
        for (int k = 0; k < 6; ++k) { lua_pushnumber(L, lamps->spots[i][static_cast<std::size_t>(k)]); lua_rawseti(L, -2, k + 1); }
        if (lamps->spots[i][6] != 1.f) { lua_pushnumber(L, lamps->spots[i][6]); lua_rawseti(L, -2, 7); }
        lua_rawseti(L, -2, static_cast<int>(n + i + 1));
    }
    return 1;
}
// Replaces this district's lamps with a list of {x, y, z} light positions (nil: back to the detected ones).
int l_renderer_set_lamps(lua_State* L) {
    auto& m = mod_of(L);
    m.touched_lamps = true;
    if (lua_isnoneornil(L, 1)) { render::set_host_lamp_override(nullptr); return 0; }
    luaL_checktype(L, 1, LUA_TTABLE);
    const auto detected = render::host_detected_lamps();
    auto lamps = std::make_shared<render::HostLamps>();
    lamps->district = detected ? detected->district : std::string();
    const std::size_t n = lua_objlen(L, 1);
    if (n > 20000) return luaL_error(L, "set_lamps: at most 20000 lamps");
    for (std::size_t i = 1; i <= n; ++i) {
        lua_rawgeti(L, 1, static_cast<int>(i));
        if (!lua_istable(L, -1)) return luaL_error(L, "set_lamps: entry %d is not {x, y, z [, size]} or {x, y, z, dx, dy, dz [, size]}", static_cast<int>(i));
        // 3 / 4 numbers: a lamp [and its size]; 6 / 7: a spotlight shining along (dx, dy, dz) [and its size]
        const std::size_t count = std::min<std::size_t>(lua_objlen(L, -1), 7);
        if (count != 3 && count != 4 && count != 6 && count != 7)
            return luaL_error(L, "set_lamps: entry %d is not {x, y, z [, size]} or {x, y, z, dx, dy, dz [, size]}", static_cast<int>(i));
        std::array<float, 7> p{};
        for (std::size_t k = 0; k < count; ++k) {
            lua_rawgeti(L, -1, static_cast<int>(k + 1));
            if (lua_type(L, -1) != LUA_TNUMBER) return luaL_error(L, "set_lamps: entry %d holds a non-number", static_cast<int>(i));
            p[k] = static_cast<float>(lua_tonumber(L, -1));
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        const bool spot = count >= 6;
        const float size = std::clamp(count == 4 ? p[3] : count == 7 ? p[6] : 1.f, 0.1f, 4.f);
        if (spot) {
            const float len = std::sqrt(p[3] * p[3] + p[4] * p[4] + p[5] * p[5]);
            if (len < 1e-6f) return luaL_error(L, "set_lamps: spotlight %d has no direction", static_cast<int>(i));
            for (std::size_t k = 3; k < 6; ++k) p[k] /= len;
            p[6] = size;
            lamps->spots.push_back(p);
        } else { lamps->heads.push_back({p[0], p[1], p[2]}); lamps->head_sizes.push_back(size); }
    }
    lamps->lights = render::group_lamp_heads(lamps->heads, lamps->head_sizes, &lamps->light_sizes);
    render::set_host_lamp_override(std::move(lamps));
    return 0;
}
// A lamp editor's cursor: a dim light at (x, y, z); no arguments hide it.
int l_renderer_set_lamp_cursor(lua_State* L) {
    auto& m = mod_of(L);
    m.touched_lamps = true;
    if (lua_isnoneornil(L, 1)) { render::set_host_lamp_cursor(std::nullopt); return 0; }
    render::set_host_lamp_cursor(std::array<float, 4>{static_cast<float>(luaL_checknumber(L, 1)), static_cast<float>(luaL_checknumber(L, 2)),
                                                      static_cast<float>(luaL_checknumber(L, 3)),
                                                      std::clamp(static_cast<float>(luaL_optnumber(L, 4, 1.0)), 0.1f, 4.f)});
    return 0;
}

int l_cas_is_open(lua_State* L) { auto& h = mod_of(L).owner->host; lua_pushboolean(L, h.cas_open && h.cas_open()); return 1; }
int l_cas_import_logo(lua_State* L) {
    auto& m = mod_of(L);
    const std::string path = luaL_checkstring(L, 1);
    if (!m.owner->dropped.contains(path)) return luaL_error(L, "import_logo: only files dropped on the game window");
    auto& h = m.owner->host;
    lua_pushboolean(L, h.cas_import_logo && h.cas_import_logo(from_utf8(path)));
    return 1;
}

// ---- settings rows: Lua tables -> assets::HostSettingRow
struct RowRefs { int get = LUA_NOREF, set = LUA_NOREF, values = LUA_NOREF; std::string type; double min = 0, max = 10, step = 0; };
// Pushes the row's values table (calling `values` when it is a function); false (nothing pushed) on error.
bool push_values(LoadedMod& m, const RowRefs& r) {
    lua_rawgeti(m.L, LUA_REGISTRYINDEX, r.values);
    if (lua_isfunction(m.L, -1) && !m.owner->call(m, 0, 1, "a settings row's values")) return false;
    if (!lua_istable(m.L, -1)) { lua_pop(m.L, 1); return false; }
    return true;
}
// Calls get(); leaves its result on the stack (nil on error).
void push_get(LoadedMod& m, const RowRefs& r) {
    lua_rawgeti(m.L, LUA_REGISTRYINDEX, r.get);
    if (!m.owner->call(m, 0, 1, "a settings row's get")) lua_pushnil(m.L);
}
void call_set(LoadedMod& m, const RowRefs& r, int pushed_args) {
    lua_rawgeti(m.L, LUA_REGISTRYINDEX, r.set);
    lua_insert(m.L, -1 - pushed_args);
    m.owner->call(m, pushed_args, 0, "a settings row's set");
}
assets::HostSettingRow make_row(LoadedMod& m, lua_State* L, int index) {
    luaL_checktype(L, index, LUA_TTABLE);
    auto refs = std::make_shared<RowRefs>();
    assets::HostSettingRow row;
    row.title = field_string(L, index, "title");
    refs->type = field_string(L, index, "type");
    if (refs->type.empty()) refs->type = "selector";
    if (refs->type == "submenu") { // opens another screen of this mod (add_screen id = `screen`) as its own page
        const std::string target = field_string(L, index, "screen");
        if (target.empty()) luaL_error(L, "submenu row '%s' needs screen = \"<id of one of your screens>\"", row.title.c_str());
        row.opens = "core:mods/" + m.id + "." + target;
        return row;
    }
    if (refs->type != "selector" && refs->type != "slider" && refs->type != "toggle")
        luaL_error(L, "row '%s': type is selector, slider, toggle or submenu", row.title.c_str());
    lua_getfield(L, index, "get");
    if (!lua_isfunction(L, -1)) luaL_error(L, "row '%s' needs get = function", row.title.c_str());
    refs->get = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_getfield(L, index, "set");
    if (!lua_isfunction(L, -1)) luaL_error(L, "row '%s' needs set = function", row.title.c_str());
    refs->set = luaL_ref(L, LUA_REGISTRYINDEX);
    if (refs->type == "selector") {
        lua_getfield(L, index, "values");
        if (!lua_istable(L, -1) && !lua_isfunction(L, -1)) luaL_error(L, "selector row '%s' needs values = {...} or a function", row.title.c_str());
        refs->values = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    field_number(L, index, "min", refs->min);
    field_number(L, index, "max", refs->max);
    if (refs->max <= refs->min) refs->max = refs->min + 10;
    field_number(L, index, "step", refs->step);
    if (refs->step <= 0) refs->step = (refs->max - refs->min) / 10.0;
    LoadedMod* mod = &m;
    row.slider = refs->type == "slider";
    row.text = [mod, refs]() -> std::string {
        lua_State* l = mod->L;
        const int top = lua_gettop(l);
        std::string out;
        if (refs->type == "toggle") { push_get(*mod, *refs); out = lua_toboolean(l, -1) ? "On" : "Off"; }
        else if (refs->type == "selector" && push_values(*mod, *refs)) {
            push_get(*mod, *refs);
            const int i = lua_isnumber(l, -1) ? static_cast<int>(lua_tonumber(l, -1)) : 1;
            lua_rawgeti(l, -2, i);
            out = lua_isstring(l, -1) ? lua_tostring(l, -1) : "";
        }
        lua_settop(l, top);
        return out;
    };
    row.number = [mod, refs]() -> int {
        lua_State* l = mod->L;
        const int top = lua_gettop(l);
        push_get(*mod, *refs);
        const double v = lua_isnumber(l, -1) ? lua_tonumber(l, -1) : refs->min;
        lua_settop(l, top);
        return static_cast<int>(std::lround((v - refs->min) / (refs->max - refs->min) * 10.0));
    };
    row.change = [mod, refs](int direction) {
        lua_State* l = mod->L;
        const int top = lua_gettop(l);
        if (refs->type == "toggle") {
            push_get(*mod, *refs);
            const bool on = lua_toboolean(l, -1) != 0;
            lua_settop(l, top);
            lua_pushboolean(l, !on);
            call_set(*mod, *refs, 1);
        } else if (refs->type == "slider") {
            push_get(*mod, *refs);
            const double v = lua_isnumber(l, -1) ? lua_tonumber(l, -1) : refs->min;
            lua_settop(l, top);
            lua_pushnumber(l, std::clamp(v + refs->step * direction, refs->min, refs->max));
            call_set(*mod, *refs, 1);
        } else if (push_values(*mod, *refs)) {
            const int n = static_cast<int>(lua_objlen(l, -1));
            push_get(*mod, *refs);
            const int i = lua_isnumber(l, -1) ? static_cast<int>(lua_tonumber(l, -1)) : 1;
            lua_settop(l, top);
            if (n > 0) {
                lua_pushnumber(l, ((i - 1 + direction) % n + n) % n + 1);
                call_set(*mod, *refs, 1);
            }
        }
        lua_settop(l, top);
    };
    return row;
}
std::vector<assets::HostSettingRow> make_rows(LoadedMod& m, lua_State* L, int index) {
    luaL_checktype(L, index, LUA_TTABLE);
    std::vector<assets::HostSettingRow> rows;
    for (int k = 1; ; ++k) {
        lua_rawgeti(L, index, k);
        if (lua_isnil(L, -1)) { lua_pop(L, 1); break; }
        rows.push_back(make_row(m, L, lua_gettop(L)));
        lua_pop(L, 1);
    }
    return rows;
}
int l_settings_add_screen(lua_State* L) {
    auto& m = mod_of(L);
    luaL_checktype(L, 1, LUA_TTABLE);
    assets::HostSettingsScreen screen;
    screen.owner = m.id;
    screen.id = field_string(L, 1, "id");
    screen.title = field_string(L, 1, "title");
    if (screen.title.empty()) return luaL_error(L, "add_screen needs a title");
    lua_getfield(L, 1, "rows");
    screen.rows = make_rows(m, L, lua_gettop(L));
    lua_pop(L, 1);
    if (screen.rows.size() > 90) return luaL_error(L, "a screen holds at most 90 rows");
    const auto same = std::find_if(m.screens.begin(), m.screens.end(), [&](const auto& s) { return s.id == screen.id; });
    if (same != m.screens.end()) *same = std::move(screen);
    else m.screens.push_back(std::move(screen));
    m.owner->dirty = true;
    return 0;
}
int l_settings_add_rows(lua_State* L) {
    auto& m = mod_of(L);
    const std::string where = luaL_checkstring(L, 1);
    if (where != "controls") return luaL_error(L, "add_rows: the only place is \"controls\" (Control Settings)");
    for (auto& row : make_rows(m, L, 2)) m.control_rows.push_back(std::move(row));
    m.owner->dirty = true;
    return 0;
}

// require "name": mods/<id>/name.lua (dots are folders), once.
int l_require(lua_State* L) {
    auto& m = mod_of(L);
    std::string name = luaL_checkstring(L, 1);
    std::replace(name.begin(), name.end(), '.', '/');
    if (!safe_relative(name + ".lua")) return luaL_error(L, "require: bad module name");
    lua_getfield(L, LUA_REGISTRYINDEX, "skate3.modules");
    lua_getfield(L, -1, name.c_str());
    if (!lua_isnil(L, -1)) return 1;
    lua_pop(L, 1);
    const fs::path file = m.folder / from_utf8(name + ".lua");
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) return luaL_error(L, "require: no %s.lua in the mod", name.c_str());
    const std::string code = read_text(file);
    if (luaL_loadbuffer(L, code.data(), code.size(), ("@" + m.id + "/" + name + ".lua").c_str())) return lua_error(L);
    lua_call(L, 0, 1);
    if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_pushboolean(L, 1); }
    lua_pushvalue(L, -1);
    lua_setfield(L, -3, name.c_str());
    return 1;
}
int l_os_time(lua_State* L) { lua_pushnumber(L, static_cast<lua_Number>(std::time(nullptr))); return 1; }
int l_os_clock(lua_State* L) { lua_pushnumber(L, static_cast<lua_Number>(std::clock()) / CLOCKS_PER_SEC); return 1; }

void set_functions(lua_State* L, const char* table, std::initializer_list<std::pair<const char*, lua_CFunction>> fns) {
    lua_newtable(L);
    for (const auto& [name, fn] : fns) { lua_pushcfunction(L, fn); lua_setfield(L, -2, name); }
    lua_setfield(L, -2, table);
}
} // namespace

void ModManager::Impl::load_storage(LoadedMod& m) {
    std::ifstream f(m.data_dir / "storage.txt");
    for (std::string line; std::getline(f, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto tab = line.find('\t');
        if (tab == std::string::npos || line.size() < tab + 3) continue;
        m.storage[line.substr(0, tab)] = line.substr(tab + 1);
    }
}
void ModManager::Impl::save_storage(const LoadedMod& m) {
    std::error_code ec;
    fs::create_directories(m.data_dir, ec);
    std::ofstream f(m.data_dir / "storage.txt");
    for (const auto& [k, v] : m.storage) f << k << '\t' << v << '\n';
}

bool ModManager::Impl::load(ModInfo& info) {
    if (running(info.id)) return true;
    info.error.clear();
    auto m = std::make_unique<LoadedMod>();
    m->owner = this;
    m->id = info.id;
    m->folder = info.folder;
    m->data_dir = private_dir / "mod-data" / info.id;
    load_storage(*m);
    lua_State* L = luaL_newstate();
    if (!L) { info.error = "out of memory"; return false; }
    m->L = L;
    // Sandbox: base (without dofile / loadfile), table, string, math; a small os; our require.
    for (const auto& [name, open] : {std::pair<const char*, lua_CFunction>{"", luaopen_base}, {LUA_TABLIBNAME, luaopen_table},
                                     {LUA_STRLIBNAME, luaopen_string}, {LUA_MATHLIBNAME, luaopen_math}}) {
        lua_pushcfunction(L, open);
        lua_pushstring(L, name);
        lua_call(L, 1, 0);
    }
    for (const char* banned : {"dofile", "loadfile", "module", "require", "getfenv", "setfenv", "newproxy", "gcinfo"}) {
        lua_pushnil(L);
        lua_setglobal(L, banned);
    }
    lua_newtable(L);
    lua_pushcfunction(L, l_os_time); lua_setfield(L, -2, "time");
    lua_pushcfunction(L, l_os_clock); lua_setfield(L, -2, "clock");
    lua_setglobal(L, "os");
    lua_pushlightuserdata(L, m.get());
    lua_setfield(L, LUA_REGISTRYINDEX, kRegistryKey);
    lua_newtable(L);
    lua_setfield(L, LUA_REGISTRYINDEX, "skate3.modules");
    lua_pushcfunction(L, l_require);
    lua_setglobal(L, "require");
    lua_pushcfunction(L, l_log);
    lua_setglobal(L, "print");

    lua_newtable(L); // game
    lua_pushcfunction(L, l_log); lua_setfield(L, -2, "log");
    lua_pushnumber(L, api_version); lua_setfield(L, -2, "api_version");
    lua_newtable(L);
    lua_pushstring(L, info.id.c_str()); lua_setfield(L, -2, "id");
    lua_pushstring(L, info.name.c_str()); lua_setfield(L, -2, "name");
    lua_pushstring(L, info.version.c_str()); lua_setfield(L, -2, "version");
    lua_pushstring(L, to_utf8(info.folder).c_str()); lua_setfield(L, -2, "path");
    lua_pushstring(L, to_utf8(m->data_dir).c_str()); lua_setfield(L, -2, "data_path");
    lua_setfield(L, -2, "mod");
    set_functions(L, "storage", {{"get", l_storage_get}, {"set", l_storage_set}});
    set_functions(L, "files", {{"list", l_files_list}, {"import", l_files_import}, {"read", l_files_read}, {"write", l_files_write}});
    set_functions(L, "world", {{"district", l_world_district}, {"raycast", l_world_raycast}});
    set_functions(L, "events", {{"on", l_events_on}});
    set_functions(L, "input", {{"pad_down", l_input_down}, {"pad_pressed", l_input_pressed}, {"trigger", l_input_trigger}});
    set_functions(L, "settings", {{"add_screen", l_settings_add_screen}, {"add_rows", l_settings_add_rows}});
    set_functions(L, "hud", {{"set_colours", l_hud_set_colours}});
    set_functions(L, "skater", {{"require_regular_board_catch_aim", l_skater_require_regular_board_catch_aim}});
    set_functions(L, "renderer", {{"set_lighting", l_renderer_set_lighting}, {"set_sky", l_renderer_set_sky}, {"clear_sky", l_renderer_clear_sky},
                                  {"sky_status", l_renderer_sky_status}, {"lamps", l_renderer_lamps}, {"set_lamps", l_renderer_set_lamps},
                                  {"set_lamp_cursor", l_renderer_set_lamp_cursor}});
    set_functions(L, "camera", {{"set_debug_enabled", l_camera_set_debug}, {"toggle_debug", l_camera_toggle_debug}, {"view", l_camera_view},
                                {"debug_active", l_camera_debug_active}});
    set_functions(L, "window", {{"set_mouse_lock", l_window_mouse_lock}});
    set_functions(L, "cas", {{"set_custom_logos", l_cas_set_custom_logos}, {"is_open", l_cas_is_open}, {"import_logo", l_cas_import_logo}});
    lua_setglobal(L, "game");

    const fs::path main_file = info.folder / from_utf8(info.main);
    std::error_code ec;
    if (!fs::is_regular_file(main_file, ec)) { info.error = "no " + info.main; lua_close(L); return false; }
    const std::string code = read_text(main_file);
    LoadedMod& ref = *m;
    loaded.push_back(std::move(m));
    if (luaL_loadbuffer(L, code.data(), code.size(), ("@" + info.id + "/" + info.main).c_str())) {
        info.error = lua_tostring(L, -1) ? lua_tostring(L, -1) : "syntax error";
        say("MOD " + info.id + ": " + info.error);
        unload(info.id);
        return false;
    }
    if (!call(ref, 0, 0, info.main)) { // ref is gone after unload: keep the error from info
        const auto error = info.error;
        unload(info.id);
        info.error = error;
        return false;
    }
    info.loaded = true;
    say("MOD " + info.id + " " + info.version + " loaded");
    return true;
}

void ModManager::Impl::unload(const std::string& id, bool reset_engine) {
    const auto it = std::find_if(loaded.begin(), loaded.end(), [&](const auto& m) { return m->id == id; });
    if (it == loaded.end()) return;
    LoadedMod& m = **it;
    if (!m.failed)
        for (const int ref : m.handlers["unload"]) { lua_rawgeti(m.L, LUA_REGISTRYINDEX, ref); call(m, 0, 0, "unload"); }
    if (reset_engine) { // undo what the mod changed in the engine: back to retail
        if (m.touched_hud) assets::set_apt_hud_palette({});
        if (m.touched_lamps) { render::set_host_lamp_override(nullptr); render::set_host_lamp_cursor(std::nullopt); }
        if (m.touched_cas) assets::set_local_cas_graphics_enabled(false);
        if (m.touched_renderer || m.touched_camera || m.touched_mouse) {
            auto g = assets::host_graphics();
            const assets::HostGraphics retail;
            if (m.touched_renderer) {
                g.dynamic_lighting = retail.dynamic_lighting; g.dynamic_shadows = retail.dynamic_shadows; g.sky.clear();
                g.sky_lighting = retail.sky_lighting; g.sky_rotation = retail.sky_rotation; g.sky_brightness = retail.sky_brightness;
                g.street_lamps = retail.street_lamps; g.lamp_brightness = retail.lamp_brightness;
                g.live_reflections = retail.live_reflections;
                g.fog = retail.fog; g.light_bloom = retail.light_bloom;
            }
            if (m.touched_camera) g.debug_camera = false;
            if (m.touched_mouse) g.mouse_lock = false;
            assets::set_host_graphics(g);
        }
    }
    lua_State* L = m.L;
    loaded.erase(it); // its rows leave the registry before its Lua state goes
    if (auto* i = info(id)) i->loaded = false;
    register_mods_screen();
    lua_close(L);
}

std::string ModManager::Impl::state(const ModInfo& m) const {
    for (const auto& [id, on] : pending) if (id == m.id) return on ? "On" : "Off"; // switched this frame: show the new state at once
    if (!m.enabled) return m.error.find("needs a newer") != std::string::npos ? "Needs update" : "Off";
    return m.loaded ? "On" : "Error";
}

// Game Settings > Mods (listed after Video Settings): one `option` row per installed mod, opening that mod's screen (not listed):
// Enabled (On / Off), the rows of every screen the mod added, Version, and "By <author>" as plain text at the bottom. Control Settings gets the running mods' control
// rows. Rebuilt whenever a mod starts or stops, and at the next frame after a mod adds rows.
void ModManager::Impl::register_mods_screen() {
    dirty = false;
    auto& reg = assets::host_settings();
    reg.screens.clear();
    reg.control_rows.clear();
    assets::HostSettingsScreen list;
    list.owner = "core:mods";
    list.id = "mods";
    list.title = "Mods";
    std::vector<assets::HostSettingsScreen> screens;
    for (const auto& m : mods) {
        const std::string id = m.id, name = m.name.empty() ? m.id : m.name;
        assets::HostSettingRow entry;
        const std::string now = state(m);
        entry.title = now == "On" ? name : name + " (" + now + ")";
        entry.opens = "core:mods/" + id;
        list.rows.push_back(std::move(entry));
        assets::HostSettingsScreen screen;
        screen.owner = "core:mods";
        screen.id = id;
        screen.title = name;
        screen.listed = false;
        assets::HostSettingRow enabled;
        enabled.title = "Enabled";
        enabled.text = [this, id]() -> std::string { const auto* i = info(id); return i ? state(*i) : "Removed"; };
        enabled.change = [this, id](int) {
            const auto* i = info(id);
            if (!i) return;
            bool on = i->enabled;
            for (const auto& [pid, pon] : pending) if (pid == id) on = pon;
            pending.emplace_back(id, !on); // applied at the next frame, outside the menu's callback
        };
        screen.rows.push_back(std::move(enabled));
        if (!m.error.empty() && !m.loaded) {
            assets::HostSettingRow why;
            why.title = "Problem";
            const std::string error = m.error.size() > 40 ? m.error.substr(0, 37) + "..." : m.error;
            why.text = [error] { return error; };
            screen.rows.push_back(std::move(why));
        }
        std::vector<assets::HostSettingsScreen> subs; // the mod's screens that a submenu row opens: pages of their own
        if (const auto* r = running(id)) {
            const std::string prefix = "core:mods/" + id + ".";
            std::set<std::string> targets;
            for (const auto& own : r->screens)
                for (const auto& row : own.rows)
                    if (row.opens.rfind(prefix, 0) == 0) targets.insert(row.opens.substr(prefix.size()));
            for (const auto& own : r->screens) {
                if (targets.contains(own.id)) {
                    assets::HostSettingsScreen sub;
                    sub.owner = "core:mods";
                    sub.id = id + "." + own.id;
                    sub.title = own.title;
                    sub.listed = false;
                    sub.rows = own.rows;
                    subs.push_back(std::move(sub));
                } else for (const auto& row : own.rows) screen.rows.push_back(row); // the others: on the mod's own page
            }
            for (const auto& row : r->control_rows) reg.control_rows.push_back({id, row});
        }
        // Then Version, and the author as plain text at the bottom (a label row: greyed out, not selectable).
        if (!m.version.empty()) {
            assets::HostSettingRow version;
            version.title = "Version";
            version.text = [v = m.version] { return v; };
            screen.rows.push_back(std::move(version));
        }
        if (!m.author.empty()) {
            assets::HostSettingRow by;
            by.title = "By " + m.author;
            by.label = true;
            screen.rows.push_back(std::move(by));
        }
        screens.push_back(std::move(screen));
        for (auto& sub : subs) screens.push_back(std::move(sub));
    }
    if (mods.empty()) {
        assets::HostSettingRow none;
        none.title = "No mods installed";
        none.text = [] { return std::string("Drop a mod .zip on the game"); };
        list.rows.push_back(std::move(none));
    }
    reg.screens.push_back(std::move(list));
    for (auto& screen : screens) reg.screens.push_back(std::move(screen));
    ++reg.revision;
}

ModManager::ModManager(fs::path mods_dir, fs::path private_dir) : impl_(std::make_unique<Impl>()) {
    impl_->mods_dir = std::move(mods_dir);
    impl_->private_dir = std::move(private_dir);
    // The player's mod files moved from private/ to local/ (the profile and caches' folder): copy an old copy over once.
    if (impl_->private_dir == fs::path("local")) {
        std::error_code ec;
        const fs::path old = "private";
        for (const char* name : {"mods.txt", "mod-data", "mods-backup"})
            if (fs::exists(old / name, ec) && !fs::exists(impl_->private_dir / name, ec)) {
                fs::create_directories(impl_->private_dir, ec);
                fs::copy(old / name, impl_->private_dir / name, fs::copy_options::recursive, ec);
                impl_->say(std::string("MODS copied ") + (old / name).generic_string() + " to " + (impl_->private_dir / name).generic_string() +
                           (ec ? " (failed: " + ec.message() + ")" : ""));
            }
    }
}
ModManager::~ModManager() {
    while (!impl_->loaded.empty()) impl_->unload(impl_->loaded.back()->id, false);
    auto& reg = assets::host_settings();
    reg.screens.clear();
    reg.control_rows.clear();
    ++reg.revision;
}
void ModManager::set_host(ModHost host) { impl_->host = std::move(host); }
const std::vector<ModInfo>& ModManager::mods() const { return impl_->mods; }
bool ModManager::regular_board_catch_aim_required() const {
    return std::any_of(impl_->loaded.begin(), impl_->loaded.end(), [](const auto& mod) {
        return !mod->failed && mod->regular_board_catch_aim_required;
    });
}
std::vector<std::string> ModManager::take_log() { return std::exchange(impl_->log, {}); }

void ModManager::load_all() {
    std::error_code ec;
    fs::create_directories(impl_->mods_dir, ec);
    impl_->discover();
    for (auto& m : impl_->mods) {
        if (!m.error.empty() && !m.enabled) impl_->say("MOD " + m.id + " not loaded: " + m.error);
        if (m.enabled && !impl_->running(m.id) && impl_->tried.insert(m.id).second) impl_->load(m);
        if (!m.enabled && impl_->running(m.id)) impl_->unload(m.id);
    }
    impl_->register_mods_screen();
}

void ModManager::set_enabled(const std::string& id, bool enabled) {
    auto* m = impl_->info(id);
    if (!m) return;
    if (enabled && m->api > api_version) return;
    m->enabled = enabled;
    impl_->tried.erase(id);
    impl_->save_choices();
    if (enabled) impl_->load(*m);
    else impl_->unload(id);
    impl_->say(std::string("MOD ") + id + (enabled ? " switched on" : " switched off"));
    impl_->register_mods_screen();
}

void ModManager::frame(double dt, const ModPad& pad) {
    // switches made in the menu (applied here, outside its callbacks; the last one for a mod wins)
    for (const auto pending = std::exchange(impl_->pending, {}); const auto& [id, on] : pending)
        if (const auto* i = impl_->info(id); i && i->enabled != on) set_enabled(id, on);
    if (impl_->dirty) impl_->register_mods_screen();
    impl_->pad = pad;
    std::vector<std::string> failed;
    for (const auto& m : impl_->loaded) {
        if (m->failed) { failed.push_back(m->id); continue; }
        for (const int ref : m->handlers["frame"]) {
            lua_rawgeti(m->L, LUA_REGISTRYINDEX, ref);
            lua_pushnumber(m->L, dt);
            if (!impl_->call(*m, 1, 0, "frame")) break;
        }
        if (m->failed) failed.push_back(m->id);
    }
    for (const auto& id : failed) { impl_->unload(id); impl_->say("MOD " + id + " stopped after an error (switch it off and on in Game Settings > Mods to retry)"); }
    if (!failed.empty()) impl_->register_mods_screen();
    impl_->previous_pad = pad;
}

bool ModManager::file_drop(const fs::path& path) {
    if (lower(path.extension().string()) == ".zip") {
        const auto r = install_zip(path);
        impl_->say(r.ok ? "MOD installed " + r.id + " from " + to_utf8(path.filename()) : "MOD install of " + to_utf8(path.filename()) + " failed: " + r.message);
        return r.ok;
    }
    const std::string key = to_utf8(path);
    impl_->dropped.insert(key);
    for (const auto& m : impl_->loaded) {
        if (m->failed) continue;
        for (const int ref : m->handlers["file_drop"]) {
            lua_rawgeti(m->L, LUA_REGISTRYINDEX, ref);
            lua_pushstring(m->L, key.c_str());
            if (!impl_->call(*m, 1, 1, "file_drop")) break;
            const bool taken = lua_toboolean(m->L, -1) != 0;
            lua_pop(m->L, 1);
            if (taken) return true;
        }
    }
    return false;
}

ModManager::InstallResult ModManager::install_zip(const fs::path& zip) {
    InstallResult r;
    try {
        std::error_code ec;
        if (fs::file_size(zip, ec) > kMaxZipBytes || ec) throw std::runtime_error("the zip is missing or larger than 512 MiB");
        std::ifstream f(zip, std::ios::binary);
        const std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(f)), {});
        const auto entries = zip_entries(data);
        // mod.json at the root, or inside one top folder
        std::string prefix;
        const ZipEntry* manifest = nullptr;
        for (const auto& e : entries) {
            if (e.name == "mod.json") { manifest = &e; prefix.clear(); break; }
            const auto slash = e.name.find('/');
            if (slash != std::string::npos && e.name.substr(slash + 1) == "mod.json" && !manifest) { manifest = &e; prefix = e.name.substr(0, slash + 1); }
        }
        if (!manifest) throw std::runtime_error("no mod.json in the zip (at its top, or in one folder)");
        const auto manifest_bytes = zip_read(data, *manifest);
        ModInfo info;
        std::string error;
        if (!read_manifest(std::string(manifest_bytes.begin(), manifest_bytes.end()), info, error)) throw std::runtime_error(error);
        if (info.api > api_version) throw std::runtime_error("the mod needs a newer game (mod API " + std::to_string(info.api) + ")");
        std::uint64_t total = 0;
        for (const auto& e : entries) total += e.size;
        if (total > kMaxZipBytes) throw std::runtime_error("the mod unpacks to more than 512 MiB");
        const fs::path staging = impl_->mods_dir / (".install-" + info.id);
        fs::remove_all(staging, ec);
        fs::create_directories(staging, ec);
        for (const auto& e : entries) {
            if (e.name.rfind(prefix, 0) != 0) continue;
            const std::string rel = e.name.substr(prefix.size());
            if (rel.empty() || rel.back() == '/') continue;
            if (!safe_relative(rel) || rel.find(':') != std::string::npos) throw std::runtime_error("unsafe path in the zip: " + e.name);
            const auto bytes = zip_read(data, e);
            const fs::path out = staging / from_utf8(rel);
            fs::create_directories(out.parent_path(), ec);
            std::ofstream o(out, std::ios::binary);
            o.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            if (!o) throw std::runtime_error("could not write " + rel);
        }
        const fs::path target = impl_->mods_dir / info.id;
        impl_->tried.erase(info.id);
        const bool was_running = impl_->running(info.id) != nullptr;
        if (was_running) impl_->unload(info.id);
        if (fs::exists(target, ec)) {
            const auto stamp = std::to_string(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
            const fs::path backup = impl_->private_dir / "mods-backup" / (info.id + "-" + stamp);
            fs::create_directories(backup.parent_path(), ec);
            fs::rename(target, backup, ec);
            if (ec) throw std::runtime_error("could not move the installed copy aside: " + ec.message());
        }
        fs::rename(staging, target, ec);
        if (ec) throw std::runtime_error("could not install: " + ec.message());
        load_all();
        r.ok = true;
        r.id = info.id;
        r.message = "installed";
    } catch (const std::exception& e) {
        r.message = e.what();
    }
    return r;
}

} // namespace skate3::modding
