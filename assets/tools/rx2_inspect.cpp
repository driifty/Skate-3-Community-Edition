// SPDX-License-Identifier: GPL-3.0-only
// skate3_rx2_inspect: read-only inventory of an original Skate 3 district's world RX2 data
// (worldDIST_<Name>.big -> stream cells -> RX2). Prints metadata only, never game bytes.
//
//   skate3_rx2_inspect <data dir> <District>                 cells, assets, mesh/material totals
//       [--cell NAME]         per-arena listing of one cell (e.g. cPres_-350_-1050_high)
//       [--decls]             distinct vertex declarations across the district (with counts)
//       [--params]            material parameter names, type words and value statistics
//       [--shader VSNAME --material ATTRIB]
//                             map the declarations used by meshes of material ATTRIB onto the
//                             VS vertex-fetch slots (needs <data dir>/big/shaders_final.big)
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/rx2_world.hpp"
#include "skate3/assets/xenos_shader.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace skate3::assets;

namespace {

struct DeclStats {
    Rx2VertexDeclaration decl;
    std::size_t meshes{}, arenas{};
    std::map<std::string, std::size_t> by_material;
};

struct ParamStats {
    std::size_t count{}, mesh_count{};
    std::map<std::uint32_t, std::size_t> type_words;
    std::map<float, std::size_t> floats;
    std::size_t references{}, strings{}, empty{};
};

struct District {
    std::size_t model_arenas{}, meshes{}, materials{}, referenced_materials{}, shared_material_meshes{}, unbound{}, warnings{};
    std::uint64_t triangles{}, vertices{}, indices{};
    std::map<std::string, DeclStats> decls;
    std::map<std::string, std::size_t> attrib_meshes, attrib_materials;
    std::map<std::string, ParamStats> params;
    std::map<std::uint32_t, std::size_t> primitive_types, range_counts, ib_common, vb_endian, decl_word2;
    std::size_t mask_mismatch{}, stride_mismatch{}, multi_stream{}, element_overflow{}, guid_checked{}, guid_mismatch{};
    std::map<std::string, std::size_t> warning_kinds;
    std::size_t textures{};
    std::map<std::uint32_t, std::size_t> texture_formats;
    std::size_t cube_textures{};
};

std::string warning_kind(const std::string& w) {
    const auto colon = w.find(": ");
    return colon == std::string::npos ? w : w.substr(colon + 2);
}

void accumulate(District& d, const Rx2Arena& a) {
    if (a.header.arena_type == kAtocModel || !a.meshes.empty()) ++d.model_arenas;
    d.materials += a.materials.size();
    d.warnings += a.warnings.size();
    for (const auto& w : a.warnings) ++d.warning_kinds[warning_kind(w)];
    std::set<std::string> arena_decls;
    std::set<std::uint32_t> referenced;
    for (const auto& m : a.meshes) {
        if (m.material_index) {
            if (!referenced.insert(*m.material_index).second) ++d.shared_material_meshes;
            for (const auto& p : a.materials[*m.material_index].params) ++d.params[p.name].mesh_count;
        }
        ++d.meshes;
        d.triangles += m.triangle_count();
        d.vertices += m.vertices.count;
        d.indices += m.indices.count;
        for (const auto& rg : m.ranges) ++d.primitive_types[rg.primitive_type];
        ++d.range_counts[static_cast<std::uint32_t>(m.ranges.size())];
        ++d.ib_common[m.indices.common];
        ++d.vb_endian[m.vertices.endian()];
        if (!m.material_index) ++d.unbound;
        if (m.material_import_guid && m.material_index) {
            ++d.guid_checked;
            if (*m.material_import_guid != a.materials[*m.material_index].guid) ++d.guid_mismatch;
        }
        const std::string attrib = m.material_index ? m.attributor_material : std::string("<unbound>");
        ++d.attrib_meshes[attrib];
        const auto& decl = a.declarations[m.declaration_index];
        const std::string key = decl.key();
        auto& ds = d.decls[key];
        if (ds.meshes == 0) ds.decl = decl;
        ++ds.meshes;
        ++ds.by_material[attrib];
        if (arena_decls.insert(key).second) ++ds.arenas;
    }
    d.referenced_materials += referenced.size();
    for (const auto& decl : a.declarations) {
        std::uint32_t mask = 0;
        bool multi = false, overflow = false, stride_bad = false;
        for (const auto& e : decl.elements) {
            if (e.rw_element_type < 32) mask |= 1u << e.rw_element_type;
            if (e.stream != 0) multi = true;
            if (e.stride != decl.stride()) stride_bad = true;
            if (e.byte_size() && e.offset + e.byte_size() > e.stride) overflow = true;
        }
        if (mask != decl.element_mask) ++d.mask_mismatch;
        if (multi) ++d.multi_stream;
        if (overflow) ++d.element_overflow;
        if (stride_bad) ++d.stride_mismatch;
        ++d.decl_word2[decl.word2_low];
    }
    for (const auto& mat : a.materials) {
        ++d.attrib_materials[mat.attributor_material];
        for (const auto& p : mat.params) {
            auto& ps = d.params[p.name];
            ++ps.count;
            ++ps.type_words[p.type_word];
            if (p.value_f) ++ps.floats[*p.value_f];
            if (p.reference && *p.reference) ++ps.references;
            else if (!p.string_value.empty()) ++ps.strings;
            else if (!p.value_f) ++ps.empty;
        }
    }
    for (const auto& t : a.textures) {
        ++d.textures;
        ++d.texture_formats[t.format];
        if (t.dimension == 3) ++d.cube_textures;
    }
}

void print_decl(const Rx2VertexDeclaration& decl, const char* indent) {
    std::printf("%sstride %u, %zu elements, element mask 0x%08X, word2_low %u\n", indent, decl.stride(), decl.elements.size(),
                decl.element_mask, decl.word2_low);
    for (const auto& e : decl.elements)
        std::printf("%s  stream %u offset %2u  %-10s 0x%08X (%s, endian %u, %s, %s)  method %u  %s%u  rw_type 0x%02X word3 %u\n",
                    indent, e.stream, e.offset, d3d_decltype_name(e.format).c_str(), e.format,
                    xenos_vertex_format_name(e.gpu_format()).c_str(), e.endian(), e.is_signed() ? "signed" : "unsigned",
                    e.is_integer() ? "integer" : "normalised", e.method, d3d_declusage_name(e.usage).c_str(), e.usage_index,
                    e.rw_element_type, e.rw_word3);
}

void print_summary(const District& d, const DistrictLoadStats& st, double seconds) {
    std::printf("\nPres stream: %zu cells, %zu slots, %zu unique assets, %zu duplicate slots, %zu conflicting copies, "
                "%.1f MB decoded (models+textures), %.1f s\n",
                st.cells, st.slots, st.unique_assets, st.duplicate_slots, st.conflicting_copies, double(st.decoded_bytes) / 1e6, seconds);
    std::printf("model arenas %zu  meshes %zu  materials %zu (referenced by meshes %zu, meshes reusing a material %zu)  "
                "unbound meshes %zu  arena warnings %zu\n",
                d.model_arenas, d.meshes, d.materials, d.referenced_materials, d.shared_material_meshes, d.unbound, d.warnings);
    for (const auto& [k, n] : d.warning_kinds) std::printf("  warning x%zu: %s\n", n, k.c_str());
    std::printf("triangles %llu  vertices %llu  indices %llu\n", static_cast<unsigned long long>(d.triangles),
                static_cast<unsigned long long>(d.vertices), static_cast<unsigned long long>(d.indices));
    std::printf("material import GUID cross-check: %zu checked, %zu mismatched\n", d.guid_checked, d.guid_mismatch);
    std::printf("primitive types (per range):");
    for (const auto& [k, n] : d.primitive_types) std::printf(" %u x%zu", k, n);
    std::printf("\nranges per mesh:");
    for (const auto& [k, n] : d.range_counts) std::printf(" %u x%zu", k, n);
    std::printf("\nindex buffer Common words:");
    for (const auto& [k, n] : d.ib_common) std::printf(" 0x%08X x%zu", k, n);
    std::printf("\nvertex fetch endian:");
    for (const auto& [k, n] : d.vb_endian) std::printf(" %u x%zu", k, n);
    std::printf("\ndeclaration invariants: mask mismatches %zu, per-element stride mismatches %zu, non-zero streams %zu, "
                "elements past stride %zu; word2_low:",
                d.mask_mismatch, d.stride_mismatch, d.multi_stream, d.element_overflow);
    for (const auto& [k, n] : d.decl_word2) std::printf(" %u x%zu", k, n);
    std::printf("\ndistinct vertex declarations: %zu\n", d.decls.size());
    std::printf("textures (Pres+Tex metadata): %zu, cube %zu, formats:", d.textures, d.cube_textures);
    for (const auto& [k, n] : d.texture_formats) std::printf(" 0x%02X x%zu", k, n);
    std::printf("\nAttribulatorMaterialName: %zu distinct (meshes / materials)\n", d.attrib_meshes.size());
    for (const auto& [k, n] : d.attrib_meshes) {
        const auto it = d.attrib_materials.find(k);
        std::printf("  %-40s %6zu / %6zu\n", k.c_str(), n, it == d.attrib_materials.end() ? 0 : it->second);
    }
}

void print_decls(const District& d) {
    std::vector<const std::pair<const std::string, DeclStats>*> v;
    for (const auto& kv : d.decls) v.push_back(&kv);
    std::sort(v.begin(), v.end(), [](auto* a, auto* b) { return a->second.meshes > b->second.meshes; });
    std::printf("\n== %zu distinct vertex declarations (by meshes) ==\n", v.size());
    int i = 0;
    for (const auto* kv : v) {
        std::printf("\n[D%d] %zu meshes in %zu arenas\n", i++, kv->second.meshes, kv->second.arenas);
        print_decl(kv->second.decl, "  ");
        std::printf("  used by:");
        for (const auto& [m, n] : kv->second.by_material) std::printf(" %s x%zu;", m.c_str(), n);
        std::printf("\n");
    }
}

void print_params(const District& d) {
    std::printf("\n== material parameters (%zu distinct names) ==\n", d.params.size());
    for (const auto& [name, ps] : d.params) {
        std::printf("%-26s records %-5zu meshes %-5zu types:", name.c_str(), ps.count, ps.mesh_count);
        for (const auto& [t, n] : ps.type_words) std::printf(" 0x%X x%zu", t, n);
        if (!ps.floats.empty()) {
            std::printf("  floats:");
            int shown = 0;
            for (const auto& [f, n] : ps.floats) {
                if (shown++ == 8) { std::printf(" ... (%zu distinct)", ps.floats.size()); break; }
                std::printf(" %g x%zu", f, n);
            }
        }
        if (ps.references) std::printf("  ids %zu", ps.references);
        if (ps.strings) std::printf("  strings %zu", ps.strings);
        if (ps.empty) std::printf("  EMPTY %zu", ps.empty);
        std::printf("\n");
    }
    for (const char* n : {"embeddedDecal", "exposure", "gamePlayDesignate"}) {
        const auto it = d.params.find(n);
        if (it == d.params.end()) { std::printf("previously lost '%s': not present\n", n); continue; }
        std::size_t numeric = 0;
        for (const auto& [f, c] : it->second.floats) numeric += c;
        std::printf("previously lost '%s': %zu records, %zu decoded as numbers\n", n, it->second.count, numeric);
    }
}

void print_cell(WorldArchive& w, const std::string& cell) {
    const auto assets = w.load_cell(cell);
    std::printf("cell %s: %zu assets\n", cell.c_str(), assets.size());
    for (const auto& a : assets) {
        std::printf("  asset 0x%016llX type 0x%X size %zu (cpu %u)", static_cast<unsigned long long>(a.asset_id), a.asset_type,
                    a.data.size(), a.cpu_size);
        if (a.asset_type != kAtocModel && a.asset_type != kAtocTexture) { std::printf("\n"); continue; }
        const Rx2Arena r = parse_rx2(a.data, cell);
        std::printf("  dict %zu subrefs %zu refs %zu decls %zu materials %zu meshes %zu textures %zu warnings %zu\n",
                    r.dictionary.size(), r.subrefs.size(), r.references.size(), r.declarations.size(), r.materials.size(),
                    r.meshes.size(), r.textures.size(), r.warnings.size());
        for (const auto& m : r.meshes)
            std::printf("    mesh dict %u: %s  decl D(dict %u) stride %u  vb %u verts @0x%llX  ib %u idx%s @0x%llX  ranges %zu tris %u  handle 0x%08X\n",
                        m.descriptor_dict_index, m.attributor_material.c_str(), m.declaration_dict, m.vertices.stride, m.vertices.count,
                        static_cast<unsigned long long>(m.vertices.data_offset), m.indices.count, m.indices.is32 ? "(32)" : "",
                        static_cast<unsigned long long>(m.indices.data_offset), m.ranges.size(), m.triangle_count(), m.material_handle);
        for (const auto& t : r.textures)
            std::printf("    texture %s %ux%u fmt 0x%02X endian %u dim %u data %u bytes\n", t.name.c_str(), t.width, t.height, t.format,
                        t.endian, t.dimension, t.data_size);
        for (const auto& wv : r.warnings) std::printf("    warning: %s\n", wv.c_str());
    }
}

// VS input words (SHADER_RECOVERY.md 1.2, PARTIAL): low 12 bits = vfetch slot, bits 12..15 =
// D3DDECLUSAGE, bits 16..19 = usage index (INFERRED from the four baseenvironment words).
void print_shader_mapping(const std::filesystem::path& data, const std::string& vs, const std::string& material, const District& d) {
    const BigArchive big(data / "big" / "shaders_final.big");
    std::optional<XenosShader> shader;
    for (const BigEntry& e : big.entries()) {
        XenosShader s = parse_xenos_shader(big.read(e));
        if (s.name == vs) { shader = std::move(s); break; }
    }
    if (!shader) { std::printf("no shader named %s\n", vs.c_str()); return; }
    std::printf("\n== %s vertex fetches vs declarations of '%s' meshes ==\n", vs.c_str(), material.c_str());
    std::printf("descriptor words:");
    for (auto w : shader->descriptor_words) std::printf(" %08X", w);
    std::printf("\n");
    for (const auto& [key, ds] : d.decls) {
        const auto it = ds.by_material.find(material);
        if (it == ds.by_material.end()) continue;
        std::printf("\ndeclaration used by %zu '%s' meshes:\n", it->second, material.c_str());
        print_decl(ds.decl, "  ");
        for (const auto& f : shader->fetches) {
            if (f.kind != XenosFetchKind::vertex) continue;
            int usage = -1, index = -1;
            for (std::size_t i = 3; i < shader->descriptor_words.size(); ++i) {
                const auto w = shader->descriptor_words[i];
                if ((w & 0xFFFu) == f.slot && w > 0xFFFu && w < 0x01000000u) { usage = int((w >> 12) & 0xF); index = int((w >> 16) & 0xF); break; }
            }
            const XenosVertexElement* el = nullptr;
            for (const auto& e : ds.decl.elements)
                if (int(e.usage) == usage && int(e.usage_index) == index) el = &e;
            std::printf("  slot %u dst r%u words %08X %08X %08X  input %s%d -> ", f.slot, f.dst_register, f.words[0], f.words[1], f.words[2],
                        usage >= 0 ? d3d_declusage_name(std::uint8_t(usage)).c_str() : "?", index);
            if (!el) { std::printf("NO ELEMENT\n"); continue; }
            std::printf("offset %u B (%u dwords) stride %u B (%u dwords) format %u (%s) signed %d integer %d\n", el->offset, el->offset / 4u,
                        el->stride, el->stride / 4u, el->gpu_format(), xenos_vertex_format_name(el->gpu_format()).c_str(), el->is_signed(),
                        el->is_integer());
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    // DLC worlds: --archive DLC.big --stream DIR instead of <data dir> <District> (see WorldStreamLocation).
    const bool scoped = argc >= 2 && std::string(argv[1]) == "--archive";
    if (argc < 3 || (scoped && (argc < 5 || std::string(argv[3]) != "--stream"))) {
        std::puts("Usage: skate3_rx2_inspect <data dir> <District> [--cell NAME] [--decls] [--params] "
                  "[--shader VSNAME --material ATTRIB]\n"
                  "       skate3_rx2_inspect --archive DLC.big --stream DIST_AGPark [--cell NAME] [--decls] [--params]");
        return 2;
    }
    try {
        const std::filesystem::path data = scoped ? std::filesystem::path() : std::filesystem::path(argv[1]);
        std::string cell, shader, material;
        bool decls = false, params = false;
        for (int i = scoped ? 5 : 3; i < argc; ++i) {
            const std::string a = argv[i];
            if (a == "--cell" && i + 1 < argc) cell = argv[++i];
            else if (a == "--decls") decls = true;
            else if (a == "--params") params = true;
            else if (a == "--shader" && i + 1 < argc && !scoped) shader = argv[++i];
            else if (a == "--material" && i + 1 < argc) material = argv[++i];
            else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
        }
        std::unique_ptr<WorldArchive> world = scoped ? std::make_unique<WorldArchive>(WorldStreamLocation{argv[2], argv[4]})
                                                     : std::make_unique<WorldArchive>(data, argv[2]);
        WorldArchive& w = *world;
        std::printf("%s (%s)\n", w.district().c_str(), w.big_path().string().c_str());
        for (const char* s : {"Pres", "Sim", "Tex"}) {
            const auto& t = w.table(s);
            std::map<std::uint32_t, std::size_t> types;
            for (const auto& r : t.records) ++types[r.asset_type];
            std::printf("  %-4s: %3zu cells, ATOC %zu records:", s, w.cells(s).size(), t.records.size());
            for (const auto& [k, n] : types) std::printf(" type 0x%X x%zu", k, n);
            std::printf("\n");
        }
        if (!cell.empty()) { print_cell(w, cell); return 0; }

        District d;
        const auto t0 = std::chrono::steady_clock::now();
        auto visit = [&](const StreamAsset& a) {
            if (a.asset_type != kAtocModel && a.asset_type != kAtocTexture) return;
            const Rx2Arena r = parse_rx2(a.data, a.cell);
            accumulate(d, r);
        };
        const DistrictLoadStats st = w.for_each_asset("Pres", 0, visit);
        DistrictLoadStats tex = w.for_each_asset("Tex", kAtocTexture, visit);
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        print_summary(d, st, secs);
        std::printf("Tex stream: %zu cells, %zu unique assets, %zu duplicate slots, %zu conflicting copies\n", tex.cells, tex.unique_assets,
                    tex.duplicate_slots, tex.conflicting_copies);
        if (decls) print_decls(d);
        if (params) print_params(d);
        if (!shader.empty()) print_shader_mapping(data, shader, material.empty() ? "environment.default" : material, d);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
