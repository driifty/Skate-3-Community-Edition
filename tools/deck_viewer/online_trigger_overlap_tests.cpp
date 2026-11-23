// SPDX-License-Identifier: GPL-3.0-only
// ==== online ==== online_trigger_overlap.hpp against the Skate 2 Rust game: player 1 leaving the start volume
// 0x2c701706001501be of skate_univ_01 in an online S.K.A.T.E. round (2026-11-15). The tester points are the port's own
// skater as the Rust game logged its MissionFrame facts (Rust prints the shortest round-trip f32, so these are the exact
// bits); the Rust game's exit came with tick 1895. The volume is as the port's ONLINE_CHALLENGE log printed it (6 decimals).
#include "online_trigger_overlap.hpp"

#include <cmath>
#include <cstdio>

namespace {

struct Facts {
    int tick;
    online_trigger::V3 base, top, com;
};

// online: inputs frame @T: MissionFrame { player: 1, ... } of the Rust log, ticks 1885 to 1899.
constexpr Facts kFacts[] = {
    {1885, {158.7355f, 64.02945f, -191.0036f}, {158.82942f, 65.53483f, -191.09962f}, {158.67122f, 64.93889f, -191.06815f}},
    {1886, {158.79388f, 64.029434f, -190.94925f}, {158.88867f, 65.50434f, -191.05858f}, {158.72112f, 64.91997f, -191.02213f}},
    {1887, {158.85226f, 64.02946f, -190.89494f}, {158.95103f, 65.469604f, -191.01628f}, {158.7735f, 64.89827f, -190.97491f}},
    {1888, {158.91068f, 64.029434f, -190.84065f}, {159.0133f, 65.43397f, -190.97205f}, {158.82642f, 64.87581f, -190.927f}},
    {1889, {158.96904f, 64.02946f, -190.78629f}, {159.07664f, 65.39583f, -190.92365f}, {158.88058f, 64.851265f, -190.8771f}},
    {1890, {159.02742f, 64.029434f, -190.73198f}, {159.14037f, 65.3542f, -190.87593f}, {158.93509f, 64.824326f, -190.82733f}},
    {1891, {159.08583f, 64.02944f, -190.67769f}, {159.20403f, 65.31056f, -190.82867f}, {158.98961f, 64.79615f, -190.77768f}},
    {1892, {159.1442f, 64.02944f, -190.62335f}, {159.26505f, 65.267235f, -190.78247f}, {159.04382f, 64.76739f, -190.72836f}},
    {1893, {159.2026f, 64.02944f, -190.56903f}, {159.33078f, 65.19693f, -190.74023f}, {159.09647f, 64.721756f, -190.68127f}},
    {1894, {159.26103f, 64.02944f, -190.51474f}, {159.39561f, 65.16478f, -190.69687f}, {159.15f, 64.7032f, -190.63106f}},
    {1895, {159.31941f, 64.02946f, -190.46046f}, {159.44994f, 65.20485f, -190.6467f}, {159.20361f, 64.73214f, -190.57585f}},
    {1896, {159.37784f, 64.029434f, -190.40614f}, {159.49754f, 65.25655f, -190.59381f}, {159.25479f, 64.77025f, -190.52031f}},
    {1897, {159.43622f, 64.02944f, -190.35184f}, {159.54053f, 65.30652f, -190.5451f}, {159.3026f, 64.80954f, -190.46678f}},
    {1898, {159.49461f, 64.02946f, -190.29753f}, {159.59116f, 65.35379f, -190.49648f}, {159.35481f, 64.85223f, -190.41333f}},
    {1899, {159.55307f, 64.029434f, -190.24326f}, {159.64998f, 65.39504f, -190.44362f}, {159.41371f, 64.8925f, -190.3577f}},
};
constexpr int kRustExitTick = 1895;

skate3::assets::ArenaTriggerVolume start_volume() {
    skate3::assets::ArenaTriggerVolume v;
    v.instance_id = 0x2c701706001501beull;
    v.rows = {{{0.707127f, 0.000013f, -0.707086f}, {0.000020f, 1.000000f, 0.000038f}, {0.707086f, -0.000041f, 0.707127f},
               {154.857864f, 64.658501f, -194.642365f}}};
    v.half_extent = {6.271370f, 3.298803f, 5.468720f};
    v.fatness = 0.f;
    // The item's m_BBox is not in the log: the box's own world bounds (the authored one is at least this large).
    for (std::size_t i = 0; i < 3; ++i) {
        float reach = 0.f;
        for (std::size_t k = 0; k < 3; ++k) reach += std::fabs(v.rows[k][i]) * v.half_extent[k];
        v.aabb_min[i] = v.rows[3][i] - reach - 0.01f;
        v.aabb_max[i] = v.rows[3][i] + reach + 0.01f;
    }
    return v;
}

int failures = 0;
void check(bool ok, const char* what, int tick) {
    if (ok) return;
    ++failures;
    std::printf("FAIL %s (tick %d)\n", what, tick);
}

} // namespace

int main() {
    const auto volume = start_volume();
    using namespace online_trigger;
    for (const Facts& f : kFacts) {
        const bool overlaps = tester_overlaps(f.base, f.top, f.com, volume);
        const Tester t = generate_tester(f.base, f.top, f.com);
        const GpPrimitive cylinder = tester_primitive(t), box = box_primitive(volume);
        const Separating s = best_separating_direction(cylinder, box, cylinder_box_separating_candidates(cylinder, box));
        std::printf("tick %d overlap %d separation %.9g\n", f.tick, overlaps ? 1 : 0, static_cast<double>(s.separation));
        check(overlaps == (f.tick < kRustExitTick), f.tick < kRustExitTick ? "should overlap" : "should not overlap", f.tick);
    }
    // a standing skater at the box's centre, and one 50 m away
    const V3 c = volume.rows[3];
    check(tester_overlaps({c[0], c[1] - 1.f, c[2]}, {c[0], c[1] + 0.7f, c[2]}, {c[0], c[1], c[2]}, volume), "centre should overlap", 0);
    check(!tester_overlaps({c[0] + 50.f, c[1] - 1.f, c[2]}, {c[0] + 50.f, c[1] + 0.7f, c[2]}, {c[0] + 50.f, c[1], c[2]}, volume),
          "far point should not overlap", 0);
    std::printf(failures ? "online_trigger_overlap: %d failures\n" : "online_trigger_overlap: ok\n", failures);
    return failures ? 1 : 0;
}
