#pragma once
// Online play: custom items between players of this port (research/ONLINE.md "Custom items between players"; the server's side is
// the Rust port's docs/online/ce-items.md, branch ce-item-streaming). DESIGN, this port's own (user 2026-12-04: "can we modify the
// server so that it allows the custom cosmetics to load between clients including streaming meshes and textures if the client
// doesnt have it ... make sure the streaming of custom items are safe as theres real chance for buffer exploits").
//
// - Asked for at connect (an extension after the connect's proof); a server that has it answers with a grant after the accept's
//   proof. A server without it ignores the bytes and grants nothing, and a Skate 2 game never asks: its connection is unchanged.
// - A player announces the pack items it wears (ItemManifest: the id its look names, the SHA-256 and size of the item); a player
//   whose game lacks one asks the server for it by hash; the server has the owner upload it once, checks its hash and container,
//   caches it and sends it on.
// - What crosses is an S3CI container: the pack entry's fields and its files ALREADY DECODED (block-compressed BC1 / BC3 texels,
//   plain vertex and index arrays). The receiver runs no PNG, JPEG, glTF or decompression code on received bytes: decode_item checks
//   every count against the bytes left before allocating, every float for range, every index for bounds, and refuses the item
//   whole on the first failure.
#include "skate3/online/codec.hpp"
#include "skate3/online/crypto.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace skate3::online::items {

inline constexpr std::array<std::uint8_t, 4> EXTENSION_MAGIC{'S', '3', 'C', 'E'};
inline constexpr std::uint8_t EXTENSION_VERSION = 1;
inline constexpr std::uint32_t FEATURE_ITEMS = 1;
inline constexpr std::size_t EXTENSION_BYTES = 9; // magic, version, features
inline constexpr std::size_t GRANT_BYTES = 21;    // magic, version, features, max item, max manifest, chunk
inline constexpr std::uint32_t MAX_ITEM = 8u << 20;           // the most bytes of one item
inline constexpr std::size_t MAX_MANIFEST_ITEMS = 24;         // the most items one player announces
inline constexpr std::uint64_t MAX_MANIFEST_BYTES = 32u << 20; // their sizes summed
inline constexpr std::uint32_t CHUNK = 16u << 10;             // the most bytes of one chunk

// The bytes a connect carries after its proof to ask for `features`.
Bytes connect_extension(std::uint32_t features);

// What the server granted, from the bytes of an accept after its proof: exactly GRANT_BYTES with the magic and version, else none
// (a server without the extension, or one that turned it off). The limits are held to this build's own (never above them).
struct Grant {
    std::uint32_t features = 0, max_item = 0, max_manifest = 0, chunk = 0;
    bool items() const { return (features & FEATURE_ITEMS) != 0; }
};
std::optional<Grant> read_grant(ByteSpan after_proof);
Bytes grant_bytes(const Grant& grant); // (tests, and a local server)

using Hash = Key32;
// One item a player wears: the id its look names (a pack material 0xCE5C..., or a pack wear style's model 0xCE5E...), the SHA-256 of
// its container, the container's size.
struct ItemRef {
    std::uint64_t key = 0;
    Hash hash{};
    std::uint32_t size = 0;
    bool operator==(const ItemRef&) const = default;
};

// ---- client to server ----
Bytes manifest_message(std::span<const ItemRef> items); // throws std::invalid_argument past the limits (the sender's own check)
Bytes request_message(const Hash& hash);
Bytes chunk_message(const Hash& hash, std::uint32_t offset, ByteSpan data);

// ---- server to client ----
struct ServerItemMessage {
    enum class Kind : std::uint8_t { Manifest = 0xC0, Upload = 0xC1, Chunk = 0xC2, Unavailable = 0xC3 };
    Kind kind = Kind::Unavailable;
    std::uint64_t user_id = 0;  // Manifest: whose
    std::vector<ItemRef> items; // Manifest
    Hash hash{};                // Upload, Chunk, Unavailable
    std::uint32_t total = 0, offset = 0;
    Bytes data;                 // Chunk
};
// Whether a message is one of these (its tag 0xC0 or above: the protocol's own stay below).
bool is_item_message(ByteSpan bytes);
// Throws DecodeError: an unknown tag, a limit broken, trailing bytes.
ServerItemMessage decode_server_item_message(ByteSpan bytes);
// (tests, and a local server) the server's encoding, and the reading of a client message.
Bytes encode_server_item_message(const ServerItemMessage& message);
struct ClientItemMessage {
    enum class Kind : std::uint8_t { Manifest = 0xC0, Request = 0xC1, Chunk = 0xC2 };
    Kind kind = Kind::Request;
    std::vector<ItemRef> items;
    Hash hash{};
    std::uint32_t offset = 0;
    Bytes data;
};
ClientItemMessage decode_client_item_message(ByteSpan bytes);

// ---- the S3CI container (version 1) ----
struct Item {
    enum Flag : std::uint16_t { Rope = 1, OverClothes = 2, BaseUnder = 4, WearStyle = 8, Pbr = 16, NormalOpenGl = 32 };
    static constexpr std::uint16_t all_flags = 63;
    enum Role : std::uint8_t { Image = 0, Normal = 1, Roughness = 2, Metallic = 3, Ao = 4, Emissive = 5 };
    enum MeshRole : std::uint8_t { Mesh = 0, SkinMesh = 1 };
    enum Format : std::uint8_t { Bc1 = 1, Bc3 = 3 };
    struct Texture {
        std::uint8_t role = Image, format = Bc1;
        std::uint16_t width = 0, height = 0;
        Bytes data; // mip 0's blocks
        bool operator==(const Texture&) const = default;
    };
    struct Shape {
        std::uint8_t role = Mesh;
        std::vector<std::string> joints; // the skin's joints by name (empty: not skinned)
        std::vector<std::array<float, 3>> positions, normals;
        std::vector<std::array<float, 2>> uvs;
        std::vector<std::array<std::uint8_t, 4>> joint_index; // only with joints
        std::vector<std::array<float, 4>> weights;            // only with joints
        std::vector<std::uint32_t> indices;
        bool operator==(const Shape&) const = default;
    };
    std::uint16_t flags = 0;
    std::string pack, key, name, slot, location;
    std::uint64_t model = 0, material = 0, base_under_material = 0;
    float cloth = 0.f;
    std::vector<Texture> textures;
    std::vector<Shape> meshes;
    bool has(Flag f) const { return (flags & f) != 0; }
    const Texture* texture(std::uint8_t role) const;
    const Shape* mesh(std::uint8_t role) const;
    bool operator==(const Item&) const = default;
};
inline constexpr std::size_t MAX_STRING_PACK = 64, MAX_STRING_KEY = 128, MAX_STRING_NAME = 64, MAX_STRING_SLOT = 32, MAX_JOINT_NAME = 48;
inline constexpr std::size_t MAX_TEXTURES = 6, MAX_MESHES = 2, MAX_TEXTURE_SIDE = 1024, MAX_VERTICES = 65535, MAX_INDICES = 196608;
// The bytes a texture of this size and format has (BC1 8, BC3 16 per 4 x 4 block); 0 for a size or format not allowed.
std::size_t texture_bytes(std::uint8_t format, std::uint16_t width, std::uint16_t height);
// Throws std::invalid_argument naming the rule an item breaks (the same rules decode_item holds).
Bytes encode_item(const Item& item);
// Throws DecodeError naming the first rule the bytes break.
Item decode_item(ByteSpan bytes);

} // namespace skate3::online::items
