// SPDX-License-Identifier: GPL-3.0-only
// ==== Create-A-Skater ==== materials (assets/include/skate3/assets/cas_parts.hpp) checked against the old Python pipeline:
//  1. decode_cas_texture vs extract_default_skater.decode_texture: private/cas/test-reference/mat/tex/<id>.rgba (u32 w, h, RGBA8),
//     a sample of every format / tiling / cube / channel class of the createacharacter textures;
//  2. the programs' bank layout read from shaders_final.big vs private/character-native-programs.json (role mask, hair flag,
//     the registers written) for every translated program with a named VLT variant;
//  3. per profile in private/cas/test-reference/mat/<name>.txt: each part's material maps vs the <name>.native.s3matx that
//     `tools/cas/cas_build.py <name>.txt <name>.s3skater` wrote (kind 4 bank word by word, kinds 5..10 byte exact), the albedo
//     vs the <name>.s3skater base texture, the whole saved file vs the reference file, and the S3MATX01 round trip;
//  4. the default skater's parts (private/character-native-inputs.json) vs private/character-native.s3matx.
// Usage: skate3_cas_material_tests <game data dir> <repo dir>. Missing data / references: prints why and returns 0.
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/cas_parts.hpp"
#include "skate3/assets/game_data.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <optional>
#include <sstream>
#include <tuple>

using namespace skate3::assets;
namespace fs = std::filesystem;

