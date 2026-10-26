// S3SKEL01 skater profile reader. `--profile FILE` checks the private stock data.
#include "skate3/skater_profile.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace skate3::research;
unsigned checks = 0;
void require(bool ok, const char* why) { ++checks; if (!ok) throw std::runtime_error(why); }
void stock(const std::string& path) {
    const auto p = SkaterProfile::read(path);
    require(p.bones.size() == 24 && p.bones[0].name == "SKATEBOARD_ROOT", "24 PHYS_TPOSE bones; part 0 is the board root");
    bool finite = true; for (const auto& b : p.bones) for (float x : b.size()) finite = finite && std::isfinite(x) && x >= 0.f;
    require(finite, "Bone box sizes finite and non-negative");
    require(p.bone_index("skateboard_root") == 0 && p.bone_index("NO_SUCH_BONE") == -1, "Case-insensitive bone lookup");
    std::cout << "SKATER_PROFILE bones:";
    for (const auto& b : p.bones) std::cout << ' ' << b.name;
    std::cout << '\n';
}
} // namespace
int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string(argv[1]) == "--profile") stock(argv[2]);
        else if (argc != 1) { std::cerr << "Usage: skate3_skater_profile_tests [--profile FILE]\n"; return 2; }
        bool threw = false; try { SkaterProfile::read("nonexistent.s3skel"); } catch (const std::exception&) { threw = true; }
        require(threw, "Missing profile rejected");
        std::cout << "PASS " << checks << " skater profile checks\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << '\n'; return 1; }
}
