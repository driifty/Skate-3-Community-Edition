// ==== skate 2 world ==== Skate 2's San Vanelona read at run time from the user's Skate 2 data (skate2_world.hpp,
// research/SKATE2_WORLD.md).
#include "skate3/assets/skate2_world.hpp"

#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/game_volume.hpp"
#include "skate3/io/long_path.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <utility>

namespace skate3::assets {
namespace {

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// The text between <tag> and </tag> after `from` (a self-closing <tag /> is empty); npos when the tag is absent.
std::optional<std::string_view> element(std::string_view xml, std::string_view tag, std::size_t from, std::size_t end) {
    const std::string open = "<" + std::string(tag);
    std::size_t at = xml.find(open, from);
    while (at != std::string_view::npos && at < end) {
        const std::size_t after = at + open.size();
        if (after < xml.size() && (xml[after] == '>' || xml[after] == ' ' || xml[after] == '/' || xml[after] == '\t')) break;
        at = xml.find(open, after);
    }
    if (at == std::string_view::npos || at >= end) return std::nullopt;
    const std::size_t close_angle = xml.find('>', at);
    if (close_angle == std::string_view::npos || close_angle >= end) return std::nullopt;
    if (xml[close_angle - 1] == '/') return std::string_view{};
    const std::string close = "</" + std::string(tag) + ">";
    const std::size_t stop = xml.find(close, close_angle + 1);
    if (stop == std::string_view::npos || stop > end) return std::nullopt;
    return xml.substr(close_angle + 1, stop - close_angle - 1);
}

std::string trim(std::string_view s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return std::string(s.substr(a, b - a));
}

std::vector<std::uint8_t> read_misc(const std::filesystem::path& data, const std::string& name) {
    const BigArchive misc(data / "big" / "miscboot.big");
    const auto* e = misc.find("data/content/world/models/" + name + ".rx2");
    if (!e) return {};
    return misc.read(*e);
}

} // namespace

bool is_skate2_world(std::string_view map_stem) { return lower(map_stem) == lower(kSkate2WorldStem); }

std::optional<std::filesystem::path> find_skate2_data() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const auto holds = [&](const fs::path& data) { return skate3::io::is_regular_file(data / "db" / "db.big", ec); };
#pragma warning(suppress : 4996)
    if (const char* env = std::getenv("SKATE2_DATA"); env && *env) {
        const fs::path p(env);
        // ==== Skate 2 ISO ==== (user 2026-11-24: "for the skate 2 iso along side just the path input") the player's Skate 2 disc
        // image itself (Xbox 360), read in place as Skate 3's is (game_volume.hpp): its files are <iso>\data\... to skate3::io.
        if (skate3::io::is_regular_file(p, ec) && identify_container(p) == ContainerKind::disc_image) {
            try {
                mount_container(p);
                if (holds(p / "data")) return p / "data";
            } catch (const std::exception&) {
            }
        }
        for (const auto& c : {p, p / "data", p.parent_path(), p.parent_path().parent_path()})
            if (!c.empty() && holds(c)) return c;
    }
    fs::path dir = fs::current_path(ec);
    for (int up = 0; up < 6 && !dir.empty(); ++up) {
        if (const fs::path c = dir / "skate 2 data" / "data"; holds(c)) return c;
        if (dir == dir.parent_path()) break;
        dir = dir.parent_path();
    }
    return std::nullopt;
}

WorldStreamLocation skate2_world_location(const std::filesystem::path& data) {
    const auto archive = data / "content" / "worldbam.big";
    std::error_code ec;
    if (!skate3::io::is_regular_file(archive, ec)) throw std::runtime_error("Skate 2 world: no " + archive.string());
    return WorldStreamLocation{archive, std::string(kSkate2WorldStream)};
}

bool skate2_world_available() {
    const auto data = find_skate2_data();
    std::error_code ec;
    return data && skate3::io::is_regular_file(*data / "content" / "worldbam.big", ec);
}

