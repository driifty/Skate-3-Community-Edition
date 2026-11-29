// SPDX-License-Identifier: GPL-3.0-only
// HOST (Community Edition): map packs, the sealed one-way file a custom map is shared as (map_pack.hpp, research/CUSTOM_MAPS.md).
// Windows' own crypto (bcrypt: SHA-256, HMAC-SHA256, AES-256-GCM, random) and compression (cabinet: XPRESS Huffman, LZMS).
#include "skate3/viewer/map_pack.hpp"
#include "skate3/assets/bc_encode.hpp"
#include "skate3/assets/mesh_simplify.hpp"
#include "skate3/assets/zlib_inflate.hpp"
#include "skate3/io/long_path.hpp"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#include <compressapi.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <chrono>
#include <cstring>
#include <ctime>
#include <deque>
#include <iterator>
#include <set>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace skate3::viewer {
namespace fs = std::filesystem;
namespace cm = assets::custom_map;
using Bytes = std::vector<std::uint8_t>;
using ByteSpan = std::span<const std::uint8_t>;

namespace {

MapPackKey& key_slot() {
    static MapPackKey key{};
    return key;
}

[[noreturn]] void fail(const std::string& what) { throw std::runtime_error(what); }

// The packing each section's table entry names. LZMS packs smallest; XPRESS Huffman unpacks fastest.
constexpr std::uint32_t kStored = 0, kXpress = 1, kLzms = 2;
constexpr std::uint32_t kMapPacking = kLzms;
constexpr char kChanged[] = "it has been changed since it was packed, or it was packed by another build of the game, so it cannot be played";

// ---- bytes
void put(Bytes& out, const void* p, std::size_t n) { out.insert(out.end(), static_cast<const std::uint8_t*>(p), static_cast<const std::uint8_t*>(p) + n); }
void put32(Bytes& out, std::uint32_t v) { put(out, &v, 4); }
void put64(Bytes& out, std::uint64_t v) { put(out, &v, 8); }
void pad16(Bytes& out) { out.resize((out.size() + 15) & ~std::size_t{15}, 0); }
std::uint32_t get32(const std::uint8_t* p) { std::uint32_t v; std::memcpy(&v, p, 4); return v; }
std::uint64_t get64(const std::uint8_t* p) { std::uint64_t v; std::memcpy(&v, p, 8); return v; }
ByteSpan text_bytes(std::string_view s) { return {reinterpret_cast<const std::uint8_t*>(s.data()), s.size()}; }
std::string hex(ByteSpan bytes) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    for (const auto b : bytes) { out += digits[b >> 4]; out += digits[b & 15]; }
    return out;
}

Bytes read_all(const fs::path& path) {
    io::ifstream in(path, std::ios::binary);
    if (!in) fail("it could not be opened");
    return Bytes((std::istreambuf_iterator<char>(in)), {});
}
Bytes read_range(io::ifstream& in, std::uint64_t at, std::uint64_t n) {
    Bytes out(static_cast<std::size_t>(n));
    in.clear();
    in.seekg(static_cast<std::streamoff>(at));
    if (n && !in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(n))) fail("it is cut short");
    return out;
}

