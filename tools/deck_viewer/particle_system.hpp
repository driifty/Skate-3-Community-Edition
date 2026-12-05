// SPDX-License-Identifier: GPL-3.0-only
// Retail Skate 3 (TU3) particle runtime: Sk8::ParticleSystem (82D99DC0..82D9C488) and Sk8::ParticlePresentation's controllers
// (827987B0..8279AF88), ported from the TU3 image. Evidence, labels and the open gaps: research/PARTICLES.md.
// Data: skate3::assets::ParticleCatalog (db.big particleeffects*, AudioSurfaceMap). Nothing here is tuned by hand; the constants
// below are TU3's own (addresses given).
#pragma once
#include "skate3/assets/particles.hpp"
#include "skate3/render/ui.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>

namespace skate3::viewer::particles {
namespace sa = skate3::assets;

struct V3 { float x{}, y{}, z{}; };
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline V3 normalize(V3 v) { const float l = std::sqrt(dot(v, v)); return l > 0.f ? v * (1.f / l) : V3{}; }
inline V3 v3(const std::array<float, 3>& a) { return {a[0], a[1], a[2]}; }

// ---------------------------------------------------------------- cParticleRandomManager (82D99DC0 / 827AD060), RECOVERED
// One LCG shared by every emitter (cParticleManager::mRandomManager 830C7240; TU3's VI splines draw from it too, which the port does
// not reproduce: the sequence is not bit-identical to a console run). seed = mBaseSeed (0x12345678 at 82FCA3AC) + 42 (82D9C144).
struct Random {
    std::uint32_t seed = 0x12345678u + 42u;
    float next() { // (seed & 0x7FFFFF | 0x3F800000) as a float, minus 1: [0, 1)
        seed = 69069u * seed + 41u;
        const std::uint32_t bits = (seed & 0x7FFFFFu) | 0x3F800000u;
        float f;
        std::memcpy(&f, &bits, 4);
        return f - 1.0f;
    }
    V3 build(V3 base, V3 variance) { // the Vector3 Build draws z, y, x
        const float rz = next(), ry = next(), rx = next();
        return {rx * variance.x + base.x, ry * variance.y + base.y, rz * variance.z + base.z};
    }
    std::array<float, 4> build4(std::array<float, 4> base, std::array<float, 4> variance) { // the Vector4 Build draws w, z, y, x
        const float rw = next(), rz = next(), ry = next(), rx = next();
        return {rx * variance[0] + base[0], ry * variance[1] + base[1], rz * variance[2] + base[2], rw * variance[3] + base[3]};
    }
};

// ---------------------------------------------------------------- tParticle / cParticleEmitter (82D9A2D8 / 82D9A510), RECOVERED
struct Particle {
    std::array<float, 4> colour{}; // +0x00
    V3 position{};                  // +0x10
    V3 velocity{};                  // +0x20
    V3 rotation{};                  // +0x30
    V3 rotation_velocity{};         // +0x40
    float life{};                   // +0x50
    float life_percent{};           // +0x54
    float scale{};                  // +0x58
};
struct Axes { V3 x{1.f, 0.f, 0.f}, y{0.f, 1.f, 0.f}, z{0.f, 0.f, 1.f}; };

// UpdateParticle 82D9A2D8 (VMX128 decoded by hand: research/PARTICLES.md 2.2). Order: life, drag, position, alpha, rotation, scale, gravity.
inline bool update_particle(Particle& p, const sa::ParticleDescriptor& d, float dt) {
    constexpr float k01 = 0.0099999998f; // 820D71E8
    p.life_percent = dt / p.life + p.life_percent;
    p.velocity = p.velocity - p.velocity * d.drag * k01 * dt; // vel -= vel * Drag * 0.01 * dT
    p.position = p.velocity * dt + p.position;
    const float fade_in = static_cast<float>(d.alpha_fade_in_complete) * k01;
    const float fade_out = 1.0f - static_cast<float>(d.alpha_fade_out_commence) * k01;
    float alpha;
    if (!(p.life_percent > fade_in)) alpha = p.life_percent / fade_in;
    else if (p.life_percent < fade_out) alpha = 1.0f;
    else alpha = 1.0f - (p.life_percent - fade_out) / (1.0f - fade_out);
    p.colour[3] = alpha;
    p.rotation = p.rotation_velocity * dt + p.rotation;
    p.scale = d.scale_growth_rate * dt + p.scale;
    p.velocity.y = p.velocity.y - d.gravity * dt;
    return p.life_percent < 1.0f && alpha > 0.0f;
}

struct Emitter {
    std::vector<Particle> particles; // eastl::list in TU3 (push_back, erase in place): order kept
    Axes axes;
    V3 position{};
    float time{}, next_emission{};
    const sa::ParticleDescriptor* descriptor{};
    float host_scale = 1.f; // ==== Realistic Mod ==== x each new particle's size (Krinsher's "Landing Particle Size" on the player's land effects)

