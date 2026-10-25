// skate3_shader_inspect: inventory of the original shaders in shaders_final.big.
// Read-only; prints names, registers and statistics, never shader bytes.
//
//   skate3_shader_inspect <data dir>                    summary + structural checks
//   skate3_shader_inspect <data dir> --shader NAME      constants / fetches of one program
//   skate3_shader_inspect <data dir> --materials map.skate
//        join each Attribulator material in a map with its effect's programs and
//        report where every shader constant would come from (binding by name)
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/skate_map.hpp"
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
const char* set_name(XenosRegisterSet s) {
    switch (s) {
    case XenosRegisterSet::boolean: return "b";
    case XenosRegisterSet::int4: return "i";
    case XenosRegisterSet::float4: return "c";
    case XenosRegisterSet::sampler: return "s";
    }
    return "?";
}

void print_shader(const XenosShader& s) {
    std::printf("%s  %s  target=%s ucode=%zu dwords execs=%zu fetches=%zu literals=%zu program_cntl=0x%08x%s\n",
                s.name.c_str(), s.stage == XenosShaderStage::pixel ? "PS" : "VS", s.ctab_target.c_str(), s.microcode.size(),
                s.execs.size(), s.fetches.size(), s.literals.size(), s.descriptor_words.size() > 2 ? s.descriptor_words[2] : 0u,
                s.has_placeholder_vertex_fetches() ? "  [vertex fetches are placeholders: patch from vertex declaration]" : "");
    for (const auto& c : s.constants)
        std::printf("  %-28s %s%u%s\n", c.name.c_str(), set_name(c.set), c.index,
                    c.count > 1 ? ("[" + std::to_string(c.count) + "]").c_str() : "");
    for (const auto& l : s.literals) std::printf("  literal block @%u x%zu floats\n", l.first_register, l.values.size());
    for (const auto& f : s.fetches)
        std::printf("  fetch slot %u %s const %u dst r%u\n", f.slot,
                    f.kind == XenosFetchKind::vertex ? "vertex" : f.kind == XenosFetchKind::texture ? "texture" : "other",
                    f.fetch_constant, f.dst_register);
}

struct Library {
    std::map<std::string, XenosShader> by_name; // untruncated name from the debug path
    std::size_t vertex{}, pixel{}, placeholders{}, sampler_mismatch{};
};

Library load_library(const std::filesystem::path& data) {
    const BigArchive big(data / "big" / "shaders_final.big");
    Library lib;
    for (const BigEntry& e : big.entries()) {
        XenosShader s = parse_xenos_shader(big.read(e));
        (s.stage == XenosShaderStage::vertex ? lib.vertex : lib.pixel)++;
        if (s.has_placeholder_vertex_fetches()) ++lib.placeholders;
        // Research claim: every texture fetch constant index is a CTAB sampler register.
        std::set<std::uint32_t> samplers;
        for (const auto& c : s.constants)
            if (c.set == XenosRegisterSet::sampler)
                for (std::uint32_t i = 0; i < std::max<std::uint32_t>(1, c.count); ++i) samplers.insert(c.index + i);
        for (const auto& f : s.fetches)
            if (f.kind == XenosFetchKind::texture && !samplers.contains(f.fetch_constant)) { ++lib.sampler_mismatch; break; }
        const std::string name = s.name;
        lib.by_name.emplace(name, std::move(s));
    }
    return lib;
}

