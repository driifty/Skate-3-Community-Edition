#include "../../viewer/src/mixmap_format.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: skate3_mixmap_format_tests <MixMapSK8.mxb>\n");
        return 2;
    }
    const auto bytes = [&] {
        std::ifstream in(argv[1], std::ios::binary);
        if (!in) throw std::runtime_error("cannot open MixMap file");
        return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {});
    }();
    auto check = [](bool ok, const char* message) {
        if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
    };
    try {
        const auto mix = skate3::viewer::audio::MixMapFile::parse(bytes);
        check(mix.slots.size() == 14, "retail MixMapSK8 has fourteen slots");
        std::size_t sections = 0, products = 0, lookups = 0, sums = 0, outputs = 0, envelopes = 0;
        for (const auto& section : mix.slots) {
            if (!section) continue;
            ++sections;
            products += section->products.size();
            lookups += section->lookups.size();
            sums += section->sums.size();
            outputs += section->outputs.size();
            envelopes += section->envelopes.size();
        }
        check(sections > 0 && products > 0 && lookups > 0 && sums > 0 && outputs > 0 && envelopes > 0,
              "retail file contains every supported MixMap record family");
        bool rejected_truncated = false;
        try {
            (void)skate3::viewer::audio::MixMapFile::parse(std::span<const std::uint8_t>(bytes).first(10));
        } catch (const skate3::viewer::audio::MixMapFormatError&) {
            rejected_truncated = true;
        }
        check(rejected_truncated, "truncated MixMap header is rejected with a format error");
        std::printf("PASS: MixMap id=%08X sections=%zu products=%zu lookups=%zu sums=%zu outputs=%zu envelopes=%zu\n",
                    mix.id, sections, products, lookups, sums, outputs, envelopes);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "MixMap parse failed: %s\n", e.what());
        return 1;
    }
}