    // cParticleEmitter::Update 82D9A510: returns the particle count after the frame (the new particle included).
    std::uint32_t update(float dt, bool emit, Random& rng) {
        const auto& d = *descriptor;
        time = time + dt;
        std::size_t live = 0;
        for (auto& p : particles)
            if (update_particle(p, d, dt)) particles[live++] = p;
        particles.resize(live);
        if (!emit || (d.emission_duration != 0.0f && d.emission_duration <= time) || time <= next_emission)
            return static_cast<std::uint32_t>(particles.size());
        Particle p;
        p.colour = rng.build4({1.f, 1.f, 1.f, 0.f}, d.rgb_variance);
        const V3 t = rng.build(v3(d.translation), v3(d.translation_variance));
        p.position = position + axes.z * t.z + axes.y * t.y + axes.x * t.x;
        const float r_life = rng.next(), r_scale = rng.next();
        p.life = r_life * d.life_variance + d.life;
        p.scale = r_scale * d.scale_variance + d.scale;
        if (host_scale != 1.f) p.scale *= host_scale; // (==== Realistic Mod ====)
        p.rotation_velocity = rng.build(v3(d.rotation_velocity), v3(d.rotation_velocity_variance));
        const V3 v = rng.build(v3(d.velocity), v3(d.velocity_variance));
        p.velocity = axes.z * v.z + axes.y * v.y + axes.x * v.x;
        p.rotation = {};
        p.life_percent = 0.f;
        particles.push_back(p);
        const float r_rate = rng.next();
        next_emission = 1.0f / (r_rate * d.emission_rate_variance + d.emission_rate) + time; // rate 0 -> +inf: one particle ever
        return static_cast<std::uint32_t>(particles.size());
    }
};

// ---------------------------------------------------------------- cParticleEffect (82D9A838 / 82D9AA00), RECOVERED
struct Camera {
    V3 x{1.f, 0.f, 0.f}, y{0.f, 1.f, 0.f}, z{0.f, 0.f, 1.f}; // camera matrix axes (z = view direction)
    V3 position{};
};
struct Effect {
    Emitter emitter;
    int type{};
    bool active = true;  // flags 0x800 (cleared = "stopped": no more emission, destroyed once its particles are gone)
    bool paused = false; // flags 0x400 (the skater controller's per-frame pause)
    std::uint16_t count{}; // mParticleCount: the last frame's drawn particle count (0 when culled)
    float time{};
};

// ---------------------------------------------------------------- cParticleEffectFactory / cParticleManager, RECOVERED
class Manager {
public:
    static constexpr std::size_t kMaxEffectsPerType = 64;   // UseEffect 82D9B640: fixed_vector<cParticleEffect*, 64>
    static constexpr std::size_t kMaxQuadsPerType = 500;    // VertexBufferCreate 82D9BB18: 2000 vertices per type buffer (INFERRED cap)

    explicit Manager(const sa::ParticleCatalog& catalog) : catalog_(catalog) {}
    const sa::ParticleCatalog& catalog() const { return catalog_; }