// ---- bcrypt
struct Provider {
    BCRYPT_ALG_HANDLE handle = nullptr;
    Provider(LPCWSTR algorithm, ULONG flags) {
        if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&handle, algorithm, nullptr, flags))) fail("Windows' cryptography is not available");
    }
    ~Provider() { if (handle) BCryptCloseAlgorithmProvider(handle, 0); }
    Provider(const Provider&) = delete;
    Provider& operator=(const Provider&) = delete;
};
std::array<std::uint8_t, 32> sha256(const std::vector<ByteSpan>& parts, ByteSpan hmac_key = {}) {
    Provider provider(BCRYPT_SHA256_ALGORITHM, hmac_key.empty() ? 0 : BCRYPT_ALG_HANDLE_HMAC_FLAG);
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (!BCRYPT_SUCCESS(BCryptCreateHash(provider.handle, &hash, nullptr, 0, const_cast<PUCHAR>(hmac_key.data()), static_cast<ULONG>(hmac_key.size()), 0)))
        fail("Windows' cryptography is not available");
    for (const auto& part : parts)
        for (std::size_t at = 0; at < part.size(); at += 1u << 30) {
            const auto n = std::min<std::size_t>(part.size() - at, 1u << 30);
            BCryptHashData(hash, const_cast<PUCHAR>(part.data() + at), static_cast<ULONG>(n), 0);
        }
    std::array<std::uint8_t, 32> out{};
    BCryptFinishHash(hash, out.data(), static_cast<ULONG>(out.size()), 0);
    BCryptDestroyHash(hash);
    return out;
}
struct GcmKey {
    Provider provider{BCRYPT_AES_ALGORITHM, 0};
    BCRYPT_KEY_HANDLE handle = nullptr;
    explicit GcmKey(const std::array<std::uint8_t, 32>& secret) {
        if (!BCRYPT_SUCCESS(BCryptSetProperty(provider.handle, BCRYPT_CHAINING_MODE, reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_GCM)),
                                              sizeof(BCRYPT_CHAIN_MODE_GCM), 0)) ||
            !BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(provider.handle, &handle, nullptr, 0, const_cast<PUCHAR>(secret.data()), 32, 0)))
            fail("Windows' cryptography is not available");
    }
    ~GcmKey() { if (handle) BCryptDestroyKey(handle); }
    GcmKey(const GcmKey&) = delete;
    GcmKey& operator=(const GcmKey&) = delete;
};
// AES-256-GCM: the data encrypted, then its 16-byte tag.
Bytes gcm_seal(const std::array<std::uint8_t, 32>& secret, ByteSpan nonce, ByteSpan aad, ByteSpan plain) {
    GcmKey key(secret);
    Bytes out(plain.size() + 16);
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    BCRYPT_INIT_AUTH_MODE_INFO(info);
    info.pbNonce = const_cast<PUCHAR>(nonce.data());
    info.cbNonce = static_cast<ULONG>(nonce.size());
    info.pbAuthData = const_cast<PUCHAR>(aad.data());
    info.cbAuthData = static_cast<ULONG>(aad.size());
    info.pbTag = out.data() + plain.size();
    info.cbTag = 16;
    std::uint8_t none = 0;
    ULONG written = 0;
    if (plain.size() > 0xFFFFFFF0u ||
        !BCRYPT_SUCCESS(BCryptEncrypt(key.handle, plain.empty() ? &none : const_cast<PUCHAR>(plain.data()), static_cast<ULONG>(plain.size()), &info, nullptr, 0,
                                      plain.empty() ? &none : out.data(), static_cast<ULONG>(plain.size()), &written, 0)))
        fail("it could not be sealed");
    return out;
}
// The reverse: nullopt when the tag does not match (the data or anything in `aad` was changed, or another key sealed it).
std::optional<Bytes> gcm_open(const std::array<std::uint8_t, 32>& secret, ByteSpan nonce, ByteSpan aad, ByteSpan sealed) {
    if (sealed.size() < 16) return std::nullopt;
    GcmKey key(secret);
    const std::size_t n = sealed.size() - 16;
    Bytes out(n);
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    BCRYPT_INIT_AUTH_MODE_INFO(info);
    info.pbNonce = const_cast<PUCHAR>(nonce.data());
    info.cbNonce = static_cast<ULONG>(nonce.size());
    info.pbAuthData = const_cast<PUCHAR>(aad.data());
    info.cbAuthData = static_cast<ULONG>(aad.size());
    info.pbTag = const_cast<PUCHAR>(sealed.data() + n);
    info.cbTag = 16;
    std::uint8_t none = 0;
    ULONG written = 0;
    if (!BCRYPT_SUCCESS(BCryptDecrypt(key.handle, n ? const_cast<PUCHAR>(sealed.data()) : &none, static_cast<ULONG>(n), &info, nullptr, 0,
                                      n ? out.data() : &none, static_cast<ULONG>(n), &written, 0)))
        return std::nullopt;
    return out;
}

// ---- cabinet compression
DWORD algorithm_of(std::uint32_t packing) { return packing == kLzms ? COMPRESS_ALGORITHM_LZMS : COMPRESS_ALGORITHM_XPRESS_HUFF; }
Bytes pack_bytes(ByteSpan in, std::uint32_t packing) {
    COMPRESSOR_HANDLE c = nullptr;
    if (!CreateCompressor(algorithm_of(packing), nullptr, &c)) fail("Windows' compression is not available");
    SIZE_T needed = 0;
    Compress(c, in.data(), in.size(), nullptr, 0, &needed);
    Bytes out(needed);
    SIZE_T got = 0;
    const BOOL ok = Compress(c, in.data(), in.size(), out.data(), out.size(), &got);
    CloseCompressor(c);
    if (!ok) fail("it could not be compressed");
    out.resize(got);
    return out;
}
Bytes unpack_bytes(ByteSpan in, std::uint32_t packing, std::uint64_t size) {
    DECOMPRESSOR_HANDLE d = nullptr;
    if (!CreateDecompressor(algorithm_of(packing), nullptr, &d)) fail("Windows' compression is not available");
    Bytes out(static_cast<std::size_t>(size));
    SIZE_T got = 0;
    const BOOL ok = Decompress(d, in.data(), in.size(), out.data(), out.size(), &got);
    CloseDecompressor(d);
    if (!ok || got != size) fail(kChanged);
    return out;
}

// ---- S3CM chunks as they are
struct Chunk {
    std::string tag;
    Bytes body;
};
std::vector<Chunk> split(ByteSpan bytes) {
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "S3CM", 4) != 0) fail("it is not a map export");
    if (get32(bytes.data() + 4) != cm::format_version) fail("its export is of another version");
    const auto count = get32(bytes.data() + 8);
    std::vector<Chunk> out;
    std::size_t at = 12;
    for (std::uint32_t c = 0; c < count; ++c) {
        if (bytes.size() - at < 8) fail("it is cut short");
        Chunk chunk{std::string(reinterpret_cast<const char*>(bytes.data() + at), 4), {}};
        const auto size = get32(bytes.data() + at + 4);
        at += 8;
        if (bytes.size() - at < size) fail("it is cut short");
        chunk.body.assign(bytes.begin() + static_cast<std::ptrdiff_t>(at), bytes.begin() + static_cast<std::ptrdiff_t>(at + size));
        at += size;
        out.push_back(std::move(chunk));
    }
    return out;
}
Bytes join(const std::vector<const Chunk*>& chunks) {
    Bytes out;
    put(out, "S3CM", 4);
    put32(out, cm::format_version);
    put32(out, static_cast<std::uint32_t>(chunks.size()));
    for (const auto* c : chunks) {
        put(out, c->tag.data(), 4);
        put32(out, static_cast<std::uint32_t>(c->body.size()));
        put(out, c->body.data(), c->body.size());
    }
    return out;
}

