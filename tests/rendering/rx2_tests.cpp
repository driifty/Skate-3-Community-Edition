// SPDX-License-Identifier: GPL-3.0-only
// RX2 world reader tests: synthetic in-memory ATOC/SFIL/RX2 pieces (header + dictionary +
// subreferences, material table records with type words, vertex declaration record, buffers,
// mesh descriptor ranges) and optional checks against the user's own University data.
#include "skate3/assets/rx2_world.hpp"
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#include <process.h>
#define SKATE3_RX2_GETPID _getpid
#else
#include <unistd.h>
#define SKATE3_RX2_GETPID getpid
#endif

using namespace skate3::assets;

namespace {
using Bytes = std::vector<std::uint8_t>;
unsigned checks = 0;
void require(bool condition, const char* label) { ++checks; if (!condition) throw std::runtime_error(label); }
template <class F> void rejects(F action, const char* label) {
    bool rejected = false;
    try { action(); } catch (const std::exception&) { rejected = true; }
    require(rejected, label);
}

// Big-endian random-access writer.
struct Buf {
    Bytes b;
    void fit(std::size_t n) { if (b.size() < n) b.resize(n, 0); }
    void u8(std::size_t o, std::uint32_t v) { fit(o + 1); b[o] = std::uint8_t(v); }
    void u16(std::size_t o, std::uint32_t v) { fit(o + 2); b[o] = std::uint8_t(v >> 8); b[o + 1] = std::uint8_t(v); }
    void u32(std::size_t o, std::uint32_t v) { u16(o, v >> 16); u16(o + 2, v & 0xFFFF); }
    void u64(std::size_t o, std::uint64_t v) { u32(o, std::uint32_t(v >> 32)); u32(o + 4, std::uint32_t(v)); }
    void f32(std::size_t o, float v) { u32(o, std::bit_cast<std::uint32_t>(v)); }
    void str(std::size_t o, const std::string& s) { fit(o + s.size() + 1); std::memcpy(b.data() + o, s.data(), s.size()); b[o + s.size()] = 0; }
    void bytes(std::size_t o, const Bytes& s) { fit(o + s.size()); std::memcpy(b.data() + o, s.data(), s.size()); }
};

// ---------------------------------------------------------------- ATOC / SFIL

void stream_tests() {
    Buf atoc;
    atoc.str(0, "ATOC");
    atoc.u32(4, 3);
    atoc.u32(12, 0x1F60378E);
    atoc.u32(16, 2);
    atoc.u64(24, 0x1111);        // raw asset, 10 bytes, type texture
    atoc.u32(24 + 12, 10);
    atoc.u32(24 + 36, kAtocTexture);
    atoc.u64(88, 0x2222);        // sectioned asset, 8 bytes, type model
    atoc.u32(88 + 12, 8);
    atoc.u32(88 + 36, kAtocModel);
    atoc.fit(24 + 2 * 64);
    const AtocTable t = parse_atoc(atoc.b);
    require(t.version == 3 && t.table_id == 0x1F60378E && t.records.size() == 2, "atoc header");
    require(t.records[0].asset_id == 0x1111 && t.records[0].total_size == 10 && t.records[0].asset_type == kAtocTexture, "atoc record 0");
    require(t.records[1].asset_type == kAtocModel && t.records[1].raw[7] == 0x22, "atoc record 1 + raw bytes");
    Buf bad = atoc;
    bad.u32(16, 3);
    rejects([&] { (void)parse_atoc(bad.b); }, "atoc size/count mismatch rejected");

    Buf cell;
    cell.str(0, "SFIL");
    cell.u32(4, 3);
    cell.u32(12, 0x1F60378E);
    cell.u32(16, 128);
    // slot 1 at 128: raw, stored == total
    cell.u64(128, 0x1111);
    cell.u32(136, 10);
    cell.u32(140, 128);
    cell.u32(144, 256);
    cell.str(256, "0123456789");
    // slot 2 at 384: CPU section RefPack "ABCDE", GPU section raw "xyz"
    const Bytes rp{0x10, 0xFB, 0x00, 0x00, 0x05, 0xE0, 'A', 'B', 'C', 'D', 0xFD, 'E'};
    cell.u64(384, 0x2222);
    cell.u32(392, 0x50 + 12 + 3);
    cell.u32(396, 128);
    cell.u32(400, 384);
    cell.u32(384 + 128, 5);
    cell.u32(384 + 132, 12);
    cell.u32(384 + 136, 1);
    cell.u32(384 + 160, 3);
    cell.u32(384 + 164, 3);
    cell.u32(384 + 168, 0);
    cell.bytes(384 + 208, rp);
    cell.str(384 + 208 + 12, "xyz");
    cell.fit(384 + 384 + 128); // trailing zero padding
    const SfilCell c = parse_sfil(cell.b);
    require(c.table_id == 0x1F60378E && c.entries.size() == 2, "sfil slots");
    require(c.entries[0].asset_id == 0x1111 && c.entries[1].offset == 384 && c.entries[1].stride == 384, "sfil slot fields");
    std::uint32_t cpu = 99;
    const auto raw = decode_sfil_asset(cell.b, c.entries[0], 10, &cpu);
    require(std::string(raw.begin(), raw.end()) == "0123456789" && cpu == 0, "sfil raw slot decode");
    const auto sec = decode_sfil_asset(cell.b, c.entries[1], 8, &cpu);
    require(std::string(sec.begin(), sec.end()) == "ABCDExyz" && cpu == 5, "sfil RefPack CPU + raw GPU sections");
    rejects([&] { (void)decode_sfil_asset(cell.b, c.entries[1], 9); }, "sfil decoded size checked against ATOC");
    Buf badcell = cell;
    badcell.u32(400, 100);
    rejects([&] { (void)parse_sfil(badcell.b); }, "sfil stride not a multiple of the first offset rejected");
}

// ---------------------------------------------------------------- synthetic RX2

constexpr std::uint64_t kGuidA = 0x1122334455667788ull, kGuidB = 0xAABBCCDDEEFF0011ull, kTex = 0x2C70170A001D00AAull;

// Material table at `T`: 2 materials, 7 records (types 0xFFFF, 0x20000 and an unknown 0x30000).
std::uint32_t write_material_table(Buf& a, std::size_t T) {
    a.u32(T + 0, 2);
    a.u32(T + 4, 7);
    a.u32(T + 8, 0x14);
    a.u32(T + 12, 0x2C);
    a.u32(T + 16, 0x2C + 7 * 32);
    a.u32(T + 0x14, 3); a.u32(T + 0x18, 0); a.u32(T + 0x1C, 0x2C);
    a.u32(T + 0x20, 4); a.u32(T + 0x24, 0); a.u32(T + 0x28, 0x2C + 3 * 32);
    std::size_t strings = 0x2C + 7 * 32;
    auto string = [&](const std::string& s) {
        const std::size_t at = strings;
        a.str(T + at, s);
        strings += s.size() + 1;
        return std::uint32_t(at);
    };
    int index = 0;
    auto record = [&](const std::string& name, std::uint32_t type, std::uint64_t value, const std::string& text) {
        const std::size_t r = T + 0x2C + 32 * std::size_t(index++);
        a.u32(r, string(name));
        a.u32(r + 4, type);
        a.u32(r + 8, 0xDEADBEEF);
        a.u32(r + 12, 0xDEADC0DE);
        a.u64(r + 16, value);
        a.u32(r + 24, text.empty() ? 0 : string(text));
        a.u32(r + 28, 0);
    };
    record("Name", kRx2ParamReference, kGuidA, "matA_long_mangled_name");
    record("AttribulatorMaterialName", kRx2ParamReference, 0, "environment.decal");
    record("embeddedDecal", kRx2ParamFloat, std::uint64_t(std::bit_cast<std::uint32_t>(1.0f)) << 32, "");
    record("Name", kRx2ParamReference, kGuidB, "matB");
    record("diffuse", kRx2ParamReference, kTex, "sur_X_D_0x2c70170a001d00aa");
    record("exposure", kRx2ParamFloat, std::uint64_t(std::bit_cast<std::uint32_t>(5.0f)) << 32, "");
    record("mystery", 0x00030000, std::uint64_t(0x40A00000) << 32, "");
    return std::uint32_t(strings);
}

Bytes build_arena() {
    Buf a;
    const std::uint8_t magic[] = {0x89, 'R', 'W', '4', 'x', 'b', '2', 0x00, 0x0D, 0x0A, 0x1A, 0x0A};
    a.bytes(0, Bytes(std::begin(magic), std::end(magic)));
    const std::uint32_t N = 8, dict = 0x3D0, base = 0x500, subrefs = 0x3C0;
    a.u32(0x20, N);
    a.u32(0x24, N);
    a.u32(0x30, dict);
    a.u32(0x44, base);
    a.u32(0x58, kAtocModel);
    a.u32(0x60, 0x00010007); // subreference section
    a.u32(0x64, 2);
    a.u32(0x74, subrefs);
    a.u32(0x78, 2);
    // dict 0: material table
    const std::uint32_t mat_size = write_material_table(a, 0x80);
    if (0x80 + mat_size > 0x230) throw std::logic_error("synthetic material table overlaps");
    // dict 1 (at 0x230, after the table's strings): references {name off, hash, guid, type, handle}
    a.u32(0x230, 1);
    a.u32(0x234, 0x14);
    a.u32(0x244, 0);
    a.u32(0x248, 0xFEFFFFFF);
    a.u64(0x24C, kGuidB);
    a.u32(0x254, kRx2MaterialImport);
    a.u32(0x258, 0x00800001);
    // dict 2: vertex declaration, 3 elements
    a.u32(0x280, 0);
    a.u32(0x284, 0xC2);
    a.u16(0x288, 3);
    a.u16(0x28A, 1);
    const std::uint32_t types[3] = {0x002A23B9, 0x002C235F, 0x002C2159};
    const std::uint8_t offs[3] = {0, 12, 16}, usage[3] = {0, 5, 5}, uidx[3] = {0, 0, 1}, rw[3] = {1, 6, 7};
    for (int i = 0; i < 3; ++i) {
        const std::size_t e = 0x290 + 16 * std::size_t(i);
        a.u16(e, 0);
        a.u16(e + 2, offs[i]);
        a.u32(e + 4, types[i]);
        a.u8(e + 8, 0);
        a.u8(e + 9, usage[i]);
        a.u8(e + 10, uidx[i]);
        a.u8(e + 11, rw[i]);
        a.u32(e + 12, 1);
        a.u8(0x290 + 48 + std::size_t(i), 20);
    }
    // dict 4 (at 0x2D0, after the 0x43-byte declaration): vertex buffer (3 x 20 bytes), base resource dict 3
    a.u32(0x2D0, 1); a.u32(0x2D4, 1); a.u32(0x2E4, 0xFFFF0000);
    a.u32(0x2E8, (3u << 2) | 3u);
    a.u32(0x2EC, ((60u / 4) << 2) | 2u);
    a.u32(0x2F0, 60);
    // dict 6: index buffer (3 u16), base resource dict 5
    a.u32(0x300, 0x20000002); a.u32(0x304, 1); a.u32(0x314, 0xFFFF0000);
    a.u32(0x318, 5);
    a.u32(0x31C, 8);
    a.u32(0x320, 3);
    // dict 7: mesh descriptor
    const float bounds[8] = {-1, -2, -3, 0, 1, 2, 3, 0};
    for (int i = 0; i < 8; ++i) a.f32(0x340 + 4 * std::size_t(i), bounds[i]);
    a.u32(0x364, 0x00800001);
    a.u32(0x368, 2);
    a.u32(0x370, 6);
    a.u32(0x374, 4);
    a.u32(0x378, 1);
    a.u32(0x384, 0x60);
    a.u32(0x38C, 0x70);
    a.u32(0x3A0, 4); a.u32(0x3A4, 0); a.u32(0x3A8, 0); a.u32(0x3AC, 3);
    // subreferences: 0 -> material 0 entry, 1 -> material 1 entry
    a.u32(subrefs, 0); a.u32(subrefs + 4, 0x14);
    a.u32(subrefs + 8, 0); a.u32(subrefs + 12, 0x20);
    // dictionary
    const std::uint32_t entries[8][6] = {
        {0x80, 0, mat_size, 16, 10, kRx2MaterialTable},
        {0x230, 0, 0x2C, 16, 19, kRx2References},
        {0x280, 0, 16 + 17 * 3, 4, 0x34, kRx2VertexDeclaration},
        {0x00, 0, 64, 4, 2, kRx2BaseResource},
        {0x2D0, 0, 0x28, 4, 0x33, kRx2VertexBuffer},
        {0x40, 0, 8, 4, 2, kRx2BaseResource},
        {0x300, 0, 0x24, 4, 0x32, kRx2IndexBuffer},
        {0x340, 0, 0x74, 16, 0x28, kRx2MeshDescriptor},
    };
    for (std::uint32_t i = 0; i < N; ++i)
        for (int w = 0; w < 6; ++w) a.u32(dict + 24 * i + 4 * std::size_t(w), entries[i][w]);
    // GPU data: 3 vertices, indices 0 1 2
    for (int v = 0; v < 3; ++v) a.f32(base + 20 * std::size_t(v), float(v));
    a.u16(base + 0x40, 0); a.u16(base + 0x42, 1); a.u16(base + 0x44, 2);
    a.fit(base + 0x48);
    return a.b;
}

void rx2_synthetic_tests() {
    const Bytes arena = build_arena();
    const Rx2Arena a = parse_rx2(arena, "synthetic");
    require(a.header.file_count == 8 && a.header.dict_offset == 0x3D0 && a.header.buffer_base == 0x500, "rx2 header fields");
    require(a.header.arena_type == kAtocModel && a.dictionary.size() == 8, "rx2 arena type + dictionary");
    require(a.dictionary[7].type_id == kRx2MeshDescriptor && a.dictionary[3].ptr == 0 && a.dictionary[5].ptr == 0x40, "rx2 dictionary records");
    require(a.header.subref_count == 2 && a.subrefs.size() == 2 && a.subrefs[1].offset == 0x20, "rx2 subreference section");
    require(a.references.size() == 1 && a.references[0].guid == kGuidB && a.references[0].handle == 0x00800001, "rx2 reference table");

    // material table + type words
    require(a.materials.size() == 2, "material count from table header");
    const Rx2Material& m0 = a.materials[0];
    const Rx2Material& m1 = a.materials[1];
    require(m0.name == "matA_long_mangled_name" && m0.guid == kGuidA && m0.attributor_material == "environment.decal", "material 0 identity");
    require(m0.params.size() == 3 && m1.params.size() == 4, "per-material parameter counts from the entry table");
    const auto* decal = m0.param("embeddedDecal");
    require(decal && decal->type_word == kRx2ParamFloat && decal->value_f && *decal->value_f == 1.0f, "embeddedDecal decoded as float by type word");
    require(decal->string_value.empty() && !decal->reference, "float record has no reference/string");
    require(decal->words[2] == 0xDEADBEEF && decal->words[3] == 0xDEADC0DE, "raw record words kept");
    const auto* expo = m1.param("exposure");
    require(expo && expo->value_f && *expo->value_f == 5.0f, "exposure decoded as float by type word");
    const auto* diffuse = m1.param("diffuse");
    require(diffuse && diffuse->reference && *diffuse->reference == kTex && diffuse->string_value == "sur_X_D_0x2c70170a001d00aa",
            "reference record id + string");
    require(m1.texture_refs.size() == 1 && m1.texture_refs.at("diffuse") == kTex && m0.texture_refs.empty(), "texture_refs exclude Name/plain strings");
    const auto* mystery = m1.param("mystery");
    require(mystery && !mystery->known_type() && !mystery->value_f && !mystery->reference && mystery->words[4] == 0x40A00000,
            "unknown type word kept raw, not guessed");
    require(m1.params[0].record_offset == 0x80 + 0x2C + 3 * 32, "record provenance offset");

    // vertex declaration
    require(a.declarations.size() == 1, "declaration count");
    const Rx2VertexDeclaration& d = a.declarations[0];
    require(d.element_count == 3 && d.element_mask == 0xC2 && d.word2_low == 1 && d.stride() == 20, "declaration header + stride bytes");
    require(d.elements[1].offset == 12 && d.elements[1].format == 0x002C235F && d.elements[1].usage == 5 && d.elements[1].usage_index == 0,
            "declaration element fields");
    require(d.elements[2].usage_index == 1 && d.elements[2].rw_element_type == 7 && d.elements[2].rw_word3 == 1, "declaration RW fields");
    require(d.elements[0].gpu_format() == 57 && d.elements[0].endian() == 2 && d.elements[0].byte_size() == 12, "FLOAT3 field split");
    require(d.elements[1].gpu_format() == 31 && d.elements[1].endian() == 1, "FLOAT16_2 field split");
    require(d.elements[2].gpu_format() == 25 && d.elements[2].is_signed() && !d.elements[2].is_integer(), "SHORT2N field split");
    require(d.key() == "s0+0:FLOAT3:POSITION0 s0+12:FLOAT16_2:TEXCOORD0 s0+16:SHORT2N:TEXCOORD1 /20", "declaration key");

    // mesh
    require(a.meshes.size() == 1 && a.warnings.empty(), "one mesh, no warnings");
    const Rx2Mesh& m = a.meshes[0];
    require(m.material_index && *m.material_index == 1 && m.attributor_material.empty(), "material resolved through subreference");
    require(m.material_import_guid && *m.material_import_guid == kGuidB, "import GUID matches the Name GUID");
    require(m.vertices.base_dict_index == 3 && m.vertices.data_offset == 0x500 && m.vertices.count == 3 && m.vertices.stride == 20,
            "vertex buffer via fetch-constant dictionary index");
    require(m.vertices.endian() == 2 && m.vertices.size_bytes == 60, "vertex fetch constant fields");
    require(m.indices.data_offset == 0x540 && m.indices.count == 3 && !m.indices.is32, "index buffer via address dictionary index");
    require(m.ranges.size() == 1 && m.primitive_type == 4 && m.triangle_count() == 1, "primitive ranges");
    require(m.bounds[2] == -3.0f && m.bounds[6] == 3.0f, "descriptor bounds");

    // failure / warning cases
    Bytes broken = arena;
    broken[0] = 0;
    rejects([&] { (void)parse_rx2(broken); }, "bad magic rejected");
    Buf noncontig{arena};
    noncontig.u32(0x3A8, 1);
    require(!parse_rx2(noncontig.b).warnings.empty(), "non-contiguous range reported");
    Buf badfetch{arena};
    badfetch.u32(0x2E8, 3u << 2);
    rejects([&] { (void)parse_rx2(badfetch.b); }, "vertex fetch constant type checked");
    Buf badbase{arena};
    badbase.u32(0x318, 4);
    rejects([&] { (void)parse_rx2(badbase.b); }, "index buffer base must be a 0x00010031 entry");
    Buf uncovered{arena};
    uncovered.u32(0x80 + 4, 8);
    rejects([&] { (void)parse_rx2(uncovered.b); }, "material entries must cover every record");
    Buf baddecl{arena};
    baddecl.u16(0x288, 9);
    rejects([&] { (void)parse_rx2(baddecl.b); }, "declaration longer than its record rejected");
}

// ---------------------------------------------------------------- WorldArchive stream scoping (DLC layout)

// Minimal EB BIG v3 writer (layout as big_archive.cpp reads it) with 64-byte name/directory records.
struct BigItem { std::string dir, name; Bytes data; };
Bytes make_big(const std::vector<BigItem>& items) {
    const std::uint32_t count = static_cast<std::uint32_t>(items.size()), shift = 4, rec = 64;
    std::vector<std::string> dirs;
    std::vector<std::uint32_t> dir_index;
    for (const BigItem& it : items) {
        std::size_t k = 0;
        while (k < dirs.size() && dirs[k] != it.dir) ++k;
        if (k == dirs.size()) dirs.push_back(it.dir);
        dir_index.push_back(static_cast<std::uint32_t>(k));
    }
    auto a16 = [](std::uint32_t v) { return (v + 15) / 16 * 16; };
    const std::uint32_t comp_start = 48 + a16(count * 16), index_size = comp_start + a16(count);
    const std::uint32_t names_size = a16(count * rec) + static_cast<std::uint32_t>(dirs.size()) * rec;
    Buf b;
    b.u16(0, 0x4542); b.u16(2, 3); b.u32(4, count); b.u8(10, shift);
    b.u32(12, index_size); b.u32(16, names_size); b.u8(20, rec); b.u8(21, rec);
    std::uint32_t pos = a16(index_size + names_size);
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto size = static_cast<std::uint32_t>(items[i].data.size());
        b.u32(48 + 16 * i, pos >> shift); b.u32(52 + 16 * i, size); b.u32(56 + 16 * i, size);
        b.u8(comp_start + i, 0);
        b.u16(index_size + rec * i, dir_index[i]);
        b.str(index_size + rec * i + 2, items[i].name);
        b.bytes(pos, items[i].data);
        pos = a16(pos + size);
    }
    for (std::size_t k = 0; k < dirs.size(); ++k) b.str(index_size + a16(count * rec) + rec * k, dirs[k]);
    return b.b;
}
Bytes one_asset_atoc(std::uint32_t table_id, std::uint64_t id) {
    Buf t;
    t.str(0, "ATOC"); t.u32(4, 3); t.u32(12, table_id); t.u32(16, 1);
    t.u64(24, id); t.u32(24 + 12, 10); t.u32(24 + 36, kAtocTexture);
    t.fit(24 + 64);
    return t.b;
}
Bytes one_asset_cell(std::uint32_t table_id, std::uint64_t id, const std::string& payload10) {
    Buf c;
    c.str(0, "SFIL"); c.u32(4, 3); c.u32(12, table_id); c.u32(16, 128);
    c.u64(128, id); c.u32(136, 10); c.u32(140, 128); c.u32(144, 256);
    c.bytes(256, Bytes(payload10.begin(), payload10.end()));
    c.fit(384);
    return c.b;
}

