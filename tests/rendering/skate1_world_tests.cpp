// Skate 1's San Vanelona (assets/skate1_world.hpp): the data folder lookup, the teleport places and the colour grade's world-painter
// layer, on synthetic data built in memory (no game files). The retail disc is checked by skate3_district_check --skate1-grade.
#include "skate3/assets/skate1_world.hpp"
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

using namespace skate3::assets;

namespace {

struct Be {
    std::vector<std::uint8_t> b;
    void u32(std::uint32_t v) { for (int i = 3; i >= 0; --i) b.push_back(static_cast<std::uint8_t>(v >> (8 * i))); }
    void u16(std::uint16_t v) { b.push_back(static_cast<std::uint8_t>(v >> 8)); b.push_back(static_cast<std::uint8_t>(v)); }
    void f32(float v) { u32(std::bit_cast<std::uint32_t>(v)); }
    void pad(std::size_t to) { while (b.size() < to) b.push_back(0); }
};

// An RW4 arena with one colour-cube layer tile at (100, 200), 64 m half size: a root node of four leaves, the key table 0x87, 0x89.
// Child 0 (-x,-z) key 0 (0x87), child 1 (-x,+z) key 1 (0x89), child 2 (+x,-z) key 1, child 3 (+x,+z) key 0.
std::vector<std::uint8_t> layer_arena(std::uint32_t layer_word) {
    Be tree;
    tree.f32(100.f); tree.f32(200.f); tree.pad(16); tree.f32(64.f); tree.f32(64.f); tree.pad(32);
    tree.u32(5); tree.u32(48); tree.pad(48);
    tree.u16(1); tree.u16(2); tree.u16(3); tree.u16(4); tree.u16(0xFFFF);        // the root: four children, no key
    for (const std::uint16_t key : std::initializer_list<std::uint16_t>{0, 1, 1, 0}) { for (int i = 0; i < 4; ++i) tree.u16(0xFFFF); tree.u16(key); } // leaves 1..4
    Be keys;
    for (const std::uint32_t w : {2u, 2u, 0u, 0x14u, 0x24u, 0x24u, 1u, 0x28u, 1u, 0x87u, 0x89u}) keys.u32(w);
    Be record;
    record.u32(1); record.u32(2); record.u32(layer_word); record.u32(0x03E387C2);
    // arena: header 0x40, directory at 0x40 (3 entries x 24), then the three records
    Be arena;
    arena.b.assign(0x40, 0);
    arena.b[0] = 0x89; arena.b[1] = 'R'; arena.b[2] = 'W'; arena.b[3] = '4';
    const std::uint32_t at_record = 0x40 + 3 * 24, at_tree = at_record + 16, at_keys = at_tree + static_cast<std::uint32_t>(tree.b.size());
    auto put = [&](std::size_t at, std::uint32_t v) { for (int i = 0; i < 4; ++i) arena.b[at + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(v >> (8 * (3 - i))); };
    put(0x20, 3); put(0x30, 0x40);
    auto entry = [&](std::uint32_t at, std::uint32_t ptr, std::uint32_t size, std::uint32_t type) {
        for (int i = 0; i < 24; ++i) arena.b.push_back(0);
        put(at, ptr); put(at + 8, size); put(at + 20, type);
    };
    entry(0x40, at_record, 16, 0x00EB000F);
    entry(0x40 + 24, at_tree, static_cast<std::uint32_t>(tree.b.size()), 0x00EB0010);
    entry(0x40 + 48, at_keys, static_cast<std::uint32_t>(keys.b.size()), 0x00EB0011);
    arena.b.insert(arena.b.end(), record.b.begin(), record.b.end());
    arena.b.insert(arena.b.end(), tree.b.begin(), tree.b.end());
    arena.b.insert(arena.b.end(), keys.b.begin(), keys.b.end());
    return arena.b;
}

Skate2Location place(const char* name, const char* category, float x, float y, float z) {
    Skate2Location l;
    l.name = name; l.category = category;
    l.transform = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1};
    return l;
}

void touch(const std::filesystem::path& file, const std::string& text = "x") {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

void write(const std::filesystem::path& file, const std::vector<std::uint8_t>& bytes) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

// A tiny BAM stream: a global cell (a shared texture), the near cell of one 200 m box (a model, a texture, a simulation asset) and
// the far cell of the same box (the shared texture again, a model, a texture and a simulation asset of its own). `levels` writes
// BAM.xss; `far_level` is the far cell's level byte (0: both cells are near copies, nothing is left out).
constexpr std::uint64_t kSharedTexture = 0x10, kNearModel = 0x20, kNearTexture = 0x21, kNearSim = 0x22, kFarModel = 0x30, kFarTexture = 0x31, kFarSim = 0x32;
void write_bam(const std::filesystem::path& data, bool levels, std::uint8_t far_level = 1) {
    constexpr std::uint32_t table_id = 0x93A72ADA;
    struct Asset { std::uint64_t id; std::uint32_t type; };
    const std::vector<Asset> assets{{kSharedTexture, kAtocTexture}, {kNearModel, kAtocModel}, {kNearTexture, kAtocTexture}, {kNearSim, kAtocSimulation},
                                    {kFarModel, kAtocModel}, {kFarTexture, kAtocTexture}, {kFarSim, kAtocSimulation}};
    Be atoc;
    atoc.b = {'A', 'T', 'O', 'C'};
    atoc.u32(2); atoc.u32(0); atoc.u32(table_id); atoc.u32(static_cast<std::uint32_t>(assets.size())); atoc.u32(0);
    for (const auto& a : assets) {
        const std::size_t at = atoc.b.size();
        atoc.u32(static_cast<std::uint32_t>(a.id >> 32)); atoc.u32(static_cast<std::uint32_t>(a.id));
        atoc.u32(0xAB329A6A); atoc.u32(8); // processor, total size (8 stored bytes, not compressed)
        atoc.pad(at + 36); atoc.u32(a.type); atoc.pad(at + 64);
    }
    const std::vector<std::vector<std::uint64_t>> cells{{kSharedTexture}, {kNearModel, kNearTexture, kNearSim}, {kSharedTexture, kFarModel, kFarTexture, kFarSim}};
    const std::array<std::uint64_t, 3> cell_ids{0xA0, 0xA1, 0xA2};
    Be sfil, cmap;
    sfil.b = {'S', 'F', 'I', 'L'};
    sfil.u32(2); sfil.u32(0); sfil.u32(table_id); sfil.u32(128); sfil.u32(static_cast<std::uint32_t>(cells.size())); sfil.pad(128);
    cmap.b = {'C', 'M', 'A', 'P'};
    cmap.u32(2); cmap.u32(0); cmap.u32(table_id); cmap.u32(static_cast<std::uint32_t>(cells.size())); cmap.pad(32);
    for (std::size_t c = 0; c < cells.size(); ++c) {
        const auto offset = static_cast<std::uint32_t>(sfil.b.size());
        for (const auto id : cells[c]) {
            const std::size_t at = sfil.b.size();
            sfil.u32(static_cast<std::uint32_t>(id >> 32)); sfil.u32(static_cast<std::uint32_t>(id));
            sfil.u32(8); sfil.u32(128); sfil.u32(256); // stored bytes, header size, stride
            sfil.pad(at + 128);
            for (int k = 0; k < 8; ++k) sfil.b.push_back(static_cast<std::uint8_t>(id + static_cast<std::uint64_t>(k)));
            sfil.pad(at + 256);
        }
        const std::size_t at = cmap.b.size();
        cmap.u32(0); cmap.u32(static_cast<std::uint32_t>(cell_ids[c])); cmap.u32(0); cmap.u32(static_cast<std::uint32_t>(cell_ids[0]));
        cmap.u32(offset); cmap.u32(static_cast<std::uint32_t>(sfil.b.size()) - offset); cmap.u32(static_cast<std::uint32_t>(cells[c].size()));
        cmap.pad(at + 40);
    }
    Be cspa;
    cspa.b = {'C', 'S', 'P', 'A'};
    cspa.u32(2); cspa.u32(0); cspa.u32(table_id); cspa.u32(2); cspa.u32(0);
    for (std::size_t c = 1; c < 3; ++c) { // the global cell has no box
        const std::size_t at = cspa.b.size();
        cspa.u32(0); cspa.u32(static_cast<std::uint32_t>(cell_ids[c]));
        cspa.b.push_back(c == 2 ? far_level : std::uint8_t{0}); cspa.pad(at + 16);
        for (const float f : {1200.f, -25.f, 400.f, 1.f, 1400.f, 43.f, 600.f, 1.f}) cspa.f32(f); // the outer box, the same for both
        cspa.pad(at + 80);
    }
    const auto dir = data / "content" / "world" / "stream";
    write(dir / "BAM.xst", atoc.b);
    write(dir / "BAM.xsm", cmap.b);
    write(dir / "BAM.xsf", sfil.b);
    if (levels) write(dir / "BAM.xss", cspa.b);
}

} // namespace

unsigned run_skate1_world_tests() {
    unsigned checks = 0;
    const auto check = [&](bool ok, const char* label) { ++checks; if (!ok) throw std::runtime_error(std::string("skate 1 world: ") + label); };

    // the nine cubes
    for (const auto region : kSkate1ColourRegions) check(skate1_colour_cube_name(region).starts_with("cc_"), "every region names a cube");
    check(skate1_colour_cube_name(0x87) == "cc_financial.rgb" && skate1_colour_cube_name(0x99) == "cc_outskirts.rgb", "cube names");
    check(skate1_colour_cube_name(0x14).empty() && skate1_colour_cube_name(0).empty(), "an id that is not a cube's has no name");

    // the lightmap ramp (RenderMan::Update_LightmapLUTTexture): the disc's values, three runs, each channel x 255 truncated, alpha 0xFF
    {
        const Skate1LightmapRamp ramp{6, 24, {0.f, 0.f, 0.f, 1.f}, {0.165f, 0.220066f, 0.3f, 1.f}, {0.9f, 0.8748f, 0.81f, 1.f}, {1.f, 0.974359f, 0.897436f, 1.f}};
        const auto t = ramp.texels();
        check(t[0] == 0xFF000000u, "texel 0 is the base colour (black)");
        check(t[6] == (0xFF000000u | 42u << 16 | 56u << 8 | 76u), "texel 6 (the low level) is the low colour");
        check(t[24] == (0xFF000000u | 229u << 16 | 223u << 8 | 206u), "texel 24 (the med level) is the med colour");
        check(t[31] == (0xFF000000u | 255u << 16 | 248u << 8 | 228u), "texel 31 is the top colour");
        check((t[3] >> 16 & 0xFFu) == 21u, "half-way through the first run: half the low colour, truncated");
        check((t[15] >> 16 & 0xFFu) > (t[6] >> 16 & 0xFFu) && (t[15] >> 16 & 0xFFu) < (t[24] >> 16 & 0xFFu), "the middle run climbs from low to med");
        const Skate1LightmapRamp odd{40, 50, {}, {}, {1.f, 1.f, 1.f, 1.f}, {1.f, 1.f, 1.f, 1.f}};
        check(odd.texels()[31] == 0xFFFFFFFFu && odd.texels()[0] == 0xFF000000u, "levels past the width are clamped (med 31, low 31)");
    }

    // the colour layer: quadrants, tiles outside, other layers, foreign bytes
    {
        Skate1ColourLayer layer;
        layer.add_arena(layer_arena(19));
        check(layer.tile_count() == 1, "one colour tile");
        check(layer.region_at(60.f, 150.f) == 0x87u, "-x -z is child 0");
        check(layer.region_at(60.f, 250.f) == 0x89u, "-x +z is child 1");
        check(layer.region_at(140.f, 150.f) == 0x89u, "+x -z is child 2");
        check(layer.region_at(140.f, 250.f) == 0x87u, "+x +z is child 3");
        check(layer.region_at(100.f, 200.f) == 0x87u, "the centre ties to the lowest child");
        check(!layer.region_at(300.f, 200.f) && !layer.region_at(100.f, 400.f), "outside the tile nothing is painted");
        Skate1ColourLayer other;
        other.add_arena(layer_arena(13)); // another painter layer (census, audio ...): not the colour grade's
        other.add_arena(std::vector<std::uint8_t>(0x80, 0)); // not an arena
        check(other.tile_count() == 0 && !other.region_at(60.f, 150.f), "other layers and foreign bytes add no tile");
    }

    // the teleport places
    {
        const std::vector<Skate2Location> locations{place("z_library", "DIST_financial", 105.6f, -35.5f, 720.f), place("Z_Zen", "DIST_financial", 71.8f, -23.4f, 271.1f),
                                                    place("Financial_subway1001_spawn", "DIST_financial", -62.5f, -27.6f, 238.9f),
                                                    place("old_town_punkshop_spawn", "DIST_Old_Town", 1420.9f, -50.1f, 1046.f), place("Unrelated", "", 0, 0, 0)};
        const auto groups = skate1_teleport_groups(locations);
        check(groups.size() == 3 && groups[0].title == "Spots" && groups[1].title == "Subway Stations" && groups[2].title == "Skate Shops", "three groups in order");
        check(groups[0].places.size() == 2 && groups[0].places[0].name == "z_library" && groups[0].places[0].locator == "Z_Library", "spots follow the table's order, named in lower case");
        check(groups[0].places[0].title == "Library" && groups[0].places[1].title == "Zen" && groups[1].places[0].title == "Financial 1", "titles");
        check(groups[0].places[0].photo == "34_location_photo_library" && groups[0].places[1].photo.empty() && groups[1].places[0].photo.empty(),
              "the Free Skate table's photo, none for the others");
        check(skate1_place_photo("z_xgames") == "13_location_photo_xgames" && skate1_place_photo("Z_DIYPark") == "location_photo_DIY" &&
              skate1_place_photo("z_cathedral").empty() && skate1_place_photo("nowhere").empty(), "photos by place name");
        check(groups[2].places.size() == 1 && groups[2].places[0].locator == "old_town_punkshop_spawn", "a shop");
        check(skate1_teleport_groups({place("Z_Zen", "", 0, 0, 0)}).size() == 1 && skate1_teleport_groups({}).empty(), "a group without places is dropped");
    }

    // the detail levels: the far copy of a cell is not drawn with the near copy
    {
        const auto root = std::filesystem::temp_directory_path() / "skate3-skate1-bam-tests";
        std::filesystem::remove_all(root);
        const auto visited = [&](const std::filesystem::path& data, bool far_detail, Skate1WorldStats& stats) {
            std::vector<std::uint64_t> ids;
            stats = visit_skate1_world(data, [&](const AtocRecord& record, std::span<const std::uint8_t> bytes) {
                if (bytes.size() != 8 || bytes[0] != static_cast<std::uint8_t>(record.asset_id)) throw std::runtime_error("skate 1 world: an asset's bytes");
                ids.push_back(record.asset_id);
            }, far_detail);
            return ids;
        };
        Skate1WorldStats stats;
        write_bam(root / "levels", true);
        check(visited(root / "levels", false, stats) == std::vector<std::uint64_t>{kSharedTexture, kNearModel, kNearTexture, kNearSim, kFarSim},
              "the far cell's own model and texture are left out; its simulation asset and the shared texture are read");
        check(stats.cells == 3 && stats.slots == 8 && stats.far_cells == 1 && stats.far_models_skipped == 1 && stats.far_textures_skipped == 1 && stats.unique_assets == 5,
              "the far copy is counted");
        check(visited(root / "levels", true, stats).size() == 7 && stats.far_models_skipped == 0, "far_detail reads every asset");
        write_bam(root / "no-table", false);
        check(visited(root / "no-table", false, stats).size() == 7 && stats.far_cells == 0, "without BAM.xss every cell is read");
        write_bam(root / "two-near", true, 0);
        check(visited(root / "two-near", false, stats).size() == 7 && stats.far_cells == 0, "two near cells of one box are both read");
        // ==== skate 1 proxy world ==== another stream of the same folder by its file name (DIST_ProxyHulls holds the proxy's textures)
        write_bam(root / "stem", true);
        const auto stream = root / "stem" / "content" / "world" / "stream";
        for (const char* ext : {".xst", ".xsm", ".xsf", ".xss"}) std::filesystem::rename(stream / (std::string("BAM") + ext), stream / (std::string("DIST_ProxyHulls") + ext));
        std::vector<std::uint64_t> hull_ids;
        visit_skate1_world(root / "stem", [&](const AtocRecord& record, std::span<const std::uint8_t>) { hull_ids.push_back(record.asset_id); }, true, nullptr, "DIST_ProxyHulls");
        check(hull_ids.size() == 7, "a stream named by its stem is read");
        bool missing = false;
        try { visit_skate1_world(root / "stem", [](const AtocRecord&, std::span<const std::uint8_t>) {}); } catch (const std::exception&) { missing = true; }
        check(missing, "the default stem is BAM");
        std::filesystem::remove_all(root);
    }

    // ==== skate 1 proxy world ==== the far city cut along the 200 m collection grid (split_skate1_by_cell)
    {
        const auto vertex = [](float x, float y, float z, float u) {
            SkateVertex v{};
            v.position[0] = x, v.position[1] = y, v.position[2] = z;
            v.normal[1] = 1.f;
            v.uv[0] = u, v.lightmap_uv[0] = u;
            v.material = 7;
            return v;
        };
        // one triangle inside cell (0, 0); one from x 150 to 450 across cells 0, 1 and 2 (z 20 .. 80, cell row 0); one with no area;
        // one with an index past the vertices
        const std::vector<SkateVertex> v{vertex(10, 0, 10, 0), vertex(20, 0, 10, 0), vertex(10, 0, 20, 0),
                                         vertex(150, 5, 20, 0.f), vertex(450, 5, 20, 1.f), vertex(150, 5, 80, 0.f),
                                         vertex(50, 0, 50, 0), vertex(60, 0, 50, 0), vertex(70, 0, 50, 0)};
        const std::vector<std::uint32_t> f{0, 1, 2, 3, 5, 4, 6, 7, 8, 0, 1, 99};
        const auto pieces = split_skate1_by_cell(v, f);
        check(pieces.size() == 3 && pieces.contains({0, 0}) && pieces.contains({1, 0}) && pieces.contains({2, 0}), "the crossing triangle lies in cells 0, 1 and 2");
        const auto area = [](const Skate1CellPiece& p) { // xz area of the piece's triangles
            double a = 0.0;
            for (std::size_t k = 0; k + 2 < p.faces.size(); k += 3) {
                const auto& A = p.vertices[p.faces[k]].position;
                const auto& B = p.vertices[p.faces[k + 1]].position;
                const auto& C = p.vertices[p.faces[k + 2]].position;
                a += 0.5 * std::abs(double(B[0] - A[0]) * (C[2] - A[2]) - double(C[0] - A[0]) * (B[2] - A[2]));
            }
            return a;
        };
        double crossing = 0.0;
        bool inside = true, uv_follows_x = true, attributes = true;
        for (const auto& [cell, p] : pieces) {
            for (const auto& q : p.vertices) {
                inside = inside && q.position[0] >= cell.first * 200.f - 1e-3f && q.position[0] <= (cell.first + 1) * 200.f + 1e-3f &&
                         q.position[2] >= cell.second * 200.f - 1e-3f && q.position[2] <= (cell.second + 1) * 200.f + 1e-3f;
                uv_follows_x = uv_follows_x && (q.position[0] < 100.f || std::abs(q.uv[0] - (q.position[0] - 150.f) / 300.f) < 1e-4f);
                attributes = attributes && q.material == 7 && q.normal[1] == 1.f && q.position[1] == (q.position[0] < 100.f ? 0.f : 5.f) && q.lightmap_uv[0] == q.uv[0];
            }
            crossing += area(p);
        }
        crossing -= 50.0; // the first triangle (cell 0)
        check(inside, "every piece lies in its cell");
        check(std::abs(crossing - 9000.0) < 1e-2, "the cut pieces cover the crossing triangle exactly (300 x 60 / 2)");
        check(uv_follows_x && attributes, "a cut vertex interpolates the texture coordinates and keeps the rest");
        const auto& first = pieces.at({0, 0}).vertices; // the triangle within cell 0 comes first there, then the crossing triangle's piece
        check(first.size() > 3 && first[0].position[0] == 10.f && first[1].position[0] == 20.f && first[2].position[2] == 20.f, "a triangle within one cell is kept as it is");
        check(split_skate1_by_cell(v, std::vector<std::uint32_t>{6, 7, 8}).empty(), "a triangle with no area gives no piece");
        // a triangle at negative coordinates: cells by floor
        const std::vector<SkateVertex> w{vertex(-10, 0, -10, 0), vertex(-20, 0, -10, 0), vertex(-10, 0, -20, 0)};
        check(split_skate1_by_cell(w, std::vector<std::uint32_t>{0, 1, 2}).contains({-1, -1}), "negative coordinates are in cell -1");
    }

    // the data folder (the 2007 preview's layout, with and without data/)
    {
        const auto root = std::filesystem::temp_directory_path() / "skate3-skate1-world-tests";
        std::filesystem::remove_all(root);
        for (const char* file : {"BAM.xst", "BAM.xsm", "BAM.xsf"}) { touch(root / "plain" / "content" / "world" / "stream" / file); touch(root / "nested" / "data" / "content" / "world" / "stream" / file); }
        touch(root / "partial" / "content" / "world" / "stream" / "BAM.xst");
        touch(root / "plain" / "content" / "world" / "stream" / "BAM.loc",
              "<LocationTable><Location><Name>Z_Zen</Name><Category>DIST_financial</Category><Transform>1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 71.8, -23.4, 271.1, 1</Transform></Location></LocationTable>");
        check(resolve_skate1_data(root / "plain") == root / "plain", "a folder holding content/");
        check(resolve_skate1_data(root / "nested") == root / "nested" / "data", "a folder holding data/content/");
        check(!resolve_skate1_data(root / "partial") && !resolve_skate1_data(root / "missing") && !resolve_skate1_data(root / "plain" / "content" / "world" / "stream" / "BAM.xst"),
              "a folder without all three stream files, a missing path and a plain file are not Skate 1 data");
        const auto locations = read_skate1_locations(root / "plain");
        check(locations.size() == 1 && locations[0].name == "Z_Zen" && locations[0].transform[12] == 71.8f, "BAM.loc is read");
        check(read_skate1_locations(root / "nested" / "data").empty(), "a folder without BAM.loc has no locations");
        std::filesystem::remove_all(root);
    }
    return checks;
}