    // CreateEffect 82D9C248 / UseEffect 82D9B640. Type 15 ("invalid") returns null, as TU3's switch does.
    Effect* create(V3 position, int type) {
        if (!enable_creation || type < 0 || type >= 15) return nullptr;
        auto& pool = pools_[static_cast<std::size_t>(type)];
        if (pool.size() >= kMaxEffectsPerType) return nullptr;
        const auto* d = catalog_.descriptor_for_type(type);
        if (!d) return nullptr;
        auto e = std::make_unique<Effect>();
        e->type = type;
        e->emitter.descriptor = d;
        e->emitter.position = position;
        pool.push_back(std::move(e));
        return pool.back().get();
    }
    static void stop(Effect*& e) { if (e) { e->active = false; e = nullptr; } }

    // cParticleManager::Update 82D9C2A8 -> cParticleEffectFactory::Update 82D9B508 per type 0..14 -> cParticleEffect::Update 82D9AA00.
    void update(const Camera& cam, float dt) {
        for (std::size_t type = 0; type < 15; ++type) {
            auto& pool = pools_[type];
            std::size_t keep = 0;
            for (std::size_t i = 0; i < pool.size(); ++i) {
                Effect& e = *pool[i];
                if (!e.active && e.count == 0) continue; // destroyed (82D9B5D0..)
                update_effect(e, cam, dt);
                pool[keep++] = std::move(pool[i]);
            }
            pool.resize(keep);
        }
    }

    // The frame's quads, type 0..14, effects in creation order, particles oldest first (the cParticleRender buffers 82D9BEA0 draws).
    // `texture_of[type]` = the APT table slot of that type's descriptor texture (~0u: none -> the type is not drawn).
    void build(const Camera& cam, const std::array<std::uint32_t, 16>& texture_of, std::vector<render::RibbonVertex>& out,
               std::vector<render::RibbonBatch>& batches) const {
        for (std::size_t type = 0; type < 15; ++type) {
            if (texture_of[type] == ~0u) continue;
            render::RibbonBatch batch;
            batch.first_vertex = static_cast<std::uint32_t>(out.size());
            batch.program = render::RibbonProgram::particle;
            batch.wrapped = false;
            std::size_t quads = 0;
            for (const auto& ep : pools_[type]) {
                const Effect& e = *ep;
                if (e.count == 0) continue;
                for (const auto& p : e.emitter.particles) {
                    if (quads++ >= kMaxQuadsPerType) break;
                    append_quad(cam, p, texture_of[type], out);
                }
            }
            batch.vertex_count = static_cast<std::uint32_t>(out.size()) - batch.first_vertex;
            if (batch.vertex_count) batches.push_back(batch);
        }
    }
    std::size_t effect_count() const { std::size_t n = 0; for (const auto& p : pools_) n += p.size(); return n; }
    std::size_t particle_count() const {
        std::size_t n = 0;
        for (const auto& pool : pools_) for (const auto& e : pool) n += e->emitter.particles.size();
        return n;
    }
    void clear() { for (auto& p : pools_) p.clear(); }

