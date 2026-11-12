// SPDX-License-Identifier: GPL-3.0-only
// Retail Skate 3 (TU3) particle data, read from the user's own db.big / miscboot.big / worldDIST_*.big.
// Evidence, addresses and labels: research/PARTICLES.md. Nothing here is hand-tuned: every value comes from the
// Attribulator classes particleeffects*, aud_general's AudioSurfaceMap and the district Sim streams.
//
//   RECOVERED  particleeffects layout (TU3 type Attrib::Gen::particleeffects::_LayoutStruct, 192 bytes; field names by
//              lookup8 hash): the emitter (82D9A510) and particle integrator (82D9A2D8) read exactly these offsets.
//   RECOVERED  descriptor table: cParticleEffectDescManager::Init (82D99F70) loads every leaf collection of class
//              particleeffects into mEffectDescriptors[<collection>.type]; an effect is created by TYPE, so the data's
//              `type` field (not the enum names) decides which collection draws (e.g. type 9 = `splash`).
//   RECOVERED  particleeffects_skater.effects (tSkaterParticleEffect {surface, landeffect, slideeffect, throweffect}),
//              keyed by the AudioSurfaceMap particle set (word 11; SurfaceMapping::GetParticleEffectSet 82494FF8).
//   RECOVERED  particleeffects_ambient LoSpeedEffect (cWorldParticleController::Update 82799B00; HiSpeedEffect is not read).
//   RECOVERED  particleeffects_locators.particleeffect (waypoint emitters) and particleeffects_dynamicobject land / slide.
//   INFERRED   when two leaf collections share a type, the later one in vault order wins (TU3 iterates the class's
//              leaf list; its order is not proven to equal the vault export order).
#pragma once
#include "skate3/assets/attrib_vlt.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace skate3::assets {

inline constexpr int kParticleEffectTypeCount = 16; // eParticleEffect_Max (14) + Custom slots; data uses 0..13 and 15

// One `particleeffects` collection, inheritance resolved (Attrib layout offsets in comments).
struct ParticleDescriptor {
    std::string name;
    std::uint64_t key{};
    std::array<float, 3> velocity_variance{};            // +0
    std::array<float, 3> velocity{};                     // +16
    std::array<float, 3> translation_variance{};         // +32
    std::array<float, 3> translation{};                  // +48
    std::array<float, 3> rotation_velocity_variance{};   // +64
    std::array<float, 3> rotation_velocity{};            // +80
    std::array<float, 4> rgb_variance{};                 // +96 (Vector4)
    std::array<float, 3> emission_radius{};              // +112 (no TU3 reader found)
    std::string texture;                                 // +128 ("dust.Texture")
    float visible_distance{};                            // +132
    std::int32_t type{-1};                               // +136 (eParticleEffectTypeId)
    float scale_variance{};                              // +140
    float scale_growth_rate{};                           // +144
    float scale{};                                       // +148
    float rotational_cohesion{};                         // +152 (no TU3 reader found)
    float life_variance{};                               // +156
    float life{};                                        // +160
    float gravity{};                                     // +164
    float emission_rate_variance{};                      // +168
    float emission_rate{};                               // +172
    float emission_duration{};                           // +176 (0 = endless)
    float drag{};                                        // +180
    std::int16_t max_particle_count{};                   // +184 (no TU3 reader found)
    std::int16_t alpha_fade_out_commence{};              // +186 (percent of life)
    std::int16_t alpha_fade_in_complete{};               // +188 (percent of life)
};

// particleeffects_skater.<local|nonlocal>.effects[] (tSkaterParticleEffect, 80 bytes).
struct SkaterParticleSet {
    std::int32_t surface{};      // particle set (AudioSurfaceMap word 11): 0 dust, 1 grass, 3 = fallback row
    std::uint64_t land{}, slide{}, throw_{}; // particleeffects collection keys (0 = none)
};

struct DynamicObjectParticles {
    std::string name;
    std::uint64_t key{};
    std::uint64_t land{}, slide{};
};

struct ParticleCatalog {
    std::vector<ParticleDescriptor> descriptors;           // every leaf particleeffects collection, vault order
    std::array<int, kParticleEffectTypeCount> by_type{};   // descriptor index per type, -1 = none
    std::unordered_map<std::uint64_t, int> by_key;         // collection key -> descriptor index
    std::vector<SkaterParticleSet> skater_local, skater_nonlocal;
    std::uint64_t ambient_lo{}, ambient_hi{};              // particleeffects_ambient.default
    std::unordered_map<std::uint64_t, std::uint64_t> locator_effect; // particleeffects_locators key -> particleeffects key
    std::vector<DynamicObjectParticles> dynamic_objects;   // particleeffects_dynamicobject collections
    float dmo_contact_threshold{};  // particleeffects_dynamicobject.default 0x39BAAD2377B23CC8 (827986E0; 8279C0E0 compares contact > it)
    float dmo_slide_speed_sq{};     // particleeffects_dynamicobject.default 0xCDDF7276BBBB55FE (82798748; |v|^2 > it -> sliding)
    std::array<std::int32_t, 95> surface_particle_set{};   // AudioSurfaceMap rows 0..94, word 11

    const ParticleDescriptor* descriptor_for_type(int type) const;
    const ParticleDescriptor* descriptor(std::uint64_t key) const;
    // GetParticleEffectSet(material): rows 0..93 by material, else row 94 (82494FF8).
    std::int32_t particle_set(std::int32_t audio_material) const;
    // The skater effect row for a particle set, else the set-3 fallback row (8279A52C..8279A618). nullptr if neither.
    const SkaterParticleSet* skater_set(bool local, std::int32_t set) const;
};

ParticleCatalog load_particle_catalog(const AttribDatabase& db);
std::string describe_particle_catalog(const ParticleCatalog&);

// pegasus::tEmitterWayPointData (arena record 0x00EB001C).
struct EmitterWayPoint {
    std::array<float, 3> position{};
    std::array<float, 4> orientation{};
    std::uint32_t id{};
    std::string name;
};
struct EmitterWayPointGroup {
    std::array<float, 3> centroid{};
    std::uint64_t guid{};        // key of the active-effect map (group +0x38, 82799BC0)
    std::uint64_t attrib_key{};  // particleeffects_locators collection (group +0x48, 82799BE8)
    std::string name;
    std::vector<EmitterWayPoint> points;
};
struct EmitterWayPointData {
    std::vector<EmitterWayPointGroup> groups;
};
EmitterWayPointData parse_emitter_waypoints(std::span<const std::uint8_t> record);

} // namespace skate3::assets
