// RECOVERED aud_wp_ambiences fields, matching startup zone and TU3 reference export.
#pragma once
#include "audio_regions.hpp"
#include "skate3/assets/game_data.hpp"
#include <array>
#include <cmath>
#include <string>
#include <unordered_map>
namespace skate3::viewer::audio {
struct WorldAmbienceZone {
    std::uint64_t key{};
    std::int32_t bed{};
    std::string stem;
    float volume{}, fade_out{}, fade_in{};
};
inline std::unordered_map<std::uint64_t,WorldAmbienceZone> load_world_ambience_zones(
    const skate3::assets::AttribDatabase& db,const AudioRegions& regions) {
    // Reference audio_export.py uses the corrected bed 19 member, while preserving both owned sources.
    static constexpr std::array<const char*,23> stems{
        "01_dt_apt","02_dt_less_busy","03_dt_rez","04_dt_main","05_dt_parks","06_dt_open",
        "07_univ_mt_high","08_univ_mt_low","09_univ_campus","10_univ_housing","11_indu_shipyard",
        "12_indu_drydock","13_indu_quarry","14_reclaimed_a","15_indu_new_factory","16_spillway",
        "17_space_park","18_skate_school","19_reclaimed_b_fix","20_indu_old_factory",
        "21_interior_arena_amb","22_interior_tunnel_amb","23_Press_start_screen"};
    std::unordered_map<std::uint64_t,WorldAmbienceZone> result;
    for(const auto& tile:regions.tiles) for(const auto key:tile.keys) {
        if(result.contains(key)) continue;
        const auto* row=db.find_collection(0x656AAE7BB40F6C7Full,key);
        if(!row) throw std::runtime_error("Missing retail ambience zone");
        auto value=[&](std::uint64_t field) {
            const auto resolved=db.resolve_field(*row,field);
            if(!resolved || !resolved->value) throw std::runtime_error("Missing retail ambience field");
            return resolved->value;
        };
        WorldAmbienceZone zone;
        zone.key=key; zone.bed=value(0x4042D2F96C4E4B8Cull)->as_int32();
        zone.volume=value(skate3::assets::attrib_hash64("volume"))->as_float();
        zone.fade_out=value(0x17C3EB9C543E1210ull)->as_float();
        zone.fade_in=value(0x2E2ABEBF53F107ECull)->as_float();
        if(zone.bed<1 || zone.bed>23) throw std::runtime_error("Unresolved retail ambience bed number");
        if(!std::isfinite(zone.volume) || !std::isfinite(zone.fade_in) || !std::isfinite(zone.fade_out) ||
           zone.volume<0 || zone.fade_in<0 || zone.fade_out<0)
            throw std::runtime_error("Invalid retail ambience tuning");
        zone.stem=stems[static_cast<std::size_t>(zone.bed-1)];
        result.emplace(key,std::move(zone));
    }
    return result;
}
}