// The gameplay hash (map_pack.hpp): MATS, COLL, RAIL, OBJS in that order, each chunk's tag, size and payload.
std::array<std::uint8_t, 32> gameplay_of(const std::vector<const Chunk*>& chunks) {
    std::vector<Bytes> heads;
    heads.reserve(chunks.size());
    std::vector<ByteSpan> parts;
    for (const char* tag : {"MATS", "COLL", "RAIL", "OBJS"})
        for (const auto* c : chunks)
            if (c->tag == tag) {
                Bytes head;
                put(head, tag, 4);
                put32(head, static_cast<std::uint32_t>(c->body.size()));
                heads.push_back(std::move(head));
                parts.push_back(heads.back());
                parts.push_back(c->body);
            }
    return sha256(parts);
}

// INFO with the .blend's file name only (not where it was on the computer that packed it).
Bytes info_for_pack(const Bytes& info) {
    std::vector<std::string> strings;
    std::size_t at = 0;
    while (at + 2 <= info.size() && strings.size() < 4) {
        std::uint16_t n;
        std::memcpy(&n, info.data() + at, 2);
        at += 2;
        if (info.size() - at < n) fail("its INFO is cut short");
        strings.emplace_back(reinterpret_cast<const char*>(info.data() + at), n);
        at += n;
    }
    if (strings.size() < 4) fail("its INFO is cut short");
    const auto cut = strings[2].find_last_of("/\\");
    if (cut != std::string::npos) strings[2] = strings[2].substr(cut + 1);
    Bytes out;
    for (const auto& s : strings) {
        const auto n = static_cast<std::uint16_t>(std::min<std::size_t>(s.size(), 65535));
        put(out, &n, 2);
        put(out, s.data(), n);
    }
    put(out, info.data() + at, info.size() - at); // (anything a newer exporter adds)
    return out;
}

// MESH with identical vertices (all 48 bytes) made one, kept in the order they are first used.
Bytes welded_mesh(const Bytes& mesh, MapPackReport& report) {
    if (mesh.size() < 8) fail("its mesh is cut short");
    const std::uint32_t nv = get32(mesh.data()), ni = get32(mesh.data() + 4);
    constexpr std::size_t kVertex = sizeof(cm::Vertex);
    static_assert(kVertex == 48);
    if (mesh.size() != 8 + std::size_t(nv) * kVertex + std::size_t(ni) * 4) fail("its mesh is cut short");
    const std::uint8_t* vertices = mesh.data() + 8;
    const std::uint8_t* indices = vertices + std::size_t(nv) * kVertex;
    std::size_t slots = 16;
    while (slots < std::size_t(nv) * 2) slots <<= 1;
    std::vector<std::uint32_t> table(slots, UINT32_MAX), remap(nv);
    Bytes kept;
    kept.reserve(std::size_t(nv) * kVertex);
    std::uint32_t count = 0;
    for (std::uint32_t v = 0; v < nv; ++v) {
        const std::uint8_t* record = vertices + std::size_t(v) * kVertex;
        std::uint64_t h = 1469598103934665603ull;
        for (std::size_t k = 0; k < kVertex; ++k) h = (h ^ record[k]) * 1099511628211ull;
        std::size_t s = static_cast<std::size_t>(h) & (slots - 1);
        while (table[s] != UINT32_MAX && std::memcmp(kept.data() + std::size_t(table[s]) * kVertex, record, kVertex) != 0) s = (s + 1) & (slots - 1);
        if (table[s] == UINT32_MAX) {
            table[s] = count++;
            put(kept, record, kVertex);
        }
        remap[v] = table[s];
    }
    Bytes out;
    put32(out, count);
    put32(out, ni);
    put(out, kept.data(), kept.size());
    for (std::uint32_t i = 0; i < ni; ++i) {
        const auto old = get32(indices + std::size_t(i) * 4);
        if (old >= nv) fail("its mesh has an index past its vertices");
        put32(out, remap[old]);
    }
    report.vertices = nv;
    report.welded = count;
    return out;
}

// ---- levels of detail (LODS, custom_map.hpp LodIsland)
// The welded mesh cut into cells (cubes of kCellSize metres, by triangle centre); each cell's pieces of one material simplified
// twice (assets/mesh_simplify.hpp) with every border vertex locked (a cell's or material's edge, an open edge, a UV or material seam:
// any position two vertex records share, and any vertex two pieces share), so the levels of neighbouring cells meet whatever level
// each is drawn at. Blended materials keep their one level. MESH is rewritten with every level's triangles, run by run.
constexpr float kCellSize = 32.f;
constexpr float kLevel1From = 48.f, kLevel2From = 128.f;           // metres from the eye to the cell's box
constexpr double kLevel1Error = 0.011, kLevel2Error = 0.27;          // quadric error caps (about 3 cm / 15 cm of movement)
constexpr std::size_t kSimplifyFrom = 32;                            // pieces smaller than this keep one level

