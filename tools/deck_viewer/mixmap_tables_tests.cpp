#include "../../viewer/src/mixmap_tables.hpp"

#include <cstdio>
#include <cstdlib>

int main() {
    using namespace skate3::viewer::audio;
    const MixMapTables t;
    auto check = [](bool ok, const char* message) {
        if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
    };
    check(t.mb_to_lin(0) == 32730 && t.mb_to_lin(-10000) == 0 && t.mb_to_lin(-602) == (32730 >> 1),
          "mB to Q15 conversion examples");
    check(t.lin_to_mb(32767) == -1 && t.lin_to_mb(16384) == -602 && t.lin_to_mb(1) == 601 - 602 * 15,
          "Q15 to mB conversion examples");
    check(t.lin_to_mb(0) == -10000 && t.lin_to_mb(40000) == -10000, "silent linear values use fallback");
    check(t.pow[601] == 16384 && t.curve[0] == 32767 && t.curve[511] == 0, "generated table endpoints");
    check(t.shape(0, 0) == 32766 && t.shape(32767, 0) == 0 && t.shape(1000, 8) == 31767 && t.shape(1000, 9) == 1000,
          "retail curve shape examples");
    check(t.shape(1000, 12) == 0, "unknown curve kind is silent");
    check(t.pitch_4096(0) == 4096 && t.pitch_4096(1200) == 8192 && t.pitch_4096(-1200) == 2048,
          "pitch conversion examples");
    check(mixmap_trunc(t.cents_ratio(-2) * 25000.0f) == 24971 &&
          mixmap_trunc(t.cents_ratio(-1) * 25000.0f) == 24985 &&
          mixmap_trunc(t.cents_ratio(-10000) * 25000.0f) == 77,
          "filter frequency conversion examples");
    std::puts("PASS: retail MixMap tables and fixed-point conversions");
}
