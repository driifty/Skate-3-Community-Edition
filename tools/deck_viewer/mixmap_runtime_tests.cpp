#include "../../viewer/src/mixmap_runtime.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: skate3_mixmap_runtime_tests <MixMapSK8.mxb>\n");
        return 2;
    }
    try {
        std::ifstream in(argv[1], std::ios::binary);
        if (!in) throw std::runtime_error("cannot open MixMapSK8.mxb");
        const std::vector<std::uint8_t> bytes(std::istreambuf_iterator<char>(in), {});
        auto map = skate3::viewer::audio::MixMapRuntime::from_bytes(bytes);
        const std::array<std::size_t, 6> expected{547, 853, 635, 350, 240, 1044};
        if (map.counts() != expected || map.controller_count() != 247 || map.output_blocks() != 154) {
            std::fprintf(stderr, "FAIL: graph census [%zu,%zu,%zu,%zu,%zu,%zu], controllers=%zu outputs=%zu\n",
                         map.counts()[0], map.counts()[1], map.counts()[2], map.counts()[3], map.counts()[4], map.counts()[5],
                         map.controller_count(), map.output_blocks());
            return 1;
        }
        using namespace skate3::viewer::audio::mixmap_keys;
        if (!map.has_controller(master) || !map.has_controller(ambience) || !map.has_controller(emitter(0))) {
            std::fprintf(stderr, "FAIL: required retail sound controllers are missing\n");
            return 1;
        }
        for (std::size_t id = 1; id <= 4; ++id) map.set_input(master, id, 32767);
        for (int i = 0; i < 5; ++i) map.tick(1.0f / 60.0f);
        if (map.level(master, 0) != 14568 || map.level(emitter(0), 4) != 16365 || map.pitch_4096(emitter(0), 5) != 4096 ||
            map.filter_hz(emitter(0), 6) != 24971 || map.level(emitter(0), 8) != 0 ||
            map.pitch_4096(ambience, 2) != 4096 || map.filter_hz(ambience, 3) != 24971 || map.ticks() != 5) {
            std::fprintf(stderr, "FAIL: free-skate output sample master=%d emitter=(%d,%d,%d) ambience=(%d,%d) ticks=%llu\n",
                         map.level(master, 0), map.level(emitter(0), 4), map.pitch_4096(emitter(0), 5), map.filter_hz(emitter(0), 6),
                         map.pitch_4096(ambience, 2), map.filter_hz(ambience, 3), static_cast<unsigned long long>(map.ticks()));
            return 1;
        }
        const auto bed_db = map.tables().lin_to_mb(map.level(ambience, 0));
        if (std::abs(bed_db + 1100) >= 20) {
            std::fprintf(stderr, "FAIL: ambience bed output %d mB\n", bed_db);
            return 1;
        }
        std::printf("PASS: retail MixMap graph + free-skate outputs (%zu controllers, bed=%d mB)\n", map.controller_count(), bed_db);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "MixMap runtime build failed: %s\n", e.what());
        return 1;
    }
}