struct LodResult {
    Bytes mesh, lods;
};
LodResult build_lods(const Bytes& welded, const cm::File& file, MapPackReport& report) {
    constexpr std::size_t kVertex = sizeof(cm::Vertex);
    const std::uint32_t nv = get32(welded.data()), ni = get32(welded.data() + 4);
    const std::uint8_t* vertices = welded.data() + 8;
    const std::uint8_t* index_bytes = vertices + std::size_t(nv) * kVertex;
    std::vector<std::array<float, 3>> positions(nv);
    std::vector<std::uint32_t> material_of(nv);
    for (std::uint32_t v = 0; v < nv; ++v) {
        std::memcpy(positions[v].data(), vertices + std::size_t(v) * kVertex, 12);
        material_of[v] = get32(vertices + std::size_t(v) * kVertex + offsetof(cm::Vertex, material));
    }
    std::vector<std::uint32_t> indices(ni);
    for (std::uint32_t i = 0; i < ni; ++i) indices[i] = get32(index_bytes + std::size_t(i) * 4);
    const std::uint32_t triangles = ni / 3;

    // pieces: (cell, material) -> their triangles, cells in first-use order, materials ascending
    struct Piece { std::uint32_t material{}; std::vector<std::uint32_t> triangles; std::vector<std::uint32_t> levels[3]; };
    struct Cell { std::vector<Piece> pieces; };
    std::vector<Cell> cells;
    std::map<std::array<std::int32_t, 3>, std::uint32_t> cell_index;
    for (std::uint32_t t = 0; t < triangles; ++t) {
        std::array<float, 3> centre{};
        for (std::size_t k = 0; k < 3; ++k)
            for (std::size_t a = 0; a < 3; ++a) centre[a] += positions[indices[3 * t + k]][a] / 3.f;
        const std::array<std::int32_t, 3> key{static_cast<std::int32_t>(std::floor(centre[0] / kCellSize)), static_cast<std::int32_t>(std::floor(centre[1] / kCellSize)),
                                              static_cast<std::int32_t>(std::floor(centre[2] / kCellSize))};
        const auto [it, added] = cell_index.try_emplace(key, static_cast<std::uint32_t>(cells.size()));
        if (added) cells.emplace_back();
        auto& pieces = cells[it->second].pieces;
        const std::uint32_t material = material_of[indices[3 * t]];
        auto piece = std::find_if(pieces.begin(), pieces.end(), [&](const Piece& p) { return p.material == material; });
        if (piece == pieces.end()) {
            pieces.push_back(Piece{material, {}, {}});
            piece = pieces.end() - 1;
        }
        piece->triangles.push_back(t);
    }
    for (auto& c : cells) std::sort(c.pieces.begin(), c.pieces.end(), [](const Piece& a, const Piece& b) { return a.material < b.material; });

    // locked vertices: shared positions (seams), vertices of two pieces, open edges of a piece
    std::vector<std::uint8_t> locked(nv, 0);
    {
        std::map<std::array<float, 3>, std::uint32_t> at_position;
        for (std::uint32_t v = 0; v < nv; ++v) ++at_position[positions[v]];
        for (std::uint32_t v = 0; v < nv; ++v)
            if (at_position[positions[v]] > 1) locked[v] = 1;
        std::vector<std::uint32_t> owner(nv, UINT32_MAX);
        std::uint32_t piece_id = 0;
        for (const auto& c : cells)
            for (const auto& p : c.pieces) {
                std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> edges;
                for (const auto t : p.triangles)
                    for (std::size_t k = 0; k < 3; ++k) {
                        const auto a = indices[3 * t + k], b = indices[3 * t + (k + 1) % 3];
                        ++edges[{std::min(a, b), std::max(a, b)}];
                        if (owner[a] == UINT32_MAX) owner[a] = piece_id;
                        else if (owner[a] != piece_id) locked[a] = 1;
                    }
                for (const auto& [e, n] : edges)
                    if (n == 1) locked[e.first] = locked[e.second] = 1;
                ++piece_id;
            }
    }

    // the levels
    for (auto& c : cells)
        for (auto& p : c.pieces) {
            auto& full = p.levels[0];
            for (const auto t : p.triangles) full.insert(full.end(), {indices[3 * t], indices[3 * t + 1], indices[3 * t + 2]});
            const bool blended = p.material < file.materials.size() && file.materials[p.material].alpha_mode == 2;
            if (blended || p.triangles.size() < kSimplifyFrom) continue;
            auto one = assets::simplify::simplify(positions, full, locked, std::max<std::size_t>(p.triangles.size() / 4, 8), kLevel1Error);
            if (one.indices.size() > full.size() * 8 / 10 || one.indices.empty()) continue;
            p.levels[1] = std::move(one.indices);
            auto two = assets::simplify::simplify(positions, p.levels[1], locked, std::max<std::size_t>(p.triangles.size() / 16, 4), kLevel2Error);
            if (two.indices.size() <= p.levels[1].size() * 8 / 10 && !two.indices.empty()) p.levels[2] = std::move(two.indices);
        }

    // runs: per cell, per level, per material
    std::vector<std::uint32_t> out_indices;
    out_indices.reserve(indices.size() * 3 / 2);
    Bytes runs;
    std::uint32_t run_count = 0;
    for (std::uint32_t ci = 0; ci < cells.size(); ++ci)
        for (std::uint32_t level = 0; level < 3; ++level)
            for (const auto& p : cells[ci].pieces) {
                const auto& list = p.levels[level];
                if (list.empty()) continue;
                const bool has1 = !p.levels[1].empty(), has2 = !p.levels[2].empty();
                const float from_distance = level == 0 ? 0.f : level == 1 ? kLevel1From : kLevel2From;
                const float to_distance = level == 0 ? (has1 ? kLevel1From : INFINITY) : level == 1 ? (has2 ? kLevel2From : INFINITY) : INFINITY;
                std::array<float, 3> lo{INFINITY, INFINITY, INFINITY}, hi{-INFINITY, -INFINITY, -INFINITY};
                for (const auto v : list)
                    for (std::size_t a = 0; a < 3; ++a) {
                        lo[a] = std::min(lo[a], positions[v][a]);
                        hi[a] = std::max(hi[a], positions[v][a]);
                    }
                put32(runs, static_cast<std::uint32_t>(out_indices.size() / 3));
                put32(runs, static_cast<std::uint32_t>(list.size() / 3));
                put32(runs, ci);
                put32(runs, level);
                put(runs, &from_distance, 4);
                put(runs, &to_distance, 4);
                put(runs, lo.data(), 12);
                put(runs, hi.data(), 12);
                out_indices.insert(out_indices.end(), list.begin(), list.end());
                ++run_count;
                (level == 0 ? report.lod_full : level == 1 ? report.lod_level1 : report.lod_level2) += list.size() / 3;
            }
    report.lod_cells = cells.size();
    LodResult r;
    put32(r.mesh, nv);
    put32(r.mesh, static_cast<std::uint32_t>(out_indices.size()));
    put(r.mesh, vertices, std::size_t(nv) * kVertex);
    for (const auto i : out_indices) put32(r.mesh, i);
    put32(r.lods, run_count);
    const float cell = kCellSize;
    put(r.lods, &cell, 4);
    put(r.lods, runs.data(), runs.size());
    return r;
}

