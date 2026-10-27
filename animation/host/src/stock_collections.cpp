#include "skate3/anim/stock_collections.hpp"
#include "skate3/assets/game_data.hpp"
#include <bit>
#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace skate3::anim {
namespace {

std::string text(std::string_view s) { return std::string(s); }

bool parse_hex64(std::string_view hex, std::uint64_t& out) {
    // u64::from_str_radix(hex, 16): an optional '+', one or more hex digits, no overflow.
    if (hex.starts_with('+')) hex.remove_prefix(1);
    if (hex.empty()) return false;
    std::uint64_t value = 0;
    for (const char c : hex) {
        unsigned digit;
        if (c >= '0' && c <= '9') digit = static_cast<unsigned>(c - '0');
        else if (c >= 'a' && c <= 'f') digit = static_cast<unsigned>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') digit = static_cast<unsigned>(c - 'A' + 10);
        else return false;
        if (value >> 60) return false;
        value = (value << 4) | digit;
    }
    out = value;
    return true;
}

std::uint64_t type_hash(std::string_view name) { return assets::attrib_hash64(name); }

} // namespace

std::uint64_t numeric_name(std::string_view name) {
    std::uint64_t key{};
    if (name.starts_with("Hash_") && parse_hex64(name.substr(5), key)) return key;
    if (name.starts_with("0x") && parse_hex64(name.substr(2), key)) return key;
    return assets::attrib_hash64(name);
}

StockCollections StockCollections::load(const std::filesystem::path& db_big) {
    return StockCollections(std::make_shared<const assets::AttribDatabase>(assets::load_attrib_database(db_big)));
}

StockCollections::StockCollections(std::shared_ptr<const assets::AttribDatabase> database)
    : database_(std::move(database)) {
    if (!database_) throw std::invalid_argument("StockCollections: null database");
}

StockCollections::Field StockCollections::field(std::string_view class_name, std::string_view key,
                                                std::string_view name) const {
    const std::uint64_t class_id = numeric_name(class_name);
    const std::uint64_t field_id = numeric_name(name);
    std::uint64_t current = numeric_name(key);
    // collections.rs: at most one step per collection before reporting a cycle.
    for (std::size_t step = 0; step <= database_->collections().size(); ++step) {
        const assets::AttribCollection* item = database_->find_collection(class_id, current);
        if (!item)
            throw std::runtime_error("Missing stock collection " + text(class_name) + "/" +
                                     (step == 0 ? text(key) : database_->name(current)));
        if (const assets::AttribValue* value = item->own(field_id)) return Field{value->type, value->raw, value};
        if (item->parent == 0)
            throw std::runtime_error("Missing stock field " + text(class_name) + "/" + text(key) + "/" + text(name));
        current = item->parent;
    }
    throw std::runtime_error("Cyclic stock collection inheritance " + text(class_name) + "/" + text(key));
}

float StockCollections::real(std::string_view class_name, std::string_view key, std::string_view name) const {
    const Field f = field(class_name, key, name);
    if (f.type != type_hash("EA::Reflection::Float"))
        throw std::runtime_error("Expected float at " + text(class_name) + "/" + text(key) + "/" + text(name));
    std::array<std::uint32_t, 1> word{};
    decode_words(f.data, word);
    const float value = std::bit_cast<float>(word[0]);
    if (!std::isfinite(value))
        throw std::runtime_error("Non-finite stock float " + text(class_name) + "/" + text(key) + "/" + text(name));
    return value;
}

std::uint32_t StockCollections::integer(std::string_view class_name, std::string_view key, std::string_view name) const {
    const Field f = field(class_name, key, name);
    if (f.type != type_hash("EA::Reflection::Int32") && f.type != type_hash("EA::Reflection::UInt32"))
        throw std::runtime_error("Expected integer at " + text(class_name) + "/" + text(key) + "/" + text(name));
    std::array<std::uint32_t, 1> word{};
    decode_words(f.data, word);
    return word[0];
}

bool StockCollections::boolean(std::string_view class_name, std::string_view key, std::string_view name) const {
    const Field f = field(class_name, key, name);
    if (f.type != type_hash("EA::Reflection::Bool"))
        throw std::runtime_error("Expected boolean at " + text(class_name) + "/" + text(key) + "/" + text(name));
    // The byte, followed by padding in attribute storage.
    if (!f.data.empty() && f.data[0] == 0) return false;
    if (!f.data.empty() && f.data[0] == 1) return true;
    throw std::runtime_error("Invalid stock boolean " + text(class_name) + "/" + text(key) + "/" + text(name));
}

void StockCollections::decode_words(std::span<const std::uint8_t> data, std::span<std::uint32_t> out) {
    if (data.size() != out.size() * 4) {
        char message[96];
        std::snprintf(message, sizeof message, "Expected %zu big-endian words, found %zu bytes of hex", out.size(),
                      data.size() * 2);
        throw std::runtime_error(message);
    }
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = static_cast<std::uint32_t>(data[i * 4]) << 24 | static_cast<std::uint32_t>(data[i * 4 + 1]) << 16 |
                 static_cast<std::uint32_t>(data[i * 4 + 2]) << 8 | static_cast<std::uint32_t>(data[i * 4 + 3]);
}

} // namespace skate3::anim