void world_scope_tests() {
    const std::string stream = "data/content/world/stream/";
    // Two worlds with colliding cell names plus two mission streams with the same bare cSim name, as in
    // the DLC play_00000000.big / creator_00000000.big archives.
    const std::vector<BigItem> items{
        {"data/content/missions/m1", "cSim_Global.xsf", one_asset_cell(0x77, 0x7777, "missionone")},
        {stream + "DIST_A", "DIST_A_Pres.xst", one_asset_atoc(0xA, 0x1111)},
        {stream + "DIST_A", "cPres_0_0_high.xsf", one_asset_cell(0xA, 0x1111, "AAAAAAAAAA")},
        {stream + "Dist_B", "Dist_B_Pres.xst", one_asset_atoc(0xB, 0x2222)},
        {stream + "Dist_B", "cPres_0_0_high.xsf", one_asset_cell(0xB, 0x2222, "BBBBBBBBBB")},
        {stream + "Dist_B/nested", "cPres_9_9_high.xsf", one_asset_cell(0xB, 0x2222, "nestednest")},
        {"data/content/missions/m2", "cSim_Global.xsf", one_asset_cell(0x78, 0x7878, "missiontwo")},
    };
    const auto root = std::filesystem::temp_directory_path() / ("skate3_rx2_world_test_" + std::to_string(SKATE3_RX2_GETPID()));
    std::filesystem::create_directories(root / "content");
    const auto archive = root / "content" / "worldDIST_A.big";
    {
        const Bytes big = make_big(items);
        std::ofstream out(archive, std::ios::binary);
        out.write(reinterpret_cast<const char*>(big.data()), static_cast<std::streamsize>(big.size()));
    }
    struct Cleanup { std::filesystem::path p; ~Cleanup() { std::error_code ec; std::filesystem::remove_all(p, ec); } } cleanup{root};
    auto text = [](const std::vector<std::uint8_t>& d) { return std::string(d.begin(), d.end()); };

    WorldArchive a(WorldStreamLocation{archive, "DIST_A"});
    require(a.district() == "DIST_A" && a.stream_directory() == stream + "DIST_A", "scoped world: stream name expands to the stream directory");
    require(a.cells("Pres") == std::vector<std::string>{"cPres_0_0_high"} && a.cells("Sim").empty(), "scoped world: only its own cells");
    require(a.table("Pres").table_id == 0xA && a.table("Pres").records.size() == 1, "scoped world: its own .xst by full path");
    const auto cell_a = a.load_cell("cPres_0_0_high");
    require(cell_a.size() == 1 && text(cell_a[0].data) == "AAAAAAAAAA", "scoped world: colliding cell name resolved by full path");
    std::vector<std::uint64_t> visited;
    const auto st = a.for_each_asset("Pres", 0, [&](const StreamAsset& s) { visited.push_back(s.asset_id); });
    require(st.cells == 1 && visited == std::vector<std::uint64_t>{0x1111}, "scoped world: for_each_asset stays in the stream");

    WorldArchive b(WorldStreamLocation{archive, "DATA\\content\\world\\stream\\dist_b\\"});
    require(b.district() == "Dist_B", "scoped world: district takes the archive's spelling");
    require(b.cells("Pres") == std::vector<std::string>{"cPres_0_0_high"}, "scoped world: nested directories excluded");
    const auto cell_b = b.load_cell("cPres_0_0_high");
    require(cell_b.size() == 1 && text(cell_b[0].data) == "BBBBBBBBBB", "scoped world: second world's cell");
    rejects([&] { WorldArchive c(WorldStreamLocation{archive, "DIST_C"}); }, "scoped world: missing stream directory rejected");

    // Legacy mode keeps its archive-wide view; an ambiguous bare cell name is now an error, not a crash.
    WorldArchive legacy(root, "A");
    require(legacy.stream_directory().empty() && legacy.cells("Pres").size() == 3 && legacy.cells("Sim").size() == 2,
            "legacy world: every cell in the archive");
    require(legacy.table("Pres").table_id == 0xA, "legacy world: unique .xst by bare name");
    rejects([&] { (void)legacy.for_each_asset("Sim", 0, [](const StreamAsset&) {}); }, "legacy world: ambiguous cell name throws");
}

