#include "skate3/collision.hpp"
#include "skate3/physics_probe.hpp"
#include <chrono>
#include <exception>
#include <iomanip>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string(argv[1]) == "--replay-physics") {
            using namespace skate3::research;
            const auto snapshot=read_snapshot(argv[2]);
            const auto differences=compare(snapshot.expected,replay(snapshot,host_ieee_candidate()));
            std::cout << "PHYSICS_PROBE backend=host_ieee_candidate origin="
                      << (snapshot.origin==Origin::synthetic?"synthetic":"external_unverified")
                      << " kernel=" << static_cast<std::uint32_t>(snapshot.kernel)
                      << " mismatched_words=" << differences.size() << '\n';
            for (std::size_t i=0;i<differences.size() && i<8;++i) {
                const auto& d=differences[i];
                std::cout << "word=" << d.output_word << " expected=0x" << std::hex
                          << std::setw(8) << std::setfill('0') << d.expected
                          << " actual=0x" << std::setw(8) << d.actual << std::dec << '\n';
            }
            std::cout << "This checks isolated kernels, not full-body integration or Xbox parity.\n";
            return differences.empty()?0:4;
        }
        if (argc != 3 || std::string(argv[1]) != "--inspect-collision") {
            std::cout << "Skate 3 C++ physics-first research harness (Easy target)\n"
                         "Usage: skate3_lab --inspect-collision <map.s3collision>\n"
                         "       skate3_lab --replay-physics <capture.s3physics>\n"
                         "Loads original collision; not a playable skating simulation yet.\n";
            return argc == 1 ? 0 : 2;
        }
        const auto start = std::chrono::steady_clock::now();
        skate3::CollisionWorld world(skate3::load_collision_asset(argv[2]));
        const auto& asset = world.asset();
        std::cout << std::setprecision(9) << "COLLISION_READY map=" << asset.name
                  << " triangles=" << asset.triangles.size() << " meshes=" << asset.mesh_names.size()
                  << " filtered_meshes=" << asset.filtered_meshes << '\n'
                  << "decoded_fnv64=" << std::hex << std::setw(16) << std::setfill('0') << skate3::collision_fingerprint(asset.triangles) << std::dec << '\n'
                  << "spawn=" << asset.spawn.x << ',' << asset.spawn.y << ',' << asset.spawn.z
                  << " heading=" << asset.heading << '\n';
        const auto hit = world.debug_raycast({asset.spawn.x,asset.spawn.y+10.f,asset.spawn.z},{0,-1,0},1000.f);
        if (hit) {
            const auto& triangle = asset.triangles[hit->triangle];
            std::cout << "DEBUG_GROUND point=" << hit->point.x << ',' << hit->point.y << ',' << hit->point.z
                      << " surface=" << triangle.surface << " group=" << triangle.group
                      << " mesh=" << asset.mesh_names.at(triangle.mesh) << '\n';
        } else std::cout << "DEBUG_GROUND no hit (not a retail contact verdict)\n";
        std::cout << "load_and_index_ms=" << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count() << '\n';
        return hit ? 0 : 3;
    } catch (const std::exception& e) { std::cerr << "ERROR: " << e.what() << '\n'; return 1; }
}