    bool enable_creation = true; // cParticleManager +6904 (mEnableCreation), 1 from the constructor
    Random rng;

private:
    void update_effect(Effect& e, const Camera& cam, float dt) {
        e.time += dt;
        const bool emit = enable_creation && e.active && !e.paused;
        e.count = static_cast<std::uint16_t>(e.emitter.update(dt, emit, rng));
        if (e.count == 0) return;
        // vcmpgtfp 0 > dot(camera z, emitter - camera): an emitter behind the camera draws nothing this frame (count 0).
        if (dot(cam.z, e.emitter.position - cam.position) < 0.0f) e.count = 0;
    }
    // 82D9AB48..82D9AE00: corners pos -/+ A -/+ B, A / B = the camera basis times the first two columns of the particle's ZYX
    // rotation, times scale * 0.5 (k5_OSideJumpScalar 8209975C = 0.5); UV (0,0) (0,1) (1,1) (1,0); D3DCOLOR (CreateColorRGBA8 82D9A1B8).
    // HOST diagnostic: SKATE3_PARTICLE_DEBUG_SCALE=<n> draws every quad n times larger (to see where particles are); 1 = retail.
    static float debug_scale() {
        static const float s = [] {
            char* e = nullptr;
            std::size_t len = 0;
            float v = 1.f;
            if (_dupenv_s(&e, &len, "SKATE3_PARTICLE_DEBUG_SCALE") == 0 && e != nullptr) v = static_cast<float>(std::atof(e));
            std::free(e);
            return v > 0.f ? v : 1.f;
        }();
        return s;
    }
    static void append_quad(const Camera& cam, const Particle& p, std::uint32_t texture, std::vector<render::RibbonVertex>& out) {
        const float h = p.scale * 0.5f * debug_scale();
        const float sx = std::sin(p.rotation.x), cx = std::cos(p.rotation.x);
        const float sy = std::sin(p.rotation.y), cy = std::cos(p.rotation.y);
        const float sz = std::sin(p.rotation.z), cz = std::cos(p.rotation.z);
        const V3 a{cy * cz, cy * sz, -sy};
        const V3 b{sy * sx * cz - cx * sz, sy * sx * sz + cx * cz, cy * sx};
        const V3 A = (cam.x * a.x + cam.y * a.y + cam.z * a.z) * h;
        const V3 B = (cam.x * b.x + cam.y * b.y + cam.z * b.z) * h;
        float colour[4];
        for (int i = 0; i < 4; ++i) { // the byte the console packs: (int)(c * 255), then back to [0, 1]
            const float c = p.colour[static_cast<std::size_t>(i)] * 255.0f;
            const int q = static_cast<int>(c);
            colour[i] = static_cast<float>(q < 0 ? 0 : (q > 255 ? 255 : q)) / 255.0f;
        }
        const V3 corners[4] = {p.position - A - B, p.position - A + B, p.position + A + B, p.position + A - B};
        const float uvs[4][2] = {{0.f, 0.f}, {0.f, 1.f}, {1.f, 1.f}, {1.f, 0.f}};
        static constexpr int order[6] = {0, 1, 2, 0, 2, 3}; // the Xenos quad list as two triangles
        for (int k : order) {
            render::RibbonVertex v;
            v.position[0] = corners[k].x;
            v.position[1] = corners[k].y;
            v.position[2] = corners[k].z;
            v.uv[0] = uvs[k][0];
            v.uv[1] = uvs[k][1];
            for (int i = 0; i < 4; ++i) v.colour[i] = colour[i];
            v.texture = texture;
            out.push_back(v);
        }
    }
    const sa::ParticleCatalog& catalog_;
    std::array<std::vector<std::unique_ptr<Effect>>, 16> pools_;
};

// ---------------------------------------------------------------- the per-skater input (AudioPresentation::SkaterData, 827A1B78)
// One player's SkaterData fields the skater / world controllers read (offsets: research/PARTICLES.md 3.1).
struct SkaterFrame {
    bool valid = false;
    bool local = true;          // +0x98 bit 31 (isLocal)
    bool offboard = false;      // +0x98 bit 30 (PHYSICS_CATEGORY_OFFBOARD)
    V3 position{};              // +0x00 SystemReckoning mDampedCentreOfMass
    V3 look{};                  // +0x10 Skeleton +0x50 (the wheel effects' emitter z)
    V3 velocity{};              // +0x20 SystemReckoning mCentreOfMassVelocity
    float board_speed{};        // +0x68 SkateboardMotion mSkateboardSurfaceSpeed
    float wheel_slide{};        // +0x74 PhysOut_Audio mWheelSlide (UpdateWheelSlide 82772E18)
    std::array<bool, 4> wheel_landed{}; // +0x94 bits 22..19: PhysOut_Audio mWheelLanding.mLanded[i] (UpdateWheelLanding 82772FD8)
    std::array<V3, 4> wheel_position{}; // +0xD0: SkateboardReckoning mWheelPos
    std::array<std::int32_t, 4> wheel_material{143, 143, 143, 143}; // +0x1B4: Collision wheel audio surface - 1, else 143
    bool splash = false;        // +0xAC bit 29 (827A2C44..827A2D20)
};

// PhysOutConditioner_Audio::UpdateWheelLanding 82772FD8 (RECOVERED): a wheel is "landed" from a touchdown after more than five frames
// off the ground until it has been off the ground for more than five frames again (short hops keep it). Reset 827725E8: contact true,
// counter 0; the landed bytes start zero (constructor), so nothing lands until the first real landing.
struct WheelLanding {
    std::array<bool, 4> previous_contact{true, true, true, true};
    std::array<int, 4> frames_off{};
    std::array<bool, 4> landed{};
    void update(const std::array<bool, 4>& contact) {
        for (std::size_t i = 0; i < 4; ++i) {
            if (!previous_contact[i] && frames_off[i] > 5) landed[i] = false;
            if (contact[i] && !previous_contact[i] && frames_off[i] > 5) landed[i] = true;
            previous_contact[i] = contact[i];
            frames_off[i] = contact[i] ? 0 : frames_off[i] + 1;
        }
    }
};
// UpdateWheelSlide 82772E18 (RECOVERED): clamp((|deck velocity . deck x| - offset) / range, 0, 1), 0 without a wheel in contact;
// offset / range = aud_general.wheelslide 0xE6C3FFE8AA70F944 (-0.75) / 0x56D931D202881C2D (45), read from db.big by the caller.
inline float wheel_slide(int wheels_in_contact, float lateral_speed, float offset, float range) {
    if (wheels_in_contact <= 0) return 0.f;
    const float raw = std::fabs(lateral_speed) - offset;
    float v = (raw >= 0.f ? raw : 0.f) / range;
    return v > 1.f ? 1.f : v;
}

// The emitter frame (8279A454..8279A498, the same sequence at every effect): z = the given direction, then two cross products with
// world up (gJVector), RECOVERED from the VMX128 words: vpermwi 0x63 = .yzx, vnmsubfp b - a*c, so x = (z * J.yzx - z.yzx * J).yzx
// = z x up and y = x x z (not normalised).
inline Axes axes_from(V3 z) {
    Axes a;
    a.z = z;
    a.x = cross(z, V3{0.f, 1.f, 0.f});
    a.y = cross(a.x, z);
    return a;
}

// ---------------------------------------------------------------- cSkaterParticleController::Update 8279A2D0, RECOVERED
struct SkaterController {
    Effect* splash{};                       // this+8 (type 9 = `splash`)
    std::array<Effect*, 4> throw_{};        // this+0x0C: rear wheels only (throweffect)
    std::array<Effect*, 4> land{};          // this+0x1C (landeffect)
    std::array<Effect*, 4> slide{};         // this+0x2C (slideeffect)
    std::array<bool, 4> in_air{};           // this+0x3C (constructor 0)
    float host_land_scale = 1.f;            // ==== Realistic Mod ==== the land effects' particle size (Emitter::host_scale)