// TEXB (custom_map.hpp): every texture as BC1 (opaque) or BC3 with every mip, except the ones the game changes per material,
// which stay RGBA8: a blended material's image under an Alpha below 1 (its faded copy) and every emission image (its dimmed copy).
Bytes texture_chunk(const cm::File& file, MapPackReport& report) {
    std::set<std::int32_t> rgba;
    for (const auto& m : file.materials) {
        if (m.emission_texture >= 0) rgba.insert(m.emission_texture);
        if (m.alpha_mode == 2 && m.albedo >= 0 && m.colour[3] < 0.999f) rgba.insert(m.albedo);
    }
    Bytes out;
    put32(out, static_cast<std::uint32_t>(file.textures.size()));
    for (std::size_t i = 0; i < file.textures.size(); ++i) {
        const auto& t = file.textures[i];
        const auto n = static_cast<std::uint16_t>(std::min<std::size_t>(t.name.size(), 65535));
        put(out, &n, 2);
        put(out, t.name.data(), n);
        put32(out, t.width);
        put32(out, t.height);
        put32(out, t.kind);
        if (rgba.count(static_cast<std::int32_t>(i)) || t.rgba.size() != std::size_t(t.width) * t.height * 4) {
            put32(out, 0);
            put32(out, 1);
            put32(out, t.width);
            put32(out, t.height);
            put32(out, static_cast<std::uint32_t>(t.rgba.size()));
            put(out, t.rgba.data(), t.rgba.size());
            ++report.textures_rgba;
            continue;
        }
        bool alpha = false;
        for (std::size_t k = 3; k < t.rgba.size() && !alpha; k += 4) alpha = t.rgba[k] < 255;
        std::vector<std::pair<std::array<std::uint32_t, 2>, Bytes>> levels;
        Bytes level = t.rgba;
        std::uint32_t w = t.width, h = t.height;
        while (true) {
            levels.push_back({{w, h}, assets::bc::encode(level.data(), w, h, alpha)});
            if (w == 1 && h == 1) break;
            std::uint32_t nw = 0, nh = 0;
            level = assets::bc::half(level.data(), w, h, nw, nh);
            w = nw;
            h = nh;
        }
        put32(out, alpha ? 2 : 1);
        put32(out, static_cast<std::uint32_t>(levels.size()));
        for (const auto& [size, blocks] : levels) {
            put32(out, size[0]);
            put32(out, size[1]);
            put32(out, static_cast<std::uint32_t>(blocks.size()));
            put(out, blocks.data(), blocks.size());
        }
        ++report.textures_bc;
    }
    return out;
}

