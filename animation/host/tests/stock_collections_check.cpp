// Stock vault parity: every field of the reference's converted collections JSON
// (flattened by tools/export_collections_listing.py) against the game's own
// skatercollections vault read through StockCollections. Checks collection
// identity, parent, field type, stored bytes (or text), array elements, the
// per-collection field count, and the typed getters for Float/Int/Bool fields.
// Usage: skate3_anim_stock_collections_check GAME_DATA_DIR LISTING.tsv
#include "skate3/anim/stock_collections.hpp"
#include <bit>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace skate3;
namespace {

std::vector<std::string> split(const std::string& line, char separator) {
    std::vector<std::string> out;
    std::string part;
    std::istringstream in(line);
    while (std::getline(in, part, separator)) out.push_back(part);
    return out;
}

std::string hex(std::span<const std::uint8_t> bytes) {
    static constexpr char digits[] = "0123456789ABCDEF";
    std::string out;
    for (const auto b : bytes) {
        out.push_back(digits[b >> 4]);
        out.push_back(digits[b & 15]);
    }
    return out.empty() ? "-" : out;
}

std::string unhex_text(const std::string& payload) {
    std::string out;
    if (payload == "-") return out;
    for (std::size_t i = 0; i + 1 < payload.size(); i += 2) out.push_back(static_cast<char>(std::stoi(payload.substr(i, 2), nullptr, 16)));
    return out;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::printf("usage: %s GAME_DATA_DIR LISTING.tsv\n", argv[0]);
        return 2;
    }
    const auto collections = anim::StockCollections::load(std::filesystem::path(argv[1]) / "big" / "db.big");
    const auto& db = collections.database();
    std::ifstream listing(argv[2]);
    if (!listing) {
        std::printf("cannot open %s\n", argv[2]);
        return 2;
    }
    std::size_t lines = 0, failures = 0, typed = 0;
    std::map<std::pair<std::uint64_t, std::uint64_t>, std::set<std::uint64_t>> fields_seen;
    const auto fail = [&](const std::string& what) {
        if (failures < 40) std::printf("FAIL %s\n", what.c_str());
        ++failures;
    };
    std::string line;
    while (std::getline(listing, line)) {
        const auto f = split(line, '\t');
        if (f.size() == 5 && f[0] == "#C") {
            const auto class_id = anim::numeric_name(f[1]), key_id = anim::numeric_name(f[2]);
            if (!db.find_collection(class_id, key_id)) fail("missing collection " + f[1] + "/" + f[2]);
            else if (!fields_seen.emplace(std::pair{class_id, key_id}, std::set<std::uint64_t>{}).second)
                fail("duplicate collection " + f[1] + "/" + f[2]);
            continue;
        }
        if (f.size() != 8) {
            fail("malformed line " + std::to_string(lines + 1));
            continue;
        }
        ++lines;
        const std::string& cls = f[0], &key = f[1], &parent = f[2], &name = f[3], &type = f[4], &kind = f[5], &payload = f[6],
                           &items = f[7];
        const std::string where = cls + "/" + key + "/" + name;
        const auto class_id = anim::numeric_name(cls), key_id = anim::numeric_name(key);
        const auto* item = db.find_collection(class_id, key_id);
        if (!item) {
            fail("missing collection " + where);
            continue;
        }
        if (item->parent != (parent.empty() ? 0 : anim::numeric_name(parent))) fail("parent " + where);
        const auto field_id = anim::numeric_name(name);
        fields_seen[{class_id, key_id}].insert(field_id);
        const auto* value = item->own(field_id);
        if (!value) {
            fail("missing field " + where);
            continue;
        }
        if (value->type != anim::numeric_name(type)) fail("type " + where);
        if (kind == "T") {
            if (value->text() != unhex_text(payload)) fail("text " + where);
        } else if (hex(value->raw) != payload) {
            fail("bytes " + where + " vault " + hex(value->raw) + " json " + payload);
        }
        if (items != "-") {
            const auto expected = split(items, ',');
            if (!value->array || value->array->items.size() != expected.size()) {
                fail("array count " + where);
            } else {
                for (std::size_t i = 0; i < expected.size(); ++i)
                    if (hex(value->array->items[i]) != expected[i]) fail("array item " + std::to_string(i) + " " + where);
            }
        } else if (value->array && value->array->count != 0) {
            fail("unexpected array " + where);
        }
        // Typed getters through the inheritance lookup (own fields resolve first).
        try {
            if (type == "EA::Reflection::Float" && items == "-" && payload.size() == 8) {
                const auto bits = static_cast<std::uint32_t>(std::stoul(payload, nullptr, 16));
                if (std::isfinite(std::bit_cast<float>(bits))) {
                    if (std::bit_cast<std::uint32_t>(collections.real(cls, key, name)) != bits) fail("real " + where);
                    ++typed;
                }
            } else if ((type == "EA::Reflection::Int32" || type == "EA::Reflection::UInt32") && items == "-" && payload.size() == 8) {
                if (collections.integer(cls, key, name) != static_cast<std::uint32_t>(std::stoul(payload, nullptr, 16)))
                    fail("integer " + where);
                ++typed;
            } else if (type == "EA::Reflection::Bool" && items == "-" && payload.size() >= 2) {
                if (collections.boolean(cls, key, name) != (payload.substr(0, 2) == "01")) fail("boolean " + where);
                ++typed;
            }
        } catch (const std::exception& e) {
            fail(std::string("getter ") + where + ": " + e.what());
        }
    }
    // Same field set per collection (the vault may carry a layout value and an entry for one key).
    std::size_t collections_checked = 0;
    for (const auto& [id, names] : fields_seen) {
        const auto* item = db.find_collection(id.first, id.second);
        std::set<std::uint64_t> vault;
        for (const auto& v : item->values) vault.insert(v.field);
        if (vault != names) fail("field set of " + db.name(id.second));
        ++collections_checked;
    }
    if (collections_checked != db.collections().size())
        fail("collection count: listing " + std::to_string(collections_checked) + " vault " + std::to_string(db.collections().size()));
    std::printf("%zu fields in %zu collections, %zu typed getters: %s\n", lines, collections_checked, typed,
                failures ? "FAILED" : "all match");
    if (failures) std::printf("%zu failures\n", failures);
    return failures ? 1 : 0;
}
