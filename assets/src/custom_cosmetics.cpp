// SPDX-License-Identifier: GPL-3.0-only
// ==== Custom Cosmetics (HOST, Community Edition) ==== custom_cosmetics.hpp. research/modding/CUSTOM_COSMETICS.md.
#include "skate3/assets/custom_cosmetics.hpp"
#include "skate3/assets/cas_parts.hpp"
#include "skate3/assets/create_skater.hpp"
#include "skate3/io/long_path.hpp"

#include "skate3/assets/skater_model.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <variant>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <wincodec.h>
#include <wrl/client.h>
#endif

namespace skate3::assets {
namespace {

// ------------------------------------------------------------------ a small JSON reader (info.json)
struct Json {
    std::variant<std::nullptr_t, bool, double, std::string, std::vector<Json>, std::map<std::string, Json>> v;
    const std::string* str() const { return std::get_if<std::string>(&v); }
    const std::vector<Json>* arr() const { return std::get_if<std::vector<Json>>(&v); }
    const std::map<std::string, Json>* obj() const { return std::get_if<std::map<std::string, Json>>(&v); }
    const Json* at(const std::string& k) const {
        const auto* o = obj();
        if (!o) return nullptr;
        const auto i = o->find(k);
        return i == o->end() ? nullptr : &i->second;
    }
};
class JsonReader {
public:
    explicit JsonReader(std::string_view t) : t_(t) {}
    Json document() {
        if (t_.size() >= 3 && static_cast<unsigned char>(t_[0]) == 0xEF && static_cast<unsigned char>(t_[1]) == 0xBB &&
            static_cast<unsigned char>(t_[2]) == 0xBF) at_ = 3; // UTF-8 BOM
        Json j = value(0);
        space();
        if (at_ != t_.size()) fail("text after the JSON value");
        return j;
    }
private:
    [[noreturn]] void fail(const std::string& why) const {
        std::size_t line = 1;
        for (std::size_t i = 0; i < at_ && i < t_.size(); ++i) line += t_[i] == '\n';
        throw std::runtime_error("info.json line " + std::to_string(line) + ": " + why);
    }
    void space() { while (at_ < t_.size() && (t_[at_] == ' ' || t_[at_] == '\t' || t_[at_] == '\r' || t_[at_] == '\n')) ++at_; }
    bool eat(char c) { space(); if (at_ < t_.size() && t_[at_] == c) { ++at_; return true; } return false; }
    void expect(char c) { if (!eat(c)) fail(std::string("expected '") + c + "'"); }
    Json value(int depth) {
        if (depth > 32) fail("nested too deeply");
        space();
        if (at_ >= t_.size()) fail("unexpected end");
        const char c = t_[at_];
        if (c == '{') {
            ++at_;
            std::map<std::string, Json> o;
            if (eat('}')) return {o};
            do {
                space();
                if (at_ >= t_.size() || t_[at_] != '"') fail("expected a key");
                auto k = string();
                expect(':');
                o[std::move(k)] = value(depth + 1);
            } while (eat(','));
            expect('}');
            return {std::move(o)};
        }
        if (c == '[') {
            ++at_;
            std::vector<Json> a;
            if (eat(']')) return {a};
            do a.push_back(value(depth + 1)); while (eat(','));
            expect(']');
            return {std::move(a)};
        }
        if (c == '"') return {string()};
        if (t_.substr(at_, 4) == "true") { at_ += 4; return {true}; }
        if (t_.substr(at_, 5) == "false") { at_ += 5; return {false}; }
        if (t_.substr(at_, 4) == "null") { at_ += 4; return {nullptr}; }
        if (c == '-' || (c >= '0' && c <= '9')) {
            const auto start = at_;
            while (at_ < t_.size() && std::strchr("+-0123456789.eE", t_[at_])) ++at_;
            return {std::strtod(std::string(t_.substr(start, at_ - start)).c_str(), nullptr)};
        }
        fail("unexpected character");
    }
    void utf8(std::string& out, std::uint32_t cp) {
        if (cp < 0x80) out += static_cast<char>(cp);
        else if (cp < 0x800) { out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { out += static_cast<char>(0xE0 | (cp >> 12)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
        else { out += static_cast<char>(0xF0 | (cp >> 18)); out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
    }
    std::uint32_t hex4() {
        if (at_ + 4 > t_.size()) fail("short \\u escape");
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            const char h = t_[at_++];
            v = v * 16 + (h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : (fail("bad \\u escape"), 0));
        }
        return v;
    }
    std::string string() {
        ++at_; // the opening quote
        std::string out;
        while (true) {
            if (at_ >= t_.size()) fail("unterminated string");
            const char c = t_[at_++];
            if (c == '"') return out;
            if (c != '\\') { out += c; continue; }
            if (at_ >= t_.size()) fail("unterminated string");
            switch (const char e = t_[at_++]) {
            case '"': case '\\': case '/': out += e; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                std::uint32_t cp = hex4();
                if (cp >= 0xD800 && cp < 0xDC00 && t_.substr(at_, 2) == "\\u") {
                    at_ += 2;
                    const auto lo = hex4();
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                }
                utf8(out, cp);
                break;
            }
            default: fail("bad escape");
            }
        }
    }
    std::string_view t_;
    std::size_t at_ = 0;
};

std::string lower(std::string_view s) {
    std::string out(s);
    for (auto& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}
std::string trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return std::string(s);
}
std::string hex16(std::uint64_t v) {
    char out[17];
    std::snprintf(out, sizeof out, "%016llx", static_cast<unsigned long long>(v));
    return out;
}
std::uint64_t fnv1a64(std::string_view s) {
    std::uint64_t h = 0xcbf29ce484222325ull;
    for (const char c : s) { h ^= static_cast<std::uint8_t>(c); h *= 0x100000001b3ull; }
    return h;
}
// "0x9ca4448c26d404ce" or 16 hex digits -> the id; nullopt for anything else.
std::optional<std::uint64_t> parse_id(std::string_view s) {
    if (s.starts_with("0x") || s.starts_with("0X")) s.remove_prefix(2);
    else if (s.size() != 16) return std::nullopt;
    if (s.empty() || s.size() > 16) return std::nullopt;
    std::uint64_t v = 0;
    for (const char c : s) {
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return std::nullopt;
        v = v * 16 + static_cast<std::uint64_t>(d);
    }
    return v;
}
std::string text_field(const Json& j, const char* key) {
    const auto* v = j.at(key);
    if (!v) return {};
    if (const auto* s = v->str()) return trim(*s);
    throw std::runtime_error(std::string("\"") + key + "\" must be text");
}
bool image_name(const std::filesystem::path& p) {
    const auto e = lower(p.extension().string());
    return e == ".png" || e == ".jpg" || e == ".jpeg";
}
// A pack file named in info.json: under mod/ first (the .sce layout), then the pack folder. Never outside the pack.
std::filesystem::path pack_file(const std::filesystem::path& root, const std::string& name, const char* what) {
    const std::filesystem::path rel = std::filesystem::path(std::u8string(name.begin(), name.end())).lexically_normal();
    if (name.empty() || rel.is_absolute() || rel.has_root_name() || rel.has_root_directory() || rel.empty() ||
        rel.begin()->string() == "..")
        throw std::runtime_error(std::string(what) + " \"" + name + "\" must be a file inside the pack");
    if (!image_name(rel)) throw std::runtime_error(std::string(what) + " \"" + name + "\" must be a .png or .jpg");
    std::error_code ec;
    for (const auto& base : {root / "mod", root}) {
        const auto p = base / rel;
        if (skate3::io::is_regular_file(p, ec)) return p;
    }
    throw std::runtime_error(std::string(what) + " \"" + name + "\" is not in the pack (looked in mod/ and the pack folder)");
}

// ------------------------------------------------------------------ aliases
// The retail model names (createacharacter cas_db .xml <mod n=...>) each alias stands for; the first the game data has wins.
// Picked from the base game's cas_db (research/modding/CUSTOM_COSMETICS.md lists them with their ids and slots).
#define CE_MODELS(name, ...) constexpr std::string_view name[] = {__VA_ARGS__}
CE_MODELS(m_skateboard, "skateboard");
CE_MODELS(m_deck, "skateboard");
CE_MODELS(m_wheels, "skatewheel");
CE_MODELS(m_trucks, "skatetruck");
CE_MODELS(m_shortsleeve_male, "shortsleeve_tshirt_medium_hem_male");
CE_MODELS(m_shortsleeve_female, "shortsleeve_tshirt_female");
CE_MODELS(m_longsleeve_male, "longsleeve_tshirt_low_hem_male");
CE_MODELS(m_longsleeve_female, "longsleeve_shirt_female");
CE_MODELS(m_tanktop_male, "tanktop");
CE_MODELS(m_tanktop_female, "tanktop_long_female");
CE_MODELS(m_polo_male, "shortsleeve_polo_shirt_male");
CE_MODELS(m_polo_female, "shortsleeve_polo_female");
CE_MODELS(m_buttonshirt_male, "shortsleeve_buttonup_shirt_closed_male");
CE_MODELS(m_buttonshirt_female, "shortsleeve_buttonup_shirt_closed_female");
CE_MODELS(m_longsleeve_buttonshirt_male, "shirt_ls_buttonup_male");
CE_MODELS(m_longsleeve_buttonshirt_female, "shirt_ls_buttonup_female");
CE_MODELS(m_hoodie_male, "hoodie_baggy_pullover_male");
CE_MODELS(m_hoodie_female, "hoodie_hooddown_pullover");
CE_MODELS(m_zip_hoodie_male, "hoodie_zipup_male");
CE_MODELS(m_zip_hoodie_female, "hoodie_zipup_female");
CE_MODELS(m_sweater_male, "sweater_pullover_male");
CE_MODELS(m_sweater_female, "sweater_pullover_female");
CE_MODELS(m_jacket_male, "track_jacket_closed_male");
CE_MODELS(m_jacket_female, "track_jacket_closed");
CE_MODELS(m_windbreaker_male, "windbreaker_closed_male");
CE_MODELS(m_jeans_male, "denim_straight_leg_pants_male");
CE_MODELS(m_jeans_female, "straight_leg_denim_pants_female");
CE_MODELS(m_skinny_jeans_male, "denim_tight_pants_male");
CE_MODELS(m_skinny_jeans_female, "denim_tight_famle");
CE_MODELS(m_baggy_jeans_male, "jeans_straight_leg_baggy_low_waistline_male1");
CE_MODELS(m_cargo_pants_male, "cargo_pants_male");
CE_MODELS(m_sweatpants_female, "wide_sweat_pants_female");
CE_MODELS(m_shorts_male, "long_shorts_male");
CE_MODELS(m_shorts_female, "shorts_denimfrayed_female");
CE_MODELS(m_cargo_shorts_male, "cargo_shorts1_male");
CE_MODELS(m_cargo_shorts_female, "cargo_shorts_female");
CE_MODELS(m_cap_male, "fitted_cap_male");
CE_MODELS(m_cap_female, "fitted_cap_female");
CE_MODELS(m_cap_backwards_male, "fitted_cap_male_4_backward");
CE_MODELS(m_cap_backwards_female, "fitted_cap_female_4_backward");
CE_MODELS(m_snapback_male, "new_era_hat_male");
CE_MODELS(m_snapback_female, "new_era_female");
CE_MODELS(m_trucker_hat_male, "trucker_cap_male");
CE_MODELS(m_trucker_hat_female, "trucker_cap_female");
CE_MODELS(m_beanie_male, "beanie_hat_male");
CE_MODELS(m_beanie_female, "beanie_hat_female");
CE_MODELS(m_bucket_hat_male, "bucket_hat_male");
CE_MODELS(m_bucket_hat_female, "bucket_hat_female");
CE_MODELS(m_helmet_male, "helmet_generic_male");
CE_MODELS(m_helmet_female, "helmet_generic_female");
CE_MODELS(m_shoes, "skate_shoes");
CE_MODELS(m_hightops, "sk8_hi");
CE_MODELS(m_socks_male, "regular_socks");
CE_MODELS(m_socks_female, "regular_socks_female");
CE_MODELS(m_knee_socks_male, "kneehigh_socks");
CE_MODELS(m_knee_socks_female, "kneehigh_socks_female");
#undef CE_MODELS

constexpr CustomCosmeticAlias kAliases[] = {
    {"skateboard", "SkateBoard", "the stock deck (grip on top, graphic underneath)", m_skateboard},
    {"deck", "SkateBoard", "the same as skateboard", m_deck},
    {"wheels", "SkateWheel", "the stock wheels", m_wheels},
    {"trucks", "SkateTruck", "the stock trucks", m_trucks},
    {"shortsleeve_male", "OuterTorso", "short-sleeve T-shirt (male)", m_shortsleeve_male},
    {"shortsleeve_female", "OuterTorso", "short-sleeve T-shirt (female)", m_shortsleeve_female},
    {"longsleeve_male", "OuterTorso", "long-sleeve T-shirt (male)", m_longsleeve_male},
    {"longsleeve_female", "OuterTorso", "long-sleeve T-shirt (female)", m_longsleeve_female},
    {"tanktop_male", "OuterTorso", "tank top (male)", m_tanktop_male},
    {"tanktop_female", "OuterTorso", "tank top (female)", m_tanktop_female},
    {"polo_male", "OuterTorso", "polo shirt (male)", m_polo_male},
    {"polo_female", "OuterTorso", "polo shirt (female)", m_polo_female},
    {"buttonshirt_male", "OuterTorso", "short-sleeve button shirt (male)", m_buttonshirt_male},
    {"buttonshirt_female", "OuterTorso", "short-sleeve button shirt (female)", m_buttonshirt_female},
    {"longsleeve_buttonshirt_male", "OuterTorso", "long-sleeve button shirt (male)", m_longsleeve_buttonshirt_male},
    {"longsleeve_buttonshirt_female", "OuterTorso", "long-sleeve button shirt (female)", m_longsleeve_buttonshirt_female},
    {"hoodie_male", "OuterTorso", "pullover hoodie (male)", m_hoodie_male},
    {"hoodie_female", "OuterTorso", "pullover hoodie (female)", m_hoodie_female},
    {"zip_hoodie_male", "OuterTorso", "zip-up hoodie (male)", m_zip_hoodie_male},
    {"zip_hoodie_female", "OuterTorso", "zip-up hoodie (female)", m_zip_hoodie_female},
    {"sweater_male", "OuterTorso", "pullover sweater (male)", m_sweater_male},
    {"sweater_female", "OuterTorso", "pullover sweater (female)", m_sweater_female},
    {"jacket_male", "OuterTorso", "track jacket, closed (male)", m_jacket_male},
    {"jacket_female", "OuterTorso", "track jacket, closed (female)", m_jacket_female},
    {"windbreaker_male", "OuterTorso", "windbreaker, closed (male)", m_windbreaker_male},
    {"jeans_male", "Pants", "straight-leg jeans (male)", m_jeans_male},
    {"jeans_female", "Pants", "straight-leg jeans (female)", m_jeans_female},
    {"skinny_jeans_male", "Pants", "tight jeans (male)", m_skinny_jeans_male},
    {"skinny_jeans_female", "Pants", "tight jeans (female)", m_skinny_jeans_female},
    {"baggy_jeans_male", "Pants", "baggy low jeans (male)", m_baggy_jeans_male},
    {"cargo_pants_male", "Pants", "cargo pants (male)", m_cargo_pants_male},
    {"sweatpants_female", "Pants", "wide sweatpants (female)", m_sweatpants_female},
    {"shorts_male", "Pants", "long shorts (male)", m_shorts_male},
    {"shorts_female", "Pants", "frayed denim shorts (female)", m_shorts_female},
    {"cargo_shorts_male", "Pants", "cargo shorts (male)", m_cargo_shorts_male},
    {"cargo_shorts_female", "Pants", "cargo shorts (female)", m_cargo_shorts_female},
    {"cap_male", "Hat", "fitted cap, forwards (male)", m_cap_male},
    {"cap_female", "Hat", "fitted cap, forwards (female)", m_cap_female},
    {"cap_backwards_male", "Hat", "fitted cap, backwards (male)", m_cap_backwards_male},
    {"cap_backwards_female", "Hat", "fitted cap, backwards (female)", m_cap_backwards_female},
    {"snapback_male", "Hat", "New Era cap (male)", m_snapback_male},
    {"snapback_female", "Hat", "New Era cap (female)", m_snapback_female},
    {"trucker_hat_male", "Hat", "trucker cap (male)", m_trucker_hat_male},
    {"trucker_hat_female", "Hat", "trucker cap (female)", m_trucker_hat_female},
    {"beanie_male", "Hat", "beanie (male)", m_beanie_male},
    {"beanie_female", "Hat", "beanie (female)", m_beanie_female},
    {"bucket_hat_male", "Hat", "bucket hat (male)", m_bucket_hat_male},
    {"bucket_hat_female", "Hat", "bucket hat (female)", m_bucket_hat_female},
    {"helmet_male", "Hat", "skate helmet (male)", m_helmet_male},
    {"helmet_female", "Hat", "skate helmet (female)", m_helmet_female},
    {"shoes", "Feet", "skate shoes (both)", m_shoes},
    {"hightops", "Feet", "high-top shoes (both)", m_hightops},
    {"socks_male", "Sock", "regular socks (male)", m_socks_male},
    {"socks_female", "Sock", "regular socks (female)", m_socks_female},
    {"knee_socks_male", "Sock", "knee-high socks (male)", m_knee_socks_male},
    {"knee_socks_female", "Sock", "knee-high socks (female)", m_knee_socks_female},
};

// ------------------------------------------------------------------ the registry
struct Registry {
    std::mutex mutex;
    std::filesystem::path dir;
    std::vector<CustomCosmetic> items;
    std::unordered_map<std::uint64_t, std::size_t> by_material, by_texture;
};
Registry& registry() { static Registry r; return r; }

std::string attribute(const CasDbModel& m, const CasDbMaterial& mat, std::string_view key) {
    auto v = mat.attribute(key); // the part's value: the model's cas ud overlaid by the material's non-empty one
    return v.empty() ? m.attribute(key) : v;
}
bool has_diffuse(const CasDbMaterial& m) {
    return std::any_of(m.textures.begin(), m.textures.end(), [](const auto& t) { return t.first == "diffuse"; });
}
const CasDbModel::Lod* lod0(const CasDbModel& m) {
    for (const auto& l : m.lods) if (l.index == 0) return &l;
    return nullptr;
}

#ifdef _WIN32
struct Com {
    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~Com() { if (SUCCEEDED(result)) CoUninitialize(); }
    bool ok() const { return SUCCEEDED(result) || result == RPC_E_CHANGED_MODE; }
};
#endif
std::uint32_t pow2_floor(std::uint32_t v, std::uint32_t cap) {
    std::uint32_t p = 4;
    while (p * 2 <= v && p * 2 <= cap) p *= 2;
    return p;
}

} // namespace

// ------------------------------------------------------------------ packs
CustomCosmeticMaps find_custom_cosmetic_maps(const std::filesystem::path& image) {
    CustomCosmeticMaps maps;
    std::string base = lower(image.stem().string());
    for (const std::string_view colour : {"_basecolor", "_base_color", "_albedo", "_diffuse", "_color", "_colour", "_col"})
        if (base.size() > colour.size() && base.ends_with(colour)) { base.resize(base.size() - colour.size()); break; }
    // the folder's image files by lower-case name
    std::unordered_map<std::string, std::filesystem::path> files;
    std::error_code ec;
    for (skate3::io::directory_iterator it(image.parent_path(), ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec) && image_name(it->path())) files.emplace(lower(it->path().stem().string()), it->path());
    const auto find = [&](std::initializer_list<std::string_view> suffixes, std::filesystem::path& out) {
        for (const auto s : suffixes)
            if (const auto f = files.find(base + std::string(s)); f != files.end() && f->second != image) { out = f->second; return std::string(s); }
        return std::string();
    };
    const auto normal = find({"_normal", "_normal_dx", "_normaldx", "_nrm", "_normal_directx", "_normal_gl", "_normalgl", "_normal_ogl",
                              "_normal_opengl"}, maps.normal);
    maps.normal_opengl = normal.find("gl") != std::string::npos;
    find({"_roughness", "_rough"}, maps.roughness);
    find({"_metallic", "_metalness", "_metal"}, maps.metallic);
    find({"_ao", "_occlusion", "_ambientocclusion", "_ambient_occlusion"}, maps.ao);
    find({"_emissive", "_emission"}, maps.emissive);
    return maps;
}

CustomCosmeticPack parse_custom_cosmetic_pack(std::string_view info_json, const std::filesystem::path& root) {
    const Json j = JsonReader(info_json).document();
    if (!j.obj()) throw std::runtime_error("info.json must hold a JSON object");
    CustomCosmeticPack pack;
    pack.root = root;
    pack.id = text_field(j, "id");
    pack.name = text_field(j, "name");
    pack.version = text_field(j, "version");
    pack.author = text_field(j, "author");
    if (pack.id.empty()) throw std::runtime_error("\"id\" is missing");
    if (pack.name.empty()) pack.name = pack.id;
    if (const auto type = lower(text_field(j, "type")); type != "cosmetics_texture")
        throw std::runtime_error("\"type\" is \"" + type + "\", not \"cosmetics_texture\"");
    const auto* data = j.at("cosmetic_data");
    if (!data || !data->arr() || data->arr()->empty()) throw std::runtime_error("\"cosmetic_data\" must be a list of at least one item");
    std::size_t n = 0;
    for (const auto& e : *data->arr()) {
        ++n;
        try {
            if (!e.obj()) throw std::runtime_error("must be an object");
            CustomCosmeticItem item;
            item.name = text_field(e, "name");
            item.model = lower(text_field(e, "model"));
            item.material = lower(text_field(e, "material"));
            item.category = lower(text_field(e, "cosmetic_category"));
            if (item.category.empty()) item.category = lower(text_field(e, "comsetic_category")); // the launcher example's spelling
            const auto image = text_field(e, "image_file");
            if (image.empty()) throw std::runtime_error("\"image_file\" is missing");
            if (item.model.empty()) throw std::runtime_error("\"model\" is missing (an alias such as skateboard, a model name or 0x<id>)");
            item.image = pack_file(root, image, "image_file");
            if (const auto thumb = text_field(e, "thumbnail"); !thumb.empty()) {
                try { item.thumbnail = pack_file(root, thumb, "thumbnail"); }
                catch (const std::exception&) {} // the image stands in for a missing thumbnail
            }
            item.key = text_field(e, "id");
            if (item.key.empty()) item.key = lower(image);
            if (item.name.empty()) item.name = item.image.stem().string();
            if (!item.category.empty() && custom_cosmetic_category_slots(item.category).empty())
                throw std::runtime_error("unknown \"cosmetic_category\" \"" + item.category + "\"");
            // ==== PBR maps ==== named in info.json (a named map must be there), else found beside the image by name
            bool named = false;
            for (const auto& [field, target] : {std::pair{"normal_file", &item.maps.normal}, std::pair{"roughness_file", &item.maps.roughness},
                                                std::pair{"metallic_file", &item.maps.metallic}, std::pair{"ao_file", &item.maps.ao},
                                                std::pair{"emissive_file", &item.maps.emissive}})
                if (const auto file = text_field(e, field); !file.empty()) { *target = pack_file(root, file, field); named = true; }
            if (!named) item.maps = find_custom_cosmetic_maps(item.image);
            if (const auto format = lower(text_field(e, "normal_format")); !format.empty()) {
                if (format != "directx" && format != "dx" && format != "opengl" && format != "gl")
                    throw std::runtime_error("\"normal_format\" must be \"directx\" or \"opengl\"");
                item.maps.normal_opengl = format == "opengl" || format == "gl";
            }
            const auto shading = lower(text_field(e, "shading"));
            if (!shading.empty() && shading != "pbr" && shading != "game")
                throw std::runtime_error("\"shading\" must be \"pbr\" or \"game\"");
            item.pbr = shading.empty() ? item.maps.any() : shading == "pbr";
            pack.items.push_back(std::move(item));
        } catch (const std::exception& ex) {
            throw std::runtime_error("cosmetic_data item " + std::to_string(n) + ": " + ex.what());
        }
    }
    // the pack's thumb.png (the launcher's picture of it) is the Edit Skater picture of a one-item pack that names none; a pack of
    // several items keeps each item's own image (all the same picture would not tell them apart) unless an item names thumb.png
    if (std::error_code ec; pack.items.size() == 1 && pack.items[0].thumbnail.empty() && skate3::io::is_regular_file(root / "thumb.png", ec))
        pack.items[0].thumbnail = root / "thumb.png";
    return pack;
}

std::vector<CustomCosmeticPack> read_custom_cosmetic_packs(const std::filesystem::path& dir, std::vector<std::string>* log) {
    std::vector<CustomCosmeticPack> packs;
    std::error_code ec;
    if (dir.empty() || !skate3::io::is_directory(dir, ec)) return packs;
    std::vector<std::filesystem::path> folders;
    for (skate3::io::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_directory(ec)) folders.push_back(it->path());
    std::sort(folders.begin(), folders.end());
    for (const auto& f : folders) {
        const auto info = f / "info.json";
        if (!skate3::io::is_regular_file(info, ec)) continue;
        try {
            skate3::io::ifstream in(info, std::ios::binary);
            std::ostringstream text;
            text << in.rdbuf();
            auto pack = parse_custom_cosmetic_pack(text.str(), f);
            if (std::any_of(packs.begin(), packs.end(), [&](const auto& p) { return p.id == pack.id; }))
                throw std::runtime_error("another pack has the id \"" + pack.id + "\"");
            packs.push_back(std::move(pack));
        } catch (const std::exception& e) {
            if (log) log->push_back("pack " + f.filename().string() + " not loaded: " + e.what());
        }
    }
    return packs;
}

std::span<const CustomCosmeticAlias> custom_cosmetic_aliases() { return kAliases; }

std::vector<std::string_view> custom_cosmetic_category_slots(std::string_view category) {
    const auto c = lower(category);
    if (c == "skateboard" || c == "deck" || c == "board") return {"SkateBoard"};
    if (c == "wheels" || c == "wheel") return {"SkateWheel"};
    if (c == "trucks" || c == "truck") return {"SkateTruck"};
    if (c == "shirt" || c == "tshirt" || c == "t-shirt" || c == "top" || c == "hoodie" || c == "jacket" || c == "sweater" ||
        c == "longsleeve" || c == "shortsleeve" || c == "buttonshirt" || c == "tanktop")
        return {"OuterTorso", "InnerTorso"};
    if (c == "pants" || c == "trousers" || c == "jeans" || c == "shorts") return {"Pants"};
    if (c == "hat" || c == "hats" || c == "cap" || c == "beanie") return {"Hat"};
    if (c == "shoes" || c == "feet" || c == "shoe") return {"Feet"};
    if (c == "socks" || c == "sock") return {"Sock"};
    if (c == "glasses") return {"Glasses"};
    if (c == "gloves" || c == "wrist") return {"WristItem"};
    if (c == "accessory" || c == "accessories") return {"Accessory"};
    return {};
}

// ------------------------------------------------------------------ the registry
void set_custom_cosmetics_dir(std::filesystem::path dir) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    r.dir = std::move(dir);
}
std::filesystem::path custom_cosmetics_dir() {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    return r.dir;
}

std::size_t apply_custom_cosmetics(CasDb& db) {
    const auto dir = custom_cosmetics_dir();
    if (dir.empty()) return 0;
    std::error_code ec;
    if (!skate3::io::is_directory(dir, ec)) {
        std::cout << "CUSTOM_COSMETICS no packs folder " << std::filesystem::absolute(dir, ec).string() << '\n';
        return apply_custom_cosmetics(db, {}, nullptr);
    }
    std::vector<std::string> log;
    const auto packs = read_custom_cosmetic_packs(dir, &log);
    for (const auto& line : log) std::cout << "CUSTOM_COSMETICS " << line << '\n';
    log.clear();
    const auto n = apply_custom_cosmetics(db, packs, &log);
    for (const auto& line : log) std::cout << "CUSTOM_COSMETICS " << line << '\n';
    std::cout << "CUSTOM_COSMETICS " << n << " items from " << packs.size() << " packs in " << dir.string() << '\n';
    return n;
}

std::size_t apply_custom_cosmetics(CasDb& db, std::span<const CustomCosmeticPack> packs, std::vector<std::string>* log) {
    const auto say = [&](std::string line) { if (log) log->push_back(std::move(line)); };
    std::vector<CustomCosmetic> items;
    for (const auto& pack : packs)
        for (const auto& item : pack.items) {
            const auto where = pack.id + " \"" + item.name + "\": ";
            // the model: an id, an alias, else a cas_db model name
            const CasDbModel* model = nullptr;
            std::uint64_t model_id = 0;
            if (const auto id = parse_id(item.model)) {
                if (const auto m = db.models.find(*id); m != db.models.end()) { model = &m->second; model_id = *id; }
                else { say(where + "the game has no model " + item.model); continue; }
            } else {
                std::vector<std::string_view> names;
                const auto alias = std::find_if(std::begin(kAliases), std::end(kAliases), [&](const auto& a) { return a.alias == item.model; });
                if (alias != std::end(kAliases)) names.assign(alias->models.begin(), alias->models.end());
                else names.push_back(item.model);
                for (const auto name : names) {
                    for (const auto k : db.model_order) {
                        const auto& m = db.models.at(k);
                        if (lower(m.name) == name) { model = &m; model_id = k; break; }
                    }
                    if (model) break;
                }
                if (!model) {
                    say(where + (alias != std::end(kAliases) ? "the alias \"" + item.model + "\" names no model this game has"
                                                             : "\"" + item.model + "\" is not an alias, a model name or a 0x model id"));
                    continue;
                }
            }
            if (!item.category.empty()) {
                const auto slots = custom_cosmetic_category_slots(item.category);
                if (std::find(slots.begin(), slots.end(), model->slot) == slots.end())
                    say(where + "\"" + item.category + "\" does not match the model's slot " + model->slot + " (the model's slot is used)");
            }
            const auto* l0 = lod0(*model);
            if (!l0 || l0->instances.empty()) { say(where + "the model " + model->name + " has no LOD 0 materials"); continue; }
            // the base variant: the one asked for, else the first of the model's first <matinst> with a diffuse map, preferring a
            // shop variant (not IsUsedInGame: the one Edit Skater lists) that is not colourized
            std::uint64_t base = 0;
            if (!item.material.empty()) {
                const auto want = parse_id(item.material);
                bool listed = false;
                if (want) for (const auto& inst : l0->instances) for (const auto& [v, n] : inst) listed = listed || v == *want;
                if (!want || !listed) { say(where + "\"material\" " + item.material + " is not one of " + model->name + "'s variants"); continue; }
                base = *want;
            } else {
                int best = -1;
                for (const auto& [v, n] : l0->instances[0]) {
                    const auto m = db.materials.find(v);
                    if (is_custom_cosmetic_material(v)) continue; // an earlier item on this model
                    if (m == db.materials.end() || !has_diffuse(m->second) || m->second.shader == "pedestrian_low") continue;
                    const auto yes = [&](std::string_view k) { const auto a = attribute(*model, m->second, k); return a == "1" || a == "on" || a == "yes"; };
                    const int score = (yes("IsColourizable") ? 0 : 2) + (yes("IsUsedInGame") ? 0 : 1);
                    if (score > best) { best = score; base = v; }
                }
                if (!base) { say(where + "the model " + model->name + " has no variant with a diffuse map"); continue; }
            }
            const auto base_mat = db.materials.find(base);
            if (base_mat == db.materials.end() || !has_diffuse(base_mat->second)) { say(where + "variant " + hex16(base) + " has no diffuse map"); continue; }
            const auto low = fnv1a64(pack.id + '\n' + item.key + '\n' + hex16(model_id)) & 0x0000FFFFFFFFFFFFull;
            const std::uint64_t material = custom_cosmetic_material_tag | low, texture = custom_cosmetic_texture_tag | low;
            if (db.materials.contains(material)) { say(where + "is the same item as one already loaded (same pack id, image and model)"); continue; }
            CasDbMaterial clone = base_mat->second;
            for (auto& [channel, id] : clone.textures) if (channel == "diffuse") id = texture;
            clone.attributes["IsUsedInGame"] = "1";        // rendered as itself in the game (no AlternateMaterialName partner)
            clone.attributes.erase("AlternateMaterialName");
            clone.attributes["IsColourizable"] = "0";      // the image's own colours, never tinted
            db.materials.emplace(material, std::move(clone));
            auto& model_rw = db.models.at(model_id);
            for (auto& l : model_rw.lods)                    // LOD 0's first <matinst> offers it (the save recipe's decal check)
                if (l.index == 0 && !l.instances.empty()) { l.instances[0].emplace_back(material, "ce_cosmetic_" + hex16(material)); break; }
            // ==== wear styles ==== (HOST, user 2026-11-28: "if say someone picks like shortsleeve tshirt it default gives it the
            // alternate modes cause all of the different "modes" use the same uvs so having the same texture is fine") The base
            // variant's wear-style group as Edit Skater forms it (PartDb::wear_style_group, CreateSkaterScreen::wear_alternates:
            // the StyleSubcategory, a hat without one its MaterialVariantName; same slot and gender, not IsUsedInGame) on each
            // other model of the slot: that model's member variant, its diffuse swapped for this item's image (the same texture
            // id), as another material of the item. Only the slots Edit Skater folds into one grid entry (PruneWearStyles: tops,
            // pants, hats); decks have no styles.
            std::vector<CustomCosmetic::Style> styles;
            if (model->slot == "OuterTorso" || model->slot == "Pants" || model->slot == "Hat") {
                const auto present = [](const std::string& v) { return !v.empty() && v != "-"; };
                const bool hat = model->slot == "Hat";
                std::string base_name;
                for (const auto& inst : l0->instances) for (const auto& [v, n] : inst) if (v == base && base_name.empty()) base_name = n;
                const auto sub = attribute(*model, base_mat->second, "StyleSubcategory");
                const std::string key = present(sub) ? sub : hat ? base_name : std::string();
                const auto gender = attribute(*model, base_mat->second, "Gender");
                const auto yes = [](const std::string& v) { const auto l = lower(v); return l == "1" || l == "true" || l == "yes"; };
                if (!key.empty())
                    for (const auto other : db.model_order) {
                        const auto& om = db.models.at(other);
                        if (other == model_id || om.slot != model->slot) continue;
                        const auto* ol = lod0(om);
                        if (!ol) continue;
                        std::uint64_t pick = 0;
                        for (const auto& inst : ol->instances) {
                            for (const auto& [v, n] : inst) {
                                const auto m = db.materials.find(v);
                                if (is_custom_cosmetic_material(v) || m == db.materials.end() || !has_diffuse(m->second)) continue;
                                if (yes(attribute(om, m->second, "IsUsedInGame")) || attribute(om, m->second, "Gender") != gender) continue;
                                const auto s = attribute(om, m->second, "StyleSubcategory");
                                if (hat && !present(sub) ? (present(s) ? s == key : n == key) : s == key) { pick = v; break; }
                            }
                            if (pick) break;
                        }
                        if (!pick) continue;
                        const auto style_low = fnv1a64(pack.id + '\n' + item.key + '\n' + hex16(model_id) + "\nstyle\n" + hex16(other)) &
                                               0x0000FFFFFFFFFFFFull;
                        const std::uint64_t style = custom_cosmetic_material_tag | style_low;
                        if (db.materials.contains(style)) continue;
                        CasDbMaterial copy = db.materials.at(pick);
                        for (auto& [channel, id] : copy.textures) if (channel == "diffuse") id = texture;
                        copy.attributes["IsUsedInGame"] = "1";
                        copy.attributes.erase("AlternateMaterialName");
                        copy.attributes["IsColourizable"] = "0";
                        db.materials.emplace(style, std::move(copy));
                        for (auto& l : db.models.at(other).lods)
                            if (l.index == 0 && !l.instances.empty()) { l.instances[0].emplace_back(style, "ce_cosmetic_" + hex16(style)); break; }
                        styles.push_back({other, pick, style, om.name});
                    }
            }
            CustomCosmetic c;
            c.styles = std::move(styles);
            c.pack = pack.id;
            c.pack_name = pack.name;
            c.name = item.name;
            c.slot = model->slot;
            c.image = item.image;
            c.thumbnail = item.thumbnail;
            c.model = model_id;
            c.base_material = base;
            c.material = material;
            c.texture = texture;
            c.model_name = model->name;
            c.maps = item.maps;
            c.pbr = item.pbr;
            std::string style_names;
            for (const auto& s : c.styles) style_names += (style_names.empty() ? "" : ", ") + s.model_name;
            say("loaded " + where + model->slot + " " + model->name + " (0x" + hex16(model_id) + "), from variant 0x" + hex16(base) +
                ", item 0x" + hex16(material) + (c.styles.empty() ? std::string() : "; wear styles: " + style_names));
            items.push_back(std::move(c));
        }
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    r.items = std::move(items);
    r.by_material.clear();
    r.by_texture.clear();
    for (std::size_t i = 0; i < r.items.size(); ++i) {
        r.by_material[r.items[i].material] = i;
        for (const auto& s : r.items[i].styles) r.by_material[s.material] = i; // its wear styles: the same item
        r.by_texture[r.items[i].texture] = i;
    }
    return r.items.size();
}

std::size_t add_custom_cosmetic_parts(cac::PartDb& parts) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    std::size_t added = 0;
    // the item's part (its wear-style group's default) and its wear styles' (the same group, listed under it in Edit Clothing)
    const auto add_part = [&](const cac::Part& base, const std::string& material, const std::string& group, bool primary,
                              const std::string& thumbnail) {
        cac::Part p = base;
        p.index = -1;
        p.material = material;
        p.cost = 0;
        p.flags[cac::is_colourizable] = 1; // ==== hex colours ==== (HOST) the colour row tints the whole image (cas_live_skater)
        p.flags[cac::is_default] = 0;
        p.flags[cac::is_default_wear_style] = primary ? 1 : 0;
        p.flags[cac::is_used_in_game] = 0;
        const auto own = parts.add_string(group);
        p.fields[cac::style_subcategory] = own;       // the item's own wear-style group: one grid entry, its styles under it
        p.fields[cac::material_variant_name] = own;
        p.fields[cac::alternate_material_name] = own; // GetInGamePart finds itself (same ModelName and MaterialVariantName)
        p.fields[cac::unlock] = cac::missing16;       // never locked
        p.fields[cac::sponsor_unlock] = cac::missing16;
        p.fields[cac::description_id] = cac::missing16;
        p.thumbnail = thumbnail;
        parts.add_part(std::move(p));
    };
    for (const auto& c : r.items) {
        const auto model = hex16(c.model), material = hex16(c.material);
        if (parts.find(model, material)) continue;
        const cac::Part* base = parts.find(model, hex16(c.base_material));
        if (!base) // another listed variant of the model gives the fit and the menu
            for (const auto& p : parts.parts)
                if (p.model == model && (!base || (base->flag(cac::is_used_in_game) && !p.flag(cac::is_used_in_game)))) base = &p;
        if (!base) {
            std::cout << "CUSTOM_COSMETICS " << c.pack << " \"" << c.name << "\": " << c.model_name
                      << " is not in Edit Skater's part table (the game never lists it): not added\n";
            continue;
        }
        const auto group = "ce_cosmetic_" + material, thumbnail = std::string(custom_cosmetic_thumbnail_prefix) + material;
        add_part(*base, material, group, true, thumbnail);
        ++added;
        for (const auto& s : c.styles) // a style whose retail part is not in the table (a pack not installed) is left out
            if (const auto* style_base = parts.find(hex16(s.model), hex16(s.base_material));
                style_base && !parts.find(hex16(s.model), hex16(s.material)))
                add_part(*style_base, hex16(s.material), group, false, thumbnail);
    }
    if (added) std::cout << "CUSTOM_COSMETICS " << added << " items in Edit Skater\n";
    return added;
}

std::span<const CustomCosmetic> custom_cosmetics() { return registry().items; }

const CustomCosmetic* custom_cosmetic_by_material(std::uint64_t material) {
    if (!is_custom_cosmetic_material(material)) return nullptr;
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    const auto i = r.by_material.find(material);
    return i == r.by_material.end() ? nullptr : &r.items[i->second];
}
const CustomCosmetic* custom_cosmetic_by_material(std::string_view material_hex) {
    const auto id = parse_id(material_hex);
    return id ? custom_cosmetic_by_material(*id) : nullptr;
}

std::optional<SkateTexture> load_custom_cosmetic_texture(std::uint64_t texture) {
    if (!is_custom_cosmetic_texture(texture)) return std::nullopt;
    std::filesystem::path image;
    {
        auto& r = registry();
        std::lock_guard lock(r.mutex);
        const auto i = r.by_texture.find(texture);
        if (i == r.by_texture.end()) return std::nullopt;
        image = r.items[i->second].image;
    }
    auto full = decode_image_file(image, 0, 0);
    if (!full) return std::nullopt;
    const auto w = pow2_floor(full->width, 2048), h = pow2_floor(full->height, 2048);
    if (w == full->width && h == full->height) { full->name = "custom_cosmetic_" + hex16(texture); return full; }
    auto scaled = decode_image_file(image, w, h);
    if (scaled) scaled->name = "custom_cosmetic_" + hex16(texture);
    return scaled;
}

const CustomCosmetic* custom_cosmetic_by_texture(std::uint64_t texture) {
    if (!is_custom_cosmetic_texture(texture)) return nullptr;
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    const auto i = r.by_texture.find(texture);
    return i == r.by_texture.end() ? nullptr : &r.items[i->second];
}

void copy_custom_cosmetic_gloss(SkateTexture& image, const SkateTexture& retail) {
    if (!image.width || !image.height || !retail.width || !retail.height) return;
    if (retail.rgba.size() < std::size_t(retail.width) * retail.height * 4 || image.rgba.size() < std::size_t(image.width) * image.height * 4) return;
    const auto at = [&](std::uint32_t x, std::uint32_t y) { return float(retail.rgba[(std::size_t(y) * retail.width + x) * 4 + 3]); };
    for (std::uint32_t y = 0; y < image.height; ++y) {
        // pixel centres: (y + 0.5) / h of the image is (v * rh - 0.5) in the retail map's texels (clamped at the edges)
        const float fy = std::clamp((y + .5f) * retail.height / image.height - .5f, 0.f, float(retail.height - 1));
        const auto y0 = static_cast<std::uint32_t>(fy), y1 = std::min(y0 + 1, retail.height - 1);
        const float ty = fy - y0;
        for (std::uint32_t x = 0; x < image.width; ++x) {
            const float fx = std::clamp((x + .5f) * retail.width / image.width - .5f, 0.f, float(retail.width - 1));
            const auto x0 = static_cast<std::uint32_t>(fx), x1 = std::min(x0 + 1, retail.width - 1);
            const float tx = fx - x0;
            const float a = (at(x0, y0) * (1 - tx) + at(x1, y0) * tx) * (1 - ty) + (at(x0, y1) * (1 - tx) + at(x1, y1) * tx) * ty;
            image.rgba[(std::size_t(y) * image.width + x) * 4 + 3] = static_cast<std::uint8_t>(std::clamp(a + .5f, 0.f, 255.f));
        }
    }
}

namespace {
// ==== cached builds ==== the version of the rules an item is built by: a change here rebuilds every cached skater with custom items
// (2: the game's shading takes the retail variant's gloss, copy_custom_cosmetic_gloss)
constexpr int custom_cosmetics_build_version = 2;
std::filesystem::path stamp_path(const std::filesystem::path& skater) {
    auto p = skater;
    p.replace_extension(".cosmetics.txt");
    return p;
}
std::string file_stamp(const std::filesystem::path& file) {
    if (file.empty()) return "-";
    std::error_code ec;
    const auto size = skate3::io::file_size(file, ec);
    if (ec) return "missing";
    const auto time = skate3::io::last_write_time(file, ec);
    std::ostringstream o;
    o << size << '@' << (ec ? 0 : static_cast<long long>(time.time_since_epoch().count()));
    return o.str();
}
} // namespace

std::string custom_cosmetics_build_stamp(std::span<const std::uint64_t> materials) {
    std::vector<std::uint64_t> ids;
    for (const auto m : materials) if (is_custom_cosmetic_material(m)) ids.push_back(m);
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    if (ids.empty()) return {};
    std::ostringstream o;
    o << "custom-cosmetics " << custom_cosmetics_build_version << '\n';
    for (const auto id : ids) {
        o << hex16(id);
        if (const auto* c = custom_cosmetic_by_material(id)) {
            o << " base " << hex16(c->base_material) << (c->pbr ? " pbr" : " game") << (c->maps.normal_opengl ? " gl" : "");
            for (const auto* f : {&c->image, &c->maps.normal, &c->maps.roughness, &c->maps.metallic, &c->maps.ao, &c->maps.emissive})
                o << ' ' << file_stamp(*f);
        } else o << " gone";
        o << '\n';
    }
    return o.str();
}

void save_custom_cosmetics_build_stamp(const std::filesystem::path& skater, std::span<const std::uint64_t> materials) {
    const auto stamp = custom_cosmetics_build_stamp(materials);
    const auto path = stamp_path(skater);
    std::error_code ec;
    if (stamp.empty()) { skate3::io::remove(path, ec); return; }
    skate3::io::ofstream out(path, std::ios::binary);
    out << stamp;
}

bool custom_cosmetics_build_current(const std::filesystem::path& skater) {
    std::error_code ec;
    const auto path = stamp_path(skater);
    std::vector<std::uint64_t> ids;
    std::string had;
    if (skate3::io::is_regular_file(path, ec)) {
        skate3::io::ifstream in(path, std::ios::binary);
        std::ostringstream text;
        text << in.rdbuf();
        had = text.str();
        std::istringstream lines(had);
        for (std::string line; std::getline(lines, line);)
            if (const auto id = parse_id(line.substr(0, line.find(' '))); id && is_custom_cosmetic_material(*id)) ids.push_back(*id);
        return !ids.empty() && custom_cosmetics_build_stamp(ids) == had;
    }
    // no stamp: built before the stamps, or without a custom item (the profile text it was built from says which, when it is kept)
    auto profile = skater;
    profile.replace_extension(".profile.txt");
    skate3::io::ifstream in(profile, std::ios::binary);
    if (!in) return true;
    for (std::string word; in >> word;)
        if (word.size() == 16)
            if (const auto id = parse_id(word); id && is_custom_cosmetic_material(*id)) return false;
    return true;
}

CasPartMaterial build_custom_cosmetic_pbr_material(const CustomCosmetic& c, std::string_view slot) {
    auto base = load_custom_cosmetic_texture(c.texture);
    if (!base) throw std::runtime_error("the custom cosmetic image " + c.image.string() + " cannot be read");
    const std::string material = "Retail_" + std::string(slot);
    // a map at powers of two of at most 2048 a side (its own size), or at w x h
    const auto map = [&](const std::filesystem::path& file, std::uint32_t w = 0, std::uint32_t h = 0) -> std::optional<SkateTexture> {
        if (file.empty()) return std::nullopt;
        std::optional<SkateTexture> out;
        if (w && h) out = decode_image_file(file, w, h);
        else if (auto full = decode_image_file(file, 0, 0)) {
            const auto pw = pow2_floor(full->width, 2048), ph = pow2_floor(full->height, 2048);
            out = pw == full->width && ph == full->height ? std::move(full) : decode_image_file(file, pw, ph);
        }
        if (!out) std::cout << "CUSTOM_COSMETICS " << c.pack << " \"" << c.name << "\": " << file.string() << " cannot be read (left out)\n";
        return out;
    };
    std::uint32_t flags = 4; // an occlusion / roughness / metallic map (always: the defaults fill what is missing)
    const auto normal = map(c.maps.normal);
    if (normal) flags |= 1u | (c.maps.normal_opengl ? 2u : 0u);
    SkateTexture orm;
    orm.width = base->width;
    orm.height = base->height;
    orm.rgba.resize(std::size_t(orm.width) * orm.height * 4);
    for (std::size_t i = 0; i < orm.rgba.size(); i += 4) { orm.rgba[i] = 255; orm.rgba[i + 1] = 204; orm.rgba[i + 2] = 0; orm.rgba[i + 3] = 255; }
    const auto pack = [&](const std::filesystem::path& file, int channel) {
        const auto m = map(file, orm.width, orm.height);
        if (!m) return;
        for (std::size_t i = 0; i < orm.rgba.size(); i += 4) orm.rgba[i + std::size_t(channel)] = m->rgba[i]; // the map's red (a grey map: its value)
    };
    pack(c.maps.ao, 0);
    pack(c.maps.roughness, 1);
    pack(c.maps.metallic, 2);
    const auto emissive = map(c.maps.emissive);
    if (emissive) flags |= 8u;
    // the strip (attach_material_maps patches words 2 and 3)
    std::array<std::uint32_t, pbr_strip_words> words{};
    words[0] = pbr_strip_magic;
    words[1] = flags;
    words[4] = std::bit_cast<std::uint32_t>(1.0f);
    SkateTexture strip;
    strip.width = pbr_strip_words;
    strip.height = 1;
    strip.rgba.resize(std::size_t(pbr_strip_words) * 4);
    for (std::size_t i = 0; i < words.size(); ++i) for (int b = 0; b < 4; ++b) strip.rgba[i * 4 + std::size_t(b)] = std::uint8_t(words[i] >> (8 * b));
    CasPartMaterial out;
    const auto add = [&](std::uint32_t kind, SkateTexture t, const char* suffix) {
        t.name = material + suffix;
        out.maps.push_back({material, kind, std::move(t)});
    };
    add(11, std::move(strip), "_params");
    out.albedo = *base;
    out.albedo.name = material + "_base";
    add(12, std::move(*base), "_base");
    if (normal) add(13, std::move(*normal), "_normal");
    add(14, std::move(orm), "_orm");
    if (emissive) add(15, std::move(*emissive), "_emissive");
    std::cout << "CUSTOM_COSMETICS " << c.pack << " \"" << c.name << "\": PBR " << out.albedo.width << " x " << out.albedo.height
              << (normal ? ", normal" : "") << (c.maps.roughness.empty() ? "" : ", roughness") << (c.maps.metallic.empty() ? "" : ", metallic")
              << (c.maps.ao.empty() ? "" : ", ao") << (emissive ? ", emissive" : "") << '\n';
    return out;
}

bool is_custom_cosmetic_thumbnail(std::string_view name) {
    return name.starts_with(custom_cosmetic_thumbnail_prefix) && parse_id(name.substr(custom_cosmetic_thumbnail_prefix.size())).has_value();
}
std::optional<SkateTexture> load_custom_cosmetic_thumbnail(std::string_view name, std::uint32_t width, std::uint32_t height) {
    if (!is_custom_cosmetic_thumbnail(name) || !width || !height) return std::nullopt;
    const auto* c = custom_cosmetic_by_material(name.substr(custom_cosmetic_thumbnail_prefix.size()));
    if (!c) return std::nullopt;
    const auto& file = c->thumbnail.empty() ? c->image : c->thumbnail;
    // fitted, centred on a transparent square: the grid's slots are square and a deck or shirt sheet is not
    auto full = decode_image_file(file, 0, 0);
    if (!full) return std::nullopt;
    const double fit = std::min(double(width) / full->width, double(height) / full->height);
    const auto fw = std::clamp(static_cast<std::uint32_t>(full->width * fit + .5), 1u, width);
    const auto fh = std::clamp(static_cast<std::uint32_t>(full->height * fit + .5), 1u, height);
    auto fitted = decode_image_file(file, fw, fh);
    if (!fitted) return std::nullopt;
    SkateTexture out;
    out.name = std::string(name);
    out.width = width;
    out.height = height;
    out.rgba.assign(std::size_t(width) * height * 4, 0);
    const auto left = (width - fw) / 2, top = (height - fh) / 2;
    for (std::uint32_t y = 0; y < fh; ++y)
        std::copy_n(fitted->rgba.data() + std::size_t(y) * fw * 4, std::size_t(fw) * 4, out.rgba.data() + (std::size_t(top + y) * width + left) * 4);
    return out;
}

std::optional<SkateTexture> decode_image_file(const std::filesystem::path& path, std::uint32_t width, std::uint32_t height) {
#ifdef _WIN32
    std::error_code ec;
    if (!skate3::io::is_regular_file(path, ec) || skate3::io::file_size(path, ec) > 256u * 1024u * 1024u) return std::nullopt;
    const Com com;
    if (!com.ok()) return std::nullopt;
    using Microsoft::WRL::ComPtr;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> converter;
    UINT w = 0, h = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.GetAddressOf()))) ||
        FAILED(factory->CreateDecoderFromFilename(skate3::io::long_path(path).c_str(), nullptr, GENERIC_READ,
                                                  WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&w, &h)) || !w || !h || w > 16384 || h > 16384)
        return std::nullopt;
    if (!width || !height) {
        width = w; height = h;
        while (width > 4096 || height > 4096) { width = std::max(1u, width / 2); height = std::max(1u, height / 2); }
    }
    IWICBitmapSource* source = frame.Get();
    if (width != w || height != h) {
        if (FAILED(factory->CreateBitmapScaler(&scaler)) || FAILED(scaler->Initialize(frame.Get(), width, height, WICBitmapInterpolationModeFant)))
            return std::nullopt;
        source = scaler.Get();
    }
    if (FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(source, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)))
        return std::nullopt;
    SkateTexture out;
    out.name = path.filename().string();
    out.width = width;
    out.height = height;
    out.rgba.resize(std::size_t(width) * height * 4);
    if (FAILED(converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(out.rgba.size()), out.rgba.data()))) return std::nullopt;
    return out;
