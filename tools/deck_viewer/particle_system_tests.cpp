// Headless checks of the retail particle runtime (tools/deck_viewer/particle_system.hpp, research/PARTICLES.md).
// Usage: skate3_particle_system_tests [<data dir>]   (with the data dir it also loads the user's db.big catalogue)
#include "particle_system.hpp"
#include "skate3/assets/game_data.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>

namespace pr = skate3::viewer::particles;
namespace sa = skate3::assets;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); ++failures; }
}
bool near(float a, float b, float eps = 1e-5f) { return std::fabs(a - b) <= eps; }

sa::ParticleCatalog synthetic() {
    sa::ParticleCatalog c;
    c.by_type.fill(-1);
    sa::ParticleDescriptor d;
    d.name = "dustland"; d.key = 1; d.type = 3; d.texture = "dust.Texture";
    d.life = 0.3f; d.life_variance = 0.1f; d.scale = 0.2f; d.scale_variance = 0.2f; d.scale_growth_rate = 0.8f;
    d.emission_rate = 10.f; d.emission_rate_variance = 3.f; d.emission_duration = 0.1f; d.gravity = -0.25f;
    d.velocity = {-0.4f, 0.f, 0.f}; d.velocity_variance = {0.8f, 0.f, 0.f}; d.rotation_velocity = {0.f, 0.f, -4.f};
    d.rotation_velocity_variance = {0.f, 0.f, 8.f}; d.alpha_fade_in_complete = 10; d.alpha_fade_out_commence = 50; d.visible_distance = 18.f;
    c.descriptors.push_back(d);
    sa::ParticleDescriptor s = d;
    s.name = "dustslide"; s.key = 2; s.type = 4; s.emission_rate = 0.f; s.emission_rate_variance = 0.f; s.emission_duration = 0.f;
    s.life = 1.f; s.life_variance = 0.1f; // the retail dustslide life
    c.descriptors.push_back(s);
    sa::ParticleDescriptor p = d;
    p.name = "pebble"; p.key = 3; p.type = 5; p.emission_rate = 0.5f; p.emission_rate_variance = 0.5f; p.emission_duration = 0.f;
    c.descriptors.push_back(p);
    for (int i = 0; i < 3; ++i) { c.by_type[static_cast<std::size_t>(c.descriptors[static_cast<std::size_t>(i)].type)] = i; c.by_key[c.descriptors[static_cast<std::size_t>(i)].key] = i; }
    c.skater_local = {{0, 1, 2, 3}};
    c.skater_nonlocal = c.skater_local;
    c.surface_particle_set.fill(3);
    c.surface_particle_set[2] = 0;
    return c;
}
} // namespace

