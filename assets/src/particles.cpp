// SPDX-License-Identifier: GPL-3.0-only
// Retail particle data loader. See particles.hpp and research/PARTICLES.md.
#include "skate3/assets/particles.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>
#include <sstream>
#include <stdexcept>

namespace skate3::assets {
namespace {

std::uint32_t be32(const std::uint8_t* p) {
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | p[3];
}
std::uint64_t be64(const std::uint8_t* p) { return (std::uint64_t(be32(p)) << 32) | be32(p + 4); }
float bef(const std::uint8_t* p) {
    const std::uint32_t u = be32(p);
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

// Field keys: lookup8 of the TU3 _LayoutStruct member names (RECOVERED by hashing, research/PARTICLES.md).
const std::uint64_t kVelocityVariance = attrib_hash64("VelocityVariance");
const std::uint64_t kVelocity = attrib_hash64("Velocity");
const std::uint64_t kTranslationVariance = attrib_hash64("TranslationVariance");
const std::uint64_t kTranslation = attrib_hash64("Translation");
const std::uint64_t kRotationVelocityVariance = attrib_hash64("RotationVelocityVariance");
const std::uint64_t kRotationVelocity = attrib_hash64("RotationVelocity");
const std::uint64_t kRGBVariance = attrib_hash64("RGBVariance");
const std::uint64_t kEmissionRadius = attrib_hash64("EmissionRadius");
const std::uint64_t kTexture = attrib_hash64("Texture");
const std::uint64_t kVisibleDistance = attrib_hash64("visible_distance");
const std::uint64_t kType = attrib_hash64("type");
const std::uint64_t kScaleVariance = attrib_hash64("ScaleVariance");
const std::uint64_t kScaleGrowthRate = attrib_hash64("ScaleGrowthRate");
const std::uint64_t kScale = attrib_hash64("Scale");
const std::uint64_t kRotationalCohesion = attrib_hash64("RotationalCohesion");
const std::uint64_t kLifeVariance = attrib_hash64("LifeVariance");
const std::uint64_t kLife = attrib_hash64("Life");
const std::uint64_t kGravity = attrib_hash64("Gravity");
const std::uint64_t kEmissionRateVariance = attrib_hash64("EmissionRateVariance");
const std::uint64_t kEmissionRate = attrib_hash64("EmissionRate");
const std::uint64_t kEmissionDuration = attrib_hash64("EmissionDuration");
const std::uint64_t kDrag = attrib_hash64("Drag");
const std::uint64_t kMaxParticleCount = attrib_hash64("MaxParticleCount");
const std::uint64_t kAlphaFadeOutCommence = attrib_hash64("AlphaFadeOutCommence");
const std::uint64_t kAlphaFadeInComplete = attrib_hash64("AlphaFadeInComplete");
const std::uint64_t kEffects = attrib_hash64("effects");
const std::uint64_t kLoSpeedEffect = attrib_hash64("LoSpeedEffect");
const std::uint64_t kHiSpeedEffect = attrib_hash64("HiSpeedEffect");
const std::uint64_t kParticleEffect = attrib_hash64("particleeffect");
const std::uint64_t kLand = attrib_hash64("land");
const std::uint64_t kSlide = attrib_hash64("slide");
constexpr std::uint64_t kDmoContactThreshold = 0x39BAAD2377B23CC8ull; // name unknown (getter 827986E0)
constexpr std::uint64_t kDmoSlideSpeedSq = 0xCDDF7276BBBB55FEull;     // name unknown (getter 82798748)
// aud_general AudioSurfaceMap (same keys as viewer/src/grain_audio_assets.hpp).
constexpr std::uint64_t kAudioSurfaceMapClass = 0xC1831BDB6CB1B1EAull;
constexpr std::uint64_t kAudioSurfaceMapCollection = 0xC489459A0C07D154ull;
constexpr std::uint64_t kAudioSurfaceMapField = 0x4CA607558B1CF440ull;

const AttribValue* field(const AttribDatabase& db, const AttribCollection& c, std::uint64_t key) {
    const auto r = db.resolve_field(c, key);
    return r ? r->value : nullptr;
}
float f32_of(const AttribDatabase& db, const AttribCollection& c, std::uint64_t key) {
    const auto* v = field(db, c, key);
    return v && v->raw.size() >= 4 ? v->as_float() : 0.0f;
}
std::int32_t i32_of(const AttribDatabase& db, const AttribCollection& c, std::uint64_t key) {
    const auto* v = field(db, c, key);
    return v && v->raw.size() >= 4 ? v->as_int32() : 0;
}
std::int16_t i16_of(const AttribDatabase& db, const AttribCollection& c, std::uint64_t key) {
    const auto* v = field(db, c, key);
    if (!v || v->raw.size() < 2) return 0;
    return static_cast<std::int16_t>((std::uint16_t(v->raw[0]) << 8) | v->raw[1]);
}
template <std::size_t N> std::array<float, N> vec_of(const AttribDatabase& db, const AttribCollection& c, std::uint64_t key) {
    std::array<float, N> out{};
    const auto* v = field(db, c, key);
    if (!v) return out;
    for (std::size_t i = 0; i < N && (i + 1) * 4 <= v->raw.size(); ++i) out[i] = bef(v->raw.data() + 4 * i);
    return out;
}
std::uint64_t ref_of(const AttribDatabase& db, const AttribCollection& c, std::uint64_t key) {
    const auto* v = field(db, c, key);
    if (!v || v->raw.size() < 16) return 0;
    return v->refspec().key;
}

std::vector<SkaterParticleSet> skater_sets(const AttribDatabase& db, const AttribCollection& c) {
    std::vector<SkaterParticleSet> out;
    const auto* v = field(db, c, kEffects);
    if (!v || !v->array) return out;
    for (const auto& item : v->array->items) {
        if (item.size() < 80) throw std::runtime_error("particleeffects_skater: tSkaterParticleEffect stride is not 80");
        // RECOVERED (8279A690..8279A6B0): keys read at element +0x10 (land), +0x28 (slide), +0x40 (throw).
        SkaterParticleSet s;
        s.surface = static_cast<std::int32_t>(be32(item.data()));
        s.land = be64(item.data() + 0x10);
        s.slide = be64(item.data() + 0x28);
        s.throw_ = be64(item.data() + 0x40);
        out.push_back(s);
    }
    return out;
}

} // namespace

const ParticleDescriptor* ParticleCatalog::descriptor_for_type(int type) const {
    if (type < 0 || type >= kParticleEffectTypeCount || by_type[static_cast<std::size_t>(type)] < 0) return nullptr;
    return &descriptors[static_cast<std::size_t>(by_type[static_cast<std::size_t>(type)])];
}
const ParticleDescriptor* ParticleCatalog::descriptor(std::uint64_t key) const {
    const auto it = by_key.find(key);
    return it == by_key.end() ? nullptr : &descriptors[static_cast<std::size_t>(it->second)];
}
std::int32_t ParticleCatalog::particle_set(std::int32_t audio_material) const {
    if (audio_material >= 0 && audio_material <= 0x5D) return surface_particle_set[static_cast<std::size_t>(audio_material)];
    return surface_particle_set[94];
}
const SkaterParticleSet* ParticleCatalog::skater_set(bool local, std::int32_t set) const {
    const auto& rows = local ? skater_local : skater_nonlocal;
    for (const auto& r : rows)
        if (r.surface == set) return &r;
    for (const auto& r : rows)
        if (r.surface == 3) return &r;
    return nullptr;
}

ParticleCatalog load_particle_catalog(const AttribDatabase& db) {
    ParticleCatalog cat;
    cat.by_type.fill(-1);
    const std::uint64_t cls = attrib_hash64("particleeffects");
    std::set<std::uint64_t> parents;
    for (const auto& c : db.collections())
        if (c.class_key == cls && c.parent != 0) parents.insert(c.parent);
    for (const auto& c : db.collections()) {
        if (c.class_key != cls || parents.count(c.key)) continue; // leaf collections only (GetLeafCollections)
        ParticleDescriptor d;
        d.key = c.key;
        d.name = db.name(c.key);
        d.velocity_variance = vec_of<3>(db, c, kVelocityVariance);
        d.velocity = vec_of<3>(db, c, kVelocity);
        d.translation_variance = vec_of<3>(db, c, kTranslationVariance);
        d.translation = vec_of<3>(db, c, kTranslation);
        d.rotation_velocity_variance = vec_of<3>(db, c, kRotationVelocityVariance);
        d.rotation_velocity = vec_of<3>(db, c, kRotationVelocity);
        d.rgb_variance = vec_of<4>(db, c, kRGBVariance);
        d.emission_radius = vec_of<3>(db, c, kEmissionRadius);
        if (const auto* t = field(db, c, kTexture); t && t->is_text()) d.texture = t->text();
        d.visible_distance = f32_of(db, c, kVisibleDistance);
        d.type = i32_of(db, c, kType);
        d.scale_variance = f32_of(db, c, kScaleVariance);
        d.scale_growth_rate = f32_of(db, c, kScaleGrowthRate);
        d.scale = f32_of(db, c, kScale);
        d.rotational_cohesion = f32_of(db, c, kRotationalCohesion);
        d.life_variance = f32_of(db, c, kLifeVariance);
        d.life = f32_of(db, c, kLife);
        d.gravity = f32_of(db, c, kGravity);
        d.emission_rate_variance = f32_of(db, c, kEmissionRateVariance);
        d.emission_rate = f32_of(db, c, kEmissionRate);
        d.emission_duration = f32_of(db, c, kEmissionDuration);
        d.drag = f32_of(db, c, kDrag);
        d.max_particle_count = i16_of(db, c, kMaxParticleCount);
        d.alpha_fade_out_commence = i16_of(db, c, kAlphaFadeOutCommence);
        d.alpha_fade_in_complete = i16_of(db, c, kAlphaFadeInComplete);
        const int index = static_cast<int>(cat.descriptors.size());
        cat.by_key[d.key] = index;
        if (d.type >= 0 && d.type < kParticleEffectTypeCount) cat.by_type[static_cast<std::size_t>(d.type)] = index; // later wins (INFERRED order)
        cat.descriptors.push_back(std::move(d));
    }
    if (cat.descriptors.empty()) throw std::runtime_error("db.big: no particleeffects collections");

    if (const auto* local = db.find_collection("particleeffects_skater", "local")) cat.skater_local = skater_sets(db, *local);
    if (const auto* nonlocal = db.find_collection("particleeffects_skater", "nonlocal")) cat.skater_nonlocal = skater_sets(db, *nonlocal);
    if (cat.skater_local.empty())
        if (const auto* def = db.find_collection("particleeffects_skater", "default")) cat.skater_local = skater_sets(db, *def);
    if (cat.skater_nonlocal.empty()) cat.skater_nonlocal = cat.skater_local;

    if (const auto* amb = db.find_collection("particleeffects_ambient", "default")) {
        cat.ambient_lo = ref_of(db, *amb, kLoSpeedEffect);
        cat.ambient_hi = ref_of(db, *amb, kHiSpeedEffect);
    }
    const std::uint64_t loc_cls = attrib_hash64("particleeffects_locators");
    for (const auto& c : db.collections())
        if (c.class_key == loc_cls) cat.locator_effect[c.key] = ref_of(db, c, kParticleEffect);
    const std::uint64_t dmo_cls = attrib_hash64("particleeffects_dynamicobject");
    for (const auto& c : db.collections()) {
        if (c.class_key != dmo_cls) continue;
        DynamicObjectParticles d;
        d.key = c.key;
        d.name = db.name(c.key);
        d.land = ref_of(db, c, kLand);
        d.slide = ref_of(db, c, kSlide);
        cat.dynamic_objects.push_back(d);
        if (d.name == "default") {
            cat.dmo_contact_threshold = f32_of(db, c, kDmoContactThreshold);
            cat.dmo_slide_speed_sq = f32_of(db, c, kDmoSlideSpeedSq);
        }
    }
    const auto* map = db.find_collection(kAudioSurfaceMapClass, kAudioSurfaceMapCollection);
    const auto map_field = map ? db.resolve_field(*map, kAudioSurfaceMapField) : std::nullopt;
    if (!map_field || !map_field->value->array || map_field->value->array->items.size() != 95)
        throw std::runtime_error("db.big: missing AudioSurfaceMap rows for the particle sets");
    for (std::size_t i = 0; i < 95; ++i) {
        const auto& row = map_field->value->array->items[i];
        if (row.size() != 72) throw std::runtime_error("db.big: malformed AudioSurfaceMap row");
        cat.surface_particle_set[i] = static_cast<std::int32_t>(be32(row.data() + 44)); // word 11 (82495028 lwz r3,0x2C)
    }
    return cat;
}

std::string describe_particle_catalog(const ParticleCatalog& cat) {
    std::ostringstream o;
    auto name_of = [&](std::uint64_t key) -> std::string {
        if (key == 0) return "-";
        if (const auto* d = cat.descriptor(key)) return d->name + "(type " + std::to_string(d->type) + ")";
        char b[24];
        std::snprintf(b, sizeof b, "%016llX", static_cast<unsigned long long>(key));
        return b;
    };
    for (const auto& d : cat.descriptors) {
        char line[512];
        std::snprintf(line, sizeof line,
                      "descriptor %-14s type %2d tex %-22s life %.3g+%.3g scale %.3g+%.3g grow %.3g rate %.3g+%.3g dur %.3g "
                      "grav %.3g drag %.3g vis %.3g fade in %d out %d max %d vel (%.3g %.3g %.3g)+(%.3g %.3g %.3g) "
                      "tr (%.3g %.3g %.3g)+(%.3g %.3g %.3g) rotv (%.3g %.3g %.3g)+(%.3g %.3g %.3g)\n",
                      d.name.c_str(), d.type, d.texture.c_str(), d.life, d.life_variance, d.scale, d.scale_variance,
                      d.scale_growth_rate, d.emission_rate, d.emission_rate_variance, d.emission_duration, d.gravity, d.drag,
                      d.visible_distance, d.alpha_fade_in_complete, d.alpha_fade_out_commence, d.max_particle_count, d.velocity[0],
                      d.velocity[1], d.velocity[2], d.velocity_variance[0], d.velocity_variance[1], d.velocity_variance[2],
                      d.translation[0], d.translation[1], d.translation[2], d.translation_variance[0], d.translation_variance[1],
                      d.translation_variance[2], d.rotation_velocity[0], d.rotation_velocity[1], d.rotation_velocity[2],
                      d.rotation_velocity_variance[0], d.rotation_velocity_variance[1], d.rotation_velocity_variance[2]);
        o << line;
    }
    for (int t = 0; t < kParticleEffectTypeCount; ++t)
        o << "type " << t << " -> " << (cat.descriptor_for_type(t) ? cat.descriptor_for_type(t)->name : std::string("-")) << "\n";
    for (const auto& s : cat.skater_local)
        o << "skater local set " << s.surface << " land " << name_of(s.land) << " slide " << name_of(s.slide) << " throw "
          << name_of(s.throw_) << "\n";
    for (const auto& s : cat.skater_nonlocal)
        o << "skater nonlocal set " << s.surface << " land " << name_of(s.land) << " slide " << name_of(s.slide) << " throw "
          << name_of(s.throw_) << "\n";
    o << "ambient lo " << name_of(cat.ambient_lo) << " hi " << name_of(cat.ambient_hi) << "\n";
    for (const auto& [k, v] : cat.locator_effect) {
        char b[24];
        std::snprintf(b, sizeof b, "%016llX", static_cast<unsigned long long>(k));
        o << "locator " << b << " -> " << name_of(v) << "\n";
    }
    for (const auto& d : cat.dynamic_objects)
        o << "dynamicobject " << d.name << " land " << name_of(d.land) << " slide " << name_of(d.slide) << "\n";
    o << "dmo contact threshold " << cat.dmo_contact_threshold << " slide speed^2 " << cat.dmo_slide_speed_sq << "\n";
    o << "surface particle sets:";
    for (std::size_t i = 0; i < cat.surface_particle_set.size(); ++i) o << ' ' << i << '=' << cat.surface_particle_set[i];
    o << "\n";
    return o.str();
}

EmitterWayPointData parse_emitter_waypoints(std::span<const std::uint8_t> r) {
    // No retail sample exists: the base game's 10 worlds and 395 mission streams hold no 0x00EB001C record (research/PARTICLES.md 4).
    // The type records name the members (tEmitterWayPointData {u32 group count, u32 waypoint count, u32 string count, groups, waypoints,
    // strings}) but the member offsets cannot be checked, so the record is reported rather than guessed at.
    throw std::runtime_error("tEmitterWayPointData: layout unverified (no retail sample, " + std::to_string(r.size()) + " bytes)");
}

} // namespace skate3::assets