// ---- the container
constexpr std::size_t kHeader = 32, kEntry = 32;
struct Entry {
    std::string tag;
    std::uint32_t packing = kStored;
    std::uint64_t raw = 0, offset = 0, size = 0;
};
struct Opened {
    Bytes head; // the header and META, as the sections' associated data begins
    std::array<std::uint8_t, 16> id{};
    std::string meta;
    std::vector<Entry> entries;
};
std::array<std::uint8_t, 32> section_key(const MapPackKey& key, ByteSpan id) {
    static constexpr char label[] = "s3map v2"; // + its terminating zero
    return sha256({text_bytes(std::string_view(label, sizeof label)), id}, ByteSpan(key.data(), key.size()));
}
Bytes section_nonce(ByteSpan id, std::string_view tag) {
    const auto h = sha256({id, text_bytes(tag)});
    return Bytes(h.begin(), h.begin() + 12);
}
Bytes section_aad(const Bytes& head, const Entry& e) {
    Bytes aad = head;
    put(aad, e.tag.data(), 4);
    put32(aad, e.packing);
    put64(aad, e.raw);
    return aad;
}

Opened open_pack(io::ifstream& in, std::uint64_t file_size) {
    if (file_size < kHeader) fail("it is not a map pack");
    Opened o;
    o.head = read_range(in, 0, kHeader);
    if (std::memcmp(o.head.data(), "S3MP", 4) != 0) fail("it is not a map pack");
    const auto version = get32(o.head.data() + 4);
    if (version != map_pack_version)
        fail(version > map_pack_version ? "it was packed by a newer version of the game" : "it was packed by an older version of the game: pack it again");
    std::memcpy(o.id.data(), o.head.data() + 8, 16);
    const auto count = get32(o.head.data() + 24), meta_size = get32(o.head.data() + 28);
    if (count == 0 || count > 16 || meta_size > (1u << 20) || kHeader + meta_size > file_size) fail("it is damaged");
    const Bytes meta = read_range(in, kHeader, meta_size);
    o.meta.assign(meta.begin(), meta.end());
    put(o.head, meta.data(), meta.size());
    const std::uint64_t table = (kHeader + meta_size + 15) & ~std::uint64_t{15};
    if (table + count * kEntry > file_size) fail("it is cut short");
    const Bytes rows = read_range(in, table, count * kEntry);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint8_t* r = rows.data() + i * kEntry;
        Entry e{std::string(reinterpret_cast<const char*>(r), 4), get32(r + 4), get64(r + 8), get64(r + 16), get64(r + 24)};
        if (e.offset > file_size || e.size > file_size - e.offset) fail("it is cut short");
        if (e.packing > kLzms || e.raw > (std::uint64_t{1} << 34)) fail("it is damaged");
        o.entries.push_back(std::move(e));
    }
    return o;
}
// A section opened (checked) but still packed as stored; `entry` its table entry.
Bytes open_stored(io::ifstream& in, const Opened& o, std::string_view tag, const MapPackKey& key, Entry& entry) {
    const auto it = std::find_if(o.entries.begin(), o.entries.end(), [&](const Entry& e) { return e.tag == tag; });
    if (it == o.entries.end()) fail("it is damaged (no " + std::string(tag) + " section)");
    entry = *it;
    const Bytes sealed = read_range(in, it->offset, it->size);
    auto plain = gcm_open(section_key(key, o.id), section_nonce(o.id, it->tag), section_aad(o.head, *it), sealed);
    if (!plain) fail(kChanged);
    if (it->packing == kStored && plain->size() != it->raw) fail(kChanged);
    return std::move(*plain);
}
Bytes open_section(io::ifstream& in, const Opened& o, std::string_view tag, const MapPackKey& key) {
    Entry entry;
    Bytes stored = open_stored(in, o, tag, key, entry);
    return entry.packing == kStored ? stored : unpack_bytes(stored, entry.packing, entry.raw);
}
struct PackFile {
    io::ifstream in;
    Opened opened;
    explicit PackFile(const fs::path& path) : in(path, std::ios::binary) {
        if (!in) fail("it could not be opened");
        in.seekg(0, std::ios::end);
        const auto size = static_cast<std::uint64_t>(in.tellg());
        opened = open_pack(in, size);
    }
};