std::vector<Skate2Location> parse_skate2_location_table(std::string_view xml) {
    if (xml.find("<LocationTable") == std::string_view::npos) throw std::runtime_error("Skate 2 locations: no <LocationTable>");
    std::vector<Skate2Location> out;
    std::size_t at = 0;
    for (;;) {
        const std::size_t start = xml.find("<Location>", at);
        if (start == std::string_view::npos) break;
        const std::size_t end = xml.find("</Location>", start);
        if (end == std::string_view::npos) throw std::runtime_error("Skate 2 locations: a <Location> without its end");
        at = end + 11;
        Skate2Location l;
        if (const auto v = element(xml, "Name", start, end)) l.name = trim(*v);
        if (const auto v = element(xml, "Category", start, end)) l.category = trim(*v);
        const auto t = element(xml, "Transform", start, end);
        if (l.name.empty() || !t) continue;
        std::string text(*t);
        const char* p = text.c_str();
        int n = 0;
        for (; n < 16; ++n) {
            char* next = nullptr;
            const float f = std::strtof(p, &next);
            if (next == p) break;
            l.transform[static_cast<std::size_t>(n)] = f;
            p = next;
            while (*p == ',' || std::isspace(static_cast<unsigned char>(*p))) ++p;
        }
        if (n == 16) out.push_back(std::move(l));
    }
    return out;
}

