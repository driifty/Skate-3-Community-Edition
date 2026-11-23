// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== custom maps ==== (research/CUSTOM_MAPS.md "Challenge boxes") The challenge boxes of a custom map as challenges the game
// can run. The game has no data of its own for them, so each box borrows a retail challenge of its type as its TEMPLATE:
//  - the retail state graph (the game's own Lua, read from the player's db.big) and the template's records run unchanged;
//  - the catalogue entry (missions::Mission) is the template's with the box's own places put in: its trigger volumes keep the
//    template's ids (the script and the objective predicates name volumes by id) but take the box's shapes, its start
//    locators keep their names but take the box's start marker, and the district is the custom map's;
//  - the few values the script reads from the records and that must be the box's own (its name, which keys results and high
//    scores; its title; its score targets; no retail intro scene, no retail indicators) are put over the records while the
//    challenge runs (assets::ChallengeDb overrides through challenge::ChallengeAlias).
// Nothing is written to the game's files and nothing of them is converted. A box's id is "cm_<map>_<object>".
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/challenge_db.hpp"
#include "skate3/assets/custom_map.hpp"
#include "skate3/challenge/graph_data.hpp"
#include "skate3/io/long_path.hpp"
#include "skate3/missions/runtime.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace skate3::viewer::host::custom_challenges {

struct Set {
    std::vector<missions::Mission> missions;                               // appended to the catalogue while the map is loaded
    std::map<std::string, challenge::ChallengeAlias, std::less<>> aliases;  // challenge::set_challenge_aliases
    std::vector<std::string> log;                                           // CUSTOM_CHALLENGE lines
    bool has(std::string_view id) const { return aliases.find(id) != aliases.end(); }
};

inline std::string challenge_id(const std::string& map, const std::string& object) {
    std::string out = "cm_";
    for (const std::string* part : {&map, &object}) {
        for (const char c : *part) out += std::isalnum(static_cast<unsigned char>(c)) ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : '_';
        if (part == &map) out += '_';
    }
    return out;
}
// A locator at `position` facing `heading` (radians, 0 = +Z): row major, rows = right, up, forward, position.
inline std::array<float, 16> placement(const std::array<float, 3>& position, float heading) {
    const float s = std::sin(heading), c = std::cos(heading);
    return {c, 0.f, -s, 0.f, 0.f, 1.f, 0.f, 0.f, s, 0.f, c, 0.f, position[0], position[1], position[2], 1.f};
}
inline void set_box(missions::Volume& volume, const assets::custom_map::Object::Box& box) {
    volume.center = box.centre;
    volume.half = box.half;
    volume.axes = box.axes;
    volume.supported = true;
    volume.unsupported_reason.clear();
}
// `box` grown by `metres` on every side.
inline assets::custom_map::Object::Box grown(assets::custom_map::Object::Box box, float metres) {
    for (float& h : box.half) h += metres;
    return box;
}
// The volume ids an objective predicate names: ObjectiveTrigger.EnteredVolume("<decimal id>", ...) / IsInVolume(...).
inline std::set<std::uint64_t> predicate_volumes(const missions::Mission& mission) {
    std::set<std::uint64_t> out;
    for (const auto& objective : mission.objectives) {
        const std::string& s = objective.source;
        for (std::size_t at = 0; (at = s.find("Volume(\"", at)) != std::string::npos;) {
            at += 8;
            std::size_t end = at;
            while (end < s.size() && std::isdigit(static_cast<unsigned char>(s[end]))) ++end;
            if (end > at && end < s.size() && s[end] == '"') out.insert(std::stoull(s.substr(at, end - at)));
        }
    }
    return out;
}