// ---------------------------------------------------------------- real data (optional)

void real_data_tests() {
#ifdef SKATE3_GAME_DATA_DIR
    const std::filesystem::path data = SKATE3_GAME_DATA_DIR;
#else
    const std::filesystem::path data;
#endif
    std::error_code ec;
    if (data.empty() || !std::filesystem::is_regular_file(data / "content" / "worldDIST_University.big", ec)) {
        std::cout << "SKIP real RX2 world checks (SKATE3_GAME_DATA_DIR not set or no worldDIST_University.big)\n";
        return;
    }
    WorldArchive w(data, "University");
    require(w.cells("Pres").size() == 232 && w.cells("Sim").size() == 231 && w.cells("Tex").size() == 172, "University cell counts");
    require(w.table("Pres").records.size() == 2665 && w.table("Tex").records.size() == 689, "University ATOC record counts");
    std::size_t meshes = 0, warnings = 0, unbound = 0, decal_floats = 0, env_default = 0, env_default_decl_ok = 0;
    std::uint64_t triangles = 0;
    std::set<std::string> attribs, decls;
    w.for_each_asset("Pres", kAtocModel, [&](const StreamAsset& asset) {
        const Rx2Arena a = parse_rx2(asset.data, asset.cell);
        warnings += a.warnings.size();
        for (const auto& mat : a.materials)
            if (const auto* p = mat.param("embeddedDecal"); p && p->value_f) ++decal_floats;
        for (const auto& m : a.meshes) {
            ++meshes;
            triangles += m.triangle_count();
            if (!m.material_index) { ++unbound; continue; }
            attribs.insert(m.attributor_material);
            const auto& d = a.declarations[m.declaration_index];
            decls.insert(d.key());
            if (m.attributor_material == "environment.default") {
                ++env_default;
                if (d.key() == "s0+0:FLOAT3:POSITION0 s0+12:FLOAT16_2:TEXCOORD0 s0+16:SHORT4N:TEXCOORD1 s0+24:HEND3N:TANGENT0 /28")
                    ++env_default_decl_ok;
            }
        }
    });
    require(meshes == 8546, "University mesh count (= .skate material count)");
    require(triangles == 1645617, "University triangle count (= .skate)");
    require(unbound == 0 && warnings == 0, "every mesh bound to a material, no arena warnings");
    require(attribs.size() == 22, "22 distinct AttribulatorMaterialNames");
    require(decls.size() == 7, "7 distinct vertex declarations");
    require(env_default == 1208 && env_default_decl_ok == env_default, "environment.default declaration");
    require(decal_floats == 1640, "embeddedDecal decoded as float on every record");
}

} // namespace

unsigned run_rx2_tests() {
    checks = 0;
    stream_tests();
    rx2_synthetic_tests();
    world_scope_tests();
    real_data_tests();
    return checks;
}
