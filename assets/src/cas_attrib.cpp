// SPDX-License-Identifier: GPL-3.0-only
// Create-A-Skater: the cac_* / sponsor Attrib collections read straight from the game's db.big at run time (create_skater.hpp
// AttribDb). Replaces private/menu/cas/attrib.txt, which tools/cas/cas_export.py wrote from private/mission-data/collections.jsonl
// (tools/mission_data/export.py over the reference project's vlt.py): the values here are the text that pipeline wrote, built by
// the same rules from the same vault records (Catalog.parse_vaults / Catalog.value / cas_export.value), so every reader in
// create_skater.cpp and the viewer parses exactly what it did. tests/cas_retail_tests.cpp compares the two field by field.
//
// RECOVERED (data layout): the vault records, class schema and value storage are attrib_vlt.hpp's (vlt.py layout).
// HOST (text form, the converter's choices kept for parity): numbers as Python repr (floats widened to double first), Bool 1 / 0,
// vectors comma joined, RefSpec "class:KEY:name", arrays of numbers comma joined, other arrays '|' joined, unknown types their u32
// words (or their raw hex). Names: db.big's two summary reports, the .bin strings and the Text values (as the exporter seeded
// them; it also took strings from the TU3 image, which the test shows add no name these classes use).
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/create_skater.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <unordered_map>

