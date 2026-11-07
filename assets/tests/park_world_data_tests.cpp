// SPDX-License-Identifier: GPL-3.0-only
// ==== skate.Park editor ==== park_world_data.hpp: GetHashValue32, the .loc XML reader, the trigger-volume composition (synthetic
// arena) and the Save Park camera choice (0x82516598) always; then, when the game data is present, the park volumes and screenshot
// viewports of the four base parks read at run time from db.big + content/missions.big against research/park_editor/remaining.md
// sections 5 / 7.1, every volume cross-checked with the old export private/mission-data/triggers.json (and dlc/*/triggers.json,
// dlc/*/locators.json) when that export exists, and the DLC parks whose packs are installed.
// Usage: skate3_park_world_data_tests <game data folder (holds big/db.big, content/missions.big) or -> <repo root> [DLC folder]
#include "skate3/assets/cas_sources.hpp"
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/park_world_data.hpp"
#include "skate3/assets/rx2_world.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace skate3::assets;

namespace {

int failures = 0;
void check(bool ok, const std::string& what) {
    if (!ok) {
        ++failures;
        std::printf("FAIL %s\n", what.c_str());
    }
}
bool near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }
bool near3(const std::array<float, 3>& a, const std::array<float, 3>& b, float tol) {
    return near(a[0], b[0], tol) && near(a[1], b[1], tol) && near(a[2], b[2], tol);
}
std::string v3(const std::array<float, 3>& v) {
    char t[96];
    std::snprintf(t, sizeof t, "(%.4f, %.4f, %.4f)", v[0], v[1], v[2]);
    return t;
}
std::string hex(std::uint64_t v) {
    char t[20];
    std::snprintf(t, sizeof t, "%016llx", static_cast<unsigned long long>(v));
    return t;
}

// ---------------------------------------------------------------- minimal JSON (for the optional cross-check only)

