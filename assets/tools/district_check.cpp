// SPDX-License-Identifier: GPL-3.0-only
// skate3_district_check: compares a converted district package (.skate) with the retail world stream it came from (the native
// district loader's verifier). Prints statistics only, never game bytes.
//
//   skate3_district_check <data dir> <District> MAP.skate [--dump N]   N materials: package fields next to the raw RX2 elements
#include "skate3/assets/rx2_world.hpp"
#include "skate3/assets/skate1_world.hpp"
#include "skate3/assets/skate2_world.hpp"
#include <memory>
#include <stdlib.h>
#include "skate3/io/long_path.hpp"
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/skate1_challenges.hpp"
#include "skate3/assets/skate_map.hpp"
#include "skate3/assets/world_district.hpp"
#include "skate3/assets/world_frames.hpp"
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/cas_sources.hpp"
#include "skate3/assets/cas_originals.hpp"
#include "skate3/assets/park_models.hpp"
#include "skate3/assets/object_dropper.hpp"
#include "skate3/assets/world_list.hpp"
#include <fstream>
#include <sstream>
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/skater_model.hpp"
#include <optional>
#include <chrono>
#include <filesystem>

#include <bit>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <exception>
#include <map>
#include <set>
#include <cctype>
#include <string>
#include <unordered_map>
#include <vector>

using namespace skate3::assets;

namespace {
[[maybe_unused]] std::uint32_t be32(const std::vector<std::uint8_t>& b, std::size_t p) {
    return std::uint32_t(b[p]) << 24 | std::uint32_t(b[p + 1]) << 16 | std::uint32_t(b[p + 2]) << 8 | b[p + 3];
}
std::uint16_t be16(const std::vector<std::uint8_t>& b, std::size_t p) { return static_cast<std::uint16_t>(b[p] << 8 | b[p + 1]); }
std::string lower_ascii(std::string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}
} // namespace

// --native: the district read from the retail stream (world_district.hpp) against the converted package, field by field.
int compare_native(const char* data_dir, const char* district_name, const SkateMap& pkg) {
    WorldArchive world(data_dir, district_name);
    DistrictLoadOptions o;
    const District d = load_district(world, o);
    const SkateMap& nat = d.map;
    std::printf("NATIVE %s: materials %zu vertices %zu indices %zu textures %zu rails %zu collision meshes %zu; read %.0f ms decode %.0f ms assemble %.0f ms total %.0f ms, %.1f MB read, notes %zu\n",
                nat.name.c_str(), nat.materials.size(), nat.geometry.vertices.size(), nat.geometry.indices.size(), nat.textures.size(), nat.rails.size(),
                d.stats.collision_meshes, d.stats.read_ms, d.stats.decode_ms, d.stats.assemble_ms, d.stats.total_ms, d.stats.bytes_read / 1048576.0, d.notes.size());
    for (std::size_t i = 0; i < d.notes.size() && i < 10; ++i) std::printf("  note %s\n", d.notes[i].c_str());
    std::printf("PACKAGE: materials %zu vertices %zu indices %zu textures %zu rails %zu\n", pkg.materials.size(), pkg.geometry.vertices.size(),
                pkg.geometry.indices.size(), pkg.textures.size(), pkg.rails.size());
    // materials
    std::map<std::string, std::size_t> mat_diff;
    std::size_t mats = std::min(nat.materials.size(), pkg.materials.size());
    for (std::size_t i = 0; i < mats; ++i) {
        const auto& a = nat.materials[i];
        const auto& b = pkg.materials[i];
        const auto diff = [&](const char* f, bool same) { if (!same && mat_diff[f]++ < 3) std::printf("  material %zu %s differs (%s vs %s)\n", i + 1, f, a.name.c_str(), b.name.c_str()); };
        diff("name", a.name == b.name);
        diff("flags/fric/rest/rough/emis", a.flags == b.flags && a.friction == b.friction && a.restitution == b.restitution && a.roughness == b.roughness && a.emissive == b.emissive);
        diff("colour", a.colour == b.colour);
        diff("textures", a.textures == b.textures);
        diff("indirect", a.indirect_strength == b.indirect_strength);
        diff("alpha", a.alpha_mode == b.alpha_mode && a.alpha_cutoff == b.alpha_cutoff && a.depth_layer == b.depth_layer);
        diff("audio/physics/pattern", a.audio == b.audio && a.physics == b.physics && a.pattern == b.pattern);
        diff("retail present", bool(a.retail) == bool(b.retail));
        if (a.retail && b.retail) {
            diff("retail guid/handle/group", a.retail->guid == b.retail->guid && a.retail->handle == b.retail->handle && a.retail->group == b.retail->group);
            diff("retail shader/family/flags", a.retail->shader == b.retail->shader && a.retail->family == b.retail->family && a.retail->render_flags == b.retail->render_flags);
            bool same = a.retail->bindings.size() == b.retail->bindings.size();
            for (std::size_t k = 0; same && k < a.retail->bindings.size(); ++k) {
                const auto& x = a.retail->bindings[k];
                const auto& y = b.retail->bindings[k];
                same = x.role == y.role && x.texture == y.texture && x.uv_set == y.uv_set && x.clamp_u == y.clamp_u && x.clamp_v == y.clamp_v;
            }
            diff("retail bindings", same);
            same = a.retail->parameters.size() == b.retail->parameters.size();
            for (std::size_t k = 0; same && k < a.retail->parameters.size(); ++k)
                same = a.retail->parameters[k].name == b.retail->parameters[k].name && a.retail->parameters[k].values == b.retail->parameters[k].values;
            diff("retail parameters", same);
            diff("retail provenance", a.retail->provenance_json == b.retail->provenance_json);
            diff("retail bytes", a.retail_definition == b.retail_definition);
        }
    }
    std::printf("materials compared %zu:", mats);
    if (mat_diff.empty()) std::printf(" all fields identical");
    for (const auto& [f, n] : mat_diff) std::printf(" [%s %zu]", f.c_str(), n);
    std::printf("\n");
    // vertices
    std::map<std::string, std::size_t> vd;
    std::map<std::string, std::size_t> by_shader_normal, by_shader_frame;
    std::map<std::string, double> vmax;
    const std::size_t verts = std::min(nat.geometry.vertices.size(), pkg.geometry.vertices.size());
    for (std::size_t i = 0; i < verts; ++i) {
        const auto& a = nat.geometry.vertices[i];
        const auto& b = pkg.geometry.vertices[i];
        const auto f = [&](const char* name, const float* x, const float* y, int n) {
            bool same = true;
            for (int k = 0; k < n; ++k) {
                if (std::bit_cast<std::uint32_t>(x[k]) != std::bit_cast<std::uint32_t>(y[k])) same = false;
                vmax[name] = std::max(vmax[name], double(std::fabs(x[k] - y[k])));
            }
            if (!same && vd[name]++ < 2) std::printf("  vertex %zu %s: %.9g %.9g %.9g vs %.9g %.9g %.9g\n", i, name, x[0], x[1], n > 2 ? x[2] : 0.f, y[0], y[1], n > 2 ? y[2] : 0.f);
        };
        f("position", a.position, b.position, 3);
        f("normal", a.normal, b.normal, 3);
        {
            bool nd = false;
            for (int k = 0; k < 3; ++k) nd = nd || std::bit_cast<std::uint32_t>(a.normal[k]) != std::bit_cast<std::uint32_t>(b.normal[k]);
            const bool td = std::memcmp(a.tangent_frame, b.tangent_frame, 4) != 0;
            const auto& pm = pkg.materials.at(b.material - 1);
            const std::string sh = pm.retail ? pm.retail->shader : std::string("-");
            if (nd) ++by_shader_normal[sh];
            if (td) ++by_shader_frame[sh];
        }
        f("uv", a.uv, b.uv, 2);
        f("lightmap_uv", a.lightmap_uv, b.lightmap_uv, 2);
        f("decal_uv", a.decal_uv, b.decal_uv, 2);
        if (a.material != b.material && vd["material"]++ < 2) std::printf("  vertex %zu material %u vs %u\n", i, a.material, b.material);
        if (std::memcmp(a.tangent_frame, b.tangent_frame, 4) != 0 && vd["tangent_frame"]++ < 4)
            std::printf("  vertex %zu tangent_frame %d %d %d %d vs %d %d %d %d (material %u)\n", i, a.tangent_frame[0], a.tangent_frame[1], a.tangent_frame[2],
                        a.tangent_frame[3], b.tangent_frame[0], b.tangent_frame[1], b.tangent_frame[2], b.tangent_frame[3], b.material);
    }
    std::printf("vertices compared %zu:", verts);
    for (const auto& [n, c] : vd) std::printf(" [%s differ %zu, max %.3g]", n.c_str(), c, vmax[n]);
    if (vd.empty()) std::printf(" all bit-identical");
    std::printf("\n  normal differs by shader:");
    for (const auto& [k, v] : by_shader_normal) std::printf(" %s %zu", k.c_str(), v);
    std::printf("\n  tangent frame differs by shader:");
    for (const auto& [k, v] : by_shader_frame) std::printf(" %s %zu", k.c_str(), v);
    std::printf("\nindices identical: %s\n", nat.geometry.indices == pkg.geometry.indices ? "yes" : "no");
    // textures
    std::size_t tex_name = 0, tex_dims = 0;
    for (std::size_t i = 0; i < std::min(nat.textures.size(), pkg.textures.size()); ++i) {
        tex_name += nat.textures[i].name != pkg.textures[i].name;
        tex_dims += nat.textures[i].width != pkg.textures[i].width || nat.textures[i].height != pkg.textures[i].height;
    }
    std::printf("textures: names differ %zu, sizes differ %zu (the package keeps the larger Tex copy)\n", tex_name, tex_dims);
    // rails
    std::size_t rail_diff = 0;
    for (std::size_t i = 0; i < std::min(nat.rails.size(), pkg.rails.size()); ++i)
        rail_diff += nat.rails[i].name != pkg.rails[i].name || nat.rails[i].native != pkg.rails[i].native || nat.rails[i].closed != pkg.rails[i].closed;
    std::printf("rails: %zu vs %zu, differ %zu\n", nat.rails.size(), pkg.rails.size(), rail_diff);
    // collision
    const auto ext = [](const SkateMap& m, const char* tag) -> const SkateExtension* {
        for (const auto& e : m.extensions) if (std::memcmp(e.tag.data(), tag, 4) == 0) return &e;
        return nullptr;
    };
    const auto* ra = ext(nat, "RWCM");
    const auto* rb = ext(pkg, "RWCM");
    std::printf("RWCM: %zu vs %zu bytes, identical %s\n", ra ? ra->payload.size() : 0, rb ? rb->payload.size() : 0, ra && rb && ra->payload == rb->payload ? "yes" : "no");
    std::printf("header: name %s vs %s\n", nat.name.c_str(), pkg.name.c_str());
    {
        const auto t0 = std::chrono::steady_clock::now();
        const auto db = load_attrib_database(std::filesystem::path(data_dir) / "big" / "db.big");
        const auto start = resolve_district_start(db, data_dir, world.district());
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (start)
            std::printf("start: %s (%s) %.4f %.4f %.4f heading %.5f vs package %.4f %.4f %.4f heading %.5f (%.0f ms with the db)\n", start->locator.c_str(),
                        start->source.c_str(), start->position[0], start->position[1], start->position[2], start->heading, pkg.spawn[0], pkg.spawn[1], pkg.spawn[2],
                        pkg.heading, ms);
        else std::printf("start: unresolved; package %.4f %.4f %.4f heading %.5f\n", pkg.spawn[0], pkg.spawn[1], pkg.spawn[2], pkg.heading);
    }
    return 0;
}

