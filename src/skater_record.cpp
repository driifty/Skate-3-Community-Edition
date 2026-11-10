#include "skate3/skater_record.hpp"
#include "skater_frames.hpp"

namespace skate3::research {
using listing::V;
namespace {
listing::Machine machine(const SkaterSpawnOps& ops) { listing::Machine m{ops.vector}; m.dot4_policy = ops.dot4; return m; }
V lanes(const BodyWords& b, unsigned n) { return {b[n], b[n + 1], b[n + 2], b[n + 3]}; }
constexpr std::uint32_t velocity_scale = 0x426fffff; // 822F860C, f31 at 82BEBD84
}

PoseWords skater_part_transform(const PoseWords& local, const BodyWords& body, const SkaterSpawnOps& ops) {
    const auto m = machine(ops);
    PoseWords b{};
    skater_frames::put(b, 0, lanes(body, 16)); skater_frames::put(b, 1, lanes(body, 20));
    skater_frames::put(b, 2, lanes(body, 24)); skater_frames::put(b, 3, lanes(body, 4));
    return skater_frames::compose(m, b, local); // 82585CCC..5D6C
}

void update_physical_record(SkaterPhysicalRecord& r, const PoseWords& board_frame, const SkaterSpawn& s,
                            const SkaterComWeights& weights, const SkaterSpawnOps& ops) {
    const auto m = machine(ops);
    const V scale{velocity_scale, velocity_scale, velocity_scale, velocity_scale};
    r.timestep_word = 0x3C888889; // 82BEBD38..BD54: lis -32248 / lfs 18888 = 820849C8 (1/60) -> +5220
    for (unsigned i = 0; i < 26; ++i) {
        r.pose[i] = i == 0 ? board_frame : skater_part_transform(s.parts[i].local_mass_frame, s.parts[i].body, ops);
        const V t = skater_frames::row(r.pose[i], 3);
        const V velocity = m.mul(m.sub(t, r.positions[i]), scale); // 82BEBDD4..DE8 / BE74..BE78
        r.velocity_changes[i] = m.sub(velocity, r.velocities[i]);
        r.velocities[i] = velocity;
        r.positions[i] = t;
    }
    V com{}, com_velocity{}; // 82BEC1E8: zero accumulators, 24 weighted parts
    for (unsigned i = 0; i < 24; ++i) {
        const auto w = m.spltw(V{weights.fractional[i], 0, 0, 0}, 0);
        com = m.madd(skater_frames::row(r.pose[i], 3), w, com);
        com_velocity = m.madd(r.velocities[i], w, com_velocity);
    }
    r.centre_of_mass = com;
    r.centre_of_mass_velocity = com_velocity;
}

void seed_com_publication(SkaterComPublication& p, const SkaterSpawn& s) {
    p.centre_of_mass = skater_frames::row(s.parts[23].requested, 3);
}

void publish_centre_of_mass(SkaterComPublication& p, const VectorWords& com, std::uint32_t dt, bool flag_0x400,
                            const SkaterSpawnOps& ops) {
    const auto m = machine(ops);
    const vmx::Ops o{ops.vector.feature};
    p.previous = p.centre_of_mass;
    p.centre_of_mass = com;
    const auto inverse = o.reciprocal2(dt); // vrefp + two refinements (82BDA01C..A03C)
    p.velocity = m.mul(V{inverse, inverse, inverse, inverse}, m.sub(com, p.previous));
    if (flag_0x400) p.previous = com;
}
}
