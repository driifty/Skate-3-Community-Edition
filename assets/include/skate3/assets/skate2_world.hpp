#pragma once
// ==== skate 2 world ==== Skate 2's San Vanelona, read at run time from the user's own Skate 2 data (research/SKATE2_WORLD.md).
// Nothing is converted: the city is the one world stream "BAM" in data/content/worldbam.big (BIG4), the same stream format the
// Skate 3 districts use (ATOC .xst tables, SFIL .xsf cells, RW4 arenas, RW ClusteredMesh collision, tSplineData rails), so the
// port's district reader (world_district.hpp load_district) reads it as it reads a Skate 3 district; only the container and the
// side data differ:
//  - container: BIG4 named table (BigArchive reads it; Rust crates/skate2-formats/src/big.rs);
//  - cells: 200 m Pres / Sim cells (cPres_<x>_<z>_high), 150 m Tex cells, against Skate 3's 100 m;
//  - locations: data/content/world/stream/BAM/BAM_Sim.loc, a plain XML <LocationTable> of named 4x4 transforms (Rust
//    crates/skate2-formats/src/location.rs), plus the standalone locator arenas of data/big/globallocators.big;
//  - sky and water: data/content/world/models/DIST_skybox(_Textures).rx2 / DIST_Water(_Textures).rx2 in data/big/miscboot.big
//    (Skate 2 loads them at boot, GameModule::OneOffLoadTexture 0x82735730), not named by a `world` row;
//  - proxy world (far LOD): stream PROXY in data/content/worldproxy.big (cPres_<x>_<z>_high_proxy, proxyworld.default).
// The viewer names the city by the map stem kSkate2WorldStem ("SanVanelona.skate", the file need not exist).
#include "skate3/assets/rx2_world.hpp"
#include "skate3/assets/world_district.hpp"

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::assets {

inline constexpr std::string_view kSkate2WorldStem = "SanVanelona"; // the map stem the viewer and the world list use
inline constexpr std::string_view kSkate2WorldStream = "BAM";       // Skate 2's world stream (DEBUG_REFERENCE_WORLD_FILE)
// The free-skate start: the Skate 2 port's selected spawn (crates/skate2-core/src/session/player.rs SELECTED_SPAWN_LOCATION),
// then a new career's start (fe_locations gamestart's locator), then Rob's Park.
inline constexpr std::array<std::string_view, 3> kSkate2StartLocators{"F_WF_Waterfront", "J_Gamestart", "A_RobsPark"};

bool is_skate2_world(std::string_view map_stem); // case-insensitive kSkate2WorldStem

// The Skate 2 data folder: the one holding content/, db/ and big/ (e.g. "...\skate 2 data\data"). From the environment variable
// SKATE2_DATA (that folder, its parent, or db.big itself; the deck viewer sets it from config.ini skate2_data), else a
// "skate 2 data\data" folder beside the working folder or one of its parents. nullopt when none holds data/db/db.big.
std::optional<std::filesystem::path> find_skate2_data();
// The world stream of a Skate 2 data folder (content/worldbam.big, directory BAM). Throws when the archive is missing.
WorldStreamLocation skate2_world_location(const std::filesystem::path& data);
bool skate2_world_available(); // find_skate2_data() and its content/worldbam.big

struct Skate2Location {
    std::string name, category;
    std::array<float, 16> transform{}; // row-major, translation at 12..14 (Skate 2's GetLocationOrientation 0x82a8de48)
};
// BAM_Sim.loc's <LocationTable> (Rust location.rs): every <Location> with its <Name>, <Category> and 16-float <Transform>.
// Throws std::runtime_error("Skate 2 locations: ...") when the file is not a location table.
std::vector<Skate2Location> parse_skate2_location_table(std::string_view xml);
// The world's locations: BAM_Sim.loc of the stream (read from `world`). Empty when the stream has none.
std::vector<Skate2Location> read_skate2_locations(WorldArchive& world);
const Skate2Location* find_skate2_location(const std::vector<Skate2Location>& locations, std::string_view name); // case-insensitive
// A location as a district start: position = translation, heading = atan2(m[8], m[10]) (resolve_district_start's rule).
DistrictStart skate2_location_start(const Skate2Location&, std::string source);
// The free-skate start (kSkate2StartLocators, the first present). nullopt when none is.
std::optional<DistrictStart> skate2_world_start(const std::vector<Skate2Location>& locations);

// The dynamic hulls a free roam of San Vanelona keeps: Skate 2 loads parts of the city as mission streams of content/missions.big
// (cChallengeDynamicHullManager, research/SKATE2_WORLD.md "Dynamic hulls"; Rust crates/skate2-core/src/challenge/dynamic_hull.rs):
// per free-skate activity of its challenge bank (challenge_global_data, load mask bit 2) the hull of the activity's state, loaded
// while the skater is within the activity's box. Here every activity in its UNLOCKED state, all resident (they are small):
// gvr_unlock AddedGvR -> GVR (the Waterfront plaza by the start; without it the plaza is a hole), training_facility_exterior
// Unlocked -> TrainingFacilityExteriorNew_10; dyrdek_skatepark (clubhouse), dannys_megapark_extension, sanvan_tunnel and
// slappys_endgame_unlock have no hull once unlocked. PROVISIONAL: the list is typed in from the vault decode (data/db/db.big
// ChallengeCore: mapping 0x0F2FE38E547C5960, load mask 0xB9E5F5414F748C65), no distance loading, no locked states.
std::vector<std::string> skate2_free_roam_hulls();
// The stream directory of a hull in <data>/content/missions.big (data/content/missions/<hull>; Skate 2 clamps the name to 30
// characters, assets.rs clamp_file_name).
WorldStreamLocation skate2_hull_location(const std::filesystem::path& data, std::string_view hull);

// ==== skate 2 dlc ==== (user 2026-12-09: "the skate 2 dlc maps and challenges dont show up in party play or online") Skate 2's
// downloadable packs: first SKATE2_DLC (the deck viewer sets it to <gamedata>/skate2/DLC beside --config's config.ini, where the
// launcher copies the player's packs: Xbox 360 STFS packages named by hash, mounted here and read in place, as Skate 3's DLC),
// else extracted, <Skate 2 data>/../dlc or <data>/dlc (any depth), each pack's BIGF .big. A pack's world is a world stream of the ordinary layout under
// data/content/world/stream/<stream> (San Van Classic Pack: DLC_Community_Center, DLC_School, DLC_Parkade; DLC_Rob_Fantasy_Plaza;
// DLC_MaloofMoneyCup), read by the district reader as San Vanelona's is. The map stem of a DLC world is its stream name.
struct Skate2DlcWorld {
    std::string stream;          // e.g. DLC_Community_Center (also the map stem)
    std::string title;           // HOST: an English title for the lists ("Community Center")
    std::filesystem::path pack;  // the .big holding the stream
};
std::vector<std::filesystem::path> skate2_dlc_packs();       // every pack .big this install has, sorted; empty without Skate 2
std::vector<std::filesystem::path> skate2_dlc_packs(const std::filesystem::path& data); // the packs beside that Skate 2 data folder
const std::vector<Skate2DlcWorld>& skate2_dlc_worlds();       // the packs' worlds, read once
const Skate2DlcWorld* find_skate2_dlc_world(std::string_view map_stem); // case-insensitive; nullptr when none
// A DLC world's start: its online free skate location (freeskate_online_*), else its first location. nullopt without locations
// (DLC_MaloofMoneyCup's stream has no <stream>_Sim.loc).
std::optional<DistrictStart> skate2_dlc_world_start(const std::vector<Skate2Location>& locations);

// The sky dome and the water model of San Vanelona (miscboot.big). nullopt when the archive does not hold them; throws when they
// do not read.
std::optional<WorldSky> load_skate2_sky(const std::filesystem::path& data);
std::optional<WorldWater> load_skate2_water(const std::filesystem::path& data);
// The proxy world: stream PROXY of content/worldproxy.big, read like load_proxy_district (no collision; textures shared with `full`).
std::optional<District> load_skate2_proxy(const std::filesystem::path& data, const District* full = nullptr, unsigned workers = 4,
                                          std::function<void(std::string_view, const AtocRecord&, std::span<const std::uint8_t>)> on_asset = {},
                                          AtocTable* pres_table = nullptr);

} // namespace skate3::assets
