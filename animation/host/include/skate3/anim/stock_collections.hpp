#pragma once
// Stock Attribulator values for the graph hosts: the skate_data Collections
// API (collections.rs field/float/integer/boolean/words) read from the game's
// own skatercollections vault in db.big instead of the reference's converted
// JSON (both come from the same vault; anim_stock_collections checks every
// field byte-for-byte against the JSON). Lookups follow collections.rs: class,
// key and field names are numeric names ("Hash_X"/"0xX" parse as the hash,
// anything else hashes with lookup8, attrib_hash.rs numeric_name), a field
// missing from a collection is looked up through its parent chain. Errors are
// std::runtime_error with the reference's messages.
#include "skate3/assets/attrib_vlt.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace skate3::anim {

// attrib_hash.rs numeric_name, as the 64-bit key.
std::uint64_t numeric_name(std::string_view text);

class StockCollections {
public:
    // Loads skaterschema/skatercollections from db.big (assets::load_attrib_database).
    static StockCollections load(const std::filesystem::path& db_big);
    explicit StockCollections(std::shared_ptr<const assets::AttribDatabase> database);

    struct Field {
        std::uint64_t type{};               // lookup8 hash of the reflection type name
        std::span<const std::uint8_t> data; // the field's stored bytes (big-endian)
        const assets::AttribValue* value{};
    };
    // collections.rs field: first collection in the chain (child first) holding `name`.
    Field field(std::string_view class_name, std::string_view key, std::string_view name) const;
    // collections.rs float (type EA::Reflection::Float, finite), integer
    // (Int32/UInt32), boolean (Bool, first byte 00/01).
    float real(std::string_view class_name, std::string_view key, std::string_view name) const;
    std::uint32_t integer(std::string_view class_name, std::string_view key, std::string_view name) const;
    bool boolean(std::string_view class_name, std::string_view key, std::string_view name) const;
    // collections.rs words::<N>: exactly N big-endian words of field data.
    template <std::size_t N>
    std::array<std::uint32_t, N> words(std::string_view class_name, std::string_view key, std::string_view name) const {
        std::array<std::uint32_t, N> out{};
        decode_words(field(class_name, key, name).data, out);
        return out;
    }

    const assets::AttribDatabase& database() const { return *database_; }

private:
    static void decode_words(std::span<const std::uint8_t> data, std::span<std::uint32_t> out);
    std::shared_ptr<const assets::AttribDatabase> database_;
};

} // namespace skate3::anim
