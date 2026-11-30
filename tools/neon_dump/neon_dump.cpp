// Local research tool (not shipped): lists a retail district's materials (shader, textures, parameters) to find the lit signs.
#include "skate3/assets/world_district.hpp"
#include <iostream>
#include <map>
#include "skate3/assets/custom_cosmetics.hpp"
#include <algorithm>
#include <filesystem>
using namespace skate3::assets;
int main(int argc, char** argv) {
    if (argc < 3) { std::cerr << "neon_dump <data_dir> <district>\n"; return 2; }
    WorldArchive a(argv[1], argv[2]);
    DistrictLoadOptions o; o.textures = argc > 4; o.collision = false; o.flip_rows = false;
    auto d = load_district(a, o);
    std::map<std::string, int> counts;
    for (std::size_t i = 0; i < d.map.materials.size(); ++i) {
        const auto& m = d.map.materials[i];
        if (!m.retail) continue;
        counts[m.retail->shader]++;
        std::cout << i << "\t" << m.retail->shader << "\t" << m.name;
        for (const auto& b : m.retail->bindings)
            std::cout << "\t" << b.role << "=" << (b.texture ? d.map.textures[b.texture - 1].name : std::string("-"));
        for (const auto& p : m.retail->parameters) {
            std::cout << "\t" << p.name << "=";
            for (const auto& v : p.values) std::cout << v << ",";
        }
        std::cout << "\n";
    }
    if (argc > 4) { // export the decoded textures whose name holds argv[4] to argv[3]
        std::filesystem::create_directories(argv[3]);
        { int k = 0; for (auto& [n, t] : d.textures) if (k++ < 5) std::cerr << "T " << n << " " << (t ? 1 : 0) << '\n'; }
        std::cerr << "TEXTURES " << d.textures.size() << " map " << d.map.textures.size() << "\n";
        std::map<std::string, std::string> wanted; // hex id -> readable name (from the materials' parameter values)
        for (const auto& m : d.map.materials) {
            if (!m.retail) continue;
            for (const auto& p : m.retail->parameters)
                for (const auto& v : p.values) {
                    std::string lo = v; std::transform(lo.begin(), lo.end(), lo.begin(), ::tolower);
                    const auto at = lo.rfind("_0x");
                    if (lo.find(argv[4]) == std::string::npos || at == std::string::npos) continue;
                    wanted[lo.substr(at + 1, 18)] = v.substr(0, at);
                }
        }
        for (const auto& [name, tex] : d.textures) {
            std::string lo = name; std::transform(lo.begin(), lo.end(), lo.begin(), ::tolower);
            if (!wanted.contains(lo) || !tex) continue;
            try {
                SkateTexture t; t.name = name; t.width = tex->levels[0].width; t.height = tex->levels[0].height;
                t.rgba = decode_texture_level(*tex, 0);
                write_png_file(std::filesystem::path(argv[3]) / (wanted[lo] + "_" + name + ".png"), t);
            } catch (const std::exception& e) { std::cerr << name << ": " << e.what() << '\n'; }
        }
    }
    for (auto& [s, c] : counts) std::cerr << "SHADER " << s << " " << c << "\n";
}