int main(int argc, char** argv) try {
    if (argc >= 5 && std::string_view(argv[1]) == "--skate1-big") {
        // Diagnostic: an entry of one of the disc's BIG archives printed as text (the effects' .fxml in big/render.big: their sampler and
        // rasterizer states): argv[3] = the archive under data/ ("big/render.big"), argv[4] = the entry ("data/render/decalmap.fxml"),
        // or "list" and an optional name filter (argv[5]) to list the entries.
        const auto data = resolve_skate1_data(argv[2]);
        if (!data) { std::fprintf(stderr, "no Skate 1 data in %s\n", argv[2]); return 2; }
        BigArchive big(*data / argv[3]);
        if (std::string_view(argv[4]) == "list") {
            for (const auto& e : big.entries())
                if (argc < 6 || e.path.find(argv[5]) != std::string::npos) std::printf("%s\n", e.path.c_str());
            return 0;
        }
        const auto* entry = big.find(argv[4]);
        if (!entry) { std::fprintf(stderr, "no entry %s\n", argv[4]); return 2; }
        const auto bytes = big.read(*entry);
        std::fwrite(bytes.data(), 1, bytes.size(), stdout);
        return 0;
    }
    if (argc == 3 && std::string_view(argv[1]) == "--skate1-spot-battles") {
        const auto data = resolve_skate1_data(argv[2]);
        if (!data) { std::fprintf(stderr, "no Skate 1 world stream (content/world/stream/BAM.xst) in %s\n", argv[2]); return 2; }
        const auto battles = load_skate1_spot_battles(*data);
        std::printf("Skate 1 Spot Battles: %zu challenge records\n", battles.size());
        for (const auto& battle : battles) {
            std::printf("\n%s (%s)\n", battle.id.c_str(), battle.online ? "online" : "local");
            std::printf("  title key: %s\n", battle.title_key.c_str());
            std::printf("  Party Play location: %s (%s)\n", battle.location_name.empty() ? "<unresolved>" : battle.location_name.c_str(),
                battle.location_key.c_str());
            if (battle.rounds) std::printf("  rounds: %d\n", *battle.rounds);
            if (battle.time_limit) std::printf("  time limit: %g seconds\n", static_cast<double>(*battle.time_limit));
            if (battle.point_requirement) std::printf("  point requirement: %d\n", *battle.point_requirement);
            const auto print_start = [](const char* role, const std::string& name, const std::optional<DistrictStart>& start) {
                std::printf("  %s: %s", role, name.c_str());
                if (start) std::printf(" (%g, %g, %g), heading %g", static_cast<double>(start->position[0]),
                    static_cast<double>(start->position[1]), static_cast<double>(start->position[2]), static_cast<double>(start->heading));
                std::puts(start ? "" : " (no matching world locator)");
            };
            print_start("attempt", battle.attempt_locator, battle.attempt);
            print_start("observer", battle.observer_locator, battle.observer);
            for (const auto& indicator : battle.indicator_locators)
                std::printf("  indicator: %s\n", indicator.c_str());
            const auto print_volumes = [](const char* role, const std::vector<Skate1BattleVolume>& volumes) {
                for (const auto& volume : volumes) {
                    std::printf("  %s: %016llx %s\n", role, static_cast<unsigned long long>(volume.id), volume.name.c_str());
                    if (!volume.shape) {
                        std::puts("    world box unresolved");
                        continue;
                    }
                    const auto& box = *volume.shape;
                    const auto print_vec = [](const std::array<float, 3>& p) {
                        std::printf(" (%g, %g, %g)", static_cast<double>(p[0]), static_cast<double>(p[1]), static_cast<double>(p[2]));
                    };
                    std::printf("    center");
                    print_vec(box.rows[3]);
                    std::printf(", half extents");
                    print_vec(box.half_extent);
                    std::printf(", axes");
                    for (std::size_t i = 0; i < 3; ++i) print_vec(box.rows[i]);
                    std::printf(" [%s]\n", volume.scene_path.c_str());
                }
            };
            print_volumes("scoring boundary", battle.scoring_boundaries);
            print_volumes("trigger boundary", battle.trigger_boundaries);
            print_volumes("spot volume", battle.spot_volumes);
            if (!battle.flythrough.empty()) std::printf("  flythrough scene: %s\n", battle.flythrough.c_str());
            if (!battle.map_outline.empty()) {
                std::printf("  challenge map outline:");
                for (const auto& p : battle.map_outline)
                    std::printf(" (%g, %g)", static_cast<double>(p[0]), static_cast<double>(p[1]));
                std::puts("");
            }
        }
        return battles.empty() ? 1 : 0;
    }
    if (argc == 3 && std::string_view(argv[1]) == "--skate1-data") {
        std::map<std::uint32_t, std::size_t> assets;
        std::map<std::string, std::size_t> errors;
        std::size_t meshes = 0, textures = 0;
        const auto skate1_data = resolve_skate1_data(argv[2]);
        if (!skate1_data) { std::fprintf(stderr, "no Skate 1 world stream (content/world/stream/BAM.xst) in %s\n", argv[2]); return 2; }
        const auto stats = visit_skate1_world(*skate1_data, [&](const AtocRecord& record, std::span<const std::uint8_t> bytes) {
            ++assets[record.asset_type];
            try {
                const auto arena = parse_rx2(bytes, {}, Rx2Layout::skate1);
                meshes += arena.meshes.size();
                textures += arena.textures.size();
            } catch (const std::exception& e) {
                ++errors[e.what()];
            }
        });
        std::printf("Skate 1 BAM: %zu cells, %zu slots, %zu unique assets\n", stats.cells, stats.slots, stats.unique_assets);
        std::printf("  far-detail copies left out: %zu cells, %zu models, %zu textures\n", stats.far_cells, stats.far_models_skipped, stats.far_textures_skipped);
        std::printf("  %zu models, %zu simulation assets, %zu texture assets\n",
                    assets[kAtocModel], assets[kAtocSimulation], assets[kAtocTexture]);
        std::printf("  current RX2 decoder: %zu meshes, %zu textures\n", meshes, textures);
        for (const auto& [error, count] : errors) std::printf("  %zu rejected: %s\n", count, error.c_str());
        return meshes == 0 || !errors.empty() ? 1 : 0;
    }
    if (argc == 5 && std::string_view(argv[1]) == "--skate1-photo") {
        // A location photo of Skate 1's front end joined into one picture and written as a PPM (a check picture outside the repo):
        // argv[3] = the photo name (34_location_photo_library), argv[4] = the output file.
        const auto data = resolve_skate1_data(argv[2]);
        if (!data) { std::fprintf(stderr, "no Skate 1 world stream in %s\n", argv[2]); return 2; }
        const auto photo = read_skate1_photo(*data, argv[3]);
        if (!photo) { std::printf("%s: not in fe/screens.big\n", argv[3]); return 1; }
        std::ofstream out(argv[4], std::ios::binary);
        out << "P6\n" << photo->width << ' ' << photo->height << "\n255\n";
        for (std::size_t i = 0; i + 4 <= photo->rgba.size(); i += 4) out.write(reinterpret_cast<const char*>(photo->rgba.data() + i), 3);
        std::printf("%s: %u x %u\n", argv[3], photo->width, photo->height);
        return 0;
    }
    if (argc == 3 && std::string_view(argv[1]) == "--skate1-sky") {
        const auto data = resolve_skate1_data(argv[2]);
        if (!data) { std::fprintf(stderr, "no Skate 1 world stream in %s\n", argv[2]); return 2; }
        const auto sky = load_skate1_sky(*data);
        if (!sky) { std::printf("no sky model\n"); return 1; }
        float lo[3]{1e30f, 1e30f, 1e30f}, hi[3]{-1e30f, -1e30f, -1e30f}, ulo[2]{1e30f, 1e30f}, uhi[2]{-1e30f, -1e30f};
        for (const auto& v : sky->vertices) {
            for (int k = 0; k < 3; ++k) { lo[k] = std::min(lo[k], v.position[k]); hi[k] = std::max(hi[k], v.position[k]); }
            for (int k = 0; k < 2; ++k) { ulo[k] = std::min(ulo[k], v.uv[k]); uhi[k] = std::max(uhi[k], v.uv[k]); }
        }
        std::printf("Skate 1 sky: %zu vertices, %zu triangles, shader %s, %zu other meshes\n  box (%.1f %.1f %.1f)..(%.1f %.1f %.1f), uv (%.3f %.3f)..(%.3f %.3f)\n  picture %u x %u\n",
                    sky->vertices.size(), sky->indices.size() / 3, sky->shader.c_str(), sky->other_meshes, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2], ulo[0], ulo[1], uhi[0], uhi[1],
                    sky->textures[0].width, sky->textures[0].height);
        return 0;
    }
    if (argc >= 3 && std::string_view(argv[1]) == "--skate1-rx2") {
        // Diagnostic: the textures, meshes and materials of RX2 files of the Skate 1 data: argv[3..] = a path under the data folder
        // (content/world/models/DIST_skybox.rx2) or "<archive>:<entry>" (fe/screens.big:data/fe/source/images/locations/x.rx2).
        const auto data = resolve_skate1_data(argv[2]);
        if (!data) { std::fprintf(stderr, "no Skate 1 world stream in %s\n", argv[2]); return 2; }
        for (int a = 3; a < argc; ++a) {
            const std::string spec = argv[a];
            std::vector<std::uint8_t> bytes;
            if (const auto colon = spec.find(".big:"); colon != std::string::npos) {
                const BigArchive big(*data / spec.substr(0, colon + 4));
                const auto* e = big.find(spec.substr(colon + 5));
                if (!e) { std::printf("%s: no such entry\n", spec.c_str()); continue; }
                bytes = big.read(*e);
            } else {
                skate3::io::ifstream in(*data / spec, std::ios::binary);
                bytes.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            }
            std::printf("%s: %zu bytes\n", spec.c_str(), bytes.size());
            for (const auto layout : {Rx2Layout::skate1, Rx2Layout::retail}) {
                try {
                    const auto arena = parse_rx2(bytes, spec, layout);
                    std::printf("  %s layout: %zu textures, %zu meshes, %zu materials\n", layout == Rx2Layout::skate1 ? "skate1" : "retail", arena.textures.size(),
                                arena.meshes.size(), arena.materials.size());
                    for (const auto& t : arena.textures)
                        std::printf("    texture %-40s %ux%u format %u tiled %d endian %u guid %016llX\n", t.name.c_str(), t.width, t.height, t.format, t.tiled ? 1 : 0, t.endian,
                                    static_cast<unsigned long long>(t.guid.value_or(0)));
                    for (std::size_t k = 0; k < arena.meshes.size(); ++k)
                        std::printf("    mesh %zu material '%s' indices %u\n", k, arena.meshes[k].attributor_material.c_str(), arena.meshes[k].indices.count);
                    for (const auto& m : arena.materials) {
                        std::printf("    material '%s':", m.attributor_material.c_str());
                        for (const auto& p : m.params) std::printf(" %s=%s", p.name.c_str(), p.string_value.c_str());
                        std::printf("\n");
                    }
                } catch (const std::exception& e) {
                    std::printf("  %s layout: %s\n", layout == Rx2Layout::skate1 ? "skate1" : "retail", e.what());
                }
            }
        }
        return 0;
    }
    if (argc >= 4 && std::string_view(argv[1]) == "--skate1-attrib") {
        // Diagnostic: Skate 1's attribute database (data/db/skater.vlt + .bin, its own schema): the collections of class argv[3]
        // and, with argv[4], that field's value through the inheritance chain (floats of its first 16 bytes).
        const auto data = resolve_skate1_data(argv[2]);
        if (!data) { std::fprintf(stderr, "no Skate 1 world stream in %s\n", argv[2]); return 2; }
        const auto slurp = [&](const char* name) {
            skate3::io::ifstream in(*data / "db" / name, std::ios::binary);
            return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        };
        const auto vlt = slurp("skater.vlt"), bin = slurp("skater.bin");
        const auto db = AttribDatabase::load(vlt, bin, vlt, bin);
        std::printf("skater.vlt %zu bytes, skater.bin %zu bytes: %zu classes, %zu collections\n", vlt.size(), bin.size(), db.classes().size(), db.collections().size());
        // argv[3] a class name, or its key as hex ("0x56740E36AE65F212": a class whose name is not in the vault)
        const auto class_key = std::string_view(argv[3]).starts_with("0x") ? std::strtoull(argv[3] + 2, nullptr, 16) : attrib_hash64(argv[3]);
        const auto* cls = db.find_class(class_key);
        if (cls && argc >= 5 && std::string_view(argv[4]) == "@raw") {
            // every collection of the class with its own values: field key (name), type, and the bytes (an array's items in hex)
            std::size_t collections = 0;
            for (const auto& c : db.collections()) {
                if (c.class_key != class_key) continue;
                ++collections;
                std::printf("collection %016llX %s (parent %016llX)\n", static_cast<unsigned long long>(c.key), db.name(c.key).c_str(), static_cast<unsigned long long>(c.parent));
                for (const auto& v : c.values) {
                    std::printf("  field %016llX %-28s type %-24s", static_cast<unsigned long long>(v.field), db.name(v.field).c_str(), db.name(v.type).c_str());
                    const auto hex = [](std::span<const std::uint8_t> s) { std::string out; char b[4]; for (const auto x : s) { std::snprintf(b, sizeof b, "%02X", x); out += b; } return out; };
                    if (v.array) {
                        std::printf(" array %u items (stride %u)\n", v.array->count, v.array->stride);
                        for (const auto& item : v.array->items) std::printf("      %s\n", hex(item).c_str());
                    } else std::printf(" %s\n", hex(v.raw.first(std::min<std::size_t>(v.raw.size(), 48))).c_str());
                }
            }
            std::printf("%zu collections of class %016llX\n", collections, static_cast<unsigned long long>(class_key));
            return 0;
        }
        if (!cls) {
            std::printf("no class %s; the classes:", argv[3]);
            for (const auto& c : db.classes()) std::printf(" %s", db.name(c.key).c_str());
            std::printf("\n");
            return 1;
        }
        std::printf("class %s: %zu fields\n", argv[3], cls->fields.size());
        if (argc < 5) {
            for (const auto& f : cls->fields) std::printf("  field %-36s type %-28s size %u%s\n", db.name(f.key).c_str(), db.name(f.type).c_str(), f.size, f.is_array() ? " array" : "");
        }
        std::size_t shown = 0, total = 0;
        if (argc >= 5 && std::string_view(argv[4]) == "@techniques") {
            // material_model's technique array (Sk8::Render::tTechniqueData, 56 bytes: RefSpec technique, RefSpec drawOrder, const
            // char* effectName; field 0xE77B90B74BFA03A5), for the collections whose name holds argv[5] (all without it)
            const auto be64 = [](std::span<const std::uint8_t> s, std::size_t at) {
                std::uint64_t v = 0;
                for (std::size_t k = 0; k < 8; ++k) v = v << 8 | s[at + k];
                return v;
            };
            for (const auto& c : db.collections()) {
                if (c.class_key != class_key) continue;
                ++total;
                const auto name = db.name(c.key);
                if (argc >= 6 && name.find(argv[5]) == std::string::npos) continue;
                const auto f = db.resolve_field(c, std::uint64_t{0xE77B90B74BFA03A5ull});
                if (!f || !f->value || !f->value->array) { std::printf("  %-36s no technique array\n", name.c_str()); continue; }
                std::printf("  %-36s %u technique(s), owner %s\n", name.c_str(), f->value->array->count, f->owner ? db.name(f->owner->key).c_str() : "-");
                for (const auto& item : f->value->array->items) {
                    if (item.size() < 52) continue;
                    const std::uint32_t text = std::uint32_t(item[48]) << 24 | std::uint32_t(item[49]) << 16 | std::uint32_t(item[50]) << 8 | item[51];
                    std::printf("      technique %s / %s  drawOrder %s / %s  effect \"%s\"\n", db.name(be64(item, 0)).c_str(), db.name(be64(item, 8)).c_str(),
                                db.name(be64(item, 24)).c_str(), db.name(be64(item, 32)).c_str(), f->value->heap_string(text).c_str());
                }
                ++shown;
            }
            std::printf("%zu collections of %s, %zu shown\n", total, argv[3], shown);
            return 0;
        }
        for (const auto& c : db.collections()) {
            if (c.class_key != class_key) continue;
            ++total;
            if (argc < 5) continue;
            const auto f = db.resolve_field(c, std::string_view(argv[4]));
            if (!f || !f->value) continue;
            if (f->value->array) { // an array field (e.g. rendering LightPosition, Skate 1's sun): its items as floats
                std::printf("  %-44s %s = [", db.name(c.key).c_str(), argv[4]);
                for (const auto& item : f->value->array->items)
                    for (std::size_t k = 0; k + 4 <= item.size() && k < 16; k += 4)
                        std::printf(" %g", std::bit_cast<float>(std::uint32_t(item[k]) << 24 | std::uint32_t(item[k + 1]) << 16 |
                                                                std::uint32_t(item[k + 2]) << 8 | item[k + 3]));
                std::printf(" ] (%u items, owner %s)\n", f->value->array->count, f->owner ? db.name(f->owner->key).c_str() : "-");
                ++shown;
                continue;
            }
            const auto raw = f->value->raw;
            float v[4]{};
            for (std::size_t k = 0; k < 4 && (k + 1) * 4 <= raw.size(); ++k) {
                const std::uint32_t w = std::uint32_t(raw[k * 4]) << 24 | std::uint32_t(raw[k * 4 + 1]) << 16 | std::uint32_t(raw[k * 4 + 2]) << 8 | raw[k * 4 + 3];
                v[k] = std::bit_cast<float>(w);
            }
            if (argc >= 6 && v[0] == 0.f && v[1] == 0.f && v[2] == 0.f && v[3] == 0.f) continue; // a third argument: only non-zero values
            std::printf("  %-44s %s = %g %g %g %g (%zu bytes, owner %s)\n", db.name(c.key).c_str(), argv[4], v[0], v[1], v[2], v[3], raw.size(),
                        f->owner ? db.name(f->owner->key).c_str() : "-");
            ++shown;
        }
        std::printf("%zu collections of %s, %zu shown\n", total, argv[3], shown);
        return 0;
    }
    if (argc >= 3 && (std::string_view(argv[1]) == "--skate1-near" || std::string_view(argv[1]) == "--skate2-near" || std::string_view(argv[1]) == "--skate3-near")) {
        // --skate3-near "<data dir>#<District>": a Skate 3 district (content/worldDIST_<District>.big under the data folder).
        // Diagnostic: the meshes (materials) whose box holds a point, argv[3..5] = x y z (default: the Cathedral locator), with their
        // asset, shader, triangle count and box: shows surfaces that exist twice (coplanar copies). --skate2-near: Skate 2's San
        // Vanelona (argv[2] = its .iso or data folder, as config.ini skate2_data) with the free-roam dynamic hulls, as the game reads it.
        const bool skate2 = std::string_view(argv[1]) == "--skate2-near";
        const float px = argc >= 6 ? static_cast<float>(std::atof(argv[3])) : 1266.2f, py = argc >= 6 ? static_cast<float>(std::atof(argv[4])) : -5.2f,
                    pz = argc >= 6 ? static_cast<float>(std::atof(argv[5])) : 519.8f;
        const float reach = argc >= 7 ? static_cast<float>(std::atof(argv[6])) : 6.f;
        DistrictLoadOptions options;
        options.collision = false;
        // "notes <filter>": the district's load notes holding the filter (a texture a material names that the district lacks ...),
        // so the textures are read for it
        const bool notes_mode = argc >= 9 && std::string_view(argv[7]) == "notes";
        // "texture <name part>": the district's textures whose name holds it: format, size, levels and the RGBA of a few level-0 texels
        const bool texture_mode = argc >= 9 && std::string_view(argv[7]) == "texture";
        options.textures = notes_mode || texture_mode;
        const bool skate3 = std::string_view(argv[1]) == "--skate3-near";
        const auto district = [&] {
            if (skate3) {
                const std::string spec = argv[2];
                const auto hash = spec.rfind('#');
                if (hash == std::string::npos) throw std::runtime_error("--skate3-near wants \"<data dir>#<District>\"");
                WorldArchive archive(spec.substr(0, hash), spec.substr(hash + 1));
                return load_district(archive, options);
            }
            if (!skate2) {
                const auto data = resolve_skate1_data(argv[2]);
                if (!data) throw std::runtime_error(std::string("no Skate 1 world stream in ") + argv[2]);
                return load_skate1_district(*data, options);
            }
            _putenv_s("SKATE2_DATA", argv[2]);
            const auto data = find_skate2_data();
            if (!data) throw std::runtime_error(std::string("no Skate 2 data in ") + argv[2]);
            WorldArchive archive(skate2_world_location(*data));
            std::vector<std::unique_ptr<WorldArchive>> hulls;
            for (const auto& hull : skate2_free_roam_hulls()) {
                try { hulls.push_back(std::make_unique<WorldArchive>(skate2_hull_location(*data, hull))); options.extra_streams.push_back(hulls.back().get()); }
                catch (const std::exception& e) { std::printf("hull %s unreadable: %s\n", hull.c_str(), e.what()); }
            }
            return load_district(archive, options);
        }();
        if (texture_mode) {
            const std::string wanted = lower_ascii(argv[8]);
            std::size_t shown = 0;
            for (const auto& st : district.map.textures) {
                const auto& name = st.name;
                const auto& t = st.original;
                if (lower_ascii(name).find(wanted) == std::string::npos) continue;
                if (!t) { std::printf("%s: %ux%u, no original (RGBA %zu bytes)\n", name.c_str(), st.width, st.height, st.rgba.size()); if (++shown >= 20) break; continue; }
                std::printf("%s: %s %ux%u faces %u levels %zu\n", name.c_str(), gpu_format_name(t->format), t->width, t->height, t->faces, t->levels.size());
                try {
                    const auto rgba = decode_texture_level(*t, 0);
                    const std::uint32_t w = t->levels.empty() ? 0 : t->levels[0].width, h = t->levels.empty() ? 0 : t->levels[0].height;
                    std::uint64_t sum[4]{};
                    std::uint8_t lo[4]{255, 255, 255, 255}, hi[4]{};
                    for (std::size_t p = 0; p + 4 <= rgba.size(); p += 4)
                        for (int c = 0; c < 4; ++c) { sum[c] += rgba[p + c]; lo[c] = std::min(lo[c], rgba[p + c]); hi[c] = std::max(hi[c], rgba[p + c]); }
                    const double n = rgba.size() / 4.0;
                    std::printf("    level 0 %ux%u mean RGBA %.1f %.1f %.1f %.1f, min %u %u %u %u, max %u %u %u %u\n", w, h, sum[0] / n, sum[1] / n, sum[2] / n, sum[3] / n,
                                lo[0], lo[1], lo[2], lo[3], hi[0], hi[1], hi[2], hi[3]);
                } catch (const std::exception& e) { std::printf("    not decoded: %s\n", e.what()); }
                if (++shown >= 20) break;
            }
            std::printf("%zu textures hold \"%s\" (of %zu", shown, argv[8], district.map.textures.size());
            for (std::size_t k = 0; k < district.map.textures.size() && k < 3; ++k) std::printf("; %s", district.map.textures[k].name.c_str());
            std::printf(")\n");
            return 0;
        }
        if (notes_mode) {
            const std::string wanted = lower_ascii(argv[8]);
            std::map<std::string, std::size_t> seen;
            for (const auto& n : district.notes) if (lower_ascii(n).find(wanted) != std::string::npos) ++seen[n];
            for (const auto& [n, c] : seen) std::printf("x%zu %s\n", c, n.c_str());
            std::printf("%zu notes hold \"%s\" (of %zu); %zu textures in the district\n", seen.size(), argv[8], district.notes.size(), district.map.textures.size());
            return 0;
        }
        const auto& g = district.map.geometry;
        struct Box { float lo[3]{1e30f, 1e30f, 1e30f}, hi[3]{-1e30f, -1e30f, -1e30f}; std::size_t triangles = 0; };
        std::vector<Box> boxes(district.map.materials.size() + 1);
        for (std::size_t i = 0; i + 3 <= g.indices.size(); i += 3) {
            const auto m = g.vertices[g.indices[i]].material;
            if (m >= boxes.size()) continue;
            ++boxes[m].triangles;
            for (int k = 0; k < 3; ++k)
                for (int c = 0; c < 3; ++c) {
                    const float v = g.vertices[g.indices[i + static_cast<std::size_t>(k)]].position[c];
                    boxes[m].lo[c] = std::min(boxes[m].lo[c], v);
                    boxes[m].hi[c] = std::max(boxes[m].hi[c], v);
                }
        }
        if (argc >= 8 && std::string_view(argv[7]) == "normals") {
            // the vertex normals of the level triangles near the point (|geometric normal y| > 0.9): how many store an upward and how
            // many a downward normal, by shader. A ground seen from above wants upward normals (Dynamic Lighting lights by them).
            struct Count { std::size_t up = 0, down = 0, agree = 0; };
            std::map<std::string, Count> by_shader;
            for (std::size_t i = 0; i + 3 <= g.indices.size(); i += 3) {
                const auto& a = g.vertices[g.indices[i]];
                const auto& b = g.vertices[g.indices[i + 1]];
                const auto& d = g.vertices[g.indices[i + 2]];
                const float cx = (a.position[0] + b.position[0] + d.position[0]) / 3.f, cy = (a.position[1] + b.position[1] + d.position[1]) / 3.f,
                            cz = (a.position[2] + b.position[2] + d.position[2]) / 3.f;
                if (std::abs(cx - px) > reach || std::abs(cy - py) > reach || std::abs(cz - pz) > reach) continue;
                const double e1[3]{b.position[0] - a.position[0], b.position[1] - a.position[1], b.position[2] - a.position[2]};
                const double e2[3]{d.position[0] - a.position[0], d.position[1] - a.position[1], d.position[2] - a.position[2]};
                const double x[3]{e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
                const double xl = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
                if (xl < 1e-9 || std::abs(x[1] / xl) < 0.9) continue;
                const float ny = a.normal[1] + b.normal[1] + d.normal[1];
                const std::string shader = a.material >= 1 && a.material <= district.map.materials.size() && district.map.materials[a.material - 1].retail
                                               ? district.map.materials[a.material - 1].retail->shader : std::string("-");
                auto& c = by_shader[shader];
                (ny > 0.f ? c.up : c.down) += 1;
                if ((ny > 0.f) == (x[1] > 0.0)) ++c.agree; // the stored normal on the cross(p1 - p0, p2 - p0) side
            }
            for (const auto& [shader, c] : by_shader)
                std::printf("  %-40s level triangles: normal up %zu, down %zu (on the cross product's side: %zu)\n", shader.c_str(), c.up, c.down, c.agree);
            return 0;
        }
        if (argc >= 8 && std::string_view(argv[7]) == "decals") {
            // the decal patches near the point: per mesh with a decal texture, the triangles whose decal coordinate lies in 0..1 (where
            // the clamped decal shows), their centre, area and mean normal (where to stand to look at one)
            std::size_t patches = 0;
            for (std::size_t m = 1; m < boxes.size(); ++m) {
                const auto& mat = district.map.materials[m - 1];
                if (!mat.retail || !mat.retail->binding("decal")) continue; // (texture ids are 0 here: the textures are not decoded)
                double c[3]{}, n[3]{}, area = 0;
                std::size_t inside = 0;
                float lo[2]{1e30f, 1e30f}, hi[2]{-1e30f, -1e30f};
                for (std::size_t i = 0; i + 3 <= g.indices.size(); i += 3) {
                    const auto& a = g.vertices[g.indices[i]];
                    if (a.material != m) continue;
                    const auto& b = g.vertices[g.indices[i + 1]];
                    const auto& d = g.vertices[g.indices[i + 2]];
                    for (const auto* v : {&a, &b, &d})
                        for (int k = 0; k < 2; ++k) { lo[k] = std::min(lo[k], v->decal_uv[k]); hi[k] = std::max(hi[k], v->decal_uv[k]); }
                    const float cu = (a.decal_uv[0] + b.decal_uv[0] + d.decal_uv[0]) / 3.f, cv = (a.decal_uv[1] + b.decal_uv[1] + d.decal_uv[1]) / 3.f;
                    if (cu <= 0.f || cu >= 1.f || cv <= 0.f || cv >= 1.f) continue;
                    const double e1[3]{b.position[0] - a.position[0], b.position[1] - a.position[1], b.position[2] - a.position[2]};
                    const double e2[3]{d.position[0] - a.position[0], d.position[1] - a.position[1], d.position[2] - a.position[2]};
                    const double x[3]{e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
                    const double t = .5 * std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
                    area += t;
                    for (int k = 0; k < 3; ++k) { c[k] += t * (a.position[k] + b.position[k] + d.position[k]) / 3.0; n[k] += x[k] * .5; }
                    ++inside;
                }
                if (!inside || area <= 0) continue;
                for (double& v : c) v /= area;
                if (std::abs(c[0] - px) > reach || std::abs(c[1] - py) > reach || std::abs(c[2] - pz) > reach) continue;
                const double nl = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                std::printf("%-22s %-30s decal uv (%.2f %.2f)..(%.2f %.2f) inside %zu tris %.1f m2 centre (%.1f %.1f %.1f) normal (%.2f %.2f %.2f)\n", mat.name.c_str(),
                            mat.retail->shader.c_str(), lo[0], lo[1], hi[0], hi[1], inside, area, c[0], c[1], c[2], n[0] / nl, n[1] / nl, n[2] / nl);
                ++patches;
            }
            std::printf("%zu decal patches within %.0f m of (%.1f, %.1f, %.1f)\n", patches, reach, px, py, pz);
            return 0;
        }
        if (argc >= 8 && std::string_view(argv[7]) == "coplanar") {
            // pairs of meshes with triangles in the same plane (normals parallel, planes within 2 cm) that overlap, within reach of
            // the point: the surfaces that z-fight unless one is biased (a banner on its wall). Per pair: the shared area (the
            // smaller triangle of each overlapping pair, an upper bound), the plane gap range and both materials.
            struct Tri { std::uint32_t m; float p[3][3]; float n[3]; float d; float lo[3], hi[3]; float area; };
            std::vector<Tri> tris;
            for (std::size_t i = 0; i + 3 <= g.indices.size(); i += 3) {
                Tri t{};
                t.m = g.vertices[g.indices[i]].material;
                bool near = false;
                for (int k = 0; k < 3; ++k) {
                    const auto& v = g.vertices[g.indices[i + static_cast<std::size_t>(k)]];
                    for (int c = 0; c < 3; ++c) t.p[k][c] = v.position[c];
                    near = near || (std::abs(v.position[0] - px) <= reach && std::abs(v.position[1] - py) <= reach && std::abs(v.position[2] - pz) <= reach);
                }
                if (!near) continue;
                const float e1[3]{t.p[1][0] - t.p[0][0], t.p[1][1] - t.p[0][1], t.p[1][2] - t.p[0][2]}, e2[3]{t.p[2][0] - t.p[0][0], t.p[2][1] - t.p[0][1], t.p[2][2] - t.p[0][2]};
                float x[3]{e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
                const float l = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
                if (l < 1e-6f) continue;
                t.area = .5f * l;
                for (int c = 0; c < 3; ++c) {
                    t.n[c] = x[c] / l;
                    t.lo[c] = std::min({t.p[0][c], t.p[1][c], t.p[2][c]});
                    t.hi[c] = std::max({t.p[0][c], t.p[1][c], t.p[2][c]});
                }
                t.d = t.n[0] * t.p[0][0] + t.n[1] * t.p[0][1] + t.n[2] * t.p[0][2];
                tris.push_back(t);
            }
            struct Pair { double area = 0; float gap_lo = 1e9f, gap_hi = -1e9f; std::size_t count = 0; float at[3]{}; };
            std::map<std::pair<std::uint32_t, std::uint32_t>, Pair> pairs;
            for (std::size_t a = 0; a < tris.size(); ++a)
                for (std::size_t b = a + 1; b < tris.size(); ++b) {
                    const auto& s = tris[a];
                    const auto& t = tris[b];
                    if (s.m == t.m) continue;
                    const float dot = s.n[0] * t.n[0] + s.n[1] * t.n[1] + s.n[2] * t.n[2];
                    if (std::abs(dot) < .9995f) continue;
                    bool apart = false;
                    for (int c = 0; c < 3; ++c) apart = apart || s.lo[c] > t.hi[c] - .02f || t.lo[c] > s.hi[c] - .02f;
                    // (an axis the plane is flat in has no extent: allow it)
                    if (apart) {
                        apart = false;
                        for (int c = 0; c < 3; ++c) {
                            const bool flat = s.hi[c] - s.lo[c] < .05f && t.hi[c] - t.lo[c] < .05f;
                            apart = apart || (!flat && (s.lo[c] > t.hi[c] - .02f || t.lo[c] > s.hi[c] - .02f)) || (flat && (s.lo[c] > t.hi[c] + .02f || t.lo[c] > s.hi[c] + .02f));
                        }
                        if (apart) continue;
                    }
                    // the gap: t's centroid from s's plane
                    const float cx = (t.p[0][0] + t.p[1][0] + t.p[2][0]) / 3.f, cy = (t.p[0][1] + t.p[1][1] + t.p[2][1]) / 3.f, cz = (t.p[0][2] + t.p[1][2] + t.p[2][2]) / 3.f;
                    const float gap = s.n[0] * cx + s.n[1] * cy + s.n[2] * cz - s.d;
                    if (std::abs(gap) > .02f) continue;
                    auto& p = pairs[{std::min(s.m, t.m), std::max(s.m, t.m)}];
                    p.area += std::min(s.area, t.area);
                    p.gap_lo = std::min(p.gap_lo, std::abs(gap));
                    p.gap_hi = std::max(p.gap_hi, std::abs(gap));
                    if (!p.count) { p.at[0] = cx; p.at[1] = cy; p.at[2] = cz; }
                    ++p.count;
                }
            std::vector<std::pair<double, std::pair<std::uint32_t, std::uint32_t>>> order;
            for (const auto& [k, p] : pairs) order.push_back({p.area, k});
            std::sort(order.rbegin(), order.rend());
            const auto label = [&](std::uint32_t m) {
                const auto& mat = district.map.materials[m - 1];
                std::string name;
                if (mat.retail) if (const auto* p = mat.retail->parameter("Name"); p && !p->values.empty()) name = p->values.front().substr(0, p->values.front().find("_0x"));
                return (mat.retail ? mat.retail->shader : std::string("-")) + " " + name;
            };
            std::size_t shown = 0;
            for (const auto& [area, k] : order) {
                const auto& p = pairs[k];
                std::printf("%7.2f m2 %4zu pairs gap %.4f..%.4f at (%.1f %.1f %.1f)\n      %s\n      %s\n", area, p.count, p.gap_lo, p.gap_hi, p.at[0], p.at[1], p.at[2],
                            label(k.first).c_str(), label(k.second).c_str());
                if (++shown >= 40) break;
            }
            std::printf("%zu mesh pairs with coplanar overlapping triangles within %.0f m of (%.1f, %.1f, %.1f); %zu triangles looked at\n", pairs.size(), reach, px, py, pz, tris.size());
            return 0;
        }
        if (argc >= 9 && (std::string_view(argv[7]) == "shader" || std::string_view(argv[7]) == "name")) {
            // "shader": every mesh whose shader name holds argv[8], wherever it is (the scrolling signs: model_diffuseanimmap and
            // its kin); "name": every mesh within reach of the point with a parameter value holding argv[8] (case ignored: the
            // material's authored name, its texture names). Prints its box, base coordinate range and material parameters.
            const bool by_name = std::string_view(argv[7]) == "name";
            const std::string wanted = lower_ascii(argv[8]);
            std::size_t listed = 0;
            for (std::size_t m = 1; m < boxes.size(); ++m) {
                const auto& mat = district.map.materials[m - 1];
                if (!boxes[m].triangles || !mat.retail) continue;
                if (!by_name && mat.retail->shader.find(argv[8]) == std::string::npos) continue;
                if (by_name) {
                    const auto& bb = boxes[m];
                    if (px < bb.lo[0] - reach || px > bb.hi[0] + reach || py < bb.lo[1] - reach || py > bb.hi[1] + reach || pz < bb.lo[2] - reach || pz > bb.hi[2] + reach) continue;
                    bool hit = false;
                    for (const auto& p : mat.retail->parameters)
                        for (const auto& v : p.values) hit = hit || lower_ascii(v).find(wanted) != std::string::npos;
                    if (!hit) continue;
                }
                float lo[2]{1e30f, 1e30f}, hi[2]{-1e30f, -1e30f};
                for (const auto& v : g.vertices)
                    if (v.material == m)
                        for (int k = 0; k < 2; ++k) { lo[k] = std::min(lo[k], v.uv[k]); hi[k] = std::max(hi[k], v.uv[k]); }
                const auto& b = boxes[m];
                std::printf("%-22s %-30s tris %5zu box (%.1f %.1f %.1f)..(%.1f %.1f %.1f) uv (%.2f %.2f)..(%.2f %.2f)\n", mat.name.c_str(), mat.retail->shader.c_str(),
                            b.triangles, b.lo[0], b.lo[1], b.lo[2], b.hi[0], b.hi[1], b.hi[2], lo[0], lo[1], hi[0], hi[1]);
                for (const auto& p : mat.retail->parameters) {
                    std::printf("    %s =", p.name.c_str());
                    for (const auto& v : p.values) std::printf(" %s", v.c_str());
                    std::printf("\n");
                }
                ++listed;
            }
            std::printf("%zu meshes with a shader holding \"%s\"\n", listed, argv[8]);
            return 0;
        }
        std::size_t shown = 0;
        for (std::size_t m = 1; m < boxes.size(); ++m) {
            const auto& b = boxes[m];
            if (!b.triangles || px < b.lo[0] - reach || px > b.hi[0] + reach || py < b.lo[1] - reach || py > b.hi[1] + reach || pz < b.lo[2] - reach || pz > b.hi[2] + reach) continue;
            const auto& mat = district.map.materials[m - 1];
            std::printf("%-22s %-34s tris %6zu box (%.1f %.1f %.1f)..(%.1f %.1f %.1f)\n", mat.name.c_str(), mat.retail ? mat.retail->shader.c_str() : "-", b.triangles,
                        b.lo[0], b.lo[1], b.lo[2], b.hi[0], b.hi[1], b.hi[2]);
            if (++shown >= 400) break;
        }
        std::printf("%zu meshes near (%.1f, %.1f, %.1f)\n", shown, px, py, pz);
        return 0;
    }
    if (argc == 4 && std::string_view(argv[1]) == "--skate1-grade-map") {
        // The colour layer as a text grid (one row per 8 m of z, one hex digit per 8 m of x: the region id's low nibble, '.' unpainted)
        // for drawing it; argv[3] = the output file.
        const auto data = resolve_skate1_data(argv[2]);
        if (!data) { std::fprintf(stderr, "no Skate 1 world stream in %s\n", argv[2]); return 2; }
        Skate1ColourLayer layer;
        visit_skate1_world(*data, [&](const AtocRecord&, std::span<const std::uint8_t> bytes) { layer.add_arena(bytes); });
        std::ofstream out(argv[3], std::ios::binary);
        if (!out) return 2;
        for (float z = -2500.f; z < 2100.f; z += 8.f) {
            for (float x = -3600.f; x < 2700.f; x += 8.f) {
                const auto r = layer.region_at(x, z);
                const auto at = r ? std::find(kSkate1ColourRegions.begin(), kSkate1ColourRegions.end(), *r) : kSkate1ColourRegions.end();
                out.put(at == kSkate1ColourRegions.end() ? '.' : static_cast<char>('0' + (at - kSkate1ColourRegions.begin()))); // cube index 0..8
            }
            out.put('\n');
        }
        return 0;
    }
    if (argc == 3 && std::string_view(argv[1]) == "--skate1-grade") {
        // The colour grade's checks: the world-painter colour layer of the Sim arenas, then every BAM.loc locator that names a zone
        // (<Category> DIST_financial ...) looked up in it: the layer must put the locator in the zone's own cube region.
        const auto data = resolve_skate1_data(argv[2]);
        if (!data) { std::fprintf(stderr, "no Skate 1 world stream in %s\n", argv[2]); return 2; }
        Skate1ColourLayer layer;
        visit_skate1_world(*data, [&](const AtocRecord&, std::span<const std::uint8_t> bytes) { layer.add_arena(bytes); });
        std::printf("colour layer: %zu tiles\n", layer.tile_count());
        const std::map<std::string, std::uint32_t> zone{{"dist_financial", 0x87}, {"dist_suburbs", 0x88}, {"dist_old_town", 0x89}, {"dist_urbanres", 0x8B},
                                                       {"dist_outskirts", 0x99}, {"financial_xgames", 0x96}, {"old_town_planb", 0x97}};
        std::map<std::string, std::array<std::size_t, 3>> table; // zone -> {in the zone's region, in another region, painted nowhere}
        std::map<std::uint32_t, std::size_t> seen;
        for (const auto& loc : read_skate1_locations(*data)) {
            auto key = loc.category;
            for (auto& c : key) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            const auto z = zone.find(key);
            const auto region = layer.region_at(loc.transform[12], loc.transform[14]);
            if (region) ++seen[*region];
            if (z == zone.end()) continue;
            ++table[loc.category][!region ? 2 : *region == z->second ? 0 : 1];
        }
        { // coherence: a painted world is a few large areas; a wrong child order makes a mosaic. Adjacent samples (8 m grid) that differ.
            std::size_t samples = 0, changes = 0, painted = 0;
            for (float z = -2400.f; z < 2100.f; z += 8.f) {
                std::optional<std::uint32_t> previous;
                for (float x = -3600.f; x < 2600.f; x += 8.f) {
                    const auto here = layer.region_at(x, z);
                    ++samples;
                    painted += here.has_value();
                    if (here && previous && *here != *previous) ++changes;
                    previous = here;
                }
            }
            std::printf("  coherence: %zu painted samples of %zu, %zu region changes between neighbours\n", painted, samples, changes);
        }
        { // continuity across the tile edges (tile edges lie on multiples of 128 m): a wrong child order breaks the regions at the edges
            std::size_t ns_same = 0, ns_total = 0, ew_same = 0, ew_total = 0;
            for (float edge = -3584.f; edge <= 2560.f; edge += 128.f) {
                for (float along = -2500.f; along < 2100.f; along += 3.f) {
                    const auto a = layer.region_at(along, edge - .5f), b = layer.region_at(along, edge + .5f); // across a z edge, walking x
                    if (a && b) { ++ns_total; ns_same += *a == *b; }
                    const auto c = layer.region_at(edge - .5f, along), d = layer.region_at(edge + .5f, along); // across an x edge, walking z
                    if (c && d) { ++ew_total; ew_same += *c == *d; }
                }
            }
            std::printf("  tile edges: z edges %zu of %zu samples continue, x edges %zu of %zu\n", ns_same, ns_total, ew_same, ew_total);
        }
        for (const auto& [name, c] : table) std::printf("  %-18s in its own region %zu, in another %zu, unpainted %zu\n", name.c_str(), c[0], c[1], c[2]);
        for (const auto& loc : read_skate1_locations(*data)) // the named places: which cube each stands in
            if (loc.name.starts_with("Z_")) {
                const auto region = layer.region_at(loc.transform[12], loc.transform[14]);
                std::printf("  %-16s (%7.1f, %7.1f) %-14s %s\n", loc.name.c_str(), loc.transform[12], loc.transform[14], loc.category.c_str(),
                            region ? std::string(skate1_colour_cube_name(*region)).c_str() : "none");
            }
        for (const auto& [region, count] : seen) std::printf("  region 0x%02X (%s): %zu locators\n", region, std::string(skate1_colour_cube_name(region)).c_str(), count);
        for (const auto region : kSkate1ColourRegions) {
            const auto cube = read_skate1_colour_cube(*data, region);
            std::printf("  cube %s: %zu bytes%s\n", std::string(skate1_colour_cube_name(region)).c_str(), cube.size(), cube.size() == 32 * 32 * 32 * 3 ? "" : "  (NOT 98304)");
        }
        return layer.tile_count() == 0 ? 1 : 0;
    }
    if (argc >= 3 && std::string_view(argv[1]) == "--skate1-arenas") {
        // Diagnostic: the record types of every RW4 arena in a Skate 1 world stream (count, bytes), then the first world-painter
        // layer records (type 0x00EB000F) as hex. Statistics and a few record bytes only.
        const auto data = resolve_skate1_data(argv[2]);
        if (!data) { std::fprintf(stderr, "no Skate 1 world stream in %s\n", argv[2]); return 2; }
        const std::size_t want = argc >= 4 ? static_cast<std::size_t>(std::atoi(argv[3])) : 6;
        std::map<std::uint32_t, std::pair<std::size_t, std::uint64_t>> types;
        std::map<std::uint32_t, std::map<std::uint64_t, std::size_t>> layer_keys; // layer word -> key (region id) -> tiles holding it
        std::map<std::uint32_t, std::size_t> layer_tiles;
        std::size_t arenas = 0, shown = 0;
        visit_skate1_world(*data, [&](const AtocRecord& record, std::span<const std::uint8_t> bytes) {
            if (bytes.size() < 0x34 || std::memcmp(bytes.data() + 1, "RW4", 3) != 0) return;
            const auto be = [&](std::size_t p) { return std::uint32_t(bytes[p]) << 24 | std::uint32_t(bytes[p + 1]) << 16 | std::uint32_t(bytes[p + 2]) << 8 | bytes[p + 3]; };
            ++arenas;
            const auto n = be(0x20), at = be(0x30);
            for (std::uint32_t i = 0; i < n && at + 24ull * (i + 1) <= bytes.size(); ++i) {
                const auto ptr = be(at + 24 * i), size = be(at + 24 * i + 8), type = be(at + 24 * i + 20);
                auto& t = types[type];
                ++t.first; t.second += size;
                if (type == 0x00EB000F && shown < want && ptr + size <= bytes.size()) {
                    ++shown;
                    std::printf("layer record in asset type %08X id %016llX (%u bytes):", record.asset_type, static_cast<unsigned long long>(record.asset_id), size);
                    for (std::uint32_t b = 0; b < size && b < 64; ++b) std::printf(" %02X", bytes[ptr + b]);
                    std::printf("\n");
                }
                if (type == 0x00EB000F && size == 16 && ptr + size <= bytes.size()) { // quadtree index, key table index, layer, hash
                    const auto key_record = be(ptr + 4), layer = be(ptr + 8);
                    static int dumped = 0;
                    if (layer == 19 && dumped < 3 && key_record < n && be(ptr) < n) {
                        const auto qptr = be(at + 24 * be(ptr)), qsize = be(at + 24 * be(ptr) + 8);
                        const auto kptr = be(at + 24 * key_record), ksize = be(at + 24 * key_record + 8);
                        std::printf("colour layer tile of asset %016llX: quadtree %u bytes, key table %u bytes\n  quadtree:", static_cast<unsigned long long>(record.asset_id), qsize, ksize);
                        for (std::uint32_t b = 0; b < qsize && b < 96; ++b) std::printf(" %02X", bytes[qptr + b]);
                        std::printf("\n  keys:");
                        for (std::uint32_t b = 0; b < ksize && b < 96; ++b) std::printf(" %02X", bytes[kptr + b]);
                        std::printf("\n");
                        ++dumped;
                    }
                    ++layer_tiles[layer];
                    if (key_record < n) {
                        const auto kptr = be(at + 24 * key_record), ksize = be(at + 24 * key_record + 8);
                        for (std::uint32_t k = 0; k + 8 <= ksize && kptr + k + 8 <= bytes.size(); k += 8)
                            ++layer_keys[layer][std::uint64_t(be(kptr + k + 4)) << 32 | be(kptr + k)];
                    }
                }
            }
        });
        for (const auto& [layer, tiles] : layer_tiles) {
            std::printf("layer word %u (0x%X): %zu tiles; region keys:", layer, layer, tiles);
            for (const auto& [key, count] : layer_keys[layer]) std::printf(" %016llX x%zu", static_cast<unsigned long long>(key), count);
            std::printf("\n");
        }
        std::printf("%zu RW4 arenas\n", arenas);
        for (const auto& [type, t] : types) std::printf("  type %08X: %zu records, %llu bytes\n", type, t.first, static_cast<unsigned long long>(t.second));
        return 0;
    }
    if (argc >= 4 && std::string_view(argv[1]) == "--skate1-textures") {
        // the world stream's textures (both detail levels) whose name or GUID contains argv[3] (lower case), with their asset and GUID;
        // argv[4]: another stream of the same folder (DIST_ProxyHulls)
        const auto data = resolve_skate1_data(argv[2]);
        if (!data) { std::fprintf(stderr, "no Skate 1 world stream in %s\n", argv[2]); return 2; }
        const std::string want = argv[3];
        std::size_t found = 0;
        visit_skate1_world(*data, [&](const AtocRecord& rec, std::span<const std::uint8_t> bytes) {
            if (rec.asset_type != kAtocTexture) return;
            const Rx2Arena arena = parse_rx2(bytes, {}, Rx2Layout::skate1);
            for (std::size_t ti = 0; ti < arena.textures.size(); ++ti) {
                const auto& t = arena.textures[ti];
                char guid[24];
                std::snprintf(guid, sizeof guid, "0x%016llx", static_cast<unsigned long long>(t.guid.value_or(0)));
                std::string n = t.name + ' ' + converter_texture_name(bytes, rec.asset_id, ti) + ' ' + guid;
                for (auto& ch : n) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (n.find(want) == std::string::npos) continue;
                ++found;
                std::printf("asset %016llX texture %-48s %ux%u guid %016llX\n", static_cast<unsigned long long>(rec.asset_id), t.name.c_str(), t.width, t.height,
                            static_cast<unsigned long long>(t.guid.value_or(0)));
            }
        }, true, nullptr, argc >= 5 ? argv[4] : "BAM");
        std::printf("%zu textures\n", found);
        return 0;
    }
    if (argc >= 3 && std::string_view(argv[1]) == "--skate1-records") {
        // the world stream's records by asset type (count, bytes), and the records whose asset id is one of argv[3..] (hex)
        const auto data = resolve_skate1_data(argv[2]);
        if (!data) { std::fprintf(stderr, "no Skate 1 world stream in %s\n", argv[2]); return 2; }
        std::set<std::uint64_t> wanted;
        for (int k = 3; k < argc; ++k) wanted.insert(std::strtoull(argv[k] + (std::string_view(argv[k]).starts_with("0x") ? 2 : 0), nullptr, 16));
        std::map<std::uint32_t, std::pair<std::size_t, std::size_t>> types;
        std::size_t instance_objects = 0, instances = 0;
        const auto be32v = [](std::span<const std::uint8_t> s, std::size_t at) { return std::uint32_t(s[at]) << 24 | std::uint32_t(s[at + 1]) << 16 | std::uint32_t(s[at + 2]) << 8 | s[at + 3]; };
        visit_skate1_world(*data, [&](const AtocRecord& rec, std::span<const std::uint8_t> bytes) {
            auto& t = types[rec.asset_type];
            ++t.first; t.second += bytes.size();
            if (wanted.contains(rec.asset_id))
                std::printf("asset %016llX type %08X %zu bytes\n", static_cast<unsigned long long>(rec.asset_id), rec.asset_type, bytes.size());
            // pegasus::tInstanceData (type 0x00EB000D: m_TypeID, m_uiNumInstances, m_uiNumStrings, m_Instances, m_StringList) and its
            // tInstances (Matrix44Affine, tAABB, m_pRModel, m_pCModel, m_uiGuid, m_uiGuidLocal, tAttribPair, 4 strings; INFERRED 160 bytes)
            try {
                const Rx2Arena arena = parse_rx2(bytes, {}, Rx2Layout::skate1);
                for (const auto& d : arena.dictionary) {
                    if (d.type_id != 0x00EB000Du || std::size_t(d.ptr) + 20 > bytes.size()) continue;
                    ++instance_objects;
                    const auto count = be32v(bytes, d.ptr + 4), first = be32v(bytes, d.ptr + 12);
                    const std::size_t stride = count > 1 ? (d.size - 20 > 0 ? 160 : 160) : 160;
                    for (std::uint32_t k = 0; k < count; ++k) {
                        const std::size_t at = std::size_t(d.ptr) + first + k * stride; // m_Instances: relative to the object
                        if (at + 152 > bytes.size()) break;
                        ++instances;
                        if (wanted.contains(0) && instances <= 3) { // "0" asks for the first instances' raw bytes
                            std::printf("instance object at %08X size %u count %u first %08X:", d.ptr, d.size, count, first);
                            for (std::size_t b = 0; b < 176 && at + b < bytes.size(); ++b) std::printf("%s%02X", b % 16 ? "" : "\n   ", bytes[at + b]);
                            std::printf("\n");
                        }
                        const std::uint64_t local = std::uint64_t(be32v(bytes, at + 112)) << 32 | be32v(bytes, at + 116);
                        const std::uint64_t global = std::uint64_t(be32v(bytes, at + 104)) << 32 | be32v(bytes, at + 108);
                        if (!wanted.contains(local) && !wanted.contains(global) && !wanted.contains(~0ull)) continue;
                        const auto f = [&](std::size_t o) { return std::bit_cast<float>(be32v(bytes, at + o)); };
                        const auto rmodel = be32v(bytes, at + 96), cmodel = be32v(bytes, at + 100);
                        const auto kind_of = [&](std::uint32_t p) { for (const auto& e : arena.dictionary) if (e.ptr == p) return e.type_id; return 0u; };
                        std::string name;
                        if (const auto np = std::size_t(d.ptr) + be32v(bytes, at + 136); np < bytes.size()) for (std::size_t c = np; c < bytes.size() && bytes[c] && name.size() < 80; ++c) name += char(bytes[c]);
                        std::printf("instance %016llX in asset %016llX (type %08X): at (%.1f %.1f %.1f) box (%.1f %.1f %.1f)..(%.1f %.1f %.1f) rmodel %08X (%08X) cmodel %08X (%08X) guid %08X%08X \"%s\"\n",
                                    static_cast<unsigned long long>(local), static_cast<unsigned long long>(rec.asset_id), rec.asset_type, f(48), f(52), f(56),
                                    f(64), f(68), f(72), f(80), f(84), f(88),
                                    rmodel, kind_of(rmodel), cmodel, kind_of(cmodel), be32v(bytes, at + 104), be32v(bytes, at + 108), name.c_str());
                        // the models as dictionary indices: tRModelData (0x00EB0001: tAABB, m_pIBPMatrices, m_pMeshTable +36, ..., u16 m_iNumMeshes
                        // +50; table {tRMeshData*, tRMaterial*}) and tCModelData (0x00EB000A: volume, m_iNumMeshes +4, m_pMeshTable +8; {mesh, bone})
                        if (rmodel < arena.dictionary.size()) {
                            const auto& e = arena.dictionary[rmodel];
                            std::printf("    rmodel dict %u type %08X size %u:", rmodel, e.type_id, e.size);
                            if (e.type_id == 0x00EB0001u && e.ptr + 52 <= bytes.size()) {
                                const auto table = be32v(bytes, e.ptr + 36), meshes = std::uint32_t(bytes[e.ptr + 50]) << 8 | bytes[e.ptr + 51];
                                std::printf(" %u meshes, table %08X:", meshes, table);
                                for (std::uint32_t m = 0; m < meshes && m < 16; ++m) {
                                    const std::size_t te = std::size_t(table) + 8 * m, abs = std::size_t(e.ptr) + te;
                                    if (te + 8 <= bytes.size()) std::printf(" [%08X %08X]", be32v(bytes, te), be32v(bytes, te + 4));
                                    if (abs + 8 <= bytes.size()) std::printf(" (rel %08X %08X)", be32v(bytes, abs), be32v(bytes, abs + 4));
                                }
                            }
                            std::printf("\n");
                        }
                        if (cmodel < arena.dictionary.size()) {
                            const auto& e = arena.dictionary[cmodel];
                            std::printf("    cmodel dict %u type %08X size %u: words", cmodel, e.type_id, e.size);
                            for (std::uint32_t w = 0; w < 6 && e.ptr + 4 * w + 4 <= bytes.size(); ++w) std::printf(" %08X", be32v(bytes, e.ptr + 4 * w));
                            if (e.ptr + 16 <= bytes.size()) {
                                const auto target = be32v(bytes, e.ptr + 12);
                                if (target < arena.dictionary.size()) {
                                    const auto& v = arena.dictionary[target];
                                    std::printf("; table[0] dict %u type %08X size %u:", target, v.type_id, v.size);
                                    for (std::uint32_t w = 0; w < 24 && v.ptr + 4 * w + 4 <= bytes.size() && 4 * w < v.size; ++w) std::printf(" %08X", be32v(bytes, v.ptr + 4 * w));
                                    for (std::uint32_t w = 0; w < 24 && v.ptr + 4 * w + 4 <= bytes.size() && 4 * w < v.size; ++w) {
                                        const auto x = be32v(bytes, v.ptr + 4 * w);
                                        if (x && x < arena.dictionary.size()) std::printf(" [w%u -> dict %u type %08X]", w, x, arena.dictionary[x].type_id);
                                    }
                                }
                            }
                            std::printf("\n");
                        }
                        for (const auto& mesh : arena.meshes) (void)mesh;
                        std::printf("    arena meshes (descriptor dict index):");
                        for (const auto& mesh : arena.meshes) std::printf(" %u", mesh.descriptor_dict_index);
                        std::printf("\n");
                    }
                }
            } catch (const std::exception&) {}
        }, true);
        std::printf("%zu instance objects, %zu instances\n", instance_objects, instances);
        for (const auto& [type, t] : types) std::printf("type %08X: %zu records, %zu bytes\n", type, t.first, t.second);
        return 0;
    }
    if (argc == 3 && std::string_view(argv[1]) == "--skate1-district") {
        // argv[2]: the Skate 1 disc image (read in place) or a data folder (resolve_skate1_data)
        const auto data = resolve_skate1_data(argv[2]);
        if (!data) { std::fprintf(stderr, "no Skate 1 world stream (content/world/stream/BAM.xst) in %s\n", argv[2]); return 2; }
        const auto district = load_skate1_district(*data);
        const auto& st = district.stats;
        std::printf("Skate 1 district: %zu models, %zu meshes, %zu textures, %zu collision meshes, %zu rails\n",
                    st.models, st.meshes, st.textures, st.collision_meshes, st.rails);
        std::printf("  %zu vertices, %zu triangles, %zu notes, %.0f ms\n", district.map.geometry.vertices.size(),
                    district.map.geometry.indices.size() / 3, district.notes.size(), st.total_ms);
        for (std::size_t i = 0; i < district.notes.size() && i < 5; ++i) std::printf("  %s\n", district.notes[i].c_str());
        for (const auto& n : district.notes) if (n.starts_with("skate 1 unlocks")) std::printf("  %s\n", n.c_str()); // ==== skate 1 unlocks ====
        { // the materials' shaders, texture roles and parameter names (what the renderer has to understand)
            std::map<std::string, std::size_t> shaders, roles, params;
            for (const auto& m : district.map.materials) {
                if (!m.retail) { ++shaders["(no retail record)"]; continue; }
                ++shaders[m.retail->shader];
                for (const auto& b : m.retail->bindings) ++roles[b.role];
                for (const auto& p : m.retail->parameters) ++params[p.name];
            }
            for (const auto& [name, count] : shaders) std::printf("  shader %-40s %zu\n", name.c_str(), count);
            for (const auto& [name, count] : roles) std::printf("  role %-20s %zu\n", name.c_str(), count);
            for (const auto& [name, count] : params) std::printf("  param %-30s %zu\n", name.c_str(), count);
        }
        return district.map.geometry.indices.empty() || st.collision_meshes == 0 ? 1 : 0;
    }
    if (argc < 4) { std::fprintf(stderr, "usage: skate3_district_check <data dir> <District> MAP.skate [--dump N] [--native]\n       skate3_district_check --skate1-spot-battles <Skate 1 data dir>\n"); return 2; }
    int dump = 3;
    bool native = false;
    for (int i = 4; i < argc; ++i) {
        if (std::string(argv[i]) == "--dump" && i + 1 < argc) dump = std::stoi(argv[++i]);
        else if (std::string(argv[i]) == "--native") native = true;
    }
    for (int i = 4; i < argc; ++i)
        if (std::string(argv[i]) == "--stream" && i + 2 < argc) { // ==== skate 2 world ==== any archive's world stream (Skate 2's worldbam.big BAM)
            WorldArchive world(WorldStreamLocation{argv[i + 1], argv[i + 2]});
            DistrictLoadOptions o;
            for (int k = i + 3; k < argc; ++k) {
                if (std::string(argv[k]) == "--no-textures") o.textures = false;
                if (std::string(argv[k]) == "--no-collision") o.collision = false;
            }
            const auto t0 = std::chrono::steady_clock::now();
            const District d = load_district(world, o);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            std::printf("stream %s (%s): %zu Pres cells, %zu Sim cells, %zu models, %zu meshes, %zu vertices, %zu triangles, %zu textures, "
                        "%zu collision meshes, %zu rails, %.1f MB read, %.0f ms (read %.0f decode %.0f assemble %.0f), notes %zu\n",
                        world.district().c_str(), d.map.name.c_str(), d.stats.pres_cells, d.stats.sim_cells, d.stats.models, d.stats.meshes,
                        d.map.geometry.vertices.size(), d.map.geometry.indices.size() / 3, d.map.textures.size(), d.stats.collision_meshes,
                        d.stats.rails, d.stats.bytes_read / 1048576.0, ms, d.stats.read_ms, d.stats.decode_ms, d.stats.assemble_ms, d.notes.size());
            std::map<std::string, std::size_t> note_kinds;
            for (const auto& n : d.notes) ++note_kinds[n.substr(0, std::min<std::size_t>(n.size(), 90))];
            std::size_t shown = 0;
            for (const auto& [n, c] : note_kinds) if (shown++ < 40) std::printf("  note x%zu %s\n", c, n.c_str());
            std::map<std::string, std::size_t> shaders;
            for (const auto& m : d.map.materials) ++shaders[m.retail ? m.retail->shader : std::string("-")];
            for (const auto& [s, n] : shaders) std::printf("  shader %s: %zu materials\n", s.c_str(), n);
            float lo[3]{1e9f, 1e9f, 1e9f}, hi[3]{-1e9f, -1e9f, -1e9f};
            for (const auto& p : d.map.geometry.vertices)
                for (int k = 0; k < 3; ++k) { lo[k] = std::min(lo[k], p.position[k]); hi[k] = std::max(hi[k], p.position[k]); }
            std::printf("  bounds %.1f %.1f %.1f .. %.1f %.1f %.1f\n", lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
            std::uint64_t texture_bytes = 0;
            for (const auto& [name, t] : d.textures) if (t) texture_bytes += t->data.size();
            std::printf("  texture originals %zu, %.1f MB; extensions:", d.textures.size(), texture_bytes / 1048576.0);
            for (const auto& ext : d.map.extensions) std::printf(" %.4s(%zu B)", ext.tag.data(), ext.payload.size());
            std::printf("\n");
            return 0;
        } else if (std::string(argv[i]) == "--proxy") { // the district's proxy stream (content/proxy<D>_100_Proxy.big) read like the district
            const std::string name = argv[2];
            WorldArchive full_world(argv[1], name);
            DistrictLoadOptions textures_only;
            textures_only.models = textures_only.collision = false;
            const District full = load_district(full_world, textures_only); // the district's textures, which the proxy models share
            const auto t0 = std::chrono::steady_clock::now();
            const auto proxy = load_proxy_district(argv[1], name, &full);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (!proxy) { std::printf("proxy %s: none\n", name.c_str()); return 1; }
            const District& d = *proxy;
            std::printf("proxy %s: %zu cells, %zu models, %zu meshes, %zu vertices, %zu triangles, %zu textures, %.1f MB read, %.0f ms, notes %zu\n",
                        d.map.name.c_str(), d.stats.pres_cells, d.stats.models, d.stats.meshes, d.map.geometry.vertices.size(),
                        d.map.geometry.indices.size() / 3, d.map.textures.size(), d.stats.bytes_read / 1048576.0, ms, d.notes.size());
            for (std::size_t n = 0; n < d.notes.size() && n < 5; ++n) std::printf("  note %s\n", d.notes[n].c_str());
            std::map<std::string, std::size_t> unresolved; // "<shader> <role>" -> bindings without a texture
            for (const auto& m : d.map.materials)
                if (m.retail) for (const auto& b : m.retail->bindings) if (!b.texture) ++unresolved[m.retail->shader + " " + b.role];
            for (const auto& [k, n] : unresolved) std::printf("  unresolved binding %s: %zu\n", k.c_str(), n);
            for (std::size_t k = 0; k < d.map.textures.size() && k < 4; ++k) std::printf("  texture name %s %ux%u\n", d.map.textures[k].name.c_str(), d.map.textures[k].width, d.map.textures[k].height);
            for (const auto& m : d.map.materials)
                if (m.retail && m.retail->shader == "proxyworld.default") {
                    for (const auto& p : m.retail->parameters) if (!p.values.empty() && p.values.front().find("0x") != std::string::npos) std::printf("  proxy param %s = %s\n", p.name.c_str(), p.values.front().c_str());
                    break;
                }
            std::map<std::string, std::size_t> shaders;
            for (const auto& m : d.map.materials) ++shaders[m.retail ? m.retail->shader : std::string("-")];
            for (const auto& [s, n] : shaders) std::printf("  shader %s: %zu materials\n", s.c_str(), n);
            std::map<std::string, std::size_t> per_cell;
            for (const auto& s : d.sources) ++per_cell[s.cell];
            std::printf("  meshes per cell: %zu cells, e.g. %s %zu\n", per_cell.size(), per_cell.empty() ? "-" : per_cell.begin()->first.c_str(),
                        per_cell.empty() ? 0 : per_cell.begin()->second);
            if (i + 1 < argc && std::string(argv[i + 1]) == "--cells") { // proxy cells against the full district's Pres cells (by the cell's x_z)
                DistrictLoadOptions models_only;
                models_only.textures = models_only.collision = false;
                WorldArchive again(argv[1], name);
                const District fd = load_district(again, models_only);
                const auto key = [](std::string c) { // "..._<x>_<z>_..." -> "<x>_<z>": the first two integer fields
                    const auto slash = c.find_last_of("/\\");
                    if (slash != std::string::npos) c = c.substr(slash + 1);
                    std::vector<std::string> parts;
                    std::string cur;
                    for (char ch : c) { if (ch == '_' || ch == '.') { parts.push_back(cur); cur.clear(); } else cur += ch; }
                    parts.push_back(cur);
                    std::vector<std::string> nums;
                    for (const auto& p : parts) if (!p.empty() && (std::isdigit(static_cast<unsigned char>(p[0])) || (p[0] == '-' && p.size() > 1))) nums.push_back(p);
                    return nums.size() >= 2 ? nums[0] + "_" + nums[1] : c;
                };
                std::set<std::string> full_cells;
                for (const auto& s : fd.sources) full_cells.insert(key(s.cell));
                std::printf("  full district: %zu Pres cells with models, e.g. %s -> %s; proxy e.g. %s -> %s\n", full_cells.size(),
                            fd.sources.empty() ? "-" : fd.sources[0].cell.c_str(), fd.sources.empty() ? "-" : key(fd.sources[0].cell).c_str(),
                            d.sources.empty() ? "-" : d.sources[0].cell.c_str(), d.sources.empty() ? "-" : key(d.sources[0].cell).c_str());
                float lo[3]{1e9f, 1e9f, 1e9f}, hi[3]{-1e9f, -1e9f, -1e9f};
                std::size_t only_cells = 0, only_tris = 0;
                std::set<std::string> counted;
                std::vector<char> only_material(d.map.materials.size() + 1, 0);
                for (std::size_t m = 0; m < d.sources.size(); ++m)
                    if (!full_cells.contains(key(d.sources[m].cell))) { only_material[m + 1] = 1; if (counted.insert(key(d.sources[m].cell)).second) ++only_cells; }
                const auto& v = d.map.geometry.vertices;
                for (std::size_t t = 0; t + 2 < d.map.geometry.indices.size(); t += 3)
                    if (only_material[v[d.map.geometry.indices[t]].material]) ++only_tris;
                for (const auto& p : v)
                    if (p.material < only_material.size() && only_material[p.material])
                        for (int k = 0; k < 3; ++k) { lo[k] = std::min(lo[k], p.position[k]); hi[k] = std::max(hi[k], p.position[k]); }
                std::printf("  proxy-only cells (no full-detail Pres cell): %zu, %zu triangles, bounds %.0f %.0f %.0f .. %.0f %.0f %.0f\n", only_cells, only_tris,
                            lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
            }
            return 0;
        } else if (std::string(argv[i]) == "--shaders") { // the district's materials per shader (triangles, bounds); a filter prefix may follow
            const std::string filter = i + 1 < argc ? argv[i + 1] : "";
            WorldArchive world(argv[1], argv[2]);
            DistrictLoadOptions o;
            o.textures = false;
            o.collision = false;
            const District d = load_district(world, o);
            struct Agg { std::size_t materials = 0, triangles = 0; float lo[3]{1e9f, 1e9f, 1e9f}, hi[3]{-1e9f, -1e9f, -1e9f}; };
            std::map<std::string, Agg> agg;
            std::vector<std::size_t> tri(d.map.materials.size());
            const auto& v = d.map.geometry.vertices;
            const auto& ix = d.map.geometry.indices;
            for (std::size_t t = 0; t + 2 < ix.size(); t += 3) if (const auto mi = v[ix[t]].material; mi && mi <= tri.size()) ++tri[mi - 1]; // one-based
            for (std::size_t m = 0; m < d.map.materials.size(); ++m) {
                const auto& mat = d.map.materials[m];
                const std::string s = mat.retail ? mat.retail->shader : std::string("-");
                if (!filter.empty() && !s.starts_with(filter)) continue;
                auto& a = agg[s];
                ++a.materials;
                a.triangles += tri[m];
            }
            for (const auto& p : v) {
                if (!p.material || p.material > d.map.materials.size()) continue;
                const auto& mat = d.map.materials[p.material - 1];
                const std::string s = mat.retail ? mat.retail->shader : std::string("-");
                const auto it = agg.find(s);
                if (it == agg.end()) continue;
                for (int k = 0; k < 3; ++k) { it->second.lo[k] = std::min(it->second.lo[k], p.position[k]); it->second.hi[k] = std::max(it->second.hi[k], p.position[k]); }
            }
            for (const auto& [s, a] : agg)
                std::printf("shader %s: %zu materials, %zu triangles, bounds %.1f %.1f %.1f .. %.1f %.1f %.1f\n", s.c_str(), a.materials, a.triangles, a.lo[0], a.lo[1],
                            a.lo[2], a.hi[0], a.hi[1], a.hi[2]);
            if (!filter.empty())
                for (std::size_t m = 0; m < d.map.materials.size(); ++m) {
                    const auto& mat = d.map.materials[m];
                    if (!mat.retail || !mat.retail->shader.starts_with(filter)) continue;
                    std::printf("  material %zu %s (%s) triangles %zu bindings", m, mat.name.c_str(), mat.retail->shader.c_str(), tri[m]);
                    for (const auto& b : mat.retail->bindings) std::printf(" %s", b.role.c_str());
                    std::printf("\n");
                }
            return 0;
        } else if (std::string(argv[i]) == "--rx2-info" && i + 2 < argc) { // one RX2 of an archive: materials (shader, texture refs), meshes, textures
            const BigArchive big(argv[i + 1]);
            const auto* e = big.find(argv[i + 2]);
            if (!e) { std::printf("not found\n"); return 1; }
            const auto bytes = big.read(*e);
            const Rx2Arena a = parse_rx2(bytes);
            for (std::size_t k = 0; k < a.materials.size(); ++k) {
                std::printf("material %zu: %s (%s)", k, a.materials[k].attributor_material.c_str(), a.materials[k].name.c_str());
                for (const auto& [n, id] : a.materials[k].texture_refs) std::printf(" %s=0x%016llx", n.c_str(), static_cast<unsigned long long>(id));
                std::printf("\n");
            }
            for (std::size_t k = 0; k < a.meshes.size(); ++k)
                std::printf("mesh %zu: material %d, %s, bounds %.1f %.1f %.1f .. %.1f %.1f %.1f\n", k, a.meshes[k].material_index ? int(*a.meshes[k].material_index) : -1,
                            a.meshes[k].attributor_material.c_str(), a.meshes[k].bounds[0], a.meshes[k].bounds[1], a.meshes[k].bounds[2], a.meshes[k].bounds[4],
                            a.meshes[k].bounds[5], a.meshes[k].bounds[6]);
            for (const auto& t : a.textures) std::printf("texture %s %ux%u format %u guid 0x%016llx\n", t.name.c_str(), t.width, t.height, t.format,
                                                       static_cast<unsigned long long>(t.guid.value_or(0)));
            return 0;
        } else if (std::string(argv[i]) == "--archive-originals") { // pro / AI / living-world bundles against marquee.big + livingworld.big
            const std::filesystem::path content = std::filesystem::path(argv[1]) / "content";
            const BigArchive marquee(content / "marquee.big"), living(content / "livingworld.big");
            const BigArchive* archives[] = {&marquee, &living};
            for (int k = i + 1; k < argc; ++k) {
                const std::filesystem::path p = argv[k];
                std::string character = p.stem().string();
                if (character.ends_with(".lod2")) character.resize(character.size() - 5);
                CasOriginalStats st;
                if (p.extension() == ".s3matx") {
                    auto maps = load_material_maps(p);
                    st = attach_archive_originals(archives, character, nullptr, &maps);
                } else {
                    auto model = load_skater_model(p);
                    st = attach_archive_originals(archives, character, &model, nullptr);
                }
                std::printf("%s: %zu textures, %zu matched (%.1f MB RGBA -> %.1f MB stored with mips), %zu candidates read, %zu decoded, %.0f ms\n",
                            p.filename().string().c_str(), st.textures, st.matched, st.rgba_bytes / 1048576.0, st.original_bytes / 1048576.0, st.candidates,
                            st.decoded, st.ms);
                for (const auto& u : st.unmatched) std::printf("  unmatched %s\n", u.c_str());
            }
            return 0;
        } else if (std::string(argv[i]) == "--big-list" && i + 2 < argc) { // entry names containing a text (no file contents)
            const BigArchive big(argv[i + 1]);
            for (const auto& e : big.entries())
                if (e.path.find(argv[i + 2]) != std::string::npos) std::printf("%8u %s\n", e.unpacked_size, e.path.c_str());
            return 0;
        } else if (std::string(argv[i]) == "--big-folders" && i + 1 < argc) { // entries per folder (no file contents)
            const BigArchive big(argv[i + 1]);
            std::map<std::string, std::pair<std::size_t, std::uint64_t>> folders;
            for (const auto& e : big.entries()) {
                std::string p = e.path;
                std::replace(p.begin(), p.end(), '\\', '/');
                const auto slash = p.rfind('/');
                auto& f = folders[slash == std::string::npos ? std::string(".") : p.substr(0, slash)];
                ++f.first;
                f.second += e.unpacked_size;
            }
            for (const auto& [name, f] : folders) std::printf("%6zu files %8.1f MB  %s\n", f.first, f.second / 1048576.0, name.c_str());
            return 0;
        } else if (std::string(argv[i]) == "--worlds") { // the world list from the game data against private/missions/worlds.tsv
            const auto t0 = std::chrono::steady_clock::now();
            const auto rows = load_world_rows(argv[1], find_dlc_bigs());
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            std::map<std::string, std::vector<std::string>> table;
            std::ifstream tsv(i + 1 < argc ? argv[i + 1] : "private/missions/worlds.tsv");
            for (std::string line; std::getline(tsv, line);) {
                if (line.empty() || line[0] == '#') continue;
                std::vector<std::string> f;
                std::size_t at = 0;
                for (std::size_t tab; (tab = line.find('\t', at)) != std::string::npos; at = tab + 1) f.push_back(line.substr(at, tab - at));
                f.push_back(line.substr(at));
                if (f.size() >= 9) table[f[0]] = f;
            }
            std::size_t same = 0, differ = 0, missing = 0;
            for (const auto& w : rows) {
                const auto it = table.find(w.world);
                if (it == table.end()) { ++missing; std::printf("  runtime only: %s\n", w.world.c_str()); continue; }
                const auto& f = it->second;
                const auto dash = [](const std::string& s) { return s.empty() ? std::string("-") : s; };
                std::string m = "-";
                if (w.start) { m.clear(); for (int k = 0; k < 16; ++k) { char b[48]; std::snprintf(b, sizeof b, "%s%.9g", k ? " " : "", (*w.start)[k]); m += b; } }
                std::vector<float> want;
                if (f[8] != "-") { std::istringstream s(f[8]); for (float v; s >> v;) want.push_back(v); }
                bool start_same = (f[8] == "-") == !w.start;
                if (start_same && w.start) for (int k = 0; k < 16 && k < static_cast<int>(want.size()); ++k) start_same = start_same && std::fabs(want[k] - (*w.start)[k]) < 1e-5f;
                const std::array<std::pair<const char*, bool>, 9> checks{{{"package", dash(w.package) == f[1]}, {"stream", dash(w.stream) == f[2]},
                    {"render_location", dash(w.render_location) == f[3]}, {"start_locator", dash(w.start_locator) == f[4]},
                    {"skate_park", (w.skate_park ? "1" : "0") == f[5]}, {"parks_tab", (w.parks_tab ? "1" : "0") == f[6]}, {"title", dash(w.title) == f[7]},
                    {"start", start_same}, {"park", dash(w.park) == (f.size() > 9 ? f[9] : std::string("-"))}}};
                std::string bad;
                for (const auto& [name, ok] : checks) if (!ok) bad += std::string(bad.empty() ? "" : ", ") + name;
                if (bad.empty()) { ++same; continue; }
                ++differ;
                std::printf("  %s differs in %s: runtime [%s|%s|%s|%s|%d|%d|%s|%s] tsv [%s|%s|%s|%s|%s|%s|%s]\n", w.world.c_str(), bad.c_str(), dash(w.package).c_str(),
                            dash(w.stream).c_str(), dash(w.render_location).c_str(), dash(w.start_locator).c_str(), w.skate_park, w.parks_tab, dash(w.title).c_str(),
                            dash(w.park).c_str(), f[1].c_str(), f[2].c_str(), f[3].c_str(), f[4].c_str(), f[5].c_str(), f[6].c_str(), f[7].c_str());
            }
            for (const auto& [name, f] : table)
                if (std::none_of(rows.begin(), rows.end(), [&](const WorldRow& w) { return w.world == name; })) { ++missing; std::printf("  tsv only: %s\n", name.c_str()); }
            std::printf("worlds: %zu rows from the game data in %.0f ms; %zu identical to worlds.tsv, %zu differ, %zu in only one\n", rows.size(), ms, same, differ, missing);
            return differ || missing ? 1 : 0;
        } else if (std::string(argv[i]) == "--palette") { // park / dropper models: the originals' level 0 against the RGBA decode
            const BigArchive parkassets(std::filesystem::path(argv[1]) / "content" / "parkassets.big");
            const BigArchive* archives[] = {&parkassets};
            const ParkModelLibrary library(archives);
            std::size_t models = 0, textures = 0, originals = 0, identical = 0, differ = 0, kept = 0;
            std::uint64_t rgba_bytes = 0, stored_bytes = 0;
            std::vector<std::string> diffs;
            for (const auto id : library.model_ids()) {
                ParkModelOptions rgba_options, original_options;
                original_options.original_textures = true;
                rgba_options.cache_textures = original_options.cache_textures = false;
                ParkModel a, b;
                try { a = library.load(id, rgba_options); b = library.load(id, original_options); } catch (const std::exception&) { continue; }
                ++models;
                for (std::size_t k = 0; k < a.map.textures.size() && k < b.map.textures.size(); ++k) {
                    const auto& ta = a.map.textures[k];
                    const auto& tb = b.map.textures[k];
                    ++textures;
                    if (!tb.original) { ++kept; continue; }
                    ++originals;
                    rgba_bytes += ta.rgba.size() * 4 / 3;
                    stored_bytes += tb.original->data.size();
                    std::vector<std::uint8_t> level;
                    for (std::uint32_t f = 0; f < tb.original->faces; ++f) { const auto face = decode_texture_level(*tb.original, 0, f); level.insert(level.end(), face.begin(), face.end()); }
                    if (level == ta.rgba) ++identical;
                    else { ++differ; if (diffs.size() < 8) diffs.push_back(ta.name + " " + std::to_string(ta.width) + "x" + std::to_string(ta.height)); }
                }
            }
            std::printf("park models: %zu models, %zu textures, %zu as originals (%zu level 0 identical to the RGBA decode, %zu differ), %zu kept RGBA; "
                        "RGBA with mips %.1f MB -> stored %.1f MB\n", models, textures, originals, identical, differ, kept, rgba_bytes / 1048576.0,
                        stored_bytes / 1048576.0);
            for (const auto& d : diffs) std::printf("  differs: %s\n", d.c_str());
            std::size_t objects = 0, oo = 0, oi = 0, od = 0;
            for (const auto& item : load_dropper_catalog(parkassets)) {
                try {
                    const auto a = load_dropper_object(parkassets, item, false), b = load_dropper_object(parkassets, item, true);
                    ++objects;
                    if (a.render.textures.empty() || b.render.textures.empty() || !b.render.textures[0].original) continue;
                    ++oo;
                    const auto level = decode_texture_level(*b.render.textures[0].original, 0);
                    const auto& rgba = a.render.textures[0].rgba;
                    if (level == rgba) { ++oi; continue; }
                    ++od;
                    if (od <= 3) { // how they differ: size, row order, per-byte
                        const auto& t = a.render.textures[0];
                        std::size_t flipped_same = 0, maxd = 0, n = 0;
                        const std::size_t pitch = std::size_t(t.width) * 4;
                        if (level.size() == rgba.size()) {
                            for (std::uint32_t y = 0; y < t.height; ++y)
                                flipped_same += std::memcmp(level.data() + y * pitch, rgba.data() + (t.height - 1 - y) * pitch, pitch) == 0;
                            for (std::size_t q = 0; q < rgba.size(); ++q) { const auto d = std::size_t(std::abs(int(level[q]) - int(rgba[q]))); maxd = std::max(maxd, d); n += d != 0; }
                        }
                        std::printf("  dropper %s: format %u %ux%u (original %ux%u), sizes %zu vs %zu, rows equal when flipped %zu / %u, bytes differing %zu (max %zu)\n",
                                    item.name.c_str(), static_cast<unsigned>(b.render.textures[0].original->format), t.width, t.height,
                                    b.render.textures[0].original->width, b.render.textures[0].original->height, level.size(), rgba.size(), flipped_same, t.height, n, maxd);
                    }
                } catch (const std::exception&) {}
            }
            std::printf("dropper objects: %zu, %zu diffuse as originals: %zu level 0 identical, %zu differ\n", objects, oo, oi, od);
            return 0;
        } else if (std::string(argv[i]) == "--cas-originals") { // character / board bundles (.s3skater / .s3matx) matched to their originals
            const auto sources = open_cas_sources(std::filesystem::path(argv[1]) / "content" / "createacharacter.big", find_dlc_bigs());
            for (int k = i + 1; k < argc; ++k) {
                const std::filesystem::path p = argv[k];
                CasOriginalStats st;
                if (p.extension() == ".s3matx") {
                    auto maps = load_material_maps(p);
                    st = attach_cas_originals(*sources, nullptr, &maps);
                } else {
                    auto model = load_skater_model(p);
                    st = attach_cas_originals(*sources, &model, nullptr);
                }
                std::printf("%s: %zu textures, %zu matched (%.1f MB RGBA -> %.1f MB stored with mips), %zu candidates read, %zu decoded, %.0f ms\n",
                            p.filename().string().c_str(), st.textures, st.matched, st.rgba_bytes / 1048576.0, st.original_bytes / 1048576.0, st.candidates,
                            st.decoded, st.ms);
                for (const auto& u : st.unmatched) std::printf("  unmatched %s\n", u.c_str());
            }
            return 0;
        } else if (std::string(argv[i]) == "--proxy-row") { // the world row's proxy stream fields (TU3 sub_828A1058), base + DLC vaults
            const std::filesystem::path data = argv[1];
            const auto packs = find_dlc_bigs();
            const auto db = load_attrib_database_with_dlc(data / "big" / "db.big", packs);
            for (int k = i + 1; k < argc; ++k) {
                const auto r = resolve_proxy_world_row(db, argv[k]);
                if (!r) { std::printf("%s: no world row\n", argv[k]); continue; }
                std::printf("%s: row %s base [%s] stream [%s] archive [%s] / [%s]\n", argv[k], r->row.c_str(), r->base.c_str(), r->stream.c_str(),
                            r->archive_dir.c_str(), r->archive_name.c_str());
            }
            return 0;
        } else if (std::string(argv[i]) == "--start") { // the district's start only (no package needed)
            const std::filesystem::path data = argv[1];
            const std::string name = argv[2];
            std::optional<DistrictStart> start;
            if (std::filesystem::is_regular_file(data / "content" / ("worldDIST_" + name + ".big"))) {
                const auto db = load_attrib_database(data / "big" / "db.big");
                const WorldArchive world(data, name);
                start = resolve_district_start(db, data, world.district());
            } else { // a DLC world: the pack holding its stream, the packs' vaults
                const auto packs = find_dlc_bigs();
                for (const auto& pack : packs)
                    for (const std::string& dir : {"DIST_" + name, name}) {
                        try {
                            const WorldArchive world(WorldStreamLocation{pack, dir});
                            const auto db = load_attrib_database_with_dlc(data / "big" / "db.big", packs);
                            start = resolve_district_start(db, data, world.district(), {pack});
                            std::printf("stream %s in %s\n", world.district().c_str(), pack.string().c_str());
                            goto resolved;
                        } catch (const std::exception&) {}
                    }
            }
        resolved:
            if (start) std::printf("start %s: %s (%s) %.4f %.4f %.4f heading %.5f\n", argv[2], start->locator.c_str(), start->source.c_str(), start->position[0],
                                   start->position[1], start->position[2], start->heading);
            else std::printf("start %s: unresolved\n", argv[2]);
            return start ? 0 : 1;
        } else if (std::string(argv[i]) == "--water") { // the world row's water model (load_world_water): meshes, shaders, unresolved bindings
            const std::filesystem::path data = argv[1];
            const auto db = load_attrib_database(data / "big" / "db.big");
            const auto t0 = std::chrono::steady_clock::now();
            const auto water = load_world_water(db, data / "big", std::string("DIST_") + argv[2]);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (!water) { std::printf("water %s: none\n", argv[2]); return 1; }
            const SkateMap& m = water->map;
            std::printf("water %s: %s + %s, %zu materials, %zu vertices, %zu triangles, %zu textures, %zu unresolved, %zu notes, %.0f ms\n", argv[2],
                        water->model.c_str(), water->texture_set.c_str(), m.materials.size(), m.geometry.vertices.size(), m.geometry.indices.size() / 3,
                        m.textures.size(), water->unresolved, water->notes.size(), ms);
            for (std::size_t n = 0; n < water->notes.size() && n < 5; ++n) std::printf("  note %s\n", water->notes[n].c_str());
            for (std::size_t k = 0; k < m.materials.size(); ++k) {
                const auto& mat = m.materials[k];
                if (!mat.retail) continue;
                std::printf("  material %zu %s:", k + 1, mat.retail->shader.c_str());
                for (const auto& b : mat.retail->bindings) {
                    std::printf(" %s=%u", b.role.c_str(), b.texture);
                    if (b.texture) std::printf("(%ux%u)", m.textures[b.texture - 1].width, m.textures[b.texture - 1].height);
                }
                for (const auto& p : mat.retail->parameters) std::printf(" %s=%s", p.name.c_str(), p.values.empty() ? "-" : p.values.front().c_str());
                std::printf("\n");
            }
            for (const char* name : {"ocean.default", "ocean.reflection"})
                if (const auto am = resolve_material(db, name)) {
                    std::printf("  %s: effect %s pass %s m_params", name, am->effect.value_or("-").c_str(), am->pass_name.c_str());
                    for (const auto& r : am->m_params) std::printf(" (%g %g %g %g)", r[0], r[1], r[2], r[3]);
                    std::printf("\n");
                }
            // each ocean.reflection mesh's bounds against the ocean.default surface's heights over the same x / z box
            const auto& v = m.geometry.vertices;
            const auto shader_of = [&](const SkateVertex& p) { const auto& mat = m.materials[p.material - 1]; return mat.retail ? mat.retail->shader : std::string(); };
            for (std::size_t k = 0; k < m.materials.size(); ++k) {
                if (!m.materials[k].retail || m.materials[k].retail->shader != "ocean.reflection") continue;
                float lo[3]{1e9f, 1e9f, 1e9f}, hi[3]{-1e9f, -1e9f, -1e9f};
                for (const auto& p : v) if (p.material == k + 1) for (int c = 0; c < 3; ++c) { lo[c] = std::min(lo[c], p.position[c]); hi[c] = std::max(hi[c], p.position[c]); }
                float olo = 1e9f, ohi = -1e9f;
                std::size_t n = 0;
                for (const auto& p : v)
                    if (shader_of(p) == "ocean.default" && p.position[0] >= lo[0] - 50 && p.position[0] <= hi[0] + 50 && p.position[2] >= lo[2] - 50 && p.position[2] <= hi[2] + 50) {
                        olo = std::min(olo, p.position[1]); ohi = std::max(ohi, p.position[1]); ++n;
                    }
                std::printf("  reflection %zu: %.1f %.2f %.1f .. %.1f %.2f %.1f; ocean vertices within 50 m: %zu, y %.2f .. %.2f\n", k + 1, lo[0], lo[1], lo[2], hi[0], hi[1],
                            hi[2], n, olo, ohi);
            }
            return 0;
        } else if (std::string(argv[i]) == "--world-row") { // every text field of the world row(s) of a stream; + every text value containing a needle
            const std::filesystem::path data = argv[1];
            const std::string want = lower_ascii(std::string("DIST_") + argv[2]);
            const std::string needle = i + 1 < argc ? lower_ascii(argv[i + 1]) : std::string();
            const auto db = load_attrib_database(data / "big" / "db.big");
            const std::uint64_t world_class = attrib_hash64("world"), stream_field = attrib_hash64("WorldStream");
            for (const auto& c : db.collections()) {
                const bool row = c.class_key == world_class && [&] {
                    const auto f = db.resolve_field(c, stream_field);
                    return f && f->value && f->value->is_text() && lower_ascii(f->value->text()) == want;
                }();
                for (const auto& f : db.resolve_all(c)) {
                    if (!f.value) continue;
                    std::string text;
                    try {
                        if (f.value->is_text()) text = f.value->text();
                        else if (f.value->array) for (const auto& s : f.value->text_array()) text += s + ";";
                    } catch (const std::exception&) { text.clear(); }
                    const bool hit = !needle.empty() && lower_ascii(text).find(needle) != std::string::npos;
                    if ((row && !text.empty()) || hit)
                        std::printf("%s %s/%s field %s (%016llx) = %s\n", row ? "row" : "hit", db.name(c.class_key).c_str(), db.name(c.key).c_str(),
                                    db.name(f.value->field).c_str(), static_cast<unsigned long long>(f.value->field), text.c_str());
                }
            }
            return 0;
        } else if (std::string(argv[i]) == "--sky") { // the world sky from the retail data, against private/retail-sky/<D>.s3skater
            const std::filesystem::path data = argv[1];
            const std::string name = argv[2];
            std::vector<std::filesystem::path> packs;
            std::string stream = "DIST_" + name;
            std::optional<AttribDatabase> db;
            if (std::filesystem::is_regular_file(data / "content" / ("worldDIST_" + name + ".big"))) db = load_attrib_database(data / "big" / "db.big");
            else {
                const auto all = find_dlc_bigs();
                for (const auto& pack : all)
                    for (const std::string& dir : {"DIST_" + name, name})
                        try { const WorldArchive w(WorldStreamLocation{pack, dir}); stream = w.district(); packs = {pack}; } catch (const std::exception&) {}
                db = load_attrib_database_with_dlc(data / "big" / "db.big", all);
            }
            const auto sky = load_world_sky(*db, data / "big", stream, packs);
            if (!sky) { std::printf("sky %s: none\n", name.c_str()); return 1; }
            std::printf("sky %s: %s + %s (%s), %zu vertices, %zu triangles, diffuse %ux%u, sun %ux%u\n", name.c_str(), sky->model.c_str(),
                        sky->texture_set.c_str(), sky->shader.c_str(), sky->vertices.size(), sky->indices.size() / 3, sky->textures[0].width,
                        sky->textures[0].height, sky->textures[1].width, sky->textures[1].height);
            const auto side = std::filesystem::path("private/retail-sky") / (name + ".s3skater");
            if (std::filesystem::is_regular_file(side)) {
                const auto s = load_skater_model(side);
                std::size_t pos = 0, uv = 0;
                for (std::size_t k = 0; k < std::min(s.vertices.size(), sky->vertices.size()); ++k) {
                    for (int c = 0; c < 3; ++c) pos += s.vertices[k].position[c] != sky->vertices[k].position[c];
                    for (int c = 0; c < 2; ++c) uv += std::fabs(s.vertices[k].uv[c] - sky->vertices[k].uv[c]) > 1e-6f;
                }
                std::printf("  sidecar: %zu vertices, %zu triangles, indices %s, position components differing %zu, uv components differing %zu, "
                            "textures %ux%u / %ux%u\n", s.vertices.size(), s.indices.size() / 3, s.indices == sky->indices ? "identical" : "differ", pos, uv,
                            s.textures.size() > 0 ? s.textures[0].width : 0, s.textures.size() > 0 ? s.textures[0].height : 0,
                            s.textures.size() > 1 ? s.textures[1].width : 0, s.textures.size() > 1 ? s.textures[1].height : 0);
                if (s.textures.size() > 1)
                    for (int k = 0; k < 2; ++k) { // level 0 decoded against the sidecar's RGBA
                        const auto rgba = decode_texture_level(*sky->textures[k].original, 0);
                        std::size_t differ = 0, maxd = 0;
                        for (std::size_t b = 0; b < std::min(rgba.size(), s.textures[k].rgba.size()); ++b) {
                            const std::size_t d = static_cast<std::size_t>(std::abs(int(rgba[b]) - int(s.textures[k].rgba[b])));
                            differ += d != 0;
                            maxd = std::max(maxd, d);
                        }
                        std::printf("  texture %d: %zu / %zu bytes differ (max %zu)\n", k, differ, rgba.size(), maxd);
                    }
            }
            return 0;
        } else if (std::string(argv[i]) == "--tex-scan") { // every Tex cell read whole: bytes, time, textures, cube maps and their cells
            WorldArchive world(argv[1], argv[2]);
            const AtocTable& table = world.table("Tex");
            std::unordered_map<std::uint64_t, const AtocRecord*> records;
            for (const auto& r : table.records) records.emplace(r.asset_id, &r);
            double read_ms = 0, parse_ms = 0;
            std::uint64_t bytes_total = 0;
            std::size_t cells = 0, textures = 0, cubes = 0;
            std::map<std::string, std::vector<std::string>> cube_cells;
            for (const auto& cell : world.cells("Tex")) {
                auto t0 = std::chrono::steady_clock::now();
                const auto bytes = world.read_cell_file(cell);
                read_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                t0 = std::chrono::steady_clock::now();
                bytes_total += bytes.size();
                ++cells;
                const SfilCell sfil = parse_sfil(bytes);
                for (const auto& e : sfil.entries) {
                    const auto r = records.find(e.asset_id);
                    if (r == records.end() || r->second->asset_type != kAtocTexture) continue;
                    std::uint32_t cpu = 0;
                    const auto data = decode_sfil_asset(bytes, e, r->second->total_size, &cpu);
                    for (const auto& t : parse_rx2(data).textures) {
                        ++textures;
                        if (t.dimension == 3) { ++cubes; cube_cells[t.name].push_back(cell); }
                    }
                }
                parse_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            }
            std::printf("TEX SCAN %s: %zu cells, %.1f MB, read %.0f ms, slot walk + decode %.0f ms, %zu textures, %zu cube copies\n", argv[2], cells,
                        bytes_total / 1048576.0, read_ms, parse_ms, textures, cubes);
            for (const auto& [name, where] : cube_cells) {
                std::printf("  cube %s in", name.c_str());
                for (const auto& c : where) std::printf(" %s", c.c_str());
                std::printf("\n");
            }
            return 0;
        }
    SkateLoadOptions lo;
    lo.decode_textures = false;
    SkateMap map = load_skate_map(argv[3], lo);
    if (native) {
        // the package as the viewer uses it: with the private .s3frames correction applied
        const auto frames = std::filesystem::path("private") / (map.name + ".s3frames");
        if (std::filesystem::is_regular_file(frames)) std::printf("package .s3frames patched %zu vertices\n", load_world_frames(map, frames));
        else std::printf("package has no private/%s.s3frames (run from the repo root to apply it)\n", map.name.c_str());
        return compare_native(argv[1], argv[2], map);
    }
    std::printf("package %s: materials %zu vertices %zu indices %zu textures %zu rails %zu doors %zu lights %zu routes %zu ext %zu env %zu spawn %g,%g,%g heading %g\n",
                map.name.c_str(), map.materials.size(), map.geometry.vertices.size(), map.geometry.indices.size(), map.textures.size(), map.rails.size(),
                map.doors.size(), map.lights.size(), map.routes.size(), map.extensions.size(), map.environment.size(), map.spawn[0], map.spawn[1], map.spawn[2], map.heading);
    for (const auto& e : map.extensions) std::printf("  extension %.4s schema %u bytes %zu\n", e.tag.data(), e.schema, e.payload.size());
    // material order: names "0x<asset id>_<mesh>"
    std::map<std::uint64_t, std::vector<std::pair<unsigned, unsigned>>> by_asset; // asset -> (mesh, material id)
    std::vector<std::uint64_t> asset_order;
    for (unsigned i = 0; i < map.materials.size(); ++i) {
        const auto& m = map.materials[i];
        if (m.name.size() < 20 || m.name.substr(0, 2) != "0x") continue;
        const auto asset = std::stoull(m.name.substr(2, 16), nullptr, 16);
        if (!by_asset.count(asset)) asset_order.push_back(asset);
        by_asset[asset].push_back({static_cast<unsigned>(std::stoul(m.name.substr(19))), i + 1});
    }
    std::printf("materials named by asset: %zu assets\n", by_asset.size());
    // first vertex of each material
    std::unordered_map<unsigned, std::size_t> first_vertex, vertex_count;
    for (std::size_t v = 0; v < map.geometry.vertices.size(); ++v) {
        const auto m = map.geometry.vertices[v].material;
        if (!first_vertex.count(m)) first_vertex[m] = v;
        ++vertex_count[m];
    }
    WorldArchive world(argv[1], argv[2]);
    std::vector<std::uint64_t> stream_order;
    int dumped = 0;
    world.for_each_asset("Pres", kAtocModel, [&](const StreamAsset& a) {
        stream_order.push_back(a.asset_id);
        const auto it = by_asset.find(a.asset_id);
        if (it == by_asset.end() || dumped >= dump) return;
        const Rx2Arena arena = parse_rx2(a.data);
        for (const auto& [mesh_index, material] : it->second) {
            if (dumped >= dump) break;
            ++dumped;
            const auto& m = map.materials[material - 1];
            const auto& mesh = arena.meshes.at(mesh_index);
            const auto& decl = arena.declarations.at(mesh.declaration_index);
            std::printf("\nMATERIAL %u %s flags %u fric %g colour %g,%g,%g rough %g tex %u,%u,%u,%u,%u ind %g alpha %u cut %g depth %d shader %s\n", material,
                        m.name.c_str(), m.flags, m.friction, m.colour[0], m.colour[1], m.colour[2], m.roughness, m.textures[0], m.textures[1], m.textures[2],
                        m.textures[3], m.textures[4], m.indirect_strength, m.alpha_mode, m.alpha_cutoff, m.depth_layer ? int(*m.depth_layer) : -1,
                        m.retail ? m.retail->shader.c_str() : "-");
            if (m.retail) {
                for (const auto& b : m.retail->bindings) std::printf("  binding %s tex %u uv %u clamp %d%d\n", b.role.c_str(), b.texture, b.uv_set, b.clamp_u, b.clamp_v);
                std::printf("  provenance %s\n", m.retail->provenance_json.c_str());
            }
            std::printf("  rx2 mesh %u: vertices %u stride %u decl %s tris %u; package vertices %zu\n", mesh_index, mesh.vertices.count, decl.stride(),
                        decl.key().c_str(), mesh.triangle_count(), vertex_count[material]);
            for (std::size_t k = 0; k < 2 && k < mesh.vertices.count; ++k) {
                const auto& pv = map.geometry.vertices[first_vertex[material] + k];
                std::printf("  pkg v%zu pos %.4f %.4f %.4f n %.4f %.4f %.4f uv %.5f %.5f lm %.5f %.5f dec %.5f %.5f tf %d %d %d %d\n", k, pv.position[0], pv.position[1],
                            pv.position[2], pv.normal[0], pv.normal[1], pv.normal[2], pv.uv[0], pv.uv[1], pv.lightmap_uv[0], pv.lightmap_uv[1], pv.decal_uv[0],
                            pv.decal_uv[1], pv.tangent_frame[0], pv.tangent_frame[1], pv.tangent_frame[2], pv.tangent_frame[3]);
                std::printf("  rx2 v%zu", k);
                for (const auto& e : decl.elements) {
                    const std::size_t at = std::size_t(mesh.vertices.data_offset) + k * decl.stride() + e.offset;
                    std::printf(" [u%u.%u f%u:", e.usage, e.usage_index, e.gpu_format());
                    for (unsigned w = 0; w < std::min<unsigned>(e.byte_size(), 16); w += 2) std::printf(" %04x", be16(a.data, at + w));
                    std::printf("]");
                }
                std::printf("\n");
            }
        }
    });
    // stream order vs package order
    std::size_t in_order = 0, k = 0;
    for (const auto id : stream_order) {
        if (k < asset_order.size() && asset_order[k] == id) { ++in_order; ++k; }
    }
    std::printf("\npackage assets %zu, stream model assets %zu, package order matches stream order for %zu leading assets\n", asset_order.size(),
                stream_order.size(), in_order);
    bool sorted_by_id = true;
    for (std::size_t i = 1; i < asset_order.size(); ++i) sorted_by_id = sorted_by_id && asset_order[i - 1] < asset_order[i];
    std::printf("package asset order sorted by id: %s; first package assets:", sorted_by_id ? "yes" : "no");
    for (std::size_t i = 0; i < 6 && i < asset_order.size(); ++i) std::printf(" %016llx", static_cast<unsigned long long>(asset_order[i]));
    std::printf("\nfirst stream assets:");
    for (std::size_t i = 0; i < 6 && i < stream_order.size(); ++i) std::printf(" %016llx", static_cast<unsigned long long>(stream_order[i]));
    std::printf("\n");

    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