namespace skate3::assets {

AttribDatabase load_cas_attrib_database(const std::filesystem::path& db_big) {
    const BigArchive big(db_big);
    const auto read = [&](std::string_view path) {
        const BigEntry* e = big.find(path);
        if (!e) throw std::runtime_error("db.big: missing " + std::string(path));
        return big.read(*e);
    };
    NameTable names;
    for (const char* report : {"data/db/skaterschema_summaryreport.txt", "data/db/skatercollections_summaryreport.txt"})
        if (const BigEntry* e = big.find(report)) {
            const auto text = big.read(*e);
            names.add_summary_report({reinterpret_cast<const char*>(text.data()), text.size()});
        }
    const auto schema_vlt = read("data/db/skaterschema.vlt"), schema_bin = read("data/db/skaterschema.bin");
    const auto coll_vlt = read("data/db/skatercollections.vlt"), coll_bin = read("data/db/skatercollections.bin");
    return AttribDatabase::load(schema_vlt, schema_bin, coll_vlt, coll_bin, std::move(names));
}

namespace cac {
namespace {

std::uint32_t be32(std::span<const std::uint8_t> b, std::size_t at) {
    return std::uint32_t{b[at]} << 24 | std::uint32_t{b[at + 1]} << 16 | std::uint32_t{b[at + 2]} << 8 | b[at + 3];
}
std::uint64_t be64(std::span<const std::uint8_t> b, std::size_t at) { return std::uint64_t{be32(b, at)} << 32 | be32(b, at + 4); }

std::string hx(std::uint64_t v) { // export.py hx: f'{value:016X}'
    char buf[20];
    std::snprintf(buf, sizeof buf, "%016llX", static_cast<unsigned long long>(v));
    return buf;
}
std::string raw_hex(std::span<const std::uint8_t> b) {
    std::string out;
    char buf[4];
    for (const auto c : b) { std::snprintf(buf, sizeof buf, "%02X", c); out += buf; }
    return out;
}

// Python repr(float) of a double: the shortest round-trip digits, fixed notation for 1e-4 <= |v| < 1e16, else d.ddde+XX.
std::string python_repr(double v) {
    if (std::isnan(v)) return "nan";
    if (std::isinf(v)) return v < 0 ? "-inf" : "inf";
    if (v == 0) return std::signbit(v) ? "-0.0" : "0.0";
    char buf[64];
    const auto r = std::to_chars(buf, buf + sizeof buf, v, std::chars_format::scientific);
    std::string s(buf, r.ptr), sign;
    if (s[0] == '-') { sign = "-"; s.erase(0, 1); }
    const auto e = s.find('e');
    std::string digits = s.substr(0, e);
    digits.erase(std::remove(digits.begin(), digits.end(), '.'), digits.end());
    const int exponent = std::stoi(s.substr(e + 1));
    const int decpt = exponent + 1;
    const int n = static_cast<int>(digits.size());
    std::string out;
    if (decpt <= -4 || decpt > 16) {
        out = digits.substr(0, 1);
        if (n > 1) out += "." + digits.substr(1);
        char ex[16];
        std::snprintf(ex, sizeof ex, "e%c%02d", exponent < 0 ? '-' : '+', exponent < 0 ? -exponent : exponent);
        out += ex;
    } else if (decpt <= 0) out = "0." + std::string(static_cast<std::size_t>(-decpt), '0') + digits;
    else if (decpt >= n) out = digits + std::string(static_cast<std::size_t>(decpt - n), '0') + ".0";
    else out = digits.substr(0, static_cast<std::size_t>(decpt)) + "." + digits.substr(static_cast<std::size_t>(decpt));
    return sign + out;
}

// One decoded value (Catalog.value) as cas_export.value prints it, and whether Python held it as a number (int / float / bool:
// a list of those is comma joined, anything else '|' joined).
struct Text { std::string text; bool number = false; };

Text scalar(const AttribDatabase& db, std::uint64_t type, std::span<const std::uint8_t> b, std::span<const std::uint8_t> heap) {
    const std::string t = db.name(type);
    const auto heap_string = [&](std::uint32_t pointer) -> std::string {
        if (!pointer) return {};
        if (pointer >= heap.size()) throw std::runtime_error("cas attrib: string pointer outside the .bin");
        std::size_t end = pointer;
        while (end < heap.size() && heap[end]) ++end;
        if (end == heap.size()) throw std::runtime_error("cas attrib: unterminated string");
        return std::string(reinterpret_cast<const char*>(heap.data() + pointer), end - pointer);
    };
    if (t == "EA::Reflection::Text") return {heap_string(be32(b, 0))};
    const std::string_view scalar_name = std::string_view(t).starts_with("EA::Reflection::") ? std::string_view(t).substr(16) : std::string_view(t);
    if (scalar_name == "Bool") return {b[0] ? "1" : "0", true};
    const auto nonfinite = [&](double x, std::size_t n) { // {'nonfinite': str(x), 'bits': raw[:n * 2]} as json.dumps
        return Text{std::string("{\"nonfinite\":\"") + (std::isnan(x) ? "nan" : x < 0 ? "-inf" : "inf") + "\",\"bits\":\"" + raw_hex(b.first(n)) + "\"}"};
    };
    if (scalar_name == "Float" && b.size() >= 4) {
        const double x = std::bit_cast<float>(be32(b, 0));
        return std::isfinite(x) ? Text{python_repr(x), true} : nonfinite(x, 4);
    }
    if (scalar_name == "Double" && b.size() >= 8) {
        const double x = std::bit_cast<double>(be64(b, 0));
        return std::isfinite(x) ? Text{python_repr(x), true} : nonfinite(x, 8);
    }
    const auto integer = [&](std::size_t n, bool is_signed) -> Text {
        std::uint64_t u = 0;
        for (std::size_t i = 0; i < n; ++i) u = u << 8 | b[i];
        if (is_signed && n < 8 && (u >> (8 * n - 1)) & 1) u |= ~std::uint64_t{0} << (8 * n);
        return {is_signed ? std::to_string(static_cast<std::int64_t>(u)) : std::to_string(u), true};
    };
    if (scalar_name == "Int8" && b.size() >= 1) return integer(1, true);
    if (scalar_name == "UInt8" && b.size() >= 1) return integer(1, false);
    if (scalar_name == "Int16" && b.size() >= 2) return integer(2, true);
    if (scalar_name == "UInt16" && b.size() >= 2) return integer(2, false);
    if (scalar_name == "Int32" && b.size() >= 4) return integer(4, true);
    if (scalar_name == "UInt32" && b.size() >= 4) return integer(4, false);
    if (scalar_name == "Int64" && b.size() >= 8) return integer(8, true);
    if (scalar_name == "UInt64" && b.size() >= 8) return integer(8, false);
    const auto ref = [&](const std::string& cls, std::uint64_t key) { return Text{cls + ":" + hx(key) + ":" + db.name(key)}; };
    if ((t == "Attrib::RefSpec" || t == "AttribSysUtils::tVaultedRefSpec") && b.size() >= 24) return ref(db.name(be64(b, 0)), be64(b, 8));
    if (t.starts_with("Attrib::Gen::ClassRefSpec_") && b.size() >= 8) return ref(t.substr(26), be64(b, 0));
    const auto tail = t.substr(t.rfind("::") == std::string::npos ? 0 : t.rfind("::") + 2);
    const std::size_t dims = tail == "Vector2" ? 2 : tail == "Vector3" ? 3 : tail == "Vector4" || tail == "FloatColour" ? 4 : tail == "Matrix" ? 16 : 0;
    if (dims && b.size() >= dims * 4) { // a list of floats: comma joined (not a number itself: inside an array it is '|' joined)
        std::string out;
        bool finite = true;
        for (std::size_t i = 0; i < dims; ++i) {
            const double x = std::bit_cast<float>(be32(b, 4 * i));
            finite = finite && std::isfinite(x);
            out += (i ? "," : "") + python_repr(x);
        }
        if (finite) return {out};
    }
    if (b.size() % 4 == 0) { // {'raw_hex', 'u32_words', ...}: cas_export prints the u32 words
        std::string out;
        for (std::size_t i = 0; i < b.size(); i += 4) out += (i ? "," : "") + std::to_string(be32(b, i));
        return {out};
    }
    return {raw_hex(b)};
}

} // namespace

const std::vector<std::string_view>& AttribDb::classes() {
    static const std::vector<std::string_view> c{"cac_asset_attribute", "cac_body", "cac_camera", "cac_colour", "cac_colour_zone",
        "cac_details", "cac_fe_morph_settings", "cac_hidden_unlocks", "cac_morph_params", "cac_posture", "cac_presets", "cac_stamp_zone",
        "cac_tattoo_categories", "cac_tattoo_category_order", "cac_unlock_sponsors", "cas_piercing_zone", "sponsor", "camera_shots"};
    return c;
}

bool AttribDb::load(const AttribDatabase& db) {
    std::unordered_map<std::uint64_t, std::string_view> wanted;
    for (const auto c : classes()) wanted.emplace(attrib_hash64(c), c);
    all_.clear();
    for (const auto& c : db.collections()) {
        const auto cls = wanted.find(c.class_key);
        if (cls == wanted.end()) continue;
        Collection r{std::string(cls->second), hx(c.key), c.key ? db.name(c.key) : std::string(), c.parent ? db.name(c.parent) : std::string(), {}};
        for (const auto& v : c.values) { // layout values, then the entries (a later one replaces an earlier one, as the export's dict)
            std::string text;
            if (v.array) {
                std::vector<Text> items;
                for (const auto& item : v.array->items) items.push_back(scalar(db, v.type, item, v.heap));
                const bool numbers = std::all_of(items.begin(), items.end(), [](const Text& x) { return x.number; });
                for (std::size_t i = 0; i < items.size(); ++i) text += (i ? (numbers ? "," : "|") : "") + items[i].text;
            } else text = scalar(db, v.type, v.raw, v.heap).text;
            for (auto& ch : text) if (ch == '\t') ch = ' '; // the export's .replace('\t', ' ') on the whole cell
            r.fields[attrib_hex_name(v.field)] = std::move(text);
        }
        all_.push_back(std::move(r));
    }
    index();
    return !all_.empty();
}

bool AttribDb::load_db_big(const std::filesystem::path& db_big) { return load(load_cas_attrib_database(db_big)); }

} // namespace cac
} // namespace skate3::assets