struct Json {
    enum Kind { Null, Bool, Number, String, Array, Object } kind = Null;
    double number = 0;
    std::string text;
    std::vector<Json> items;
    std::vector<std::pair<std::string, Json>> members;
    const Json* get(std::string_view key) const {
        for (const auto& [k, v] : members) if (k == key) return &v;
        return nullptr;
    }
    std::optional<std::array<float, 3>> vec3() const {
        if (kind != Array || items.size() < 3) return std::nullopt;
        return std::array<float, 3>{float(items[0].number), float(items[1].number), float(items[2].number)};
    }
};
class JsonParser {
public:
    explicit JsonParser(std::string_view s) : s_(s) {}
    Json parse() {
        Json v = value();
        ws();
        if (i_ != s_.size()) throw std::runtime_error("JSON: trailing data");
        return v;
    }

private:
    std::string_view s_;
    std::size_t i_ = 0;
    void ws() { while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\n' || s_[i_] == '\r' || s_[i_] == '\t')) ++i_; }
    char peek() { ws(); if (i_ >= s_.size()) throw std::runtime_error("JSON: truncated"); return s_[i_]; }
    void expect(char c) { if (peek() != c) throw std::runtime_error(std::string("JSON: expected ") + c); ++i_; }
    std::string string() {
        expect('"');
        std::string out;
        while (i_ < s_.size() && s_[i_] != '"') {
            if (s_[i_] == '\\' && i_ + 1 < s_.size()) {
                const char e = s_[++i_];
                if (e == 'u') { out.push_back('?'); i_ += 4; }
                else out.push_back(e == 'n' ? '\n' : e == 't' ? '\t' : e);
                ++i_;
                continue;
            }
            out.push_back(s_[i_++]);
        }
        expect('"');
        return out;
    }
    Json value() {
        Json v;
        const char c = peek();
        if (c == '{') {
            v.kind = Json::Object;
            ++i_;
            if (peek() == '}') { ++i_; return v; }
            for (;;) {
                std::string k = string();
                expect(':');
                v.members.emplace_back(std::move(k), value());
                if (peek() == ',') { ++i_; continue; }
                expect('}');
                return v;
            }
        }
        if (c == '[') {
            v.kind = Json::Array;
            ++i_;
            if (peek() == ']') { ++i_; return v; }
            for (;;) {
                v.items.push_back(value());
                if (peek() == ',') { ++i_; continue; }
                expect(']');
                return v;
            }
        }
        if (c == '"') { v.kind = Json::String; v.text = string(); return v; }
        if (s_.substr(i_, 4) == "true") { v.kind = Json::Bool; v.number = 1; i_ += 4; return v; }
        if (s_.substr(i_, 5) == "false") { v.kind = Json::Bool; i_ += 5; return v; }
        if (s_.substr(i_, 4) == "null") { i_ += 4; return v; }
        const std::size_t start = i_;
        while (i_ < s_.size() && (std::strchr("+-0123456789.eE", s_[i_]) != nullptr)) ++i_;
        if (start == i_) throw std::runtime_error("JSON: bad value");
        v.kind = Json::Number;
        v.number = std::stod(std::string(s_.substr(start, i_ - start)));
        return v;
    }
};
std::optional<Json> read_json(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return std::nullopt;
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string text = ss.str();
    return JsonParser(text).parse();
}

// ---------------------------------------------------------------- synthetic tests

void put32(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) {
    if (b.size() < at + 4) b.resize(at + 4);
    b[at] = std::uint8_t(v >> 24); b[at + 1] = std::uint8_t(v >> 16); b[at + 2] = std::uint8_t(v >> 8); b[at + 3] = std::uint8_t(v);
}
void putf(std::vector<std::uint8_t>& b, std::size_t at, float v) { put32(b, at, std::bit_cast<std::uint32_t>(v)); }

// A minimal RW4 arena: dictionary {0x00EB0019 set, 0x00EB000A link, 0x00080001 box, 0x00EB0009 locations}.
std::vector<std::uint8_t> synthetic_arena() {
    std::vector<std::uint8_t> b(0x500, 0);
    const char magic[] = "\x89RW4xb2";
    std::memcpy(b.data(), magic, 7);
    const std::size_t dict = 0x60, set = 0x100, link = 0x300, box = 0x340, loc = 0x400;
    put32(b, 0x20, 4);
    put32(b, 0x30, std::uint32_t(dict));
    const auto entry = [&](std::size_t i, std::size_t ptr, std::uint32_t size, std::uint32_t type) {
        put32(b, dict + 24 * i, std::uint32_t(ptr)); put32(b, dict + 24 * i + 8, size); put32(b, dict + 24 * i + 20, type);
    };
    entry(0, set, 0x200, 0x00EB0019);
    entry(1, link, 16, 0x00EB000A);
    entry(2, box, 96, 0x00080001);
    entry(3, loc, 0x100, 0x00EB0009);
    // set: 1 item at +32, name at +272
    put32(b, set, 0x46DB86E5); put32(b, set + 4, 1); put32(b, set + 8, 1); put32(b, set + 12, 32); put32(b, set + 16, 272);
    const std::size_t item = set + 32;
    // item matrix: 90 degrees about +Y (x row -> (0,0,-1), z row -> (1,0,0)), translation (10, 2, -5)
    const float m[16] = {0, 0, -1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 10, 2, -5, 1};
    for (int k = 0; k < 16; ++k) putf(b, item + 4 * std::size_t(k), m[k]);
    put32(b, item + 176, 0x11112222); put32(b, item + 180, 0x33334444); // link guid
    put32(b, item + 184, 0x2C701706); put32(b, item + 188, 0x00ABCDEF); // instance id
    put32(b, item + 216, 0); put32(b, item + 220, 1); put32(b, item + 224, 272);
    std::memcpy(b.data() + set + 272, "Object_Boundary_Volume_test", 28);
    put32(b, link, 2);
    // box: identity rows, centre (1, 0, 3), type 4, half (4, 5, 6), fatness 0
    putf(b, box + 0, 1); putf(b, box + 20, 1); putf(b, box + 40, 1);
    putf(b, box + 48, 1); putf(b, box + 52, 0); putf(b, box + 56, 3);
    put32(b, box + 64, 4);
    putf(b, box + 68, 4); putf(b, box + 72, 5); putf(b, box + 76, 6); putf(b, box + 80, 0);
    // locations: 1 record, name after the record
    put32(b, loc, 1); put32(b, loc + 12, 32); put32(b, loc + 16, 32 + 128);
    const float l[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 7, 8, 9, 1};
    for (int k = 0; k < 16; ++k) putf(b, loc + 32 + 4 * std::size_t(k), l[k]);
    put32(b, loc + 32 + 0x68, 32 + 128);
    std::memcpy(b.data() + loc + 32 + 128, "test_viewport_01", 17);
    return b;
}

void synthetic_tests() {
    // GetHashValue32 (0x8296EA10), values from the PowerPC listing run by hand (the 0xF0000000 fold is reached past 7 chars).
    check(get_hash_value32("") == 0, "GetHashValue32(\"\") == 0");
    check(get_hash_value32("a") == 0x61, "GetHashValue32(\"a\")");
    check(get_hash_value32("world") == 0x007E6924u, "GetHashValue32(\"world\")");
    check(get_hash_value32("strt_skpk_viewport_01") == 0x032A47F1u, "GetHashValue32(strt_skpk_viewport_01)");
    check(get_hash_value32("strt_skpk_viewport_03") == 0x032A47F3u, "GetHashValue32(strt_skpk_viewport_03)");

    const auto arena = synthetic_arena();
    const auto vols = parse_arena_trigger_volumes(arena);
    check(vols.size() == 1, "synthetic arena: one trigger volume");
    if (!vols.empty()) {
        const auto& v = vols[0];
        check(v.instance_id == 0x2C70170600ABCDEFull && v.link_guid == 0x1111222233334444ull, "synthetic volume ids");
        check(v.name == "Object_Boundary_Volume_test", "synthetic volume name");
        // centre (1, 0, 3) * R + t = 1*(0,0,-1) + 3*(1,0,0) + (10,2,-5) = (13, 2, -6); axes = R rows
        check(near3(v.rows[3], {13, 2, -6}, 1e-5f), "synthetic volume centre composed with the item matrix " + v3(v.rows[3]));
        check(near3(v.rows[0], {0, 0, -1}, 1e-6f) && near3(v.rows[2], {1, 0, 0}, 1e-6f), "synthetic volume axes");
        check(near3(v.half_extent, {4, 5, 6}, 0), "synthetic volume half extents");
    }
    const auto locs = parse_arena_locations(arena);
    check(locs.size() == 1 && locs[0].name == "test_viewport_01" && locs[0].key == get_hash_value32("test_viewport_01") &&
              near3(locs[0].rows[3], {7, 8, 9}, 0),
          "synthetic 0x00EB0009 location");

    const auto xml = parse_location_table_xml(
        "<LocationTable>\n <Location>\n  <Name>A_viewport_01</Name>\n  <Category />\n"
        "  <Transform>-0.707107, -0.000000, 0.707107, 0.000000, -0.146209, 0.978389, -0.146209, 0.000000, -0.691826, -0.206771, "
        "-0.691826, 0.000000, -99.388275, 17.810215, 98.244637, 1.000000</Transform>\n </Location>\n"
        " <Location><Name>short</Name><Transform>1, 2, 3</Transform></Location>\n</LocationTable>");
    check(xml.size() == 1, "XML: one complete location (the short one skipped)");
    if (!xml.empty()) {
        check(xml[0].name == "A_viewport_01" && xml[0].key == get_hash_value32("A_viewport_01"), "XML location name / key");
        check(near3(xml[0].rows[2], {-0.691826f, -0.206771f, -0.691826f}, 1e-6f) && near3(xml[0].rows[3], {-99.388275f, 17.810215f, 98.244637f}, 1e-4f),
              "XML location rows");
    }

    // The camera choice (0x82516598).
    std::vector<ParkLocation> four(4);
    for (std::size_t i = 0; i < 4; ++i) {
        four[i].name = "v" + std::to_string(i);
        four[i].rows = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {float(i), 10, 0}}};
    }
    check(!choose_screenshot_camera({}, [](auto&, auto&, float) { return std::optional<float>{}; }), "camera: empty list -> none");
    const auto run = [&](std::vector<std::optional<float>> results, std::size_t expect, const char* what) {
        std::size_t calls = 0;
        bool args_ok = true;
        const auto chosen = choose_screenshot_camera(four, [&](const std::array<float, 3>& from, const std::array<float, 3>& to, float r) {
            const auto& l = four[calls];
            args_ok = args_ok && from == l.rows[3] && near3(to, {l.rows[3][0], l.rows[3][1], l.rows[3][2] + 20.f}, 1e-6f) && r == 1.5f;
            return results[calls++];
        });
        check(calls == 4, std::string("camera ") + what + ": every cast submitted before the walk");
        check(args_ok, std::string("camera ") + what + ": cast from row 3 to row 3 + 20 * row 2, radius 1.5");
        check(chosen && (*chosen)[3][0] == float(expect), std::string("camera ") + what + ": chose " + std::to_string(expect));
    };
    run({0.2f, 0.7f, 0.7f, 0.1f}, 1, "all hit, largest fraction (tie keeps the earlier)");
    run({0.2f, std::nullopt, 0.9f, std::nullopt}, 1, "first clear cast wins at once");
    run({std::nullopt, 0.5f, 0.9f, 0.9f}, 0, "first clear");
    run({0.0f, 0.0f, 0.0f, 0.0f}, 0, "all blocked at 0");
}

