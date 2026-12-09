#pragma once
// TU3 surface types for the deck viewer (README "Surfaces"), ported from the Rust reference
// (read only) and, where the reference leaves the link open, from the TU3 listing:
//   vote            skate-core physics/contact_feedback/collision_info.rs choose_surface: the wheel
//                   surface vote 82C08818 (CollisionInfo+776) over the four wheel lines' physics
//                   surfaces (82C079E0) and the BoardGround 82C07D20 contacts / water flag 808 bit 25
//   Collision+16    Skateboard::FillPhysOut 82C02FD8..82C02FE0 stores CollisionInfo+776 into the
//                   PhysOut collision record (PhysOut+24) +16 (player_state/publication.rs
//                   surface_type_16; the FilteredState stairs counter reads the same value)
//   selection       ProcessInput 82DB4484..82DB4514 (skate-core input_phase/publication.rs
//                   select_surface: the state variant's +60 override, jump table 82DB44CC) and
//                   SurfacePhysics 82D86018 (select_surface_mode) -> Processed2540 / 2544 / 2552
//   special         ProcessOutput 82DB8120 / 82DB80C8 (skate-core input_phase/special_surface.rs
//                   publish_special_surface): State65 / State69 and Collision 3481 / 28
//   publication     publish_physical_outputs (input_phase/publication.rs): Processed2924 <- Collision28,
//                   Processed2488 bit 30 <- Collision3481 (WipeoutGround's special surface)
//   profiles        skate-game physics/ground_runtime/{settings,surface}.rs GroundProfiles (SurfacePhysics
//                   constructor 82D85D08 binds smooth / rough / slow / slippery / veryslow) and
//                   player_input/initial.rs (physics_mode Hash_5548109D7B0CB70C -> state variant +60)
//
// RECOVERED link (the reference does not make it): input_phase/types.rs documents ProcessInput's
// default surface as `player+1896 -> +0 -> +24 -> +16` but stores it in a host field
// (`surface_default_mode`) that nothing writes, so the reference always selects smooth. In TU3,
// player+1896 is the SurfacePhysics object built at 82DB1CD0..82DB1CE4 with +0 = player+1800 (the
// PhysOut, 82DE4940) and +4 = player+1804 (Processed); PhysOut+24 is the collision record (82DE4AEC
// ..82DE4B00; FillPhysOut writes Collision 3296..3299 through 24(r31)) and 82C02FE0 stores the
// vote at its +16. So Processed2540 of a tick is the completed tick's wheel surface vote after
// the variant override and 82D86018's normalization.
#include "ground_riding.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>