// The pack written to `out` (through a temporary file): a fresh id (so no key and nonce is ever used twice), META, the parts (each
// already packed as its entry says) sealed. Returns the file's size.
struct SealPart { Entry entry; Bytes data; };
std::uint64_t write_sealed(const fs::path& out, const std::string& meta, std::vector<SealPart> parts, const MapPackKey& key) {
    std::array<std::uint8_t, 16> id{};
    if (!BCRYPT_SUCCESS(BCryptGenRandom(nullptr, id.data(), static_cast<ULONG>(id.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG))) fail("Windows' random numbers are not available");
    Bytes head;
    put(head, "S3MP", 4);
    put32(head, map_pack_version);
    put(head, id.data(), id.size());
    put32(head, static_cast<std::uint32_t>(parts.size()));
    put32(head, static_cast<std::uint32_t>(meta.size()));
    put(head, meta.data(), meta.size());
    const auto secret = section_key(key, id);
    for (auto& p : parts) p.data = gcm_seal(secret, section_nonce(id, p.entry.tag), section_aad(head, p.entry), p.data);
    Bytes file_bytes = head;
    pad16(file_bytes);
    const std::size_t table = file_bytes.size();
    file_bytes.resize(table + parts.size() * kEntry, 0);
    for (std::size_t i = 0; i < parts.size(); ++i) {
        pad16(file_bytes);
        parts[i].entry.offset = file_bytes.size();
        parts[i].entry.size = parts[i].data.size();
        put(file_bytes, parts[i].data.data(), parts[i].data.size());
        Bytes row;
        put(row, parts[i].entry.tag.data(), 4);
        put32(row, parts[i].entry.packing);
        put64(row, parts[i].entry.raw);
        put64(row, parts[i].entry.offset);
        put64(row, parts[i].entry.size);
        std::memcpy(file_bytes.data() + table + i * kEntry, row.data(), kEntry);
    }
    fs::path temp = out;
    temp += ".tmp";
    {
        io::ofstream o(temp, std::ios::binary | std::ios::trunc);
        o.write(reinterpret_cast<const char*>(file_bytes.data()), static_cast<std::streamsize>(file_bytes.size()));
        if (!o) fail("it could not be written to " + out.string());
    }
    std::error_code ec;
    io::rename(temp, out, ec);
    if (ec) {
        io::remove(temp, ec);
        fail("it could not be written to " + out.string() + " (is the file open in the game?)");
    }
    return file_bytes.size();
}

// PREV of an RGBA8 picture (rows top-down): its size and a zlib stream of stored DEFLATE blocks (the game has no compressor; the
// section it goes in is packed as a whole).
Bytes picture_chunk_of(const cm::Texture& picture) {
    Bytes z{0x78, 0x01};
    const auto& data = picture.rgba;
    std::size_t at = 0;
    do {
        const std::size_t n = std::min<std::size_t>(data.size() - at, 65535);
        z.push_back(at + n == data.size() ? 1 : 0);
        const auto len = static_cast<std::uint16_t>(n), nlen = static_cast<std::uint16_t>(~n);
        put(z, &len, 2);
        put(z, &nlen, 2);
        put(z, data.data() + at, n);
        at += n;
    } while (at < data.size());
    const auto adler = assets::adler32(data);
    for (int shift = 24; shift >= 0; shift -= 8) z.push_back(static_cast<std::uint8_t>(adler >> shift));
    Bytes out;
    put32(out, picture.width);
    put32(out, picture.height);
    put32(out, static_cast<std::uint32_t>(z.size()));
    put(out, z.data(), z.size());
    return out;
}

std::string utc_now() {
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
    gmtime_s(&tm, &now);
    char text[32];
    std::strftime(text, sizeof text, "%Y-%m-%d %H:%M:%S UTC", &tm);
    return text;
}

} // namespace

void set_map_pack_key(const MapPackKey& key) { key_slot() = key; }
const MapPackKey& map_pack_key() { return key_slot(); }

MapPackReport write_map_pack(const fs::path& export_file, const fs::path& out, const std::string& name, const MapPackKey& key) {
    const auto began = std::chrono::steady_clock::now();
    MapPackReport report;
    const Bytes raw = read_all(export_file);
    report.export_bytes = raw.size();
    const auto chunks = split(raw);
    const cm::File file = cm::parse(raw); // the export checked whole; its textures as RGBA8
    std::vector<const Chunk*> all;
    for (const auto& c : chunks) all.push_back(&c);
    const auto gameplay = gameplay_of(all);
    report.gameplay = hex(gameplay);

    std::deque<Chunk> made; // the chunks the pack makes of the export's (a deque: the pointers below stay put)
    std::vector<const Chunk*> mark, map;
    const auto add = [&](std::vector<const Chunk*>& to, std::string tag, Bytes body) {
        made.push_back(Chunk{std::move(tag), std::move(body)});
        to.push_back(&made.back());
    };
    for (const auto& c : chunks) {
        if (c.tag == "INFO") add(mark, "INFO", info_for_pack(c.body));
        else if (c.tag == "OBJS" || c.tag == "PREV") mark.push_back(&c);
        else if (c.tag == "TEXS") add(map, "TEXB", texture_chunk(file, report));
        else if (c.tag == "MESH") { // welded, then its levels of detail (MESH holds them all; LODS says which runs are which)
            auto lods = build_lods(welded_mesh(c.body, report), file, report);
            add(map, "MESH", std::move(lods.mesh));
            add(map, "LODS", std::move(lods.lods));
        }
        else map.push_back(&c);
    }
    add(mark, "GAME", Bytes(gameplay.begin(), gameplay.end()));
    const Bytes mark_bytes = join(mark), map_bytes = join(map);
    report.map_bytes = map_bytes.size();

    std::string meta = "name=" + name + "\ntitle=" + file.title + "\npacked=" + utc_now() + "\ngameplay=" + report.gameplay + "\n";
    for (char& ch : meta)
        if (ch == '\r') ch = ' ';
    std::vector<SealPart> parts;
    parts.push_back({Entry{"MARK", kXpress, mark_bytes.size(), 0, 0}, pack_bytes(mark_bytes, kXpress)});
    parts.push_back({Entry{"MAP ", kMapPacking, map_bytes.size(), 0, 0}, pack_bytes(map_bytes, kMapPacking)});
    report.bytes = write_sealed(out, meta, std::move(parts), key);
    report.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    return report;
}