namespace {
int failures = 0;
void fail(const std::string& what) { ++failures; std::cout << "FAIL " << what << '\n'; }
double ms_since(std::chrono::steady_clock::time_point t) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); }
std::string hex16(std::uint64_t v) { char b[20]; std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(v)); return b; }
std::vector<std::uint8_t> read_file(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

// A tiny JSON reader for the two private reference documents (objects, arrays, strings, numbers, literals).
struct Json {
    enum Kind { null, boolean, number, string, array, object } kind = null;
    double num = 0;
    std::string str;
    std::vector<Json> items;
    std::vector<std::pair<std::string, Json>> members;
    const Json* get(std::string_view k) const { for (const auto& [n, v] : members) if (n == k) return &v; return nullptr; }
    const Json& at(std::string_view k) const { if (const auto* v = get(k)) return *v; throw std::runtime_error("json: no " + std::string(k)); }
};
struct JsonReader {
    const std::string& s;
    std::size_t i = 0;
    void ws() { while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i; }
    void expect(char c) { ws(); if (i >= s.size() || s[i] != c) throw std::runtime_error(std::string("json: expected ") + c); ++i; }
    Json value() {
        ws();
        if (i >= s.size()) throw std::runtime_error("json: truncated");
        Json v;
        const char c = s[i];
        if (c == '{' || c == '[') {
            ++i; v.kind = c == '{' ? Json::object : Json::array;
            ws();
            if (s[i] == (c == '{' ? '}' : ']')) { ++i; return v; }
            for (;;) {
                if (c == '{') { auto key = value().str; expect(':'); v.members.emplace_back(std::move(key), value()); }
                else v.items.push_back(value());
                ws();
                if (s[i] == ',') { ++i; continue; }
                expect(c == '{' ? '}' : ']');
                return v;
            }
        }
        if (c == '"') {
            ++i; v.kind = Json::string;
            while (i < s.size() && s[i] != '"') {
                if (s[i] != '\\') { v.str += s[i++]; continue; }
                const char e = s[++i]; ++i;
                if (e == 'u') { const auto cp = std::stoul(s.substr(i, 4), nullptr, 16); i += 4; v.str += cp < 128 ? char(cp) : '?'; }
                else v.str += e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e == 'b' ? '\b' : e == 'f' ? '\f' : e;
            }
            ++i;
            return v;
        }
        for (const char* lit : {"true", "false", "null"})
            if (s.compare(i, std::strlen(lit), lit) == 0) { i += std::strlen(lit); v.kind = lit[0] == 'n' ? Json::null : Json::boolean; v.num = lit[0] == 't'; return v; }
        char* end = nullptr;
        v.kind = Json::number; v.num = std::strtod(s.c_str() + i, &end);
        if (end == s.c_str() + i) throw std::runtime_error("json: bad value");
        i = std::size_t(end - s.c_str());
        return v;
    }
};
Json read_json(const fs::path& p) {
    const auto bytes = read_file(p);
    const std::string text(bytes.begin(), bytes.end());
    JsonReader r{text};
    return r.value();
}

// part_profiles: re.search(rb'character\.([a-z_0-9]+)', rx2) on the part model's RX2.
std::string shader_variant(std::span<const std::uint8_t> rx2) {
    static constexpr std::string_view key = "character.";
    const auto ok = [](std::uint8_t c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; };
    for (std::size_t at = 0; at + key.size() < rx2.size(); ++at) {
        if (std::memcmp(rx2.data() + at, key.data(), key.size()) != 0 || !ok(rx2[at + key.size()])) continue;
        std::size_t end = at + key.size();
        while (end < rx2.size() && ok(rx2[end])) ++end;
        return std::string(reinterpret_cast<const char*>(rx2.data()) + at + key.size(), end - at - key.size());
    }
    return {};
}
std::uint32_t word(const SkateTexture& bank, std::size_t i) { std::uint32_t v; std::memcpy(&v, bank.rgba.data() + i * 4, 4); return v; }
// Kind 4: the differing word indices; kinds 5..10: dimensions and bytes.
std::string compare_map(const MaterialMap& got, const MaterialMap& want) {
    if (got.kind != want.kind) return "kind " + std::to_string(got.kind) + " != " + std::to_string(want.kind);
    const auto& a = got.texture; const auto& b = want.texture;
    if (a.width != b.width || a.height != b.height)
        return "kind " + std::to_string(got.kind) + " size " + std::to_string(a.width) + "x" + std::to_string(a.height) + " != " + std::to_string(b.width) + "x" + std::to_string(b.height);
    if (a.rgba == b.rgba) return {};
    if (got.kind != 4) {
        std::size_t n = 0, first = 0;
        for (std::size_t i = 0; i < a.rgba.size(); ++i) if (a.rgba[i] != b.rgba[i] && !n++) first = i;
        return "kind " + std::to_string(got.kind) + " " + std::to_string(n) + " bytes differ (first @" + std::to_string(first) + ")";
    }
    std::ostringstream out;
    out << "bank words";
    int shown = 0;
    for (std::size_t i = 0; i < a.rgba.size() / 4; ++i)
        if (word(a, i) != word(b, i) && shown++ < 24) { char t[48]; std::snprintf(t, sizeof t, " [%zu] %08x!=%08x", i, word(a, i), word(b, i)); out << t; }
    return out.str();
}

struct Game {
    BigArchive cas;
    CasDb db;
    std::map<std::uint64_t, SkateTexture> textures;
    double decode_ms = 0;
    std::vector<std::uint8_t> read(const std::string& path) const {
        const auto* e = cas.find(path);
        if (!e) throw std::runtime_error("createacharacter.big has no " + path);
        return cas.read(*e);
    }
    const SkateTexture& texture(std::uint64_t id) {
        if (const auto it = textures.find(id); it != textures.end()) return it->second;
        const auto t = std::chrono::steady_clock::now();
        auto tex = decode_cas_texture(read(cas_texture_path(id)), hex16(id));
        decode_ms += ms_since(t);
        return textures.emplace(id, std::move(tex)).first->second;
    }
};

// cas_build.load_profile (the select / tint / stamp lines): numbers as Python's float(), then f32 at the bank.
struct Profile {
    std::vector<std::pair<std::string, std::pair<std::uint64_t, std::uint64_t>>> selections;
    std::map<std::string, std::array<std::array<float, 3>, 2>> tints;
    std::map<std::string, std::tuple<std::uint64_t, std::array<float, 4>, int>> stamps;
};
Profile load_profile(const fs::path& path) {
    Profile p;
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        std::vector<std::string> f;
        std::istringstream cells(line);
        for (std::string c; std::getline(cells, c, '\t');) f.push_back(c);
        if (f.empty()) continue;
        if (f[0] == "select" && f.size() >= 4) {
            const auto it = std::find_if(p.selections.begin(), p.selections.end(), [&](const auto& s) { return s.first == f[1]; });
            const std::pair<std::uint64_t, std::uint64_t> sel{std::stoull(f[2], nullptr, 16), std::stoull(f[3], nullptr, 16)};
            if (it != p.selections.end()) it->second = sel; else p.selections.emplace_back(f[1], sel); // a dict: a repeated slot keeps its place
        } else if (f[0] == "tint" && f.size() >= 4) {
            auto& t = p.tints[f[1]];
            for (int k = 0; k < 2; ++k) {
                std::istringstream v(f[2 + std::size_t(k)]);
                std::string x;
                for (int c = 0; c < 3 && std::getline(v, x, ','); ++c) t[std::size_t(k)][std::size_t(c)] = static_cast<float>(std::strtod(x.c_str(), nullptr));
            }
        } else if (f[0] == "stamp" && f.size() >= 8) {
            std::array<float, 4> placement{};
            for (int k = 0; k < 4; ++k) placement[std::size_t(k)] = static_cast<float>(std::strtod(f[3 + std::size_t(k)].c_str(), nullptr));
            p.stamps[f[1]] = {std::stoull(f[2], nullptr, 16), placement, std::stoi(f[7])};
        }
    }
    return p;
}
CasPartMaterialInput part_input(Game& g, const std::string& slot, std::uint64_t asset, std::uint64_t material) {
    const auto model = g.db.models.find(asset);
    const auto mat = g.db.materials.find(material);
    if (model == g.db.models.end() || mat == g.db.materials.end()) throw std::runtime_error("cas_db has no model / material for " + slot);
    CasPartMaterialInput in;
    in.slot = slot;
    in.shader_variant = shader_variant(g.read(cas_model_path(model->second)));
    for (const auto& [channel, id] : mat->second.textures) in.textures.emplace_back(channel, g.texture(id));
    return in;
}
std::map<std::string, std::vector<const MaterialMap*>> by_material(const std::vector<MaterialMap>& maps) {
    std::map<std::string, std::vector<const MaterialMap*>> out;
    for (const auto& m : maps) out[m.material].push_back(&m);
    return out;
}

