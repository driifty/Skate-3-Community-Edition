// C++ port of tools/skater_rig_export/main.rs (same output, no Rust dependency).
// Initial RIG_TPOSE global transforms of the 24 PHYS_TPOSE bones, i.e. the SkeletonData pose
// gathered by 82BD6F7C..6FC4 (B input of GetPartFrame 82BD9878): bind pose (no motion),
// sqt_to_matrix then compose_hierarchy_in_place, using this repository's animation modules.
// Output S3RIG01 (and optionally S3PAREN01), floats as raw hex bits:
//   S3RIG01 / REFERENCE RIG_TPOSE / SOURCE <bank sha256>
//   PART <part> <name> <hierarchy index> <16 words: rows X, Y, Z, translation>
// Usage: skate3_skater_rig_export ASSET_ROOT PHYS_TPOSE.txt NEW_RIG [NEW_PARENTS]
//   ASSET_ROOT holds private/stock/data/anim/{OnBoard,OffBoard}.abin (the retail banks).
#include "skate3/anim/animation_banks.hpp"
#include "skate3/anim/animation_frames.hpp"
#include "skate3/anim/pose_math.hpp"
#include "skate3/anim/sqt.hpp"

#include <algorithm>
#include <bit>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
bool iequal(const std::string& a, const std::string& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
           });
}
std::string hex(float v) {
    char buffer[9];
    std::snprintf(buffer, sizeof buffer, "%08x", std::bit_cast<std::uint32_t>(v));
    return buffer;
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 4 && argc != 5) {
            std::cerr << "Usage: skate3_skater_rig_export ASSET_ROOT PHYS_TPOSE.txt NEW_RIG [NEW_PARENTS]\n";
            return 2;
        }
        if (std::filesystem::exists(argv[3]) || (argc == 5 && std::filesystem::exists(argv[4])))
            throw std::runtime_error("Refusing existing output");
        using namespace skate3::anim;
        const auto banks = AnimationBanks::load(argv[1]);
        const auto frames = AnimationFrames::from_banks(banks);

        // PHYS_TPOSE bone names in record order (tools/prepare_physics_profiles.py).
        std::vector<std::string> bones;
        std::ifstream tpose(argv[2]);
        for (std::string line; std::getline(tpose, line);) {
            std::istringstream fields(line);
            std::string tag, name;
            if (fields >> tag >> name && tag == "BONE") bones.push_back(name);
        }
        if (bones.size() != 24) throw std::runtime_error("PHYS_TPOSE must have 24 bones");

        const auto& bind = frames.named_pose("RIG_TPOSE");
        if (bind.samples.size() != frames.parents.size()) throw std::runtime_error("RIG_TPOSE size mismatch");
        std::vector<Matrix> globals;
        globals.reserve(bind.samples.size());
        for (const auto& words : bind.samples) globals.push_back(sqt_to_matrix(sqt_from_words(words)));
        compose_hierarchy_in_place(frames.parents, 0, globals);

        const auto find = [&](const std::string& name) {
            for (std::size_t i = 0; i < frames.bone_names.size(); ++i)
                if (iequal(frames.bone_names[i], name)) return i;
            throw std::runtime_error("bone " + name + " not in the bank hierarchy");
        };
        std::vector<std::size_t> indices;
        for (const auto& b : bones) indices.push_back(find(b));

        std::string out = "S3RIG01\nREFERENCE RIG_TPOSE\nSOURCE " + frames.source_sha256 + "\n";
        std::string parents_out = "S3PAREN01\nSOURCE " + frames.source_sha256 + "\n";
        for (std::size_t part = 0; part < bones.size(); ++part) {
            const auto index = indices[part];
            out += "PART " + std::to_string(part) + " " + bones[part] + " " + std::to_string(index);
            for (const auto& row : globals[index])
                for (const float v : row) out += " " + hex(v);
            out += "\n";
            std::int32_t parent = frames.parents[index], physical = -1;
            std::size_t visited = 0;
            while (parent != -1) {
                const auto ancestor = static_cast<std::size_t>(parent);
                if (parent < 0 || ancestor >= frames.parents.size() || visited >= frames.parents.size())
                    throw std::runtime_error("invalid/cyclic hierarchy");
                const auto hit = std::find(indices.begin(), indices.end(), ancestor);
                if (hit != indices.end()) { physical = static_cast<std::int32_t>(hit - indices.begin()); break; }
                parent = frames.parents[ancestor];
                ++visited;
            }
            parents_out += "PART " + std::to_string(part) + " " + bones[part] + " " + std::to_string(physical) + "\n";
        }
        std::ofstream(argv[3], std::ios::binary) << out;
        if (argc == 5) std::ofstream(argv[4], std::ios::binary) << parents_out;
        std::cout << "Exported 24 RIG_TPOSE part transforms\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
}