    void update(Manager& m, const SkaterFrame& s) {
        if (!s.valid) return;
        const auto& cat = m.catalog();
        const V3 z = normalize(s.look);
        if (s.splash) { // 8279A3A4: type 9 at the skater, z = the normalised velocity with y negated
            if (!splash) splash = m.create(s.position, 9);
            if (splash) {
                splash->emitter.position = s.position;
                V3 v = normalize(s.velocity);
                v.y = -v.y;
                splash->emitter.axes = axes_from(v);
            }
        } else Manager::stop(splash);
        for (std::size_t w = 0; w < 4; ++w) {
            const std::int32_t material = s.wheel_material[w];
            const std::int32_t set = material < 143 ? cat.particle_set(material) : 3;
            const auto* row = cat.skater_set(s.local, set);
            const bool rear = w == 2 || w == 3;
            if (rear && throw_[w]) throw_[w]->paused = true;
            if (slide[w]) slide[w]->paused = true;
            const bool landed = s.wheel_landed[w];
            if (landed && !s.offboard && row) {
                const auto type_of = [&](std::uint64_t key) { const auto* d = cat.descriptor(key); return d ? d->type : 0; }; // missing -> zero layout -> type 0
                if (in_air[w]) { // a landing: a new land effect at the wheel
                    if (land[w]) { land[w]->active = false; land[w] = nullptr; }
                    if (Effect* e = m.create(s.wheel_position[w], type_of(row->land))) {
                        land[w] = e;
                        e->emitter.axes = axes_from(z);
                        e->emitter.host_scale = host_land_scale; // (==== Realistic Mod ====)
                    }
                }
                if (s.board_speed > 1.0f) { // 8279A774: the throw / slide effects only above 1.0
                    if (rear) {
                        const int type = type_of(row->throw_);
                        if (type != 15) refresh(m, throw_[w], type, s.wheel_position[w], z);
                    }
                    if (s.wheel_slide != 0.0f) {
                        const int type = type_of(row->slide);
                        if (type != 15) refresh(m, slide[w], type, s.wheel_position[w], z);
                    }
                }
            }
            in_air[w] = !landed;
        }
    }
    void purge() { // Purge 8279A170
        for (auto* e : {&splash}) Manager::stop(*e);
        for (std::size_t w = 0; w < 4; ++w) { Manager::stop(throw_[w]); Manager::stop(land[w]); Manager::stop(slide[w]); }
    }

private:
    static void refresh(Manager& m, Effect*& e, int type, V3 position, V3 z) { // 8279A7B4..8279A8A0 / 8279A8C0..8279A9AC
        if (e && e->type != type) { e->active = false; e = nullptr; }
        if (!e) e = m.create(position, type);
        if (!e) return;
        e->paused = false;
        e->emitter.position = position;
        e->emitter.axes = axes_from(z);
    }
};

// ---------------------------------------------------------------- cWorldParticleController::Update 82799B00, RECOVERED
// Waypoint emitters (pegasus::tEmitterWayPointData, arena record 0x00EB001C): none exist in the base game's worlds or mission
// streams (research/PARTICLES.md 4), so `waypoints` is empty in practice; the logic is kept for data that has them.
struct Waypoint { V3 position{}; std::uint64_t group_guid{}; std::uint64_t locator_key{}; };
struct WorldController {
    std::unordered_map<std::uint64_t, Effect*> active; // mParticleActiveWaypointMap (key: the group guid)
    Effect* ambient{};                                   // mLoSpeedEffect