void check_textures(Game& g, const fs::path& dir) {
    if (!fs::is_directory(dir)) { std::cout << "SKIP texture decodes: no " << dir.string() << '\n'; return; }
    int n = 0, ok = 0;
    for (const auto& e : fs::directory_iterator(dir)) {
        if (e.path().extension() != ".rgba") continue;
        ++n;
        const auto want = read_file(e.path());
        const auto id = std::stoull(e.path().stem().string(), nullptr, 16);
        try {
            const auto& t = g.texture(id);
            std::uint32_t w = 0, h = 0;
            std::memcpy(&w, want.data(), 4); std::memcpy(&h, want.data() + 4, 4);
            if (t.width != w || t.height != h || want.size() != 8 + t.rgba.size() || std::memcmp(want.data() + 8, t.rgba.data(), t.rgba.size()) != 0) {
                std::size_t diff = 0;
                for (std::size_t i = 0; i < t.rgba.size() && 8 + i < want.size(); ++i) diff += want[8 + i] != t.rgba[i];
                fail("texture " + e.path().stem().string() + ": " + std::to_string(t.width) + "x" + std::to_string(t.height) + " vs " +
                     std::to_string(w) + "x" + std::to_string(h) + ", " + std::to_string(diff) + " bytes differ");
            } else ++ok;
        } catch (const std::exception& ex) { fail("texture " + e.path().stem().string() + ": " + ex.what()); }
    }
    std::cout << "TEXTURES " << ok << "/" << n << " decodes byte exact vs extract_default_skater.decode_texture\n";
}

