// Read-only diagnostic: decodes named RX2 textures (decode_rx2_texture) to binary PPM/PAM files for inspection.
// Usage: skate3_rx2_texture_dump <file.rx2> <out-dir> <name.Texture>...
#include "skate3/assets/rx2_ui_textures.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 4) {
        std::cerr << "usage: skate3_rx2_texture_dump <file.rx2> <out-dir> <name.Texture>...\n";
        return 2;
    }
    try {
        std::ifstream in(argv[1], std::ios::binary);
        const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        for (int i = 3; i < argc; ++i) {
            const auto t = skate3::assets::decode_rx2_texture(bytes, argv[i]);
            if (!t) { std::cout << argv[i] << ": not found\n"; continue; }
            const auto path = std::filesystem::path(argv[2]) / (std::string(argv[i]) + ".pam");
            std::ofstream out(path, std::ios::binary);
            out << "P7\nWIDTH " << t->width << "\nHEIGHT " << t->height << "\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
            out.write(reinterpret_cast<const char*>(t->rgba.data()), static_cast<std::streamsize>(t->rgba.size()));
            std::cout << argv[i] << ": " << t->width << 'x' << t->height << " -> " << path.string() << '\n';
        }
    } catch (const std::exception& e) {
        std::cerr << "ERROR " << e.what() << '\n';
        return 1;
    }
    return 0;
}