namespace skate3::viewer::reference::surfaces {

// ---------------------------------------------------------------- 82C08818 (collision_info.rs choose_surface)
// Noncontacting wheels with a line hit still contribute one vote; contacting wheels four. Equal
// counts favour the lower ID; IDs 14 / 15 are accumulated but not considered by the winner scan.
// The wheel-line surfaces are (tag >> 7) & 31: an ID above 15 would overrun the native 16-entry
// histogram (the reference asserts).
inline std::uint32_t choose_surface(const std::array<std::uint32_t, 4>& surfaces, const std::array<bool, 4>& contacts,
                                    bool forced_twelve) {
    std::array<std::uint32_t, 16> votes{};
    for (std::size_t i = 0; i < 4; ++i) {
        const std::uint32_t surface = surfaces[i];
        if (surface != 0u) {
            if (surface >= 16u) throw std::runtime_error("82C08818: native surface histogram index exceeded (" + std::to_string(surface) + ")");
            votes[surface] += contacts[i] ? 4u : 1u;
        }
    }
    std::uint32_t winner = 1u, maximum = 0u;
    for (std::uint32_t surface = 1u; surface < 14u; ++surface)
        if (votes[surface] > maximum) {
            maximum = votes[surface];
            winner = surface;
        }
    return forced_twelve ? 12u : winner;
}

// ---------------------------------------------------------------- ProcessInput 82DB4484..82DB4514 + SurfacePhysics 82D86018
// The physics_mode collections' Hash_5548109D7B0CB70C (state variant +60), easy / normal /
// hardcore / motorized / test (player_input/initial.rs, keys at 82DB1B08..1B78).
inline constexpr std::array<const char*, 5> kStateVariantKeys{"easy", "normal", "hardcore", "motorized", "test"};
// SurfacePhysics 82D85D08's five collection keys at +24 / +40 / +56 / +72 / +88 (surface.rs surface_key).
inline const char* surface_key(std::uint32_t mode) {
    switch (mode) {
    case 1: return "smooth";
    case 2: return "rough";
    case 3: return "slow";
    case 4: return "slippery";
    case 5: return "veryslow";
    default: throw std::runtime_error("Processed surface mode " + std::to_string(mode) + " was not normalized by SurfacePhysics");
    }
}
struct Selection {
    std::uint32_t mode_2540{};       // normalized 1..5
    std::uint32_t primary_2544{};    // SurfacePhysics record offset: the physics_surfaces collection (24 + 16 (mode - 1))
    std::uint32_t secondary_2552{};  // SurfacePhysics record offset: the wheel material triple (104 + 12 (mode - 1))
};
// 82D86018: 2540 = requested, then (requested - 1) > 5 -> 1, 6 -> 3; 1..5 store the record pointers.
inline Selection select_surface_mode(std::uint32_t requested) {
    const std::uint32_t mode = requested >= 1u && requested <= 5u ? requested : requested == 6u ? 3u : 1u;
    return {mode, 24u + 16u * (mode - 1u), 104u + 12u * (mode - 1u)};
}
// 82DB4494..82DB4514: with the variant's +60 byte, the default 1..3 -> 1, 5 -> 3, 13 -> 2 (jump table
// 82DB44CC); other values (and every value without the byte) pass through to 82D86018.
inline std::uint32_t variant_request(bool surface_override_enabled_60, std::uint32_t surface_default) {
    if (!surface_override_enabled_60) return surface_default;
    switch (surface_default) {
    case 1: case 2: case 3: return 1u;
    case 5: return 3u;
    case 13: return 2u;
    default: return surface_default;
    }
}
// select_surface: the state variant index (Processed2528, packet 10928) must name one of the five
// variants (the reference returns InputPhaseError::InvalidStateVariant).
inline Selection select_surface(const std::array<bool, 5>& surface_override_enabled_60, std::uint32_t variant_index_2528,
                                std::uint32_t surface_default) {
    if (variant_index_2528 >= surface_override_enabled_60.size())
        throw std::runtime_error("ProcessInput: invalid state variant " + std::to_string(variant_index_2528));
    return select_surface_mode(variant_request(surface_override_enabled_60[variant_index_2528], surface_default));
}

// ---------------------------------------------------------------- ProcessOutput 82DB8120 (special_surface.rs)
// 8208081C in the TU3 mapped image, used by both air-probe branches.
inline constexpr std::uint32_t kProbeTimeBits = 0x3D851EB8u;
struct LineTestSurface { // Processed960 / 1008 / 1056 (the skeleton line tests' packed surface and hit)
    std::uint32_t surface{};
    float position_y{};
    bool valid{};
};
// The completed PhysOut fields 82DB8120 reads (written earlier in the same ProcessOutput) and the
// Processed / BoardGround values. Unused branches' inputs may stay at their reset values.
struct SpecialSurfaceFrame {
    std::uint32_t state_2508{};                    // Processed2508 (SetPhysicsState: the current state)
    std::array<LineTestSurface, 3> line_tests_960_1008_1056{};
    std::uint32_t collision_surface_16{};          // Collision+16 (the vote, FillPhysOut 82C02FE0)
    std::uint32_t board_flags_808{};               // BoardGround CollisionInfo 808 (bit 25: a contact on surface 12)
    float board_height{};                          // BoardGround: the y of the last surface-12 contact report
    std::uint32_t air_surface_category_232{};      // the trajectory selection's surface category
    float air_184{};                               // Air 184 (KnownAir time until collision)
    float air_collision_position_16_y{};           // Air 16 y (KnownAir collision position)
    bool collision_214{}, collision_217{};         // SkeletonCollision Fill 82BD60C8: material 6 / 12 contact
    float collision_surface_height_208{};          // SkeletonCollision: the y of the last material-12 report
    bool collision_3483{};                         // Wipeout300 Fill: imminent surface 12
    // HOST (Community Edition, Mods > Other "Skate Out of Bounds"): surface 6 (out of bounds: the teleport back) and 9 (grass:
    // the bail) do nothing, so the skater can ride and walk on them. Water (12) still reacts.
    bool skate_out_of_bounds{};
    float collision_predicted_position_64_y{};     // Wipeout300 Fill: predicted position y
    std::array<bool, 2> offboard_306_307{};        // OffBoard 306 / 307 (the feet bytes)
    std::uint32_t offboard_word_144{};             // BipedAir Fill: the selected landing surface category
    float offboard_scalar_32{}, offboard_scalar_148{};
    bool air_448{};                                // FootPlantManager Fill: footplant active
    std::uint32_t footplant_surface_224{};         // FootPlantManager Fill: the planted foot's packed surface
    float footplant_surface_height_216{};
};
// In / out: the state flags 65 (wipeout request) and 69 (teleport request) and Collision 3481 / 28
// as the earlier publishers left them (the ProcessOutput reset: false / 0).
struct SpecialSurfaceOutput {
    bool state_65{}, state_69{};
    std::uint8_t collision_3481{};
    float collision_28{};
};
namespace detail {
inline void react(SpecialSurfaceOutput& out, std::uint32_t surface, bool skate_out_of_bounds = false) {
    if (skate_out_of_bounds && (surface == 6u || surface == 9u)) return;
    switch (surface) {
    case 6: out.state_69 = true; break;
    case 9: case 12: out.state_65 = true; break;
    default: break;
    }
}
inline void water(SpecialSurfaceOutput& out, float height) {
    out.collision_3481 = 1;
    out.collision_28 = height;
}
} // namespace detail
inline void publish_special_surface(const SpecialSurfaceFrame& f, SpecialSurfaceOutput& out) {
    using detail::react;
    using detail::water;
    const float probe_time = bits(kProbeTimeBits);
    switch (f.state_2508) {
    case 100: case 101: case 102: case 103: case 104: case 503:
        react(out, f.collision_surface_16, f.skate_out_of_bounds);
        out.collision_3481 = static_cast<std::uint8_t>((f.board_flags_808 >> 25) & 1u);
        out.collision_28 = f.board_height; // the native branch copies the height even when the flag is zero
        break;
    case 201:
        if (f.air_surface_category_232 == 12u && f.air_184 < probe_time) {
            out.state_65 = true;
            water(out, f.air_collision_position_16_y);
        }
        break;
    case 300:
        if (f.collision_214 && !f.skate_out_of_bounds) out.state_69 = true;
        if (f.collision_217) water(out, f.collision_surface_height_208);
        else if (f.collision_3483) water(out, f.collision_predicted_position_64_y);
        break;
    case 500: case 502: {
        const auto& left = f.line_tests_960_1008_1056[0];
        const auto& right = f.line_tests_960_1008_1056[1];
        const std::uint32_t a = (left.surface >> 7) & 31u, b = (right.surface >> 7) & 31u;
        if (f.offboard_306_307[0]) {
            react(out, a, f.skate_out_of_bounds);
            if (a == 12u) water(out, left.position_y);
        } else if (f.offboard_306_307[1]) {
            react(out, b, f.skate_out_of_bounds);
            if (b == 12u && out.collision_3481 == 0u) water(out, right.position_y);
        } else if (a == 12u && b == 12u) {
            out.state_65 = true;
            if (out.collision_3481 == 0u) {
                const float l = left.position_y, r = right.position_y;
                water(out, r < l ? r : l); // vminfp v59,v60,v61 (right, left), including unordered / equal selection
            }
        }
        break;
    }
    case 501:
        if (f.offboard_word_144 == 12u && f.offboard_scalar_32 < probe_time) {
            out.state_65 = true;
            water(out, f.offboard_scalar_148);
        }
        break;
    case 601:
        if (f.air_448) {
            const std::uint32_t surface = (f.footplant_surface_224 >> 7) & 31u;
            react(out, surface, f.skate_out_of_bounds);
            if (surface == 12u) water(out, f.footplant_surface_height_216);
        }
        break;
    case 602: {
        const auto& line = f.line_tests_960_1008_1056[2];
        if (line.valid) {
            const std::uint32_t surface = (line.surface >> 7) & 31u;
            react(out, surface, f.skate_out_of_bounds);
            if (surface == 12u) water(out, line.position_y);
        }
        break;
    }
    default: break;
    }
}

// ---------------------------------------------------------------- publish_physical_outputs (Processed2488 bit 30 / 2924)
struct PhysicalOutputs {
    std::uint32_t flags_2488{};
    float collision_scalar_2924{};
};
inline PhysicalOutputs publish_physical_outputs(std::uint32_t flags_2488, std::uint8_t collision_3481, float collision_28) {
    // replace_byte(flags_2488, 30, flag_3481): the byte's low bit replaces bit 30.
    return {(flags_2488 & ~(1u << 30)) | ((static_cast<std::uint32_t>(collision_3481) & 1u) << 30), collision_28};
}

// ---------------------------------------------------------------- FilteredState stairs counter (filtered_state.rs)
// frames_since_ground_stairs = count(previous, !(category == 100 && surface == 8)).
inline std::int32_t frames_since_ground_stairs(std::int32_t previous, std::int32_t physics_category, std::int32_t physics_surface_type) {
    return !(physics_category == 100 && physics_surface_type == 8) ? previous + 1 : 0;
}

// ---------------------------------------------------------------- stock profiles (GroundProfiles / initial.rs)
// Every ground setting of the selected physics_mode for the five surfaces (index = Processed2540 - 1)
// and the five state variants' override byte. All from db.big through StockCollections.
struct Profiles {
    std::array<ground::Settings, 5> ground{};
    std::array<bool, 5> surface_override_enabled_60{};
    static Profiles load(const anim::StockCollections& d, const char* physics_mode) {
        Profiles p;
        for (std::uint32_t mode = 1; mode <= 5; ++mode) p.ground[mode - 1] = ground::Settings::load(d, physics_mode, surface_key(mode));
        for (std::size_t i = 0; i < kStateVariantKeys.size(); ++i)
            p.surface_override_enabled_60[i] = d.boolean("physics_mode", kStateVariantKeys[i], "Hash_5548109D7B0CB70C");
        return p;
    }
};

} // namespace skate3::viewer::reference::surfaces
