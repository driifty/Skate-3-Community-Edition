// Online play: custom items between players of this port. See ce_items.hpp.
#include "skate3/online/ce_items.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <string_view>

namespace skate3::online::items {

namespace {

bool power_of_two(std::uint32_t v) { return v != 0 && (v & (v - 1)) == 0; }

// The characters a container's strings may hold.
bool pack_char(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-'; }
bool key_char(char c) { return pack_char(c) || c == '(' || c == ')' || c == ' '; }
bool name_char(char c) { return c >= 0x20 && c <= 0x7e && c != '"' && c != '\\'; }
bool slot_char(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool location_char(char c) { return (c >= 'a' && c <= 'z') || c == '_'; }
bool joint_char(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

template <typename Allowed>
bool valid_string(std::string_view s, std::size_t min, std::size_t max, Allowed allowed) {
    return s.size() >= min && s.size() <= max && std::all_of(s.begin(), s.end(), allowed);
}

bool within(float v, float limit) { return std::isfinite(v) && v >= -limit && v <= limit; }

// What a rule broken means to each side: the reader's DecodeError, the writer's invalid_argument.
struct Fail {
    bool decoding;
    [[noreturn]] void operator()(const char* what) const {
        if (decoding) throw DecodeError(what);
        throw std::invalid_argument(what);
    }
};

void check_refs(std::span<const ItemRef> items, const Fail& fail) {
    if (items.size() > MAX_MANIFEST_ITEMS) fail("more items than a manifest holds");
    std::uint64_t total = 0;
    std::set<std::uint64_t> keys;
    for (const auto& item : items) {
        if (item.size == 0 || item.size > MAX_ITEM) fail("an item's size out of range");
        if (!keys.insert(item.key).second) fail("a key twice in a manifest");
        total += item.size;
    }
    if (total > MAX_MANIFEST_BYTES) fail("a manifest's items past their summed limit");
}

void write_refs(Writer& w, std::span<const ItemRef> items) {
    w.varint(items.size());
    for (const auto& item : items) {
        w.u64(item.key);
        w.raw(item.hash);
        w.varint(item.size);
    }
}

std::vector<ItemRef> read_refs(Reader& r) {
    const std::uint64_t count = r.varint();
    if (count > MAX_MANIFEST_ITEMS) throw DecodeError("more items than a manifest holds");
    // each ref is at least 8 + 32 + 1 bytes: no allocation past what the bytes can hold
    if (count * 41 > r.remaining()) throw DecodeError("truncated");
    std::vector<ItemRef> items(static_cast<std::size_t>(count));
    for (auto& item : items) {
        item.key = r.u64();
        const auto hash = r.raw(item.hash.size());
        std::copy(hash.begin(), hash.end(), item.hash.begin());
        const std::uint64_t size = r.varint();
        if (size == 0 || size > MAX_ITEM) throw DecodeError("an item's size out of range");
        item.size = static_cast<std::uint32_t>(size);
    }
    check_refs(items, Fail{true});
    return items;
}

Hash read_hash(Reader& r) {
    Hash hash{};
    const auto bytes = r.raw(hash.size());
    std::copy(bytes.begin(), bytes.end(), hash.begin());
    return hash;
}

// A container string: u8 length, then the bytes.
void write_string(Writer& w, std::string_view s) {
    w.u8(static_cast<std::uint8_t>(s.size()));
    w.raw(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(s.data()), s.size()));
}
std::string read_string(Reader& r) {
    const std::size_t n = r.u8();
    const auto b = r.raw(n);
    return std::string(reinterpret_cast<const char*>(b.data()), b.size());
}

// The rules an item's fields hold, for both sides (the arrays are checked as they are read or written).
void check_header(const Item& item, const Fail& fail) {
    if ((item.flags & ~Item::all_flags) != 0) fail("unknown item flags");
    if (!valid_string(item.pack, 1, MAX_STRING_PACK, pack_char)) fail("the pack id");
    if (!valid_string(item.key, 1, MAX_STRING_KEY, key_char)) fail("the item key");
    if (!valid_string(item.name, 0, MAX_STRING_NAME, name_char)) fail("the item name");
    if (!valid_string(item.slot, 0, MAX_STRING_SLOT, slot_char)) fail("the slot");
    if (!valid_string(item.location, 0, MAX_STRING_SLOT, location_char)) fail("the location");
    if (!std::isfinite(item.cloth) || item.cloth < 0.f || item.cloth > 0.5f) fail("the cloth sway");
}

void check_texture(const Item::Texture& t, const Fail& fail) {
    if (t.role > Item::Emissive) fail("a texture's role");
    const std::size_t want = texture_bytes(t.format, t.width, t.height);
    if (!want) fail("a texture's format or size");
    if (t.data.size() != want) fail("a texture's data size");
}

void check_shape(const Item::Shape& m, const Fail& fail) {
    if (m.role > Item::SkinMesh) fail("a mesh's role");
    if (m.joints.size() > 255) fail("a mesh's joint count");
    for (const auto& j : m.joints)
        if (!valid_string(j, 1, MAX_JOINT_NAME, joint_char)) fail("a joint name");
    const std::size_t v = m.positions.size();
    if (v < 1 || v > MAX_VERTICES) fail("a mesh's vertex count");
    if (m.normals.size() != v || m.uvs.size() != v) fail("a mesh's arrays differ in count");
    if (m.joints.empty() ? (!m.joint_index.empty() || !m.weights.empty()) : (m.joint_index.size() != v || m.weights.size() != v))
        fail("a mesh's skin arrays");
    if (m.indices.size() < 3 || m.indices.size() > MAX_INDICES || m.indices.size() % 3) fail("a mesh's index count");
    for (const auto& p : m.positions) for (float c : p) if (!within(c, 8.f)) fail("a position out of range");
    for (const auto& n : m.normals) for (float c : n) if (!within(c, 2.f)) fail("a normal out of range");
    for (const auto& t : m.uvs) for (float c : t) if (!within(c, 64.f)) fail("a uv out of range");
    for (const auto& j : m.joint_index) for (auto c : j) if (c >= m.joints.size()) fail("a joint index past the joints");
    for (const auto& w : m.weights) for (float c : w) if (!std::isfinite(c) || c < 0.f || c > 1.f) fail("a weight out of range");
    for (auto i : m.indices) if (i >= v) fail("an index past the vertices");
}

void check_whole(const Item& item, const Fail& fail) {
    if (item.textures.size() > MAX_TEXTURES) fail("more textures than an item holds");
    if (item.meshes.size() > MAX_MESHES) fail("more meshes than an item holds");
    unsigned roles = 0, mesh_roles = 0;
    for (const auto& t : item.textures) {
        if (t.role <= Item::Emissive && (roles & (1u << t.role))) fail("a texture role twice");
        if (t.role <= Item::Emissive) roles |= 1u << t.role;
    }
    for (const auto& m : item.meshes) {
        if (m.role <= Item::SkinMesh && (mesh_roles & (1u << m.role))) fail("a mesh role twice");
        if (m.role <= Item::SkinMesh) mesh_roles |= 1u << m.role;
    }
    if (item.has(Item::WearStyle) ? !(mesh_roles & 1u) : !(roles & 1u)) fail(item.has(Item::WearStyle) ? "a wear style without its mesh" : "an item without its image");
}

} // namespace

const Item::Texture* Item::texture(std::uint8_t role) const {
    for (const auto& t : textures) if (t.role == role) return &t;
    return nullptr;
}
const Item::Shape* Item::mesh(std::uint8_t role) const {
    for (const auto& m : meshes) if (m.role == role) return &m;
    return nullptr;
}

std::size_t texture_bytes(std::uint8_t format, std::uint16_t width, std::uint16_t height) {
    if (format != Item::Bc1 && format != Item::Bc3) return 0;
    if (!power_of_two(width) || !power_of_two(height) || width < 4 || height < 4 || width > MAX_TEXTURE_SIDE || height > MAX_TEXTURE_SIDE) return 0;
    return std::size_t(width / 4) * (height / 4) * (format == Item::Bc1 ? 8 : 16);
}

// ---- the handshake ----
Bytes connect_extension(std::uint32_t features) {
    Writer w;
    w.raw(EXTENSION_MAGIC);
    w.u8(EXTENSION_VERSION);
    w.u32(features);
    return w.take();
}

Bytes grant_bytes(const Grant& grant) {
    Writer w;
    w.raw(EXTENSION_MAGIC);
    w.u8(EXTENSION_VERSION);
    w.u32(grant.features);
    w.u32(grant.max_item);
    w.u32(grant.max_manifest);
    w.u32(grant.chunk);
    return w.take();
}

std::optional<Grant> read_grant(ByteSpan after_proof) {
    if (after_proof.size() != GRANT_BYTES) return std::nullopt;
    Reader r(after_proof);
    const auto magic = r.raw(EXTENSION_MAGIC.size());
    if (!std::equal(magic.begin(), magic.end(), EXTENSION_MAGIC.begin()) || r.u8() != EXTENSION_VERSION) return std::nullopt;
    Grant g;
    g.features = r.u32() & FEATURE_ITEMS; // only what this build knows
    g.max_item = std::min(r.u32(), MAX_ITEM);
    g.max_manifest = static_cast<std::uint32_t>(std::min<std::uint64_t>(r.u32(), MAX_MANIFEST_BYTES));
    g.chunk = std::min(r.u32(), CHUNK);
    if (!g.max_item || !g.max_manifest || !g.chunk) g.features = 0;
    return g;
}

// ---- messages ----
bool is_item_message(ByteSpan bytes) { return !bytes.empty() && bytes[0] >= 0xC0; }

Bytes manifest_message(std::span<const ItemRef> items) {
    check_refs(items, Fail{false});
    Writer w;
    w.u8(0xC0);
    write_refs(w, items);
    return w.take();
}
Bytes request_message(const Hash& hash) {
    Writer w;
    w.u8(0xC1);
    w.raw(hash);
    return w.take();
}
Bytes chunk_message(const Hash& hash, std::uint32_t offset, ByteSpan data) {
    if (data.empty() || data.size() > CHUNK) throw std::invalid_argument("a chunk's size");
    Writer w;
    w.u8(0xC2);
    w.raw(hash);
    w.varint(offset);
    w.bytes(data);
    return w.take();
}

ServerItemMessage decode_server_item_message(ByteSpan bytes) {
    Reader r(bytes);
    ServerItemMessage m;
    switch (r.u8()) {
    case 0xC0:
        m.kind = ServerItemMessage::Kind::Manifest;
        m.user_id = r.u64();
        m.items = read_refs(r);
        break;
    case 0xC1: m.kind = ServerItemMessage::Kind::Upload; m.hash = read_hash(r); break;
    case 0xC2: {
        m.kind = ServerItemMessage::Kind::Chunk;
        m.hash = read_hash(r);
        const std::uint64_t total = r.varint(), offset = r.varint();
        const auto data = r.bytes(CHUNK);
        if (total == 0 || total > MAX_ITEM || data.empty() || offset > total || data.size() > total - offset) throw DecodeError("a chunk out of range");
        m.total = static_cast<std::uint32_t>(total);
        m.offset = static_cast<std::uint32_t>(offset);
        m.data.assign(data.begin(), data.end());
        break;
    }
    case 0xC3: m.kind = ServerItemMessage::Kind::Unavailable; m.hash = read_hash(r); break;
    default: throw DecodeError("unknown item message");
    }
    r.finish();
    return m;
}

Bytes encode_server_item_message(const ServerItemMessage& m) {
    Writer w;
    w.u8(static_cast<std::uint8_t>(m.kind));
    switch (m.kind) {
    case ServerItemMessage::Kind::Manifest: w.u64(m.user_id); write_refs(w, m.items); break;
    case ServerItemMessage::Kind::Chunk: w.raw(m.hash); w.varint(m.total); w.varint(m.offset); w.bytes(m.data); break;
    default: w.raw(m.hash); break;
    }
    return w.take();
}

ClientItemMessage decode_client_item_message(ByteSpan bytes) {
    Reader r(bytes);
    ClientItemMessage m;
    switch (r.u8()) {
    case 0xC0: m.kind = ClientItemMessage::Kind::Manifest; m.items = read_refs(r); break;
    case 0xC1: m.kind = ClientItemMessage::Kind::Request; m.hash = read_hash(r); break;
    case 0xC2: {
        m.kind = ClientItemMessage::Kind::Chunk;
        m.hash = read_hash(r);
        m.offset = r.varint_u32();
        const auto data = r.bytes(CHUNK);
        if (data.empty()) throw DecodeError("an empty chunk");
        m.data.assign(data.begin(), data.end());
        break;
    }
    default: throw DecodeError("unknown item message");
    }
    r.finish();
    return m;
}

// ---- the container ----
Bytes encode_item(const Item& item) {
    const Fail fail{false};
    check_header(item, fail);
    check_whole(item, fail);
    for (const auto& t : item.textures) check_texture(t, fail);
    for (const auto& m : item.meshes) check_shape(m, fail);
    Writer w;
    w.raw(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>("S3CI"), 4));
    w.u16(1);
    w.u16(item.flags);
    write_string(w, item.pack);
    write_string(w, item.key);
    write_string(w, item.name);
    write_string(w, item.slot);
    write_string(w, item.location);
    w.u64(item.model);
    w.u64(item.material);
    w.u64(item.base_under_material);
    w.f32(item.cloth);
    w.u8(static_cast<std::uint8_t>(item.textures.size()));
    for (const auto& t : item.textures) {
        w.u8(t.role);
        w.u8(t.format);
        w.u16(t.width);
        w.u16(t.height);
        w.raw(t.data);
    }
    w.u8(static_cast<std::uint8_t>(item.meshes.size()));
    for (const auto& m : item.meshes) {
        w.u8(m.role);
        w.u8(static_cast<std::uint8_t>(m.joints.size()));
        for (const auto& j : m.joints) write_string(w, j);
        w.u32(static_cast<std::uint32_t>(m.positions.size()));
        w.u32(static_cast<std::uint32_t>(m.indices.size()));
        for (const auto& p : m.positions) for (float c : p) w.f32(c);
        for (const auto& n : m.normals) for (float c : n) w.f32(c);
        for (const auto& t : m.uvs) for (float c : t) w.f32(c);
        if (!m.joints.empty()) {
            for (const auto& j : m.joint_index) w.raw(j);
            for (const auto& x : m.weights) for (float c : x) w.f32(c);
        }
        for (auto i : m.indices) w.u32(i);
    }
    if (w.size() > MAX_ITEM) throw std::invalid_argument("an item past the size one item may have");
    return w.take();
}

Item decode_item(ByteSpan bytes) {
    const Fail fail{true};
    if (bytes.size() > MAX_ITEM) fail("an item past the size one item may have");
    Reader r(bytes);
    const auto magic = r.raw(4);
    if (!std::equal(magic.begin(), magic.end(), "S3CI")) fail("not an S3CI item");
    if (r.u16() != 1) fail("an item of another version");
    Item item;
    item.flags = r.u16();
    item.pack = read_string(r);
    item.key = read_string(r);
    item.name = read_string(r);
    item.slot = read_string(r);
    item.location = read_string(r);
    item.model = r.u64();
    item.material = r.u64();
    item.base_under_material = r.u64();
    item.cloth = r.f32();
    check_header(item, fail);
    const std::size_t textures = r.u8();
    if (textures > MAX_TEXTURES) fail("more textures than an item holds");
    for (std::size_t i = 0; i < textures; ++i) {
        Item::Texture t;
        t.role = r.u8();
        t.format = r.u8();
        t.width = r.u16();
        t.height = r.u16();
        const std::size_t want = texture_bytes(t.format, t.width, t.height);
        if (!want) fail("a texture's format or size");
        const auto data = r.raw(want); // throws before anything is allocated when the bytes are not there
        t.data.assign(data.begin(), data.end());
        check_texture(t, fail);
        item.textures.push_back(std::move(t));
    }
    const std::size_t meshes = r.u8();
    if (meshes > MAX_MESHES) fail("more meshes than an item holds");
    for (std::size_t i = 0; i < meshes; ++i) {
        Item::Shape m;
        m.role = r.u8();
        const std::size_t joints = r.u8();
        for (std::size_t j = 0; j < joints; ++j) m.joints.push_back(read_string(r));
        const std::uint32_t v = r.u32(), n = r.u32();
        if (v < 1 || v > MAX_VERTICES) fail("a mesh's vertex count");
        if (n < 3 || n > MAX_INDICES || n % 3) fail("a mesh's index count");
        const std::uint64_t need = std::uint64_t(v) * (12 + 12 + 8) + (joints ? std::uint64_t(v) * (4 + 16) : 0) + std::uint64_t(n) * 4;
        if (need > r.remaining()) fail("truncated");
        m.positions.resize(v);
        m.normals.resize(v);
        m.uvs.resize(v);
        for (auto& p : m.positions) for (float& c : p) c = r.f32();
        for (auto& x : m.normals) for (float& c : x) c = r.f32();
        for (auto& t : m.uvs) for (float& c : t) c = r.f32();
        if (joints) {
            m.joint_index.resize(v);
            m.weights.resize(v);
            for (auto& j : m.joint_index) {
                const auto b = r.raw(4);
                std::copy(b.begin(), b.end(), j.begin());
            }
            for (auto& x : m.weights) for (float& c : x) c = r.f32();
        }
        m.indices.resize(n);
        for (auto& index : m.indices) index = r.u32();
        check_shape(m, fail);
        item.meshes.push_back(std::move(m));
    }
    r.finish();
    check_whole(item, fail);
    return item;
}

} // namespace skate3::online::items