// ---------------------------------------------------------------- the game data

struct ExpectedVolume { std::uint64_t id; std::array<float, 3> centre, half; };
struct ExpectedPark {
    const char* world;
    std::size_t volumes;
    std::vector<ExpectedVolume> boxes;                            // remaining.md section 5 (2-decimal values)
    std::array<std::array<float, 3>, 4> viewports, forward;       // remaining.md 7.1 (position, z row)
};

std::map<std::string, std::pair<std::array<float, 3>, std::array<float, 3>>> trigger_index;       // id -> centre, half
std::map<std::string, std::array<std::array<float, 3>, 3>> trigger_axes;
std::map<std::string, std::array<std::array<float, 3>, 4>> locator_index;                         // name -> rows

void load_cross_check(const fs::path& mission_data) {
    std::vector<fs::path> triggers, locators;
    if (fs::exists(mission_data / "triggers.json")) triggers.push_back(mission_data / "triggers.json");
    if (fs::exists(mission_data / "locators.json")) locators.push_back(mission_data / "locators.json");
    std::error_code ec;
    if (fs::is_directory(mission_data / "dlc", ec))
        for (const auto& d : fs::directory_iterator(mission_data / "dlc", ec)) {
            if (fs::exists(d.path() / "triggers.json")) triggers.push_back(d.path() / "triggers.json");
            if (fs::exists(d.path() / "locators.json")) locators.push_back(d.path() / "locators.json");
        }
    for (const auto& p : triggers) {
        try {
            const auto doc = read_json(p);
            if (!doc) continue;
            for (const auto& v : doc->items) {
                const auto* id = v.get("id");
                const auto* shape = v.get("shape");
                if (!id || !shape) continue;
                const auto* c = shape->get("center");
                const auto* h = shape->get("half_extents");
                const auto* axes = shape->get("axes");
                if (!c || !h || !axes || axes->items.size() < 3 || !c->vec3() || !h->vec3()) continue;
                trigger_index.emplace(id->text, std::pair{*c->vec3(), *h->vec3()});
                std::array<std::array<float, 3>, 3> a{};
                for (std::size_t k = 0; k < 3; ++k) if (auto r = axes->items[k].vec3()) a[k] = *r;
                trigger_axes.emplace(id->text, a);
            }
        } catch (const std::exception& e) { std::printf("cross-check %s unreadable: %s\n", p.string().c_str(), e.what()); }
    }
    for (const auto& p : locators) {
        try {
            const auto doc = read_json(p);
            if (!doc) continue;
            for (const auto& v : doc->items) {
                const auto* name = v.get("locator");
                const auto* m = v.get("matrix");
                if (!name || !m || m->items.size() < 4) continue;
                std::array<std::array<float, 3>, 4> rows{};
                for (std::size_t k = 0; k < 4; ++k) if (auto r = m->items[k].vec3()) rows[k] = *r;
                locator_index.emplace(name->text, rows);
            }
        } catch (const std::exception& e) { std::printf("cross-check %s unreadable: %s\n", p.string().c_str(), e.what()); }
    }
    std::printf("cross-check export: %zu trigger volumes, %zu locators (private/mission-data, tests only)\n", trigger_index.size(), locator_index.size());
}

