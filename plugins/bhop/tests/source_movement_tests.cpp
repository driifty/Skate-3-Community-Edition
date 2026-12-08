// SPDX-License-Identifier: GPL-3.0-only
// ==== First Person Bhop ==== ctest bhop_movement: the Source movement (source_movement.hpp) on a made-up world of planes: the jump's
// height, the run speed and the stop, a wall stops and slides, a ramp slide, and the two bunny hops: CS:GO air strafing gains speed
// (holding forward does not), Half-Life 2 back hopping speeds up (hopping forward does not).
#include "source_movement.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace {

using namespace bhop;

int failures = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++failures;
}

// A solid half-space: points with dot(p, normal) < offset are inside.
struct Plane {
    V3 normal;
    float offset;
};
// A sphere swept against the planes (the first contact it moves into).
Sweep world(std::vector<Plane> planes) {
    return [planes](V3 a, V3 b, float r) -> std::optional<Hit> {
        const V3 d = b - a;
        std::optional<Hit> best;
        for (const auto& p : planes) {
            const float approach = dot(d, p.normal);
            if (approach >= 0.f) continue;
            const float distance = dot(a, p.normal) - p.offset - r;
            float t = distance / -approach;
            if (t > 1.f) continue;
            if (t < 0.f) {
                if (distance < -2.f * r) continue; // (behind it)
                t = 0.f;
            }
            if (!best || t < best->fraction) best = Hit{t, p.normal};
        }
        return best;
    };
}
const Plane kFloor{{0.f, 1.f, 0.f}, 0.f};

float ticks_for(const Mover& m, float seconds) { return seconds * m.style().tick_rate; }

void jump_height() {
    for (const auto& style : {csgo_style(), half_life_2_style()}) {
        Mover m(style, world({kFloor}));
        State s;
        m.reset(s, {0.f, 0.f, 0.f});
        Command idle;
        for (int i = 0; i < 20; ++i) m.tick(s, idle, false); // settle on the floor
        check(s.on_ground, style.name + ": stands on the floor");
        Command jump;
        jump.jump = true;
        float top = 0.f;
        int air = 0;
        m.tick(s, jump, false);
        for (int i = 0; i < 200 && !s.on_ground; ++i, ++air) { m.tick(s, idle, false); top = std::max(top, s.origin.y); }
        const float expected = style.jump_impulse * style.jump_impulse / (2.f * style.gravity) * kUnit; // v^2 / 2g
        std::printf("     %s jump: %.3f m high (v^2/2g %.3f m), %d ticks in the air\n", style.name.c_str(), top, expected, air);
        check(top > expected * 0.85f && top < expected * 1.05f, style.name + ": the jump's height");
        check(s.on_ground, style.name + ": lands");
    }
}

void run_and_stop() {
    Mover m(csgo_style(), world({kFloor}));
    State s;
    m.reset(s, {0.f, 0.01f, 0.f});
    Command run;
    run.forward_move = 450.f;
    for (int i = 0; i < ticks_for(m, 2.f); ++i) m.tick(s, run, false);
    const float speed = length_2d(s.velocity) / kUnit;
    std::printf("     CS:GO run: %.1f u/s, at z %.2f m\n", speed, s.origin.z);
    check(speed > 249.f && speed < 250.5f, "CS:GO: runs at 250 u/s (the knife)");
    check(s.velocity.z > 0.f && std::fabs(s.velocity.x) < 1e-3f, "yaw 0 runs along +z");
    Command idle;
    int stop = 0;
    for (; stop < 200 && length_2d(s.velocity) > 0.f; ++stop) m.tick(s, idle, false);
    std::printf("     stopped after %d ticks\n", stop);
    check(stop > 5 && stop < 40, "CS:GO: friction stops a run in about a third of a second");
    // strafing right (D) goes the screen's right: forward x up
    State r;
    m.reset(r, {0.f, 0.01f, 0.f});
    Command right;
    right.side_move = 450.f;
    for (int i = 0; i < 30; ++i) m.tick(r, right, false);
    check(r.origin.x < -0.1f && std::fabs(r.origin.z) < 1e-3f, "D at yaw 0 goes -x (FreeFlyCamera::right)");
}

void wall() {
    // a wall at x = 3 (solid beyond it)
    Mover m(csgo_style(), world({kFloor, Plane{{-1.f, 0.f, 0.f}, -3.f}}));
    State s;
    m.reset(s, {0.f, 0.01f, 0.f});
    Command run;
    run.yaw = kPi * 0.5f; // +x
    run.forward_move = 450.f;
    for (int i = 0; i < 128; ++i) m.tick(s, run, false);
    std::printf("     wall: stopped at x %.3f (wall 3, radius %.3f)\n", s.origin.x, m.radius());
    check(s.origin.x < 3.f - m.radius() + 1e-3f && s.origin.x > 3.f - m.radius() - 0.05f, "stops at the wall");
    // into it at 45 degrees: slides along it
    State g;
    m.reset(g, {0.f, 0.01f, 0.f});
    run.yaw = kPi * 0.25f;
    for (int i = 0; i < 192; ++i) m.tick(g, run, false);
    std::printf("     wall slide: x %.3f z %.3f speed %.1f u/s\n", g.origin.x, g.origin.z, length_2d(g.velocity) / kUnit);
    check(g.origin.x < 3.f && g.origin.z > 4.f && g.velocity.z > 0.f, "slides along the wall");
}

