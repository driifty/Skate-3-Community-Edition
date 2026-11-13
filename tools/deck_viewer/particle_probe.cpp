// Read-only diagnostic for the retail particle data (research/PARTICLES.md).
// Usage:
//   skate3_particle_probe <data dir> catalog            the particle catalogue as the port loads it
//   skate3_particle_probe <data dir> waypoints <World>   tEmitterWayPointData (0x00EB001C) records of one district
//   skate3_particle_probe <data dir> textures            particletextures.rx2 texture names / formats
//   skate3_particle_probe <data dir> class <name>        every collection of an Attribulator class, raw
// Prints derived facts only, never game bytes beyond short field dumps.
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/particles.hpp"
#include "skate3/assets/rx2_ui_textures.hpp"
#include "skate3/assets/rx2_world.hpp"

#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>

using namespace skate3::assets;

namespace {
std::uint32_t be32(const std::uint8_t* p) {
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | p[3];
}
float bef(const std::uint8_t* p) {
    const std::uint32_t u = be32(p);
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}
void dump_words(const std::uint8_t* p, std::size_t n) {
    for (std::size_t i = 0; i < n; i += 16) {
        std::printf("   +%04zx:", i);
        for (std::size_t k = i; k < i + 16 && k + 4 <= n; k += 4) std::printf(" %08X(%g)", be32(p + k), bef(p + k));
        std::printf("\n");
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::puts("usage: skate3_particle_probe <data dir> catalog|waypoints <World>|textures|class <name>");
        return 2;
    }
    try {
        const std::filesystem::path data = argv[1];
        const std::string mode = argv[2];
        if (mode == "class" && argc > 3) {
            const auto db = load_attrib_database(data / "big" / "db.big");
            const auto cls = attrib_hash64(argv[3]);
            for (const auto& c : db.collections()) {
                if (c.class_key != cls) continue;
                std::printf("coll %s (%016llX) parent %s\n", db.name(c.key).c_str(), static_cast<unsigned long long>(c.key),
                            db.name(c.parent).c_str());
                for (const auto& v : c.values) {
                    std::printf("  %s type %s size %zu:", db.name(v.field).c_str(), db.name(v.type).c_str(), v.raw.size());
                    if (v.is_text()) std::printf(" \"%s\"", v.text().c_str());
                    else if (v.array) {
                        std::printf(" array count %u stride %u\n", v.array->count, v.array->stride);
                        for (const auto& it : v.array->items) dump_words(it.data(), it.size());
                        continue;
                    } else
                        for (std::size_t i = 0; i + 4 <= v.raw.size() && i < 48; i += 4) std::printf(" %08X", be32(v.raw.data() + i));
                    std::printf("\n");
                }
            }
            return 0;
        }
        if (mode == "catalog") {
            const auto db = load_attrib_database(data / "big" / "db.big");
            const auto cat = load_particle_catalog(db);
            std::printf("%s\n", describe_particle_catalog(cat).c_str());
            return 0;
        }
        if (mode == "textures") {
            const BigArchive big(data / "big" / "miscboot.big");
            const auto* e = big.find("data/content/textures/particletextures.rx2");
            if (!e) throw std::runtime_error("particletextures.rx2 not in miscboot.big");
            const auto bytes = big.read(*e);
            const auto arena = parse_rx2(bytes, "particletextures.rx2");
            for (const auto& t : arena.textures) {
                std::printf("texture %-32s format %2u %ux%u tiled %d endian %u", t.name.c_str(), t.format, t.width, t.height,
                            t.tiled ? 1 : 0, t.endian);
                if (const auto rgba = decode_rx2_texture(bytes, t.name)) { // decoded statistics: mean colour and alpha, opaque coverage
                    double r = 0, g = 0, b = 0, a = 0;
                    std::size_t covered = 0, n = rgba->rgba.size() / 4;
                    for (std::size_t i = 0; i < n; ++i) {
                        r += rgba->rgba[4 * i]; g += rgba->rgba[4 * i + 1]; b += rgba->rgba[4 * i + 2]; a += rgba->rgba[4 * i + 3];
                        if (rgba->rgba[4 * i + 3] > 32) ++covered;
                    }
                    std::printf("  mean rgba %.0f %.0f %.0f %.0f, alpha>32 on %.1f%% of texels", r / n, g / n, b / n, a / n, 100.0 * covered / n);
                    if (argc > 3) { // write a PPM pair (colour, alpha) for a look
                        const std::string base = std::string(argv[3]) + "/" + t.name;
                        std::ofstream c(base + ".rgb.ppm", std::ios::binary), al(base + ".a.ppm", std::ios::binary);
                        c << "P6 " << rgba->width << ' ' << rgba->height << " 255\n";
                        al << "P5 " << rgba->width << ' ' << rgba->height << " 255\n";
                        for (std::size_t i = 0; i < n; ++i) { c.write(reinterpret_cast<const char*>(&rgba->rgba[4 * i]), 3); al.put(static_cast<char>(rgba->rgba[4 * i + 3])); }
                    }
                }
                std::printf("\n");
            }
            return 0;
        }
        if (mode == "types" && argc > 3) { // record-type histogram of every stream of one district
            WorldArchive world(data, argv[3]);
            for (const char* stream : {"Sim", "Pres", "Tex"}) {
                std::map<std::uint32_t, std::size_t> hist;
                std::size_t failed = 0;
                world.for_each_asset(stream, 0, [&](const StreamAsset& a) {
                    try {
                        for (const auto& d : parse_rx2(a.data, a.cell).dictionary) ++hist[d.type_id];
                    } catch (const std::exception&) {
                        ++failed;
                    }
                });
                std::printf("%s: %zu unparsed assets\n", stream, failed);
                for (const auto& [t, n] : hist) std::printf("  %08X %zu\n", t, n);
            }
            return 0;
        }
        if (mode == "rx2scan") { // every loose .rx2 under the data dir and every .rx2 entry of every BIG: record type 0x00EB001C
            std::size_t files = 0, hits = 0;
            const auto scan = [&](std::span<const std::uint8_t> bytes, const std::string& where) {
                ++files;
                try {
                    const auto arena = parse_rx2(bytes, where);
                    for (const auto& d : arena.dictionary)
                        if (d.type_id == 0x00EB001Cu) {
                            ++hits;
                            std::printf("HIT %s record at %llu size %u\n", where.c_str(), static_cast<unsigned long long>(d.ptr), static_cast<unsigned>(d.size));
                            if (hits <= 3) dump_words(bytes.data() + d.ptr, std::min<std::size_t>(d.size, 0x200));
                        }
                } catch (const std::exception&) {
                }
            };
            for (const auto& e : std::filesystem::recursive_directory_iterator(data)) {
                if (!e.is_regular_file()) continue;
                const auto ext = e.path().extension().string();
                if (ext == ".rx2" || ext == ".RX2") {
                    std::ifstream in(e.path(), std::ios::binary);
                    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
                    scan(bytes, e.path().string());
                } else if (ext == ".big" || ext == ".BIG") {
                    try {
                        const BigArchive big(e.path());
                        for (const auto& be : big.entries()) {
                            const auto& p = be.path;
                            if (p.size() < 4 || (p.compare(p.size() - 4, 4, ".rx2") != 0 && p.compare(p.size() - 4, 4, ".RX2") != 0)) continue;
                            try { scan(big.read(be), e.path().filename().string() + ":" + p); } catch (const std::exception&) {}
                        }
                    } catch (const std::exception&) {
                    }
                }
            }
            std::printf("rx2 files %zu, 0x00EB001C records %zu\n", files, hits);
            return 0;
        }
        if (mode == "bigwaypoints" && argc > 3) { // every stream directory of any BIG (missions.big, DLC packs)
            const std::filesystem::path big_path = argv[3];
            std::set<std::string> dirs;
            {
                const BigArchive big(big_path);
                for (const auto& e : big.entries()) {
                    const auto slash = e.path.rfind('/');
                    if (slash != std::string::npos && e.path.size() > 4 && e.path.compare(e.path.size() - 4, 4, ".xsf") == 0)
                        dirs.insert(e.path.substr(0, slash));
                }
            }
            std::size_t records = 0;
            for (const auto& dir : dirs) {
                try {
                    WorldArchive world(WorldStreamLocation{big_path, dir});
                    world.for_each_asset("Sim", 0, [&](const StreamAsset& a) {
                        try {
                            for (const auto& d : parse_rx2(a.data, a.cell).dictionary)
                                if (d.type_id == 0x00EB001Cu) {
                                    ++records;
                                    std::printf("%s %s size %u\n", dir.c_str(), a.cell.c_str(), static_cast<unsigned>(d.size));
                                    if (records <= 2) dump_words(a.data.data() + d.ptr, std::min<std::size_t>(d.size, 0x180));
                                }
                        } catch (const std::exception&) {
                        }
                    });
                } catch (const std::exception&) {
                }
            }
            std::printf("dirs %zu records %zu\n", dirs.size(), records);
            return 0;
        }
        if (mode == "waypoints" && argc > 3) {
            WorldArchive world(data, argv[3]);
            std::size_t records = 0;
            const auto stats = world.for_each_asset("Sim", 0, [&](const StreamAsset& a) {
                Rx2Arena arena;
                try {
                    arena = parse_rx2(a.data, a.cell);
                } catch (const std::exception&) {
                    return;
                }
                for (const auto& d : arena.dictionary) {
                    if (d.type_id != 0x00EB001Cu) continue;
                    ++records;
                    std::printf("cell %s asset %016llX record size %u\n", a.cell.c_str(), static_cast<unsigned long long>(a.asset_id),
                                static_cast<unsigned>(d.size));
                    if (records <= 3) dump_words(a.data.data() + d.ptr, std::min<std::size_t>(d.size, 0x200));
                    try {
                        const auto wp = parse_emitter_waypoints(std::span<const std::uint8_t>(a.data.data() + d.ptr, d.size));
                        for (const auto& g : wp.groups)
                            std::printf("  group %-40s attrib %016llX guid %016llX waypoints %zu\n", g.name.c_str(),
                                        static_cast<unsigned long long>(g.attrib_key), static_cast<unsigned long long>(g.guid),
                                        g.points.size());
                    } catch (const std::exception& ex) {
                        std::printf("  parse failed: %s\n", ex.what());
                    }
                }
            });
            std::printf("records %zu (cells %zu assets %zu)\n", records, stats.cells, stats.unique_assets);
            return 0;
        }
        std::puts("unknown mode");
        return 2;
    } catch (const std::exception& e) {
        std::printf("ERROR %s\n", e.what());
        return 1;
    }
}