void replace_map_pack_picture(const fs::path& pack, const cm::Texture& picture, const MapPackKey& key) {
    std::string meta;
    Entry map_entry;
    Bytes mark, map_stored;
    {
        PackFile f(pack);
        meta = f.opened.meta;
        mark = open_section(f.in, f.opened, "MARK", key);
        map_stored = open_stored(f.in, f.opened, "MAP ", key, map_entry); // (as it is: not unpacked and packed again)
    }
    const auto chunks = split(mark);
    const Chunk replacement{"PREV", picture_chunk_of(picture)};
    std::vector<const Chunk*> kept;
    bool placed = false;
    for (const auto& c : chunks) {
        if (c.tag == "PREV") { kept.push_back(&replacement); placed = true; }
        else kept.push_back(&c);
    }
    if (!placed) kept.push_back(&replacement);
    const Bytes mark_bytes = join(kept);
    std::vector<SealPart> parts;
    parts.push_back({Entry{"MARK", kXpress, mark_bytes.size(), 0, 0}, pack_bytes(mark_bytes, kXpress)});
    parts.push_back({Entry{"MAP ", map_entry.packing, map_entry.raw, 0, 0}, std::move(map_stored)});
    write_sealed(pack, meta, std::move(parts), key);
}

cm::File read_map_pack(const fs::path& pack, bool markers_only, const MapPackKey& key) {
    PackFile f(pack);
    const Bytes mark = open_section(f.in, f.opened, "MARK", key);
    cm::File out = cm::parse(mark); // (small: the title, sky, markers and the picture)
    if (markers_only) return out;
    const Bytes map = open_section(f.in, f.opened, "MAP ", key);
    cm::File whole = cm::parse(map);
    // the sealed gameplay hash is the map's own (a pack is checked as a whole, not only section by section)
    const auto mark_chunks = split(mark), map_chunks = split(map);
    std::vector<const Chunk*> all;
    const Chunk* game = nullptr;
    for (const auto& c : mark_chunks) {
        all.push_back(&c);
        if (c.tag == "GAME") game = &c;
    }
    for (const auto& c : map_chunks) all.push_back(&c);
    const auto gameplay = gameplay_of(all);
    if (!game || game->body.size() != gameplay.size() || std::memcmp(game->body.data(), gameplay.data(), gameplay.size()) != 0) fail(kChanged);
    whole.title = std::move(out.title);
    whole.sky = std::move(out.sky);
    whole.blend = std::move(out.blend);
    whole.blender_version = std::move(out.blender_version);
    whole.objects = std::move(out.objects);
    whole.picture = std::move(out.picture);
    return whole;
}

std::string map_pack_meta(const fs::path& pack, std::string_view key_name) {
    try {
        PackFile f(pack);
        std::size_t at = 0;
        while (at < f.opened.meta.size()) {
            const auto end = std::min(f.opened.meta.find('\n', at), f.opened.meta.size());
            const std::string_view line(f.opened.meta.data() + at, end - at);
            if (const auto eq = line.find('='); eq != std::string_view::npos && line.substr(0, eq) == key_name) return std::string(line.substr(eq + 1));
            at = end + 1;
        }
    } catch (const std::exception&) {}
    return {};
}

std::string gameplay_hash_of_export(const fs::path& s3cm) {
    // only the four chunks it covers are read (an export's textures and mesh are most of it)
    io::ifstream in(s3cm, std::ios::binary);
    if (!in) fail("it could not be opened");
    in.seekg(0, std::ios::end);
    const auto size = static_cast<std::uint64_t>(in.tellg());
    const Bytes head = read_range(in, 0, std::min<std::uint64_t>(size, 12));
    if (head.size() < 12 || std::memcmp(head.data(), "S3CM", 4) != 0) fail("it is not a map export");
    if (get32(head.data() + 4) != cm::format_version) fail("its export is of another version");
    std::deque<Chunk> kept;
    std::vector<const Chunk*> all;
    std::uint64_t at = 12;
    for (std::uint32_t c = 0, count = get32(head.data() + 8); c < count; ++c) {
        if (size - at < 8) fail("it is cut short");
        const Bytes h = read_range(in, at, 8);
        const std::string tag(reinterpret_cast<const char*>(h.data()), 4);
        const auto n = get32(h.data() + 4);
        at += 8;
        if (size - at < n) fail("it is cut short");
        if (tag == "MATS" || tag == "COLL" || tag == "RAIL" || tag == "OBJS") {
            kept.push_back(Chunk{tag, read_range(in, at, n)});
            all.push_back(&kept.back());
        }
        at += n;
    }
    return hex(gameplay_of(all));
}

std::string map_pack_gameplay_hash(const fs::path& pack, const MapPackKey& key) {
    PackFile f(pack);
    for (const auto& c : split(open_section(f.in, f.opened, "MARK", key)))
        if (c.tag == "GAME") return hex(c.body);
    fail(kChanged);
}

} // namespace skate3::viewer
