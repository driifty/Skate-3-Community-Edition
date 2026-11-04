// C++ port of tools/ollie_clip_export/main.rs (same output, no Rust dependency).
// Stock animation trees/clips for the T_Ollie runner, one record per line, floats as raw hex bits:
//   TREE PHASEBLEND <name> <parameter> <n> <child...>
//   CLIP <name> <fps> <frames> <base_speed> <flags> <attribute count>
//   ATTR <name> <kind> <begin> <end> <payload count> <word...>
// Usage: skate3_ollie_clip_export ASSET_ROOT NEW_OUT NAME...
#include "skate3/anim/animation_banks.hpp"
#include "skate3/anim/animation_metadata.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
std::string hex(std::uint32_t w) {
    char buffer[9];
    std::snprintf(buffer, sizeof buffer, "%08x", w);
    return buffer;
}

void walk(const skate3::anim::AnimationMetadata& meta, const std::string& name, std::string& out,
          std::vector<std::string>& seen) {
    for (const auto& s : seen)
        if (s == name) return;
    seen.push_back(name);
    const auto tree = meta.tree(name);
    if (const auto* const* clip = std::get_if<const skate3::anim::ClipMetadata*>(&tree)) {
        const auto& c = **clip;
        out += "CLIP " + c.name + " " + hex(c.fps_bits) + " " + hex(c.frames_bits) + " " + hex(c.base_speed_bits) + " " +
               hex(c.flags_word) + " " + std::to_string(c.attributes.size()) + "\n";
        for (const auto& a : c.attributes) {
            out += "ATTR " + a.name + " " + std::to_string(a.type_id) + " " + hex(a.begin_bits) + " " + hex(a.end_bits) +
                   " " + std::to_string(a.payload_words.size()) + " ";
            for (std::size_t i = 0; i < a.payload_words.size(); ++i) out += (i ? " " : "") + hex(a.payload_words[i]);
            out += "\n";
        }
    } else if (const auto* const* blend = std::get_if<const skate3::anim::PhaseBlendMetadata*>(&tree)) {
        const auto& b = **blend;
        out += "TREE PHASEBLEND " + b.name + " " + b.parameter + " " + std::to_string(b.children.size()) + " ";
        for (std::size_t i = 0; i < b.children.size(); ++i) out += (i ? " " : "") + b.children[i];
        out += "\n";
        for (const auto& child : b.children) walk(meta, child, out, seen);
    } else {
        throw std::runtime_error(name + ": tree kind not supported by this export");
    }
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 4) { std::cerr << "Usage: skate3_ollie_clip_export ASSET_ROOT NEW_OUT NAME...\n"; return 2; }
        if (std::filesystem::exists(argv[2])) throw std::runtime_error("Refusing existing output");
        const auto meta = skate3::anim::AnimationBanks::load(argv[1]).metadata();
        std::string out = "S3CLIPS1\n";
        std::vector<std::string> seen;
        for (int i = 3; i < argc; ++i) walk(meta, argv[i], out, seen);
        std::ofstream(argv[2], std::ios::binary) << out;
        std::cout << "Exported " << seen.size() << " records\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
}