// The programs' bank layout (from shaders_final.big) vs the translated bindings JSON: a bank built for a variant of each
// program with every channel bound must carry the JSON's role mask and hair flag and write exactly the set-2 registers.
void check_programs(Game& g, const CasBankContext& ctx, const fs::path& game, const fs::path& json_path) {
    if (!fs::exists(json_path)) { std::cout << "SKIP program bindings: no " << json_path.string() << '\n'; return; }
    const auto programs = read_json(json_path).at("programs");
    const auto db = load_attrib_database(game / "big" / "db.big");
    std::map<std::string, std::string> variant_of; // <effect>_defaultPS -> a named material_character collection
    for (const auto& c : db.collections()) {
        if (c.class_key != attrib_hash64("material_character")) continue;
        const auto f = db.resolve_field(c, "effect");
        const auto n = db.name(c.key);
        if (f && f->value->is_text() && !n.starts_with("Hash_") && attrib_hash64(n) == c.key) variant_of.emplace(f->value->text() + "_defaultPS", n);
    }
    SkateTexture dummy; dummy.width = dummy.height = 1; dummy.rgba.assign(4, 255);
    int ok = 0;
    for (const auto& [name, meta] : programs.members) {
        const auto v = variant_of.find(name);
        if (v == variant_of.end()) { std::cout << "  program " << name << ": no named VLT variant, not checked\n"; continue; }
        std::uint32_t roles = 0;
        static const std::map<std::string, int> role_bits{{"i_diffuse", 0}, {"i_normal", 1}, {"i_specular", 2}, {"i_alpha", 3}, {"i_decal", 4}, {"i_decal2", 5}};
        for (const auto& t : meta.at("textures").items) if (const auto r = role_bits.find(t.at("name").str); r != role_bits.end()) roles |= 1u << r->second;
        std::set<std::size_t> regs;
        for (const auto& c : meta.at("constants").items)
            if (c.at("set").num == 2) for (int k = 0; k < int(c.at("count").num); ++k) regs.insert(std::size_t(c.at("index").num) + std::size_t(k));
        CasPartMaterialInput in;
        in.slot = "Check"; in.shader_variant = v->second;
        for (const char* ch : {"diffuse", "normal", "specular", "alpha", "decal", "decal2"}) in.textures.emplace_back(ch, dummy);
        try {
            const auto built = build_cas_part_material(in, ctx);
            const auto& bank = built.maps.front().texture;
            std::set<std::size_t> written;
            for (std::size_t r = 0; r < 256; ++r)
                for (std::size_t k = 0; k < 4; ++k) if (word(bank, 32 + r * 4 + k) != 0x7fc00000u) written.insert(r);
            const bool hair = meta.at("program").str.starts_with("cac_hair") || meta.at("program").str.starts_with("defaulthair");
            if (word(bank, 10) != roles || word(bank, 11) != std::uint32_t(hair) || written != regs)
                fail("program " + name + ": roles " + std::to_string(word(bank, 10)) + " vs " + std::to_string(roles) + ", registers " +
                     std::to_string(written.size()) + " vs " + std::to_string(regs.size()));
            else ++ok;
        } catch (const std::exception& e) { fail("program " + name + " (" + v->second + "): " + e.what()); }
    }
    std::cout << "PROGRAMS " << ok << "/" << programs.members.size() << " bank layouts from shaders_final.big match the bindings JSON\n";
    (void)g;
}

// ==== hex colours ==== every named character variant of db.big: the in-place recolour (CasLiveSkater::retinted: the untinted bank
// with cas_part_tint_words patched in) equals the tinted build, for the program's colour mask and for a whole-item tint (word 14
// the colour, the mask white). Needs only the game data.
void check_recolour(const CasBankContext& ctx, const fs::path& game) {
    const auto db = load_attrib_database(game / "big" / "db.big");
    SkateTexture dummy; dummy.width = dummy.height = 1; dummy.rgba.assign(4, 255);
    const std::array<std::array<float, 3>, 2> tint{{{.8f, .2f, .35f}, {.5f, .1f, .2f}}};
    int ok = 0, n = 0, masked = 0;
    for (const auto& c : db.collections()) {
        if (c.class_key != attrib_hash64("material_character")) continue;
        const auto name = db.name(c.key);
        if (name.starts_with("Hash_") || attrib_hash64(name) != c.key) continue;
        CasPartMaterialInput in;
        in.slot = "Check"; in.shader_variant = name;
        for (const char* ch : {"diffuse", "normal", "specular", "alpha", "decal", "decal2"}) in.textures.emplace_back(ch, dummy);
        in.tint = tint;
        auto plain_in = in;
        plain_in.tint.reset();
        SkateTexture plain;
        try { plain = build_cas_part_material(plain_in, ctx).maps.front().texture; }
        catch (const std::exception&) { continue; } // a variant the builder cannot make: not a recolour question
        ++n;
        bool good = true;
        for (const bool whole : {false, true}) {
            auto tinted_in = in;
            tinted_in.whole_tint = whole;
            const auto tinted = build_cas_part_material(tinted_in, ctx).maps.front().texture;
            auto patched = plain;
            const auto words = cas_part_tint_words(in.shader_variant, in.tint, whole, ctx);
            if (!whole && words.size() > 1) ++masked;
            if (words.empty() || !patch_material_map_words(patched, words) || patched.rgba != tinted.rgba) {
                fail("recolour " + name + ": the in-place recolour differs from the tinted build (" + (whole ? "whole" : "colour mask") + ")");
                good = false;
            }
            if (word(tinted, native_bank_tint_word) != (whole ? host_tint_word(tint[0]) : 0u)) {
                fail("recolour " + name + ": bank word 14 (the whole-item tint) wrong");
                good = false;
            }
        }
        ok += good;
    }
    if (!n) fail("recolour: no character variant could be built");
    std::cout << "RECOLOUR " << ok << "/" << n << " character variants recolour in place exactly (" << masked << " with a colour mask)\n";
}