namespace detail {
// The first part of a kind among a challenge's children, else nullptr.
inline const assets::custom_map::Object* part(const std::vector<const assets::custom_map::Object*>& children, std::string_view kind) {
    for (const auto* c : children) if (c->role == "challenge_part" && c->prop("s3_part") == kind) return c;
    return nullptr;
}
// What every type shares: the template copy with the box's identity, district and start; the retail places that mean
// nothing on a custom map are dropped.
inline missions::Mission base(const missions::Mission& tmpl, const std::string& id, const assets::custom_map::Object& box, const std::string& district,
                              const std::array<float, 16>& start) {
    missions::Mission m = tmpl;
    m.id = id;
    m.title = box.prop("s3_title", box.name);
    m.description = box.prop("s3_description", m.title);
    m.district = district;
    m.start = start;
    m.challenge_start = start;
    m.signup_half_extent = std::clamp(box.number("s3_signup_radius", 3.f), 1.f, 40.f);
    m.start_slots.assign(std::max<std::size_t>(m.start_slots.size(), 1), start);
    for (auto& [name, slots] : m.locator_slots) slots.assign(std::max<std::size_t>(slots.size(), 1), start);
    m.leader_start.reset();
    m.endpoint_indicator.reset();
    m.spline_indicators.clear();
    m.signup_camera.reset();
    m.teleport.reset();
    m.required_hulls.clear();
    m.lot_activity_keys.clear();
    m.lot_parent_key = 0;
    return m;
}
inline std::array<float, 16> start_of(const assets::custom_map::Object& box, const std::vector<const assets::custom_map::Object*>& children) {
    if (const auto* marker = part(children, "start")) return placement(marker->origin, marker->heading());
    // No start marker: 2 m in front of the box (its local -Y side), facing it, on the box's floor.
    const auto b = box.box();
    const std::array<float, 3> front{b.centre[0] - b.axes[1][0] * (b.half[1] + 2.f), b.centre[1] - b.half[2], b.centre[2] - b.axes[1][2] * (b.half[1] + 2.f)};
    return placement(front, std::atan2(b.axes[1][0], b.axes[1][2]));
}
// The first retail challenge of a family that `usable` accepts (catalogue order: the base game's first).
template <class Usable> const missions::Mission* template_of(const missions::Catalog& retail, std::string_view family, Usable&& usable) {
    for (const auto& m : retail.missions)
        if (m.family == family && m.start && usable(m)) return &m;
    return nullptr;
}
// The records' overrides every type needs: the box's own name and title; no retail intro scene or indicators.
inline void common_overrides(const assets::ChallengeDb& db, const challenge::ChallengeRecords& records, const std::string& id, const std::string& title) {
    db.override_text(records.definition, assets::attrib_hash64("Name"), id);
    db.override_text(records.global_data, assets::attrib_hash64("Title"), title);
    for (const char* list : {"IntroPresentationEvents", "VisualIndicators"}) {
        db.override_empty_array(records.local_data, assets::attrib_hash64(list));
        db.override_empty_array(records.global_data, assets::attrib_hash64(list));
    }
}
// PointRequirement of the first group of a group list field ("ObjectivesOwned" / "ObjectivesKilledIt") of the global data.
inline void override_group_points(const assets::ChallengeDb& db, const challenge::ChallengeRecords& records, const char* list, float points) {
    assets::ChallengeDb::Ref owner;
    const auto* value = db.field(records.global_data, assets::attrib_hash64(list), &owner);
    if (!value) return;
    const auto groups = db.follow_all(owner, *value);
    if (!groups.empty() && groups.front()) db.override_number(groups.front(), assets::attrib_hash64("PointRequirement"), points);
}
} // namespace detail

// ---- Own the Spot: the box is the spot (tricks done in it score); `boundary` is the area to stay in; `start`.
inline bool add_own_the_spot(Set& set, const assets::custom_map::File& file, const assets::custom_map::Object& box, const std::string& map,
                             const std::string& district, const missions::Catalog& retail) {
    // A template with one spot: a trigger boundary the script names and exactly one volume its objective names.
    const auto* tmpl = detail::template_of(retail, "own_the_spots", [](const missions::Mission& m) {
        return m.spot_trigger_volume_id && predicate_volumes(m).size() == 1 && !m.owned_objectives.empty() && !m.killed_it_groups.empty();
    });
    if (!tmpl) { set.log.push_back("CUSTOM_CHALLENGE " + box.name + ": no retail Own the Spot to run it on"); return false; }
    const auto children = file.children(box);
    const std::string id = challenge_id(map, box.name);
    auto m = detail::base(*tmpl, id, box, district, detail::start_of(box, children));
    const auto spot = box.box();
    const auto* boundary_part = detail::part(children, "boundary");
    const auto boundary = boundary_part ? boundary_part->box() : grown(spot, 10.f);
    const auto spot_ids = predicate_volumes(*tmpl);
    for (auto& volume : m.volumes) set_box(volume, spot_ids.contains(volume.id) ? spot : boundary);
    const float own = std::max(1.f, box.number("s3_own_score", 500.f)), kill = std::max(own, box.number("s3_kill_score", own * 3.f));
    m.owned_point_requirement = static_cast<std::uint32_t>(own);
    if (!m.killed_it_groups.empty()) m.killed_it_groups.front().point_requirement = static_cast<std::uint32_t>(kill);
    m.spot = missions::Mission::SpotRequirements{own, kill};
    const std::string title = m.title;
    set.aliases[id] = challenge::ChallengeAlias{tmpl->id, [id, title, own, kill](const assets::ChallengeDb& db, const challenge::ChallengeRecords& records) {
        detail::common_overrides(db, records, id, title);
        detail::override_group_points(db, records, "ObjectivesOwned", own);
        detail::override_group_points(db, records, "ObjectivesKilledIt", kill);
    }};
    set.log.push_back("CUSTOM_CHALLENGE " + id + " \"" + title + "\": Own the Spot on " + tmpl->id + " (own " + std::to_string(static_cast<int>(own)) + ", kill " +
                      std::to_string(static_cast<int>(kill)) + ", " + std::to_string(m.volumes.size()) + " volumes, " + (boundary_part ? "its own boundary" : "boundary = the spot + 10 m") + ")");
    set.missions.push_back(std::move(m));
    return true;
}