void ramp_slide() {
    // a 35 degree ramp going up along +z from z = 0, met at speed in the air: the player shoots up it without friction
    const float a = 35.f * kPi / 180.f;
    Mover m(csgo_style(), world({kFloor, Plane{{0.f, std::cos(a), -std::sin(a)}, 0.f}}));
    State s;
    m.reset(s, {0.f, 0.f, -3.f});
    s.origin.y = 0.5f;
    s.velocity = {0.f, 0.f, 20.f}; // 20 m/s
    Command idle;
    float top = 0.f;
    for (int i = 0; i < 64; ++i) { m.tick(s, idle, false); top = std::max(top, s.origin.y); }
    std::printf("     ramp: rose to %.2f m\n", top);
    check(top > 2.f, "a fast run into a ramp slides up it");
}

float bhop(const Style& style, const char* mode, float seconds, float* min_speed = nullptr) {
    Mover m(style, world({kFloor}));
    State s;
    m.reset(s, {0.f, 0.01f, 0.f});
    Bot bot;
    bot.mode = mode;
    float yaw = 0.f, lowest = 1e9f;
    for (int i = 0; i < ticks_for(m, seconds); ++i) {
        const Command c = bot.next(s, m, yaw);
        yaw = c.yaw;
        m.tick(s, c, true);
        if (bot.time > 2.f) lowest = std::min(lowest, length_2d(s.velocity) / kUnit);
    }
    if (min_speed) *min_speed = lowest;
    const float speed = length_2d(s.velocity) / kUnit;
    std::printf("     %s %s: %.0f u/s after %.0f s, %u jumps\n", style.name.c_str(), mode, speed, seconds, s.jumps);
    return speed;
}

void bunny_hops() {
    float low = 0.f;
    const float csgo_strafe = bhop(csgo_style(), "strafe", 10.f);
    check(csgo_strafe > 600.f, "CS:GO: air strafing gains speed");
    const float csgo_hop = bhop(csgo_style(), "hop", 6.f, &low);
    check(csgo_hop > 240.f && csgo_hop < 251.f && low > 240.f, "CS:GO: hopping forward keeps 250 u/s (no friction on a landing jump)");
    // the gain a tick is held by the 30 u/s air cap: past 30 x 64 / 250 = 7.7 a higher sv_airaccelerate gains no faster on the best
    // line (it forgives worse strafes); below it, less
    Style hundred = csgo_style(), one = csgo_style();
    hundred.air_accelerate = 100.f;
    one.air_accelerate = 1.f;
    check(bhop(hundred, "strafe", 10.f) >= csgo_strafe - 1.f, "CS:GO: sv_airaccelerate 100 gains at least as fast as 12");
    check(bhop(one, "strafe", 10.f) < csgo_strafe - 50.f, "CS:GO: sv_airaccelerate 1 gains less");
    const float abh = bhop(half_life_2_style(), "abh", 8.f);
    check(abh > 1000.f, "Half-Life 2: back hopping speeds up");
    const float hl2_hop = bhop(half_life_2_style(), "hop", 6.f);
    check(hl2_hop < 1.5f * 190.f + 1.f, "Half-Life 2: hopping forward is held to 1.5 x the run speed");
    // Portal (1.0.2): after an ABH, turned round, forward hops holding S keep accelerating (AFH: SourceRuns' "in Portal you can simply
    // hold S"); Half-Life 2's air acceleration brakes that to nothing
    const float portal_afh = bhop(portal_style(), "afh", 12.f);
    check(portal_afh > 1500.f, "Portal: after an ABH, holding S hops forward faster and faster (AFH)");
    const float hl2_afh = bhop(half_life_2_style(), "afh", 12.f);
    check(hl2_afh < 500.f, "Half-Life 2: holding S in the air through the hops brakes the AFH away");
    check(bhop(portal_style(), "hop", 6.f) < 1.5f * 150.f + 1.f, "Portal: hopping forward is held to 1.5 x its 150 u/s");
    const float portal_strafe = bhop(portal_style(), "strafe", 10.f);
    check(portal_strafe > 400.f, "Portal: CS:GO-style air strafing gains, with S at each jump over the cap");
}

} // namespace

int main() {
    jump_height();
    run_and_stop();
    wall();
    ramp_slide();
    bunny_hops();
    std::printf("%s (%d failed)\n", failures ? "FAILED" : "all ok", failures);
    return failures ? 1 : 0;
}