void check_profile(Game& g, const CasBankContext& ctx, const fs::path& txt) {
    const auto stem = (txt.parent_path() / txt.stem()).string();
    const fs::path ref = stem + ".native.s3matx", skater = stem + ".s3skater";
    if (!fs::exists(ref)) { std::cout << "SKIP " << txt.filename().string() << ": no reference " << ref.filename().string() << '\n'; return; }
    const auto profile = load_profile(txt);
    const auto want_maps = load_material_maps(ref);
    const auto want = by_material(want_maps);
    std::optional<SkaterModel> model;
    if (fs::exists(skater)) model = load_skater_model(skater);
    std::vector<MaterialMap> all;
    int parts_ok = 0;
    for (const auto& [slot, sel] : profile.selections) {
        const auto name = "Retail_" + slot;
        try {
            const double decode_before = g.decode_ms;
            auto in = part_input(g, slot, sel.first, sel.second);
            if (const auto t = profile.tints.find(slot); t != profile.tints.end()) in.tint = t->second;
            if (const auto s = profile.stamps.find(slot); s != profile.stamps.end()) {
                const auto m = g.db.materials.find(std::get<0>(s->second));
                if (m != g.db.materials.end())
                    for (const auto& [channel, id] : m->second.textures)
                        if (channel == "decal") { in.stamp = CasStamp{g.texture(id), std::get<1>(s->second), std::get<2>(s->second)}; break; }
            }
            const double decode = g.decode_ms - decode_before;
            const auto t0 = std::chrono::steady_clock::now();
            auto built = build_cas_part_material(in, ctx);
            const double bank_ms = ms_since(t0);
            std::vector<std::string> problems;
            const auto w = want.find(name);
            if (w == want.end()) problems.push_back("no reference entries");
            else if (w->second.size() != built.maps.size()) problems.push_back(std::to_string(built.maps.size()) + " maps vs " + std::to_string(w->second.size()));
            else for (std::size_t i = 0; i < built.maps.size(); ++i) if (auto d = compare_map(built.maps[i], *w->second[i]); !d.empty()) problems.push_back(d);
            std::string albedo = "albedo -";
            if (model) {
                const auto m = std::find_if(model->materials.begin(), model->materials.end(), [&](const auto& x) { return x.name == name; });
                if (m != model->materials.end() && m->albedo && m->albedo <= model->textures.size()) {
                    const auto& rt = model->textures[m->albedo - 1];
                    std::size_t diff = 0;
                    if (rt.width != built.albedo.width || rt.height != built.albedo.height) diff = SIZE_MAX;
                    else for (std::size_t i = 0; i < rt.rgba.size(); ++i) diff += rt.rgba[i] != built.albedo.rgba[i];
                    albedo = diff ? "albedo DIFF " + (diff == SIZE_MAX ? std::string("size") : std::to_string(diff) + " bytes") : "albedo ok";
                    if (diff) problems.push_back(albedo);
                }
            }
            const auto& bank = built.maps.front().texture;
            char line[256];
            std::snprintf(line, sizeof line, "  %-11s %-22s roles %02x hair %u stamp %u  decode %7.2f ms  bank %6.3f ms  %s", slot.c_str(), in.shader_variant.c_str(),
                          word(bank, 10), word(bank, 11), word(bank, 12), decode, bank_ms, albedo.c_str());
            std::cout << line << (problems.empty() ? "  OK" : "") << '\n';
            for (const auto& p : problems) fail(txt.stem().string() + " " + slot + ": " + p);
            if (problems.empty()) ++parts_ok;
            all.insert(all.end(), built.maps.begin(), built.maps.end());
        } catch (const std::exception& e) {
            if (want.contains(name)) fail(txt.stem().string() + " " + slot + ": " + e.what());
            else std::cout << "  " << slot << ": not built (" << e.what() << "), reference has none either\n";
        }
    }
    // The whole file: part_profiles' entries in selection order are the reference file when every slot was rebuilt.
    const auto out = fs::temp_directory_path() / ("cas_material_" + txt.stem().string() + ".s3matx");
    save_material_maps(all, out);
    const bool same_file = read_file(out) == read_file(ref);
    const auto back = load_material_maps(out);
    bool round_trip = back.size() == all.size();
    for (std::size_t i = 0; round_trip && i < all.size(); ++i)
        round_trip = back[i].material == all[i].material && back[i].kind == all[i].kind && back[i].texture.width == all[i].texture.width &&
                     back[i].texture.height == all[i].texture.height && back[i].texture.rgba == all[i].texture.rgba && back[i].texture.name == all[i].texture.name;
    fs::remove(out);
    if (!round_trip) fail(txt.stem().string() + ": S3MATX01 round trip");
    if (!same_file && all.size() == want_maps.size()) fail(txt.stem().string() + ": saved file differs from the reference");
    std::cout << "PROFILE " << txt.stem().string() << ": " << parts_ok << "/" << profile.selections.size() << " parts exact, file "
              << (same_file ? "byte identical" : all.size() == want_maps.size() ? "DIFFERS" : "not comparable (default entries kept)")
              << ", round trip " << (round_trip ? "ok" : "FAILED") << '\n';
}