    void update(Manager& m, const Camera& cam, const SkaterFrame* local, const std::vector<Waypoint>& waypoints) {
        const auto& cat = m.catalog();
        for (const auto& w : waypoints) { // FindNear around the camera (radius: the KD tree query, not recovered; all given ones tested)
            if (active.count(w.group_guid)) continue;
            const auto it = cat.locator_effect.find(w.locator_key);
            const auto* d = it == cat.locator_effect.end() ? nullptr : cat.descriptor(it->second);
            if (!d) continue;
            const V3 dv = cam.position - w.position;
            if (dot(dv, dv) < d->visible_distance * d->visible_distance)
                if (Effect* e = m.create(w.position, d->type)) active[w.group_guid] = e;
        }
        for (auto it = active.begin(); it != active.end();) { // stop beyond visible_distance^2 * 1.5 (cv_NormDistanceScale)
            Effect* e = it->second;
            const V3 dv = cam.position - e->emitter.position;
            const float vis = e->emitter.descriptor->visible_distance;
            if (dot(dv, dv) > vis * vis * 1.5f) { e->active = false; it = active.erase(it); } else ++it;
        }
        if (!local || !local->valid) return;
        // The ambient effect (particleeffects_ambient LoSpeedEffect = `fluff`) one second ahead of the local skater
        // (SkaterData +0x00 + +0x20), except inside x (-360, 215), z (-2200, -1850) (822F9510..822F951C).
        const V3 at = local->position + local->velocity;
        const bool excluded = at.x > -360.0f && 215.0f > at.x && -1850.0f > at.z && at.z > -2200.0f;
        if (excluded) { Manager::stop(ambient); return; }
        const auto* d = cat.descriptor(cat.ambient_lo);
        const int type = d ? d->type : 0;
        if (ambient && ambient->type != type) { ambient->active = false; ambient = nullptr; }
        if (!ambient) ambient = m.create(at, type);
        if (ambient) ambient->emitter.position = at;
    }
    void purge() { for (auto& [k, e] : active) e->active = false; active.clear(); Manager::stop(ambient); }
};

// ---------------------------------------------------------------- cLWParticleController::Update 8279AB10, RECOVERED
// One record per moving dynamic object (tDMOParticleData, built by 82799480 / 82799578 -> 8279C0E0 / 8279C1D0).
struct DmoFrame {
    std::uint32_t object_id{};
    std::uint64_t effects_key{}; // particleeffects_dynamicobject collection (characteristics layout +160 RefSpec, field 0x67CC9B21DCD0A6B7)
    V3 position{};
    bool in_air{};               // no contact
    bool sliding{};              // |v|^2 > dmo_slide_speed_sq
};
struct DmoController {
    struct Entry { Effect* land{}; Effect* slide{}; bool previous_in_air{}; bool parity{}; };
    std::unordered_map<std::uint32_t, Entry> entries; // mActiveDMOMap
    bool even_frame = true;                            // mEvenFrame (+0x2C, 1 from the constructor)