#else
    (void)path; (void)width; (void)height;
    return std::nullopt;
#endif
}

bool write_png_file(const std::filesystem::path& path, const SkateTexture& image) {
#ifdef _WIN32
    if (!image.width || !image.height || image.rgba.size() < std::size_t(image.width) * image.height * 4) return false;
    std::error_code ec;
    if (path.has_parent_path()) skate3::io::create_directories(path.parent_path(), ec);
    const Com com;
    if (!com.ok()) return false;
    using Microsoft::WRL::ComPtr;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA; // the PNG encoder's native 32-bit layout
    std::vector<std::uint8_t> bgra(image.rgba.begin(), image.rgba.begin() + std::size_t(image.width) * image.height * 4);
    for (std::size_t i = 0; i < bgra.size(); i += 4) std::swap(bgra[i], bgra[i + 2]);
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.GetAddressOf()))) ||
        FAILED(factory->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromFilename(skate3::io::long_path(path).c_str(), GENERIC_WRITE)) ||
        FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
        FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr)) ||
        FAILED(frame->SetSize(image.width, image.height)) || FAILED(frame->SetPixelFormat(&format)) ||
        format != GUID_WICPixelFormat32bppBGRA ||
        FAILED(frame->WritePixels(image.height, image.width * 4, static_cast<UINT>(bgra.size()), bgra.data())) ||
        FAILED(frame->Commit()) || FAILED(encoder->Commit()))
        return false;
    return true;
#else
    (void)path; (void)image;
    return false;
#endif
}

} // namespace skate3::assets