std::vector<Skate2Location> read_skate2_locations(WorldArchive& world) {
    const auto bytes = world.read_stream_file(world.district() + "_Sim.loc");
    if (bytes.empty()) return {};
    return parse_skate2_location_table(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
}

const Skate2Location* find_skate2_location(const std::vector<Skate2Location>& locations, std::string_view name) {
    const std::string want = lower(name);
    for (const auto& l : locations)
        if (lower(l.name) == want) return &l;
    return nullptr;
}

DistrictStart skate2_location_start(const Skate2Location& l, std::string source) {
    DistrictStart s;
    s.position = {l.transform[12], l.transform[13], l.transform[14]};
    s.heading = std::atan2(l.transform[8], l.transform[10]);
    s.locator = l.name;
    s.source = std::move(source);
    return s;
}

std::optional<DistrictStart> skate2_world_start(const std::vector<Skate2Location>& locations) {
    for (const auto name : kSkate2StartLocators)
        if (const auto* l = find_skate2_location(locations, name)) return skate2_location_start(*l, "Skate 2 BAM_Sim.loc");
    return std::nullopt;
}

// ==== skate 2 dlc ==== (skate2_world.hpp)
std::vector<std::filesystem::path> skate2_dlc_packs() {
    const auto data = find_skate2_data();
    return data ? skate2_dlc_packs(*data) : std::vector<std::filesystem::path>{};
}
std::vector<std::filesystem::path> skate2_dlc_packs(const std::filesystem::path& data_in) {
    std::vector<std::filesystem::path> out;
    const auto* data = &data_in;
    std::error_code ec;
    // The launcher's copy first: SKATE2_DLC (the deck viewer sets it to <gamedata>\skate2\DLC, where the launcher keeps the
    // player's Skate 2 packages: Xbox 360 STFS files named by their hash, read in place as Skate 3's DLC is), then an extracted
    // "dlc" folder beside or inside the data folder (a "skate 2 data" dump). A data folder inside the Skate 2 disc image has none.
    std::vector<std::filesystem::path> dirs;
#ifdef _WIN32
    wchar_t* dlc_env = nullptr; // (wide: a gamedata path outside the code page)
    if (_wdupenv_s(&dlc_env, nullptr, L"SKATE2_DLC") == 0 && dlc_env) {
        if (*dlc_env) dirs.emplace_back(dlc_env);
        std::free(dlc_env);
    }
#else
    if (const char* env = std::getenv("SKATE2_DLC"); env && *env) dirs.emplace_back(env);
#endif
    dirs.push_back(data->parent_path() / "dlc");
    dirs.push_back(*data / "dlc");
    for (const auto& dir : dirs) {
        if (!io::is_directory(dir, ec)) continue;
        // its packages mounted (once: mount_container keeps them), so their .big files list and open below
        for (io::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code type;
            const auto p = io::plain_path(it->path());
            if (!it->is_regular_file(type) || identify_container(p) != ContainerKind::package) continue;
            try {
                mount_container(p);
            } catch (const std::exception&) {} // (a damaged package lists nothing)
        }
        ec.clear();
        for (auto it = io::recursive_directory_iterator(dir, ec); !ec && it != io::recursive_directory_iterator(); it.increment(ec)) {
            std::error_code type;
            if (it->is_regular_file(type) && lower(it->path().extension().string()) == ".big") out.push_back(io::plain_path(it->path()));
        }
        if (!out.empty()) break;
    }
    std::sort(out.begin(), out.end());
    return out;
}

const std::vector<Skate2DlcWorld>& skate2_dlc_worlds() {
    static const std::vector<Skate2DlcWorld> worlds = [] {
        std::vector<Skate2DlcWorld> out;
        // HOST: the lists' English titles, the packs' own (their free skates' titles in Skate 2's strings: Community Center, Oliver
        // Elementary, The Parkade, Rob Dyrdek's Fantasy Plaza, Maloof Money Cup); another stream keeps its name without the DLC_ prefix
        static const std::pair<std::string_view, std::string_view> titles[] = {
            {"dlc_community_center", "Community Center"}, {"dlc_school", "Oliver Elementary"}, {"dlc_parkade", "The Parkade"},
            {"dlc_rob_fantasy_plaza", "Rob Dyrdek's Fantasy Plaza"}, {"dlc_maloofmoneycup", "Maloof Money Cup"}};
        const std::string prefix = "data/content/world/stream/";
        for (const auto& pack : skate2_dlc_packs()) {
            try {
                const BigArchive big(pack);
                for (const auto& entry : big.entries()) {
                    const std::string path = lower(entry.path);
                    if (!path.starts_with(prefix)) continue;
                    const auto slash = path.find('/', prefix.size());
                    if (slash == std::string::npos) continue;
                    const std::string folder = path.substr(prefix.size(), slash - prefix.size());
                    if (path != prefix + folder + "/" + folder + "_pres.xst") continue; // one world: its Pres table
                    std::string stream = entry.path.substr(prefix.size(), slash - prefix.size()); // its own case
                    std::string title;
                    for (const auto& [key, value] : titles) if (folder == key) title = value;
                    if (title.empty()) title = lower(stream).starts_with("dlc_") ? stream.substr(4) : stream;
                    out.push_back({std::move(stream), std::move(title), pack});
                }
            } catch (const std::exception&) {} // (an unreadable pack lists no world)
        }
        return out;
    }();
    return worlds;
}

const Skate2DlcWorld* find_skate2_dlc_world(std::string_view map_stem) {
    for (const auto& world : skate2_dlc_worlds()) if (lower(world.stream) == lower(map_stem)) return &world;
    return nullptr;
}

std::optional<DistrictStart> skate2_dlc_world_start(const std::vector<Skate2Location>& locations) {
    for (const auto& l : locations)
        if (lower(l.name).starts_with("freeskate_online")) return skate2_location_start(l, "Skate 2 DLC free skate location " + l.name);
    if (!locations.empty()) return skate2_location_start(locations.front(), "Skate 2 DLC first location " + locations.front().name);
    return std::nullopt;
}

std::vector<std::string> skate2_free_roam_hulls() { return {"GVR", "TrainingFacilityExteriorNew_10"}; }

WorldStreamLocation skate2_hull_location(const std::filesystem::path& data, std::string_view hull) {
    std::string name(hull.substr(0, 30));
    return WorldStreamLocation{data / "content" / "missions.big", "data/content/missions/" + name};
}

std::optional<WorldSky> load_skate2_sky(const std::filesystem::path& data) {
    auto model = read_misc(data, "DIST_skybox");
    auto textures = read_misc(data, "DIST_skybox_Textures");
    if (model.empty() || textures.empty()) return std::nullopt;
    return build_world_sky("world/models/DIST_skybox", model, "world/models/DIST_skybox_Textures", textures, true);
}

std::optional<WorldWater> load_skate2_water(const std::filesystem::path& data) {
    auto model = read_misc(data, "DIST_Water");
    auto textures = read_misc(data, "DIST_Water_Textures");
    if (model.empty() || textures.empty()) return std::nullopt;
    return build_world_water("world/models/DIST_Water", model, "world/models/DIST_Water_Textures", textures);
}

std::optional<District> load_skate2_proxy(const std::filesystem::path& data, const District* full, unsigned workers,
                                          std::function<void(std::string_view, const AtocRecord&, std::span<const std::uint8_t>)> on_asset,
                                          AtocTable* pres_table) {
    const auto archive = data / "content" / "worldproxy.big";
    std::error_code ec;
    if (!skate3::io::is_regular_file(archive, ec)) return std::nullopt;
    WorldArchive world(WorldStreamLocation{archive, "PROXY"});
    DistrictLoadOptions o;
    o.workers = workers;
    o.collision = false;
    if (full) o.shared_textures = &full->textures;
    o.on_asset = std::move(on_asset);
    auto district = load_district(world, o);
    if (pres_table) *pres_table = world.table("Pres");
    return district;
}

} // namespace skate3::assets