// The shared default banks (generate_character_shader main from character-native-inputs.json, the recipe colours as
// i_modulateColor; the current file carries blank decal / decal2 like part_profiles): every entry vs the part built here.
void check_default(Game& g, const CasBankContext& ctx, const fs::path& priv) {
    const auto inputs_path = priv / "character-native-inputs.json", banks_path = priv / "character-native.s3matx";
    if (!fs::exists(inputs_path) || !fs::exists(banks_path)) { std::cout << "SKIP default skater: no inputs / shared banks\n"; return; }
    const auto inputs = read_json(inputs_path);
    const auto ref_maps = load_material_maps(banks_path);
    const auto ref = by_material(ref_maps);
    int ok = 0, n = 0;
    for (const auto& m : inputs.at("materials").items) {
        ++n;
        const auto slot = m.at("slot").str, name = "Retail_" + slot;
        CasPartMaterialInput in;
        in.slot = slot;
        in.shader_variant = m.at("rx2_shader").str.substr(m.at("rx2_shader").str.find('.') + 1);
        std::map<std::string, std::uint64_t> ids;
        for (const auto& [role, t] : m.at("decoded_textures_rgba").members) {
            ids[role] = std::stoull(t.at("texture_id").str, nullptr, 16);
            in.textures.emplace_back(role, g.texture(ids[role]));
        }
        const auto& colours = m.at("instance_modulate_colors").items;
        in.tint = std::array<std::array<float, 3>, 2>{};
        for (std::size_t k = 0; k < 2; ++k) for (std::size_t c = 0; c < 3; ++c) (*in.tint)[k][c] = static_cast<float>(colours[k].items[c].num);
        const auto r = ref.find(name);
        if (r == ref.end()) { fail("default " + slot + ": not in character-native.s3matx"); continue; }
        try {
            const auto built = build_cas_part_material(in, ctx);
            std::vector<std::string> problems;
            for (const auto* want : r->second) {
                if (want->kind == 4) { if (auto d = compare_map(built.maps.front(), *want); !d.empty()) problems.push_back(d); continue; }
                const auto got = std::find_if(built.maps.begin(), built.maps.end(), [&](const auto& x) { return x.kind == want->kind; });
                if (got == built.maps.end()) problems.push_back("kind " + std::to_string(want->kind) + " missing");
                else if (auto d = compare_map(*got, *want); !d.empty()) problems.push_back(d);
            }
            // ==== hex colours ==== the in-place recolour (CasLiveSkater::retinted) gives the tinted build's bank: the untinted bank with
            // cas_part_tint_words patched in equals it, for the program's colour mask and for a whole-item tint (word 14 the colour,
            // the mask white)
            for (const bool whole : {false, true}) {
                auto tinted_in = in, plain_in = in;
                tinted_in.whole_tint = whole;
                plain_in.tint.reset();
                const auto tinted = build_cas_part_material(tinted_in, ctx).maps.front().texture;
                auto patched = build_cas_part_material(plain_in, ctx).maps.front().texture;
                const auto words = cas_part_tint_words(in.shader_variant, in.tint, whole, ctx);
                if (words.empty() || !patch_material_map_words(patched, words) || patched.rgba != tinted.rgba)
                    problems.push_back(std::string("the in-place recolour differs from the tinted build (") + (whole ? "whole" : "colour mask") + ")");
                std::uint32_t w14 = 0;
                for (unsigned b = 0; b < 4; ++b) w14 |= std::uint32_t(tinted.rgba[native_bank_tint_word * 4 + b]) << (8 * b);
                if (w14 != (whole ? host_tint_word((*in.tint)[0]) : 0u)) problems.push_back("bank word 14 (the whole-item tint) wrong");
            }
            std::cout << "  default " << slot << " (" << in.shader_variant << ")" << (problems.empty() ? " bank + textures exact, recolours in place" : "") << '\n';
            for (const auto& p : problems) fail("default " + slot + ": " + p);
            ok += problems.empty();
        } catch (const std::exception& e) { fail("default " + slot + ": " + e.what()); }
    }
    std::cout << "DEFAULT " << ok << "/" << n << " default-skater parts match private/character-native.s3matx\n";
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 3) { std::cout << "usage: skate3_cas_material_tests <game data dir> <repo dir>\n"; return 0; }
    const fs::path game = argv[1], repo = argv[2], priv = repo / "private";
    for (const auto& p : {game / "content" / "createacharacter.big", game / "big" / "db.big", game / "big" / "shaders_final.big"})
        if (!fs::exists(p)) { std::cout << "SKIP: no " << p.string() << " (owned game data)\n"; return 0; }
    try {
        Game g{BigArchive(game / "content" / "createacharacter.big"), {}, {}, 0};
        for (const auto& e : g.cas.entries())
            if (e.path.find("recipe/createacharacter/cas_db_") != std::string::npos && e.path.ends_with(".xml")) {
                const auto xml = g.cas.read(e);
                g.db = parse_cas_db(std::string_view(reinterpret_cast<const char*>(xml.data()), xml.size()));
                break;
            }
        if (g.db.models.empty()) { std::cout << "SKIP: no cas_db recipe in createacharacter.big\n"; return 0; }
        auto t = std::chrono::steady_clock::now();
        const auto ctx = load_cas_bank_context(game, priv);
        std::printf("CONTEXT load_cas_bank_context %.1f ms (db.big VLT + shaders_final.big)\n", ms_since(t));

        const auto refs = priv / "cas" / "test-reference" / "mat";
        check_textures(g, refs / "tex");
        check_programs(g, *ctx, game, priv / "character-native-programs.json");
        check_recolour(*ctx, game);
        if (fs::is_directory(refs)) {
            std::vector<fs::path> profiles;
            for (const auto& e : fs::directory_iterator(refs)) if (e.path().extension() == ".txt") profiles.push_back(e.path());
            std::sort(profiles.begin(), profiles.end());
            for (const auto& p : profiles) check_profile(g, *ctx, p);
            if (profiles.empty()) std::cout << "SKIP profiles: no <name>.txt in " << refs.string() << '\n';
        } else std::cout << "SKIP profiles: no " << refs.string() << " (run tools/cas/cas_build.py <name>.txt <name>.s3skater there)\n";
        check_default(g, *ctx, priv);
        std::printf("TIMING %zu textures decoded in %.1f ms (%.2f ms each)\n", g.textures.size(), g.decode_ms, g.textures.empty() ? 0.0 : g.decode_ms / double(g.textures.size()));
    } catch (const std::exception& e) {
        fail(std::string("exception: ") + e.what());
    }
    std::cout << (failures ? "cas_material_tests: " + std::to_string(failures) + " FAILURES\n" : std::string("cas_material_tests: all passed\n"));
    return failures ? 1 : 0;
}