void cross_check_volumes(const std::string& world, const std::vector<ParkVolume>& vols) {
    if (trigger_index.empty()) return;
    std::size_t matched = 0;
    for (const auto& v : vols) {
        const auto it = trigger_index.find(hex(v.id));
        if (it == trigger_index.end()) {
            check(false, world + ": volume " + hex(v.id) + " absent from the exported triggers.json");
            continue;
        }
        const auto& ax = trigger_axes[hex(v.id)];
        const bool ok = near3(v.rows[3], it->second.first, 1e-4f) && near3(v.half_extent, it->second.second, 1e-4f) &&
                        near3(v.rows[0], ax[0], 1e-5f) && near3(v.rows[1], ax[1], 1e-5f) && near3(v.rows[2], ax[2], 1e-5f);
        check(ok, world + ": volume " + hex(v.id) + " matches triggers.json (" + v3(v.rows[3]) + " vs " + v3(it->second.first) + ")");
        matched += ok;
    }
    std::printf("  %s: %zu / %zu volumes match the exported triggers.json\n", world.c_str(), matched, vols.size());
}

void cross_check_viewports(const std::string& world, const std::vector<ParkLocation>& locs) {
    std::size_t compared = 0, matched = 0;
    for (const auto& l : locs) {
        const auto it = locator_index.find(l.name);
        if (it == locator_index.end()) continue;
        ++compared;
        bool ok = true;
        for (std::size_t r = 0; r < 4; ++r) ok = ok && near3(l.rows[r], it->second[r], 1e-4f);
        check(ok, world + ": viewport " + l.name + " matches the exported locators.json");
        matched += ok;
    }
    if (compared) std::printf("  %s: %zu / %zu viewports match the exported locators.json\n", world.c_str(), matched, compared);
}

