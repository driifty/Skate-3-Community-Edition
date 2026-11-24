// ==== replay ==== track.hpp: a clip's recorded frames written as a track and read back show the same presentation (bodies and
// camera to the bit, the skater's joints within the packing's 0.1 mm / rotation precision, the living world's actors as packed),
// a recorder keeps the frames of a history tick range, and a damaged track is refused.
#include "skate3/replay/track.hpp"

#include <cmath>
#include <cstdio>

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); ++failures; }
}
skate3::render::Mat4 turn(float a, float x, float y, float z) {
    const float c = std::cos(a), s = std::sin(a);
    return {c, 0.f, -s, 0.f, 0.f, 1.f, 0.f, 0.f, s, 0.f, c, 0.f, x, y, z, 1.f};
}
} // namespace

int main() {
    using namespace skate3::replay;
    Recorder rec;
    for (std::uint64_t t = 0; t < 120; ++t) {
        skate3::render::TransformSnapshot snap;
        skate3::render::BodyTransform b;
        b.stable_id = 7;
        b.position[0] = 300.f + static_cast<float>(t) * 0.1f;
        b.rotation[1] = 0.5f;
        snap.bodies.push_back(b);
        std::vector<skate3::render::Mat4> joints{turn(0.1f * static_cast<float>(t), 301.f, 75.f, -418.f), turn(0.3f, 300.5f, 76.f, -418.25f)};
        skate3::render::FreeFlyCamera cam;
        cam.position = {298.f, 77.f, -420.f};
        cam.yaw = 0.25f;
        rec.stamp(1000 + t);
        rec.capture_with(static_cast<double>(t) / 60.0, t == 0, snap, joints, cam, {300.f, 75.5f, -418.f}, [&] {
            Actors a;
            a.recorded = true;
            a.shown.push_back(math::pack_actor(3, {turn(0.2f, 310.f, 75.f, -410.f), turn(0.4f, 310.f, 76.f, -410.f)}));
            a.looks.push_back({1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f});
            return a;
        });
    }
    const auto clip = rec.range(1030, 1090);
    check(clip.size() == 60 && clip.front().tick == 1030 && clip.back().tick == 1089, "the frames of ticks 1030..1089");
    const auto bytes = encode_track(clip);
    const auto back = decode_track(bytes);
    check(back.size() == clip.size(), "as many frames back");
    bool same = back.size() == clip.size();
    float worst = 0.f;
    for (std::size_t i = 0; same && i < back.size(); ++i) {
        const auto& a = clip[i];
        const auto& b = back[i];
        same = a.tick == b.tick && a.time == b.time && a.cut == b.cut && a.snapshot.bodies.size() == b.snapshot.bodies.size()
               && a.snapshot.bodies[0].position[0] == b.snapshot.bodies[0].position[0] && a.snapshot.bodies[0].rotation[1] == b.snapshot.bodies[0].rotation[1]
               && b.camera && b.camera->position.x == a.camera->position.x && b.camera->yaw == a.camera->yaw && a.hips.y == b.hips.y
               && b.actors.recorded && b.actors.shown.size() == 1 && b.actors.shown[0].instance == 3 && b.actors.shown[0].joints.size() == 2
               && b.actors.looks.size() == 1 && b.actors.looks[0][5] == 1.f && a.joints.size() == b.joints.size();
        for (std::size_t j = 0; same && j < a.joints.size(); ++j)
            for (std::size_t k = 0; k < 16; ++k) worst = std::max(worst, std::abs(a.joints[j][k] - b.joints[j][k]));
    }
    check(same, "ticks, times, bodies, camera, hips and actors come back");
    check(worst < 2e-4f, "the skater's joints within the packing's precision");
    std::printf("track: %zu frames, %zu bytes (%zu a frame), joint error %g\n", back.size(), bytes.size(), bytes.size() / back.size(), static_cast<double>(worst));
    Recorder played;
    played.load(back);
    check(played.size() == back.size() && played.first() == back.front().time, "a recorder plays the track's frames");
    bool refused = false;
    try { (void)decode_track(std::span<const std::uint8_t>(bytes.data(), bytes.size() / 2)); } catch (const std::exception&) { refused = true; }
    check(refused, "a track cut short is refused");
    if (failures == 0) std::printf("track_tests: all passed\n");
    return failures == 0 ? 0 : 1;
}
