#include "skate3/assets/big_archive.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

int main(int argc, char** argv) {
    if (argc != 4) {
        std::cerr << "usage: skate3_big_extract <archive.big> <entry/path> <output-file>\n";
        return 2;
    }
    try {
        const skate3::assets::BigArchive archive(argv[1]);
        const auto* entry = archive.find(argv[2]);
        if (!entry) throw std::runtime_error(std::string("BIG entry not found: ") + argv[2]);
        const auto bytes = archive.read(*entry);
        std::ofstream out(argv[3], std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error(std::string("cannot open output: ") + argv[3]);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!out) throw std::runtime_error(std::string("failed writing output: ") + argv[3]);
        std::cout << entry->path << " -> " << argv[3] << " (" << bytes.size() << " bytes)\n";
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