    void update(Manager& m, const std::vector<DmoFrame>& frames) {
        even_frame = !even_frame;
        const auto& cat = m.catalog();
        for (const auto& f : frames) {
            Entry& e = entries[f.object_id];
            e.parity = even_frame;
            const sa::DynamicObjectParticles* row = nullptr;
            for (const auto& r : cat.dynamic_objects) if (r.key == f.effects_key) row = &r;
            if (!row) for (const auto& r : cat.dynamic_objects) if (r.name == "default") row = &r;
            const auto type_of = [&](std::uint64_t key) { const auto* d = cat.descriptor(key); return d ? d->type : 0; };
            if (!f.in_air && e.previous_in_air) { // touch-down: the land effect (8279ACE0)
                if (!e.land && row) {
                    e.land = m.create(f.position, type_of(row->land));
                }
            } else Manager::stop(e.land);
            if (f.sliding && row) { // 8279AD74
                if (!e.slide) e.slide = m.create(f.position, type_of(row->slide));
                else e.slide->emitter.position = f.position;
            } else Manager::stop(e.slide);
            e.previous_in_air = f.in_air;
        }
        for (auto it = entries.begin(); it != entries.end();) { // not refreshed this frame: stop both, forget the object (8279AE9C..)
            if (it->second.parity != even_frame) {
                Manager::stop(it->second.land);
                Manager::stop(it->second.slide);
                it = entries.erase(it);
            } else ++it;
        }
    }
    void purge() { for (auto& [k, e] : entries) { Manager::stop(e.land); Manager::stop(e.slide); } entries.clear(); }
};

// ---------------------------------------------------------------- Sk8::ParticlePresentation::Update 827991A0, RECOVERED order
struct Presentation {
    explicit Presentation(const sa::ParticleCatalog& catalog) : manager(catalog) {}
    Manager manager;
    WorldController world;
    std::array<SkaterController, 7> skaters;
    DmoController dmo;
    // One game frame (dT = 1/60 per frame, 0 while the game clock stands): the world controller, the seven skater controllers,
    // the dynamic-object controller, then the manager (simulation).
    void update(const Camera& cam, const SkaterFrame* local, const std::vector<Waypoint>& waypoints, const std::vector<DmoFrame>& dmos,
                float dt) {
        world.update(manager, cam, local, waypoints);
        if (local) skaters[0].update(manager, *local);
        dmo.update(manager, dmos);
        manager.update(cam, dt);
    }
    void purge() {
        world.purge();
        for (auto& s : skaters) s.purge();
        dmo.purge();
        manager.clear();
    }
};

} // namespace skate3::viewer::particles
