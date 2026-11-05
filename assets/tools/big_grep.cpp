// Read-only diagnostic: lists the entries of EB BIG archives whose decoded bytes contain a string.
// Usage: skate3_big_grep <text> <archive.big>...
#include "skate3/assets/big_archive.hpp"
#include <algorithm>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: skate3_big_grep <text> <archive.big>...\n";
        return 2;
    }
    std::string needle = argv[1];
    if (needle.rfind("hex:", 0) == 0) { // binary needle: hex:2C701707002600AB
        std::string bytes;
        for (std::size_t i = 4; i + 1 < needle.size(); i += 2) bytes.push_back(static_cast<char>(std::stoi(needle.substr(i, 2), nullptr, 16)));
        needle = bytes;
    }
    for (int a = 2; a < argc; ++a) {
        try {
            const skate3::assets::BigArchive archive(argv[a]);
            for (const auto& entry : archive.entries()) {
                try {
                    const auto bytes = archive.read(entry);
                    const auto hit = std::search(bytes.begin(), bytes.end(), needle.begin(), needle.end(),
                                                 [](auto x, char y) { return static_cast<unsigned char>(x) == static_cast<unsigned char>(y); });
                    if (hit != bytes.end()) std::cout << argv[a] << '\t' << entry.path << '\t' << (hit - bytes.begin()) << '\n';
                } catch (const std::exception& e) {
                    std::cerr << argv[a] << '\t' << entry.path << "\tERROR " << e.what() << '\n';
                }
            }
        } catch (const std::exception& e) {
            std::cerr << "ERROR " << argv[a] << ": " << e.what() << '\n';
        }
    }
    return 0;
}