void game_data_tests(const fs::path& data, const fs::path& repo, const std::vector<fs::path>& dlc) {
    const auto t0 = std::chrono::steady_clock::now();
    const AttribDatabase db = load_attrib_database_with_dlc(data / "big" / "db.big", dlc);
    const ParkWorldArchives archives{data / "content", dlc};
    std::printf("database: db.big + %zu DLC packs, %zu collections (%.2fs)\n", dlc.size(), db.collections().size(),
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    load_cross_check(repo / "private" / "mission-data");

    // remaining.md 7.1: x/z corner pattern of the forward rows (sx, sz) per viewport, y -0.2068.
    const auto fwd = [](float sx, float sz) { return std::array<float, 3>{0.6918f * sx, -0.2068f, 0.6918f * sz}; };
    const std::vector<ExpectedPark> parks = {
        {"dist_startpark_full", 1, {{0x2C7017060025070Full, {-64.01f, 9.32f, -11.00f}, {60.00f, 9.33f, 39.00f}}},
         {{{-96.892f, 14.467f, -43.663f}, {-96.892f, 14.467f, 21.444f}, {-31.785f, 14.467f, 21.444f}, {-31.785f, 14.467f, -43.663f}}},
         {{fwd(1, 1), fwd(1, -1), fwd(-1, -1), fwd(-1, 1)}}},
        {"dist_megapark_full", 6,
         {{0x2C70170600250715ull, {142.96f, 21.96f, -88.59f}, {108.08f, 21.81f, 31.52f}},
          {0x2C70170600250BADull, {143.43f, 21.96f, -88.68f}, {92.72f, 21.81f, 47.91f}},
          {0x2C70170600250BAEull, {50.27f, 21.96f, -121.34f}, {11.71f, 21.81f, 10.07f}},
          {0x2C70170600250BAFull, {49.82f, 21.96f, -56.08f}, {11.71f, 21.81f, 10.05f}},
          {0x2C70170600250BB0ull, {236.20f, 21.96f, -55.68f}, {11.06f, 21.81f, 10.01f}},
          {0x2C70170600250BB1ull, {235.69f, 21.96f, -121.22f}, {11.60f, 21.81f, 10.13f}}},
         {{{197.056f, 24.248f, -142.753f}, {197.056f, 24.248f, -34.842f}, {89.145f, 24.248f, -34.842f}, {89.145f, 24.248f, -142.753f}}},
         {{fwd(-1, 1), fwd(-1, -1), fwd(1, -1), fwd(1, 1)}}},
        {"dist_downtownpark_full", 13, {{0x2C70170600250883ull, {64.04f, 10.00f, -68.61f}, {68.01f, 10.00f, 56.89f}}},
         {{{22.913f, 17.261f, -112.176f}, {22.913f, 17.261f, -28.369f}, {106.720f, 17.261f, -28.369f}, {106.720f, 17.261f, -112.176f}}},
         {{fwd(1, 1), fwd(1, -1), fwd(-1, -1), fwd(-1, 1)}}},
        {"dist_industrialpark_full", 6, {{0x2C70170600250711ull, {-66.99f, 19.50f, -8.21f}, {63.00f, 4.18f, 42.00f}}},
         {{{-99.384f, 25.504f, -42.574f}, {-99.384f, 25.504f, 22.105f}, {-34.704f, 25.504f, 22.105f}, {-34.704f, 25.504f, -42.574f}}},
         {{fwd(1, 1), fwd(1, -1), fwd(-1, -1), fwd(-1, 1)}}},
    };
    for (const auto& park : parks) {
        const auto t = std::chrono::steady_clock::now();
        ParkWorldReport vr, lr;
        const auto fields = read_park_world_fields(db, park.world);
        check(fields.has_value(), std::string(park.world) + ": world collection present");
        if (!fields) continue;
        const auto vols = load_park_volumes(db, park.world, archives, &vr);
        const auto views = load_park_viewports(db, park.world, archives, &lr);
        std::printf("%s: group %s, stream %s, %zu ids -> %zu volumes, %zu names -> %zu viewports (%.2fs)\n", park.world,
                    fields->volume_group.c_str(), fields->world_stream.c_str(), fields->volume_ids.size(), vols.size(),
                    fields->viewport_names.size(), views.size(), std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count());
        for (const auto& w : vr.warnings) std::printf("  warning: %s\n", w.c_str());
        for (const auto& w : lr.warnings) std::printf("  warning: %s\n", w.c_str());
        for (const auto& m : vr.missing) std::printf("  missing volume %s\n", m.c_str());
        for (const auto& m : lr.missing) std::printf("  missing viewport %s\n", m.c_str());
        check(vols.size() == park.volumes, std::string(park.world) + ": " + std::to_string(park.volumes) + " volumes (got " + std::to_string(vols.size()) + ")");
        for (const auto& e : park.boxes) {
            const ParkVolume* got = nullptr;
            for (const auto& v : vols) if (v.id == e.id) got = &v;
            check(got != nullptr, std::string(park.world) + ": volume " + hex(e.id) + " loaded");
            if (!got) continue;
            check(near3(got->rows[3], e.centre, 0.006f) && near3(got->half_extent, e.half, 0.006f),
                  std::string(park.world) + ": volume " + hex(e.id) + " centre " + v3(got->rows[3]) + " half " + v3(got->half_extent));
        }
        // Every box is upright (y row = +Y within 1e-3: Industrial ...0073 leans 1.3e-4) with orthonormal axes; the MegaPark corner
        // boxes (...0bae..0bb1) are turned ~45 degrees about Y (remaining.md 5 says identity for all: not so for those four).
        for (const auto& v : vols) {
            const auto dot = [](const std::array<float, 3>& a, const std::array<float, 3>& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
            const bool ortho = near(dot(v.rows[0], v.rows[0]), 1, 1e-4f) && near(dot(v.rows[2], v.rows[2]), 1, 1e-4f) &&
                               near(dot(v.rows[0], v.rows[2]), 0, 1e-4f) && near3(v.rows[1], {0, 1, 0}, 1e-3f);
            check(ortho, std::string(park.world) + ": volume " + hex(v.id) + " upright orthonormal box");
        }
        cross_check_volumes(park.world, vols);
        check(views.size() == 4, std::string(park.world) + ": 4 viewports");
        for (std::size_t i = 0; i < views.size() && i < 4; ++i) {
            const auto& l = views[i];
            check(near3(l.rows[3], park.viewports[i], 0.001f), std::string(park.world) + ": viewport " + l.name + " at " + v3(l.rows[3]));
            check(near3(l.rows[2], park.forward[i], 0.0002f), std::string(park.world) + ": viewport " + l.name + " forward " + v3(l.rows[2]));
            check(l.name.ends_with("_0" + std::to_string(i + 1)), std::string(park.world) + ": viewport order " + l.name);
        }
        cross_check_viewports(park.world, views);
        // Nothing in the way of any of them: the first one is the screenshot camera.
        const auto camera = choose_screenshot_camera(views, [](auto&, auto&, float) { return std::optional<float>{}; });
        check(camera && !views.empty() && (*camera)[3] == views[0].rows[3], std::string(park.world) + ": unobstructed -> viewport 01");
    }
    // The park itself and its variants share the fields (inheritance).
    for (const char* w : {"dist_startpark", "dist_startpark_empty"}) {
        const auto f = read_park_world_fields(db, w);
        check(f && f->volume_ids.size() == 1 && f->volume_ids[0] == 0x2C7017060025070Full && f->viewport_names.size() == 4,
              std::string(w) + ": inherits StartPark's volume / viewport fields");
    }
    if (const auto f = read_park_world_fields(db, "default_skateparks"))
        check(load_park_volumes(db, "default_skateparks", archives).empty(), "default_skateparks: no volumes (every position valid)");

    // DLC parks (remaining.md 5 / 7.1: Zen 40, Back Lot 5, Night Downtown 13 volumes, 4 viewports each), when their pack is
    // installed. Normally the fields come from the merged database; when a pack is present but its world collection is not (the
    // DLC vault failed to merge), the readers are still exercised with the group / stream / viewport names of remaining.md and the
    // pack's own Object_Boundary volume ids (reader-only check, reported as such).
    struct DlcPark { const char* world; std::size_t volumes; const char* group; const char* stream; const char* viewport; };
    const std::vector<DlcPark> dlc_parks = {
        {"dist_zenplazapark_full", 40, "ZenParkVolumes", "Dist_Zen", "ZenParkDLC_viewport_0"},
        {"dist_backlotpark_full", 5, "BackLotParkDLC_ParkVolumes", "DIST_BackLotParkDLC", "BackLotParkDLC_viewport_0"},
        {"dist_downtownparknight_full", 13, "Dntn_skpk_night_Park_Volumes", "DIST_DownTownSkateParkNightDLC", "night_dntn_skpk_viewport_0"}};
    std::size_t dlc_tested = 0;
    for (const auto& park : dlc_parks) {
        const char* world = park.world;
        const std::size_t count = park.volumes;
        auto fields = read_park_world_fields(db, world);
        bool reader_only = false;
        if (!fields) {
            ParkWorldFields f;
            f.world = world;
            f.volume_group = park.group;
            f.world_stream = park.stream;
            for (int i = 1; i <= 4; ++i) f.viewport_names.push_back(park.viewport + std::to_string(i));
            for (const auto& big : dlc)
                for (const std::string dir : {std::string("data/content/missions/") + park.group, std::string("data/content/world/stream/") + park.stream})
                    try {
                        WorldArchive w(WorldStreamLocation{big, dir});
                        w.for_each_asset("Sim", 0, [&](const StreamAsset& a) {
                            if (a.data.size() < 7 || a.data[0] != 0x89 || a.data[1] != 'R') return;
                            for (const auto& v : parse_arena_trigger_volumes(a.data))
                                if (v.name.find("Object_Boundary") != std::string::npos &&
                                    std::find(f.volume_ids.begin(), f.volume_ids.end(), v.instance_id) == f.volume_ids.end()) {
                                    f.volume_ids.push_back(v.instance_id);
                                    f.volume_handles.push_back(0);
                                }
                        });
                    } catch (const std::exception&) {} // the pack has no such directory
            if (f.volume_ids.empty()) {
                std::printf("%s: not installed (no DLC pack holds %s / %s): skipped\n", world, park.group, park.stream);
                continue;
            }
            std::printf("NOTE %s: its pack is installed but the merged database has no such world collection (DLC vault not merged): "
                        "reader-only check with the pack's %zu Object_Boundary volumes\n", world, f.volume_ids.size());
            fields = std::move(f);
            reader_only = true;
        }
        ++dlc_tested;
        const auto t = std::chrono::steady_clock::now();
        ParkWorldReport vr, lr;
        const auto vols = load_park_volumes(*fields, archives, &vr);
        const auto views = load_park_viewports(*fields, archives, &lr);
        if (!reader_only) {
            check(fields->volume_group == park.group, std::string(world) + ": group " + fields->volume_group);
            check(fields->world_stream == park.stream, std::string(world) + ": stream " + fields->world_stream);
        }
        std::printf("%s: group %s, stream %s, %zu ids -> %zu volumes, %zu names -> %zu viewports (%.2fs)\n", world,
                    fields->volume_group.c_str(), fields->world_stream.c_str(), fields->volume_ids.size(), vols.size(),
                    fields->viewport_names.size(), views.size(), std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count());
        for (const auto& s : vr.searched) std::printf("  volumes searched %s\n", s.c_str());
        for (const auto& s : lr.searched) std::printf("  viewports searched %s\n", s.c_str());
        for (const auto& w : vr.warnings) std::printf("  warning: %s\n", w.c_str());
        for (const auto& w : lr.warnings) std::printf("  warning: %s\n", w.c_str());
        for (const auto& m : vr.missing) std::printf("  missing volume %s\n", m.c_str());
        for (const auto& m : lr.missing) std::printf("  missing viewport %s\n", m.c_str());
        check(vols.size() == count, std::string(world) + ": " + std::to_string(count) + " volumes (got " + std::to_string(vols.size()) + ")");
        check(views.size() == 4, std::string(world) + ": 4 viewports (got " + std::to_string(views.size()) + ")");
        for (const auto& l : views) std::printf("  viewport %s at %s forward %s (%s)\n", l.name.c_str(), v3(l.rows[3]).c_str(), v3(l.rows[2]).c_str(), l.source.c_str());
        for (std::size_t i = 0; i < views.size(); ++i)
            check(views[i].name == park.viewport + std::to_string(i + 1), std::string(world) + ": viewport order " + views[i].name);
        cross_check_volumes(world, vols);
        cross_check_viewports(world, views);
    }
    if (!dlc_tested) std::printf("DLC parks: none installed: skipped\n");
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: %s <game data folder or -> <repo root> [DLC folder]\n", argv[0]);
        return 2;
    }
    try {
        synthetic_tests();
        const fs::path data = argv[1], repo = argv[2];
        if (std::string(argv[1]) == "-" || !fs::exists(data / "content" / "missions.big") || !fs::exists(data / "big" / "db.big")) {
            std::printf("SKIP park_world_data_tests game-data part: no content/missions.big + big/db.big under %s\n", argv[1]);
        } else {
            const auto dlc = argc > 3 ? dlc_bigs_in(argv[3]) : find_dlc_bigs();
            game_data_tests(data, repo, dlc);
        }
    } catch (const std::exception& e) {
        std::printf("FAIL exception: %s\n", e.what());
        ++failures;
    }
    if (failures) {
        std::printf("park_world_data_tests: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("park_world_data_tests: OK\n");
    return 0;
}