// Where a constant would be fed from, by naming convention (SHADER_RECOVERY.md 1.3).
std::string binding_source(const XenosConstant& c, const RetailMaterial* retail, const AttribMaterial& attrib) {
    const std::string& n = c.name;
    if (n == "m_params") return "attrib m_params (" + std::to_string(attrib.m_params.size()) + " rows)";
    if (n.starts_with("i_")) {
        const std::string key = n.substr(2);
        if (c.set == XenosRegisterSet::sampler) {
            const bool bound = retail && retail->binding(key);
            return bound ? "material texture role '" + key + "'" : "MISSING texture role '" + key + "'";
        }
        if (retail && retail->parameter(key)) {
            const auto& v = retail->parameter(key)->values;
            return "material param '" + key + "' = " + (v.empty() ? std::string("<empty>") : v.front());
        }
        return "MISSING material param '" + key + "' (attrib default / RX2 float record?)";
    }
    if (n.starts_with("g_")) return "frame/global constant (needs TU3 RE or recomp capture)";
    if (n.starts_with("CSM_") || n.starts_with("shadow"))
        return "shadow-map frame resource (cascaded shadow pass; needs TU3 RE or recomp capture)";
    return "unknown source";
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::puts("Usage: skate3_shader_inspect <data dir> [--shader NAME | --materials map.skate]");
        return 2;
    }
    try {
        const std::filesystem::path data = argv[1];
        const auto start = std::chrono::steady_clock::now();
        const Library lib = load_library(data);
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
        const std::string mode = argc >= 4 ? argv[2] : "";

        if (mode == "--shader") {
            const auto it = lib.by_name.find(argv[3]);
            if (it == lib.by_name.end()) { std::fprintf(stderr, "no shader named %s\n", argv[3]); return 1; }
            print_shader(it->second);
            return 0;
        }
        if (mode == "--materials") {
            const AttribDatabase db = load_attrib_database(data / "big" / "db.big");
            SkateLoadOptions options;
            options.decode_textures = false;
            const SkateMap map = load_skate_map(argv[3], options);
            std::map<std::string, const RetailMaterial*> shaders; // one representative material per Attribulator name
            for (const auto& m : map.materials)
                if (m.retail) shaders.emplace(m.retail->shader, &*m.retail);
            for (const auto& [name, retail] : shaders) {
                const auto attrib = resolve_material(db, name);
                if (!attrib) { std::printf("\n%s: NOT FOUND in Attribulator\n", name.c_str()); continue; }
                const std::string effect = attrib->effect.value_or("");
                std::printf("\n%s -> effect '%s' pass '%s' (bucket %d) m_params=%zu samplers=%zu\n", name.c_str(),
                            effect.c_str(), attrib->pass_name.c_str(), attrib->pass_guid.value_or(-1),
                            attrib->m_params.size(), attrib->samplers.size());
                if (effect.empty()) { std::printf("  (no effect)\n"); continue; }
                for (const char* stage : {"VS", "PS"}) {
                    const auto it = lib.by_name.find(effect + "_default" + stage);
                    if (it == lib.by_name.end()) { std::printf("  %s: no %s_default%s program\n", stage, effect.c_str(), stage); continue; }
                    std::printf("  %s %s\n", stage, it->first.c_str());
                    for (const auto& c : it->second.constants)
                        std::printf("    %-28s %s%-3u <- %s\n", c.name.c_str(), set_name(c.set), c.index,
                                    binding_source(c, retail, *attrib).c_str());
                }
            }
            return 0;
        }

        std::printf("shaders_final.big: %zu programs (%zu VS, %zu PS) parsed in %lld ms\n", lib.by_name.size(), lib.vertex,
                    lib.pixel, static_cast<long long>(ms));
        std::printf("vertex shaders with placeholder vertex fetches: %zu / %zu\n", lib.placeholders, lib.vertex);
        std::printf("programs whose texture fetches use a non-CTAB sampler register: %zu\n", lib.sampler_mismatch);
        std::map<std::string, std::size_t> techniques;
        for (const auto& [name, s] : lib.by_name) {
            const auto u = name.find_last_of('_');
            techniques[u == std::string::npos ? name : name.substr(u + 1)]++;
        }
        std::printf("technique suffixes:");
        for (const auto& [t, n] : techniques) std::printf(" %s(%zu)", t.c_str(), n);
        std::printf("\n");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ERROR: %s\n", e.what());
        return 1;
    }
}