int main(int argc, char** argv) {
    { // the LCG and its float (82D99DC0): seed 0x12345678 + 42
        pr::Random r;
        const std::uint32_t s1 = 69069u * (0x12345678u + 42u) + 41u;
        const float f = r.next();
        std::uint32_t bits = (s1 & 0x7FFFFFu) | 0x3F800000u;
        float expect;
        std::memcpy(&expect, &bits, 4);
        check(r.seed == s1 && f == expect - 1.0f, "random: first draw");
        check(f >= 0.f && f < 1.f, "random: range");
    }
    { // the integrator: alpha ramp, gravity after the position step, drag 0
        sa::ParticleDescriptor d;
        d.alpha_fade_in_complete = 10; d.alpha_fade_out_commence = 50; d.gravity = 2.f; d.scale_growth_rate = 1.f;
        pr::Particle p;
        p.life = 1.f; p.scale = 1.f; p.velocity = {0.f, 1.f, 0.f};
        check(pr::update_particle(p, d, 0.05f), "integrator: alive");
        check(near(p.life_percent, 0.05f), "integrator: life percent");
        check(near(p.position.y, 0.05f), "integrator: position uses the velocity before gravity");
        check(near(p.velocity.y, 1.f - 0.1f), "integrator: gravity");
        check(near(p.colour[3], 0.05f / 0.1f), "integrator: fade in");
        check(near(p.scale, 1.05f), "integrator: scale growth");
        p.life_percent = 0.74f;
        pr::update_particle(p, d, 0.01f); // 0.75: past the fade-out start 0.5 -> 1 - (0.25 / 0.5)
        check(near(p.colour[3], 0.5f, 1e-4f), "integrator: fade out");
        p.life_percent = 0.995f;
        check(!pr::update_particle(p, d, 0.01f), "integrator: dies at life percent 1");
    }
    { // emission: one particle per frame at most, duration, rate 0 = one particle ever
        const auto cat = synthetic();
        pr::Manager m(cat);
        const pr::Camera cam{{1.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, {0.f, 0.f, 1.f}, {0.f, 0.f, -5.f}};
        pr::Effect* e = m.create({0.f, 0.f, 0.f}, 4); // dustslide: rate 0
        check(e != nullptr, "factory: create");
        for (int i = 0; i < 30; ++i) m.update(cam, 1.f / 60.f);
        check(m.particle_count() == 1, "emitter: rate 0 emits exactly one particle");
        pr::Effect* land = m.create({0.f, 0.f, 0.f}, 3); // dustland: duration 0.1, rate 10..13
        (void)land;
        for (int i = 0; i < 12; ++i) m.update(cam, 1.f / 60.f);
        check(m.particle_count() >= 2 && m.particle_count() <= 3, "emitter: dustland emits 1-2 particles in 0.1 s");
        check(m.create({0.f, 0.f, 0.f}, 15) == nullptr, "factory: type 15 (invalid) is never created");
        pr::Effect* stopped = e;
        pr::Manager::stop(stopped);
        for (int i = 0; i < 120; ++i) m.update(cam, 1.f / 60.f);
        check(m.effect_count() == 1, "factory: a stopped effect is destroyed once its particles are gone; the active one stays");
        std::vector<skate3::render::RibbonVertex> v;
        std::vector<skate3::render::RibbonBatch> b;
        std::array<std::uint32_t, 16> tex{};
        tex.fill(~0u);
        m.build(cam, tex, v, b);
        check(v.empty(), "build: a type without a texture slot is not drawn");
    }
    { // the emitter frame decoded from 8279A454..8279A498: x = z x up, y = x x z
        const auto a = pr::axes_from({0.f, 0.f, 1.f});
        check(near(a.x.x, -1.f) && near(a.x.y, 0.f) && near(a.x.z, 0.f), "axes: x = z x up");
        check(near(a.y.x, 0.f) && near(a.y.y, 1.f) && near(a.y.z, 0.f), "axes: y = x x z");
    }
    { // wheel landing: more than five frames off the ground
        pr::WheelLanding w;
        std::array<bool, 4> on{true, true, true, true}, off{};
        w.update(on);
        check(!w.landed[0], "landing: nothing landed at spawn");
        for (int i = 0; i < 3; ++i) w.update(off);
        w.update(on);
        check(!w.landed[0], "landing: a short hop is not a landing");
        for (int i = 0; i < 7; ++i) w.update(off);
        w.update(on);
        check(w.landed[0], "landing: touch-down after > 5 frames");
        for (int i = 0; i < 3; ++i) w.update(off);
        check(w.landed[0], "landing: kept over a short hop");
        for (int i = 0; i < 4; ++i) w.update(off);
        check(!w.landed[0], "landing: cleared after > 5 frames off");
    }
    { // the skater controller: land effect on a landing, throw on the rear wheels above 1 m/s, slide while sliding
        const auto cat = synthetic();
        pr::Manager m(cat);
        pr::SkaterController sc;
        pr::SkaterFrame f;
        f.valid = true; f.look = {0.f, 0.f, 1.f}; f.board_speed = 3.f; f.wheel_slide = 0.02f; f.wheel_material = {2, 2, 2, 2};
        f.wheel_landed = {false, false, false, false};
        sc.update(m, f);
        check(m.effect_count() == 0, "skater: nothing before a landing");
        f.wheel_landed = {true, true, true, true};
        sc.update(m, f);
        check(sc.land[0] && sc.land[3], "skater: land effects on landing");
        check(!sc.throw_[0] && sc.throw_[2] && sc.throw_[3], "skater: throw effects on the rear wheels only");
        check(sc.slide[0] && sc.slide[3], "skater: slide effects while the wheel slide is non-zero");
        pr::Effect* first_land = sc.land[0];
        sc.update(m, f);
        check(sc.land[0] == first_land, "skater: no new land effect while landed");
        f.board_speed = 0.5f;
        sc.update(m, f);
        check(sc.throw_[2]->paused && sc.slide[0]->paused, "skater: throw / slide paused at 1 m/s or less");
    }
    if (argc > 1) { // the user's catalogue
        const auto db = sa::load_attrib_database(std::filesystem::path(argv[1]) / "big" / "db.big");
        const auto cat = sa::load_particle_catalog(db);
        check(cat.descriptors.size() >= 15, "catalogue: particleeffects descriptors");
        check(cat.descriptor_for_type(9) && cat.descriptor_for_type(9)->name == "splash", "catalogue: type 9 is the splash collection");
        check(cat.descriptor(cat.ambient_lo) && cat.descriptor(cat.ambient_lo)->name == "fluff", "catalogue: ambient LoSpeedEffect = fluff");
        const auto* dust = cat.skater_set(true, 0);
        check(dust && cat.descriptor(dust->land) && cat.descriptor(dust->land)->name == "dustland", "catalogue: dust set lands dustland");
        check(near(cat.dmo_contact_threshold, 0.3f) && near(cat.dmo_slide_speed_sq, 1.5f), "catalogue: DMO thresholds");
        std::printf("catalogue: %zu descriptors, %zu locator effects, %zu dynamic-object sets\n", cat.descriptors.size(), cat.locator_effect.size(),
                    cat.dynamic_objects.size());
    }
    std::printf("%s (%d failures)\n", failures ? "FAILED" : "OK", failures);
    return failures ? 1 : 0;
}
