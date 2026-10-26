// Physical skater body construction (82BE4900). `--profile FILE` builds the
// private stock S3SKEL02 profile and prints a per-part table.
#include "skate3/skater_body.hpp"
#include <bit>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace skate3::research;
unsigned checks = 0;
void require(bool ok, const char* why) { ++checks; if (!ok) throw std::runtime_error(why); }
float f(std::uint32_t w) { return std::bit_cast<float>(w); }
std::uint32_t u(float x) { return std::bit_cast<std::uint32_t>(x); }

void synthetic() {
    const auto q = reference_query_candidate();
    // Half extents (1,2,3), radius 0: moments (b2+c2)/3 etc., volume 8abc.
    const auto m = box_moments({u(1.f), u(2.f), u(3.f)}, 0, q);
    require(m.moments[0] == u(13.f * f(0x3eaaaaab)) && m.moments[1] == u(10.f * f(0x3eaaaaab)) && m.moments[2] == u(5.f * f(0x3eaaaaab)),
            "Box moments are (b2+c2)/3, (a2+c2)/3, (a2+b2)/3");
    require(m.volume == u(48.f), "Box volume is 8abc");
    // Degenerate axis floors at max(x,y,z)*0.05.
    const auto d = box_moments({u(1.f), u(0.f), u(1.f)}, 0, q);
    require(f(d.moments[2]) > f(0x3eaaaaab) * 1.f, "Thin box axis floored by 0.05*max extent");
}

void stock(const std::string& path) {
    const auto p = SkaterProfile::read(path);
    const auto b = build_skater_body(p, reference_query_candidate());
    require(b.parts[0].shape == SkaterShape::capsule && b.parts[0].base_mass == 0x3a83126f && b.parts[0].volume == 0,
            "Root is a capsule with fixed base mass 0.001 and zero COM volume");
    bool drag_zero = true; for (const auto& r : b.parts) drag_zero = drag_zero && r.inertia[8] == 0 && r.inertia[9] == 0;
    require(drag_zero, "82BE7280 leaves linear/angular drag 0 on all 26 parts (82BE5180's 30 is overwritten)");
    bool finite = true;
    float animated = 0, ragdoll = 0;
    std::puts("SKATER_BODY part name shape volume base animated invI.x invI.y invI.z sph");
    for (unsigned i = 0; i < 26; ++i) {
        const auto& r = b.parts[i];
        for (unsigned k : {0u, 1u, 2u, 4u, 5u}) finite = finite && std::isfinite(f(r.inertia[k])) && f(r.inertia[k]) > 0.f;
        animated += f(r.animated_mass); ragdoll += f(r.ragdoll_mass);
        std::printf("SKATER_BODY %2u %-16s %u %10.6g %10.6g %10.6g %10.6g %10.6g %10.6g %10.6g\n", i,
                    i < 24 ? p.bones[i].name.c_str() : (i == 24 ? "COM" : "COM_LIFTED"), unsigned(r.shape),
                    f(r.volume), f(r.base_mass), f(r.animated_mass), f(r.inertia[0]), f(r.inertia[1]), f(r.inertia[2]), f(r.inertia[5]));
    }
    std::printf("SKATER_BODY total animated %.6g ragdoll %.6g\n", animated, ragdoll);
    const auto w = skater_com_weights(b, reference_query_candidate());
    float sum = 0; for (auto x : w.fractional) sum += f(x);
    require(w.fractional[0] == 0 && std::fabs(sum - 1.f) < 1e-5f, "COM weights: root 0, fractions sum to 1");
    std::printf("SKATER_COM %08x", w.total);
    for (auto x : w.fractional) std::printf(" %08x", x);
    std::puts("");
    // Same line format as tools/compare_skater_body_reference (Rust differential).
    for (unsigned i = 0; i < 26; ++i) {
        const auto& r = b.parts[i];
        std::printf("SKATER_WORDS %u %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x\n", i, r.inertia[0], r.inertia[1], r.inertia[2],
                    r.inertia[4], r.inertia[5], r.ragdoll_inverse_inertia[0], r.ragdoll_inverse_inertia[1], r.ragdoll_inverse_inertia[2],
                    r.inverse_mass_animated, r.inverse_mass_ragdoll);
    }
    require(finite, "All 26 parts have finite positive inverse inertia, inverse mass and spherical inertia");
}
} // namespace

int main(int argc, char** argv) {
    try {
        synthetic();
        if (argc == 3 && std::string(argv[1]) == "--profile") stock(argv[2]);
        else if (argc != 1) { std::cerr << "Usage: skate3_skater_body_tests [--profile FILE]\n"; return 2; }
        std::cout << "PASS " << checks << " skater body checks\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << '\n'; return 1; }
}
