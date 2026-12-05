// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/assets/skate1_challenges.hpp"

#include "skate3/assets/apt_localization.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/fe_format.hpp"
#include "skate3/assets/skate1_world.hpp"
#include "skate3/io/long_path.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

namespace skate3::assets {
namespace {

std::vector<std::uint8_t> read_file(const std::filesystem::path& path) {
    const auto size = skate3::io::file_size(path);
    if (size > 64ull * 1024 * 1024) throw std::runtime_error("Skate 1 challenge file is too large: " + path.string());
    skate3::io::ifstream in(path, std::ios::binary);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (!in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("Cannot read Skate 1 challenge file: " + path.string());
    return bytes;
}

std::uint32_t be32(std::span<const std::uint8_t> raw, std::size_t offset) {
    if (offset > raw.size() || raw.size() - offset < 4) throw std::runtime_error("Truncated Skate 1 challenge field");
    return std::uint32_t(raw[offset]) << 24 | std::uint32_t(raw[offset + 1]) << 16 |
           std::uint32_t(raw[offset + 2]) << 8 | raw[offset + 3];
}

AttribDatabase load_database(const std::filesystem::path& data) {
    const auto vlt = read_file(data / "db" / "skater.vlt"), bin = read_file(data / "db" / "skater.bin");
    return AttribDatabase::load(vlt, bin, vlt, bin);
}

const ParkLocation* find_location(const std::vector<ParkLocation>& locations, std::string_view name) {
    const auto it = std::ranges::find_if(locations, [&](const auto& location) {
        return std::equal(location.name.begin(), location.name.end(), name.begin(), name.end(), [](unsigned char a, unsigned char b) {
            return std::tolower(a) == std::tolower(b);
        });
    });
    return it == locations.end() ? nullptr : &*it;
}

std::string field_text(const AttribDatabase& db, const AttribCollection& record, std::string_view field) {
    const auto value = db.resolve_field(record, field);
    return value && value->value && value->value->raw.size() >= 4
        ? value->value->heap_string(value->value->as_u32()) : std::string{};
}

std::optional<AptLocalization> party_language(const std::filesystem::path& data) {
    const auto path = data / "big" / "english.big";
    std::error_code ec;
    if (!skate3::io::is_regular_file(path, ec)) return std::nullopt;
    const BigArchive archive(path);
    const auto* global = archive.find("data/fe/languages/english/LANGUAGE_English_Global.BIN");
    const auto* histogram = archive.find("data/fe/languages/english/LANGUAGE_English_HISTOGRAM.BIN");
    if (!global || !histogram) return std::nullopt;
    return AptLocalization::parse(archive.read(*global), archive.read(*histogram));
}

int party_location_order(std::string_view key) {
    // BackEndState_PartyPlay::mLocations, Spot Battle row. The twenty numbered
    // locations follow these six in order of their LocationID.
    constexpr std::array<std::string_view, 6> first{
        "ID_LOCATION_MP_WAREHOUSESTEPS", "ID_LOCATION_MP_SPOTBATTLE_FINANCIAL_MATRIXRAIL",
        "ID_LOCATION_MP_SPOTBATTLE_MINIMEGA", "ID_LOCATION_MP_SPOTBATTLE_GARBAGECHUTE",
        "ID_LOCATION_MP_X_GAMES", "ID_LOCATION_MP_D_WAY_MEGAPARK"};
    if (const auto it = std::ranges::find(first, key); it != first.end())
        return static_cast<int>(it - first.begin());
    constexpr std::string_view numbered = "ID_LOCATION_MP_FP_U1_OWNSPOT_";
    if (key.starts_with(numbered)) {
        key.remove_prefix(numbered.size());
        int number{};
        const auto [end, ec] = std::from_chars(key.data(), key.data() + key.size(), number);
        if (ec == std::errc{} && end == key.data() + key.size() && number >= 1 && number <= 20)
            return static_cast<int>(first.size()) + number - 1;
    }
    return 26;
}

template<class Visitor>
void visit_items(const AttribValue* value, Visitor visit) {
    if (!value) return;
    if (value->array) {
        for (const auto item : value->array->items) visit(*value, item);
    } else {
        visit(*value, value->raw);
    }
}

std::vector<Skate1BattleVolume> volumes(const AttribValue* value) {
    std::vector<Skate1BattleVolume> result;
    visit_items(value, [&](const AttribValue& owner, std::span<const std::uint8_t> raw) {
        const auto id = std::uint64_t(be32(raw, 8)) << 32 | be32(raw, 12);
        if (id) result.push_back({owner.heap_string(be32(raw, 0)), id, {}, {}});
    });
    return result;
}

std::vector<std::array<float, 2>> map_outline(const BigArchive& archive, std::string_view online_id) {
    const auto* entry = archive.find("data/boundary/" + std::string(online_id) + ".xml");
    if (!entry) return {};
    if (entry->unpacked_size > 1024 * 1024) throw std::runtime_error("Skate 1 challenge outline is too large");
    const auto bytes = archive.read(*entry);
    const std::string_view xml(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    if (xml.find("<Boundary>") == xml.npos || xml.find("</Boundary>") == xml.npos)
        throw std::runtime_error("Invalid Skate 1 map outline: " + entry->path);
    std::vector<std::array<float, 2>> points;
    for (std::size_t at = 0; (at = xml.find("<Point>", at)) != xml.npos;) {
        at += 7;
        const auto end = xml.find("</Point>", at);
        if (end == xml.npos) throw std::runtime_error("Unterminated Skate 1 map outline point");
        std::istringstream input{std::string(xml.substr(at, end - at))};
        input.imbue(std::locale::classic());
        std::array<float, 2> point{};
        char comma{};
        if (!(input >> point[0] >> comma >> point[1]) || comma != ',' ||
            !std::isfinite(point[0]) || !std::isfinite(point[1]) || !(input >> std::ws).eof())
            throw std::runtime_error("Invalid Skate 1 map outline point");
        points.push_back(point);
        at = end + 8;
    }
    if (points.size() < 3) throw std::runtime_error("Skate 1 map outline has fewer than three points");
    return points;
}

} // namespace

std::vector<ParkLocation> skate1_world_locations(const std::filesystem::path& data_dir) {
    const auto bytes = read_file(data_dir / "content" / "world" / "stream" / "BAM.loc");
    return parse_location_table_xml(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
}

std::vector<Skate1FreeSkateStart> skate1_free_skate_starts(const std::filesystem::path& data_dir) {
    const auto db = load_database(data_dir);
    const auto locations = skate1_world_locations(data_dir);
    const auto cls = attrib_hash64("challenges"), root = attrib_hash64("freeskate");
    std::unordered_set<std::uint64_t> parents;
    for (const auto& record : db.collections())
        if (record.class_key == cls) parents.insert(record.parent);
    // English labels for the released game's place records. Their presence,
    // destination, and facing are read from the selected edition.
    static constexpr std::pair<std::string_view, std::string_view> titles[]{
        {"freeskate_planb", "Plan B Warehouse"}, {"freeskate_financial_xgames", "X Games"},
        {"freeskate_suburbs_mansion", "Mansion"}, {"freeskate_suburbs_communitycenter", "Community Center"},
        {"zen_freeskate", "Zen Plaza"}, {"library_freeskate", "Library"},
        {"elementaryschool_freeskate", "Elementary School"}, {"freeskate_parkade", "Parkade"},
        {"freeskate_regs_skatepark", "Reg's Skatepark"}, {"freeskate_financial_matrix", "The Matrix"},
        {"dist_urbanres_freeskate", "Art Gallery"}, {"outskirts_megapark_freeskate", "Mega Park"},
        {"oldtown_freeskate_diy", "DIY Skatepark"}, {"oldtown_freeskate_marketplace", "Marketplace"},
        {"oldtown_freeskate_cityhall", "City Hall"}, {"oldtown_freeskate_industrial_warehouse", "Industrial Warehouse"}
    };
    std::vector<Skate1FreeSkateStart> out;
    for (const auto& record : db.collections()) {
        if (record.class_key != cls || parents.contains(record.key)) continue;
        auto parent = record.parent;
        for (std::size_t depth = 0; parent && parent != root && depth < 16; ++depth) {
            const auto* ancestor = db.find_collection(cls, parent);
            parent = ancestor ? ancestor->parent : 0;
        }
        if (parent != root) continue;
        const auto id = field_text(db, record, "Name");
        const auto title = std::ranges::find_if(titles, [&](const auto& pair) { return pair.first == id; });
        if (id.empty()) continue;
        if (const auto* location = find_location(locations, field_text(db, record, "Location")))
            out.push_back({id, title != std::end(titles) ? std::string(title->second) : id, *location});
    }
    return out;
}

std::vector<Skate1SpotBattle> load_skate1_spot_battles(const std::filesystem::path& data_dir) {
    const auto db = load_database(data_dir);
    const auto language = party_language(data_dir);
    const auto streamer_locations = skate1_world_locations(data_dir);
    std::error_code ec;
    const auto misc_path = data_dir / "big" / "miscgame.big";
    const bool retail = skate3::io::is_regular_file(misc_path, ec);
    const BigArchive misc(retail ? misc_path : data_dir / "big" / "misc.big");
    const BigArchive missions(data_dir / "big" / "missions.big");
    std::vector<ParkLocation> locations;
    // The game registers the compiled location descriptors with cLocationManager.
    // BAM.loc supplies streamer positions and omits the numbered spawn transforms.
    const auto add_locations = [&](std::span<const std::uint8_t> bytes, std::string_view source) {
        for (auto& location : parse_arena_locations(bytes)) {
            location.source = source;
            locations.push_back(std::move(location));
        }
    };
    std::unordered_map<std::uint64_t, std::pair<ArenaTriggerVolume, std::string>> mission_volumes;
    for (const auto& entry : missions.entries()) {
        std::string lower = entry.path;
        for (auto& ch : lower) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (!lower.starts_with("data/content/missions/") ||
            !lower.ends_with(".rx2") || lower.ends_with("_textures.rx2")) continue;
        if (entry.unpacked_size > 64ull * 1024 * 1024)
            throw std::runtime_error("Skate 1 Spot Battle scene is too large: " + entry.path);
        const auto bytes = missions.read(entry);
        add_locations(bytes, entry.path);
        for (auto& volume : parse_arena_trigger_volumes(bytes))
            mission_volumes.try_emplace(volume.instance_id, std::move(volume), entry.path);
    }
    // ==== CE merge ==== main's visit_skate1_world has no asset-type filter: only the simulation and model assets are read here, and
    // far_detail visits the far cells' copies too (the branch's visitor read every cell's records)
    visit_skate1_world(data_dir, [&](const AtocRecord& record, std::span<const std::uint8_t> bytes) {
        if (record.asset_type != kAtocSimulation && record.asset_type != kAtocModel) return;
        add_locations(bytes, "Skate 1 BAM.xsf");
        // The released game also stores Spot Battle volumes in the BAM cells.
        if (retail)
            for (auto& volume : parse_arena_trigger_volumes(bytes))
                mission_volumes.try_emplace(volume.instance_id, std::move(volume), "BAM.xsf");
    }, true);
    const auto bind_volumes = [&](const AttribValue* field) {
        auto result = volumes(field);
        for (auto& v : result) {
            const auto it = mission_volumes.find(v.id);
            if (it == mission_volumes.end()) continue;
            v.shape = it->second.first;
            v.scene_path = it->second.second;
        }
        return result;
    };

    // The retail game registers local and online Spot Battles under these
    // roots. Most shipped records use mp_fp_u1_ownspot* or ol_fp_u1_ownspot* names.
    const auto offline = attrib_hash64("ownthespot_multi_offline");
    const auto online = attrib_hash64("ownthespot_online");
    const auto challenge_class = attrib_hash64("challenges");
    std::vector<Skate1SpotBattle> battles;
    for (const auto& record : db.collections()) {
        if (record.class_key != challenge_class || (record.parent != offline && record.parent != online)) continue;
        const auto get = [&](std::string_view name) -> const AttribValue* {
            const auto value = db.resolve_field(record, name);
            return value ? value->value : nullptr;
        };
        const auto text = [&](std::string_view name) -> std::string {
            const auto* value = get(name);
            return value ? value->heap_string(value->as_u32()) : std::string{};
        };
        Skate1SpotBattle battle;
        battle.id = text("Name");
        if (battle.id.empty()) continue;
        battle.online = record.parent == online;
        battle.title_key = text("Title");
        battle.location_key = text("LocationID");
        if (language)
            if (const auto localized = language->find(battle.location_key)) battle.location_name = fe_utf8(*localized);
        battle.flythrough = text("NISFlyThroughScene");
        if (const auto* value = get("TimeLimit")) battle.time_limit = value->as_float();
        if (const auto* value = get("NumRounds")) battle.rounds = value->as_int32();
        if (const auto* value = get("PointRequirement")) battle.point_requirement = value->as_int32();
        battle.attempt_locator = text("SkateAttemptSpawnPoint");
        battle.observer_locator = text("Location");
        const auto bind_location = [&](const std::string& name) -> const ParkLocation* {
            const auto* it = find_location(locations, name);
            if (!it) it = find_location(streamer_locations, name);
            return it;
        };
        const auto index_location = [&](const std::string& name, const ParkLocation& record) {
            auto location = record;
            location.name = name;
            if (location.source.empty()) location.source = "Skate 1 BAM.loc";
            battle.world_locations.push_back(std::move(location));
        };
        const auto start = [&](const std::string& name) -> std::optional<DistrictStart> {
            const auto* it = bind_location(name);
            if (!it) return std::nullopt;
            index_location(name, *it);
            const auto pose = spawn_location(*it, 0);
            return DistrictStart{pose[3], std::atan2(pose[2][0], pose[2][2]), name, battle.world_locations.back().source};
        };
        battle.attempt = start(battle.attempt_locator);
        battle.observer = start(battle.observer_locator);
        visit_items(get("VisualIndicators"), [&](const AttribValue& owner, std::span<const std::uint8_t> raw) {
            // The early tVisualEditorData layout stores the locator pointer at +4.
            auto name = owner.heap_string(be32(raw, 4));
            if (!name.empty()) {
                if (const auto* location = bind_location(name)) index_location(name, *location);
                battle.indicator_locators.push_back(std::move(name));
            }
        });
        battle.scoring_boundaries = bind_volumes(get("OTSScoringBoundary"));
        battle.trigger_boundaries = bind_volumes(get("OTSTriggerBoundary"));
        battle.spot_volumes = bind_volumes(get("OTSSpotVolumes"));
        if (battle.online) battle.map_outline = map_outline(misc, battle.id);
        battles.push_back(std::move(battle));
    }

    // Local variants lack their own map outlines. The exact shared attempt
    // locator identifies the matching online entry, including renamed spots.
    for (auto& battle : battles) {
        if (battle.online || battle.attempt_locator.empty()) continue;
        const auto paired = std::find_if(battles.begin(), battles.end(), [&](const auto& other) {
            return other.online && other.attempt_locator == battle.attempt_locator;
        });
        if (paired != battles.end()) battle.map_outline = paired->map_outline;
    }
    std::sort(battles.begin(), battles.end(), [](const auto& a, const auto& b) {
        if (a.online != b.online) return !a.online;
        const int left = party_location_order(a.location_key), right = party_location_order(b.location_key);
        return left == right ? a.id < b.id : left < right;
    });
    return battles;
}

} // namespace skate3::assets