// Every challenge box of the map. `district` is what the game calls the map's district (WorldDirectory::district_of).
inline Set build(const assets::custom_map::File& file, const std::string& map, const std::string& district, const missions::Catalog& retail) {
    Set set;
    for (const auto& object : file.objects) {
        if (object.role != "challenge") continue;
        const std::string type = object.prop("s3_challenge");
        if (type == "own_the_spot") add_own_the_spot(set, file, object, map, district, retail);
        else set.log.push_back("CUSTOM_CHALLENGE " + object.name + ": type \"" + type + "\" is not supported by this build yet");
    }
    return set;
}

// ---- results: a custom map's own, never the retail save
// Which boxes were owned (tier 1) or killed (tier 2) and the best score of each, in local/custom-maps/<map>.results (one
// "<id><TAB><tier><TAB><best score>" line per box). The retail career and profile never hear of a custom challenge.
class Results {
public:
    struct Entry { int tier = 0; float best = 0.f; };
    Results() = default;
    explicit Results(std::filesystem::path file) : file_(std::move(file)) {
        io::ifstream in(file_);
        for (std::string line; std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const auto a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
            if (line.empty() || line.front() == '#' || b == std::string::npos) continue;
            Entry e;
            e.tier = std::atoi(line.substr(a + 1, b - a - 1).c_str());
            e.best = std::strtof(line.substr(b + 1).c_str(), nullptr);
            entries_[line.substr(0, a)] = e;
        }
    }
    int tier(std::string_view id) const { const auto it = entries_.find(id); return it == entries_.end() ? 0 : it->second.tier; }
    float best(std::string_view id) const { const auto it = entries_.find(id); return it == entries_.end() ? 0.f : it->second.best; }
    const std::map<std::string, Entry, std::less<>>& entries() const { return entries_; }
    void complete(std::string_view id, bool killed) {
        auto& e = entries_[std::string(id)];
        e.tier = std::max(e.tier, killed ? 2 : 1);
        save();
    }
    void set_best(std::string_view id, float score) {
        auto& e = entries_[std::string(id)];
        if (!(score > e.best)) return;
        e.best = score;
        save();
    }

private:
    void save() const {
        if (file_.empty()) return;
        std::error_code ec;
        io::create_directories(file_.parent_path(), ec);
        io::ofstream out(file_, std::ios::trunc);
        out << "# Custom map results: challenge id, tier (1 owned, 2 killed), best score\n";
        for (const auto& [id, e] : entries_) out << id << '\t' << e.tier << '\t' << e.best << '\n';
    }
    std::filesystem::path file_;
    std::map<std::string, Entry, std::less<>> entries_;
};

// The career's answers for the map's own challenges come from `results`; every other id goes to the career as before.
// `Hooks` is MissionHost::RetailCareer. A custom challenge is always available and discovered, completes into the map's
// results and never advances the career.
template <class Hooks> Hooks wrap_career(Hooks hooks, const Set& set, Results& results) {
    const Hooks career = hooks;
    const auto mine = [&set](std::string_view id) { return set.has(id); };
    hooks.available = [career, mine](std::string_view id) { return mine(id) || (career.available && career.available(id)); };
    // (not "completed" for the host: the game drops a completed challenge's walk-in sign-up, and a custom map has no Challenge Map
    // to replay it from; its tier is still in the results and `killed` below)
    hooks.completed = [career, mine](std::string_view id) { return mine(id) ? false : career.completed && career.completed(id); };
    hooks.killed = [career, mine, &results](std::string_view id) { return mine(id) ? results.tier(id) > 1 : career.killed && career.killed(id); };
    hooks.reward_preview = [career, mine](std::string_view id) {
        return mine(id) || !career.reward_preview ? std::array<std::uint32_t, 2>{0u, 0u} : career.reward_preview(id);
    };
    hooks.complete = [career, mine, &results](std::string_view id, bool killed) {
        if (mine(id)) { results.complete(id, killed); return false; }
        return career.complete ? career.complete(id, killed) : false;
    };
    hooks.discovery_allowed = [career, &set] { return !set.aliases.empty() || (career.discovery_allowed && career.discovery_allowed()); };
    hooks.discovered = [career, mine](std::string_view id) { return mine(id) || (career.discovered && career.discovered(id)); };
    hooks.discover = [career, mine](std::string_view id) { if (!mine(id) && career.discover) career.discover(id); };
    return hooks;
}

} // namespace skate3::viewer::host::custom_challenges
