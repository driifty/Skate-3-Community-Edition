#pragma once
// ==== skate.Park ==== TU3's park backend P (dword_830670A8) for the deck viewer host: the CURRENT park (pieces, record, dirty flag),
// the park recipes, the profile's SPARK_SKATER container and a park staged by My Parks until its world has loaded.
//   - A park world loads its .park template straight from the user's game data (world field 79B248E8469DC5DA, e.g.
//     skatepark\Starter_Fullpark.park in big/miscload.big or a DLC pack: research/PARK_TEMPLATES.md), unless the current park
//     belongs to it (kept over in-place reloads) or My Parks staged a saved park for it (load flow, message 117).
//   - Save Park writes <profile>/SPARK_SKATER (INDEX, DDATA, <id>.H, <id>.B; MC02-wrapped like the Xbox container).
// Evidence: research/PARK_EDITOR.md (flows), research/SAVE_PHOTOS_REPLAYS_PARKS.md 3.4 (formats).
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/cas_sources.hpp"
#include "skate3/assets/content_save.hpp"
#include "skate3/assets/object_dropper.hpp"
#include "skate3/assets/park.hpp"
#include "skate3/assets/park_models.hpp"
#include "skate3/assets/rx2_world.hpp"
#include "skate3/assets/save_icon_state.hpp"
#include "skate3/assets/park_snap.hpp"
#include "skate3/assets/park_validity.hpp"
#include "skate3/assets/park_world_data.hpp"
#include "skate3/assets/pause_submenus.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/game_data.hpp"
#include "skate3/park_collision.hpp"
#include "skate3/viewer/debug_viewer.hpp"
#include <map>
#include <span>
#include <filesystem>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace park_session {
namespace sa = skate3::assets;

inline sa::ParkState park;                         // the current park
inline std::string park_world;                     // the world collection it belongs to ("" = none yet)
inline std::optional<sa::SavedPark> staged;        // My Parks: applied when the template world loads
inline std::optional<sa::SavedParkInfo> staged_record;
inline std::vector<sa::DropperCatalogItem> recipes; // static (terrain) then dynamic (DMO) recipe items
inline std::vector<std::filesystem::path> archives; // parkassets.big + the DLC packs (models, recipes, DLC .park files)
inline std::filesystem::path spark_dir;              // <profile dir>/SPARK_SKATER
inline bool loaded_recipes = false;
// db.big with the DLC packs' collection vaults merged (TU3 with the packs installed): the park lots, categories and editor tuning.
inline std::unique_ptr<sa::AttribDatabase> merged_db;
inline const sa::AttribDatabase* database(const std::optional<std::filesystem::path>& game_big_dir) {
    if (!merged_db && game_big_dir) {
        try {
            std::vector<std::filesystem::path> dlc;
            try { dlc = sa::find_dlc_bigs(); } catch (const std::exception&) {}
            merged_db = std::make_unique<sa::AttribDatabase>(sa::load_attrib_database_with_dlc(*game_big_dir / "db.big", dlc));
            std::cout << "PARK database: db.big + " << dlc.size() << " DLC archives, " << merged_db->collections().size() << " collections\n";
        } catch (const std::exception& e) { std::cout << "PARK database unavailable: " << e.what() << '\n'; }
    }
    return merged_db.get();
}
// A saved park's template id -> (world stream, title id) of its world; set once the world table is read.
inline std::function<std::pair<std::string, std::string>(std::uint64_t)> world_lookup;

inline const sa::DropperCatalogItem* recipe(std::uint64_t id) {
    for (const auto& r : recipes) if (r.id == id) return &r;
    return nullptr;
}
inline std::vector<std::unique_ptr<sa::BigArchive>> open(const std::vector<std::filesystem::path>& paths) {
    std::vector<std::unique_ptr<sa::BigArchive>> out;
    for (const auto& p : paths) try { out.push_back(std::make_unique<sa::BigArchive>(p)); } catch (const std::exception&) {}
    return out;
}
// The park archives in TU3's order: content/parkassets.big next to the game's big folder, then the DLC packs.
inline void set_archives(const std::optional<std::filesystem::path>& game_big_dir) {
    archives.clear();
    if (game_big_dir) {
        const auto parkassets = game_big_dir->parent_path() / "content/parkassets.big";
        if (std::filesystem::exists(parkassets)) archives.push_back(parkassets);
    }
    try { for (const auto& big : sa::find_dlc_bigs()) archives.push_back(big); } catch (const std::exception&) {}
}
inline std::string hex_id(std::uint64_t id); // "0x%016llx" (below)
inline void load_recipes() {
    if (loaded_recipes) return;
    loaded_recipes = true;
    try {
        const auto opened = open(archives);
        std::vector<const sa::BigArchive*> list;
        for (const auto& a : opened) list.push_back(a.get());
        recipes = sa::load_park_recipes(list);
        std::size_t terrain = 0;
        for (const auto& r : recipes) terrain += r.terrain;
        std::cout << "PARK recipes: " << terrain << " terrain pieces, " << recipes.size() - terrain << " dynamic objects\n";
        for (const auto& r : recipes)
            if (r.category == "Spawner" || r.category == "Teleports")
                for (const auto* a : list)
                    if (const auto* e = a->find(hex_id(r.arena_id) + ".rx2")) {
                        const auto bytes = a->read(*e);
                        const auto rx2 = sa::parse_rx2(bytes, r.name);
                        std::cout << "PARK marker " << r.name << " (" << r.category << ") recipe " << hex_id(r.id) << " arena " << hex_id(r.arena_id) << " in "
                                  << a->path().filename().string() << ", " << bytes.size() << " bytes, AllowCollision " << int(r.allow_collision) << " IgnoreFuser "
                                  << int(r.ignore_fuser) << " AdvanceSnap " << int(r.advance_snap) << ", types";
                        for (const auto& d : rx2.dictionary) std::cout << ' ' << std::hex << d.type_id << std::dec << '/' << d.size;
                        std::cout << '\n';
                        break;
                    }
    } catch (const std::exception& e) { std::cout << "PARK recipes unavailable: " << e.what() << '\n'; }
}
// The piece / object models, read from the game data (parkassets.big + the DLC packs: assets/park_models.hpp), indexed once per
// archive set. The library keeps its archives alive (aliasing pointer).
inline std::shared_ptr<const sa::ParkModelLibrary> model_library() {
    static std::shared_ptr<const sa::ParkModelLibrary> library;
    static std::vector<std::filesystem::path> built_for;
    if (library && built_for == archives) return library;
    struct Holder { std::vector<std::unique_ptr<sa::BigArchive>> archives; std::optional<sa::ParkModelLibrary> library; };
    try {
        auto holder = std::make_shared<Holder>();
        holder->archives = open(archives);
        std::vector<const sa::BigArchive*> list;
        for (const auto& a : holder->archives) list.push_back(a.get());
        holder->library.emplace(list);
        library = std::shared_ptr<const sa::ParkModelLibrary>(holder, &*holder->library);
        built_for = archives;
        std::cout << "PARK models: " << library->model_ids().size() << " in " << list.size() << " archives (game data)\n";
    } catch (const std::exception& e) { std::cout << "PARK models unavailable: " << e.what() << '\n'; library.reset(); }
    return library;
}
inline bool has_model(std::uint64_t arena) {
    const auto library = model_library();
    return arena && library && library->has_model(arena);
}
// A world's .park file ("skatepark\X.park") from big/miscload.big, else the DLC packs (data/<file>).
inline std::optional<sa::SavedPark> load_template(const std::optional<std::filesystem::path>& game_big_dir, std::string park_file) {
    if (park_file.empty() || park_file == "-") return std::nullopt;
    for (auto& c : park_file) if (c == '\\') c = '/';
    const std::string path = "data/" + park_file;
    std::vector<std::filesystem::path> where;
    if (game_big_dir) where.push_back(*game_big_dir / "miscload.big");
    where.insert(where.end(), archives.begin(), archives.end());
    for (const auto& archive : open(where)) {
        if (const auto* e = archive->find(path)) {
            const auto bytes = archive->read(*e);
            auto parsed = sa::parse_park_block(bytes);
            std::cout << "PARK template " << park_file << " (" << archive->path().filename().string() << ", v" << parsed.version << "): "
                      << parsed.terrain.size() << " pieces, " << parsed.objects.size() << " objects\n";
            return parsed;
        }
    }
    std::cout << "PARK template " << park_file << " not found in miscload.big or the DLC packs\n";
    return std::nullopt;
}
// The model file of a piece / object: the recipe's LOD 0 arenaid (0 when the recipe is unknown).
inline std::uint64_t arena_of(std::uint64_t id) {
    if (const auto* r = recipe(id)) return r->arena_id;
    return 0;
}
inline std::string hex_id(std::uint64_t id) {
    char t[24];
    std::snprintf(t, sizeof t, "0x%016llx", static_cast<unsigned long long>(id));
    return t;
}
// ---- the SPARK_SKATER container (SaveLoadManager type 4) ----
struct SavedEntry { std::uint32_t id = 0; sa::SavedParkInfo info; std::filesystem::file_time_type written{}; };
inline std::vector<SavedEntry> list_saved() { // INDEX order (LoadAllIndexFilesFlow: INDEX + DDATA)
    std::vector<SavedEntry> out;
    try {
        const auto folder = sa::ContentFolder::open_or_create(spark_dir, sa::ContentKind::park);
        for (const auto id : folder.ids()) {
            SavedEntry e;
            e.id = id;
            e.info = sa::read_saved_park_info(folder.record(id));
            char name[16];
            std::snprintf(name, sizeof name, "%X.B", id);
            std::error_code ec;
            e.written = std::filesystem::last_write_time(spark_dir / name, ec);
            out.push_back(std::move(e));
        }
    } catch (const std::exception& e) { std::cout << "PARK saves unreadable (" << spark_dir.string() << "): " << e.what() << '\n'; }
    return out;
}
// 0x82512500: the first LOCAL park (not downloaded) whose 16-byte name equals `name` (case-sensitive); its list index or -1.
inline int find_local_by_name(const std::string& name) {
    const auto list = list_saved();
    for (std::size_t i = 0; i < list.size(); ++i)
        if (!list[i].info.downloaded && list[i].info.name.substr(0, 16) == name.substr(0, 16)) return static_cast<int>(i);
    return -1;
}
enum class SaveResult { saved, full, failed };
// sub_82511FC0 + RequestSave(4) + the park save flow: capture (sub_825121E8), serialise (sub_825132D8, FNV-1/64 into the record),
// a new file id (AssignNextSaveIndexName: last + 1, none past 100 parks) or the overwritten one, then INDEX / DDATA / .H / .B. On
// success the stored record becomes the current record and the park is no longer dirty (OnSuccess sub_825125A0).
inline SaveResult save(std::optional<std::uint32_t> overwrite_id, std::vector<std::uint8_t> screenshot_jpeg, std::vector<std::uint8_t> thumbnail_jpeg,
                       std::string* error = nullptr) {
    try {
        auto folder = sa::ContentFolder::open_or_create(spark_dir, sa::ContentKind::park);
        const std::uint32_t id = overwrite_id ? *overwrite_id : folder.next_id();
        if (!id) return SaveResult::full; // ID_MEMCARD_MAX_SLOTS_REACHED_SKATEPARK
        auto saved = park.to_saved(recipes);
        saved.screenshot = std::move(screenshot_jpeg);
        auto record = park.record;
        record.needs_dlc = !saved.dlc_codes.empty(); // rec+57
        record.downloaded = false;                   // rec+56
        record.template_id = park.template_id;
        record.file_id = id;
        if (record.name.empty()) { char n[24]; std::snprintf(n, sizeof n, "Skate Park %u", id); record.name = std::string(n).substr(0, 16); } // 0x82527AA8
        record.block_hash = sa::park_block_hash(sa::build_park_block(saved));
        const auto body = sa::build_park_body(saved);
        folder.put(id, sa::build_saved_park_info(record), sa::build_content_header(thumbnail_jpeg), body);
        skate3::assets::save_icon::notify_write(); // ==== saves ==== the memcard write's save icon (the corner: the keyboard has closed)
        park.record = record;
        park.dirty = false;
        std::cout << "PARK saved '" << record.name << "' as " << spark_dir.string() << " item " << id << " (" << saved.terrain.size() << " pieces, "
                  << saved.objects.size() << " objects)\n";
        return SaveResult::saved;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        std::cout << "PARK save failed: " << e.what() << '\n';
        return SaveResult::failed;
    }
}
// My Parks: the body (0x82520698) staged for the world load hook (0x825113D8 makes its record the current one).
inline bool stage_load(std::uint32_t id) {
    try {
        const auto folder = sa::ContentFolder::open_or_create(spark_dir, sa::ContentKind::park);
        const auto body = folder.read(id, 'B');
        if (body.empty()) return false;
        staged = sa::parse_saved_park(body);
        staged_record = sa::read_saved_park_info(folder.record(id));
        return true;
    } catch (const std::exception& e) { std::cout << "PARK load failed: " << e.what() << '\n'; return false; }
}
// My Parks thumbnail: the 160 x 90 JPEG in the item's .H (PopulateHeaderGameData), {} when missing.
inline std::vector<std::uint8_t> thumbnail(std::uint32_t id) {
    try {
        const auto folder = sa::ContentFolder::open_or_create(spark_dir, sa::ContentKind::park);
        return sa::content_thumbnail(folder.read(id, 'H'));
    } catch (const std::exception&) { return {}; }
}
inline void remove_saved(std::uint32_t id) { // RequestDelete 0x825239F0 ("ID": INDEX + DDATA rewritten)
    try { auto folder = sa::ContentFolder::open_or_create(spark_dir, sa::ContentKind::park); folder.remove(id); skate3::assets::save_icon::notify_write(); } // the save icon (delete op)
    catch (const std::exception&) {}
    if (park.record.file_id == id) park.record.file_id = ~0u;
}
// The world whose collection key is a saved park's template id (the empty shell world), "" when none.
template <class Worlds> std::string world_of_template(const Worlds& worlds, std::uint64_t template_id) {
    for (const auto& w : worlds.worlds()) if (sa::attrib_hash64(w.world) == template_id) return w.world;
    return {};
}

// ---- the live park (park worlds): pieces drawn through the dynamic props, collision fused here ----
inline bool live = false;                                   // this world's pieces are the live park (not static map geometry)
inline std::map<std::uint64_t, std::vector<std::vector<std::uint8_t>>> mesh_cache; // model -> its ClusteredMesh objects
inline std::vector<skate3::Triangle> collision;             // the fused park + own-mesh pieces / objects (world space)
inline std::function<bool(std::uint32_t serial)> is_hidden; // pieces held in the editor: neither drawn nor solid here
// ==== DMO physics ==== object serial -> its [begin, end) in `collision`: every committed DMO, falling or not (TU3's line batches see
// the DMOPool, 82764AB0 flag 2); the host moves a range in place while the object's body moves (main.cpp dropper_live::place_triangles).
inline std::map<std::uint32_t, std::pair<std::size_t, std::size_t>> object_ranges;
// The park archives opened once per archive set (index only; reads open the file per call).
inline const std::vector<const sa::BigArchive*>& archive_list() {
    static std::vector<std::unique_ptr<sa::BigArchive>> opened;
    static std::vector<const sa::BigArchive*> list;
    static std::vector<std::filesystem::path> opened_for;
    if (opened_for != archives || list.size() != opened.size()) {
        opened = open(archives);
        list.clear();
        for (const auto& a : opened) list.push_back(a.get());
        opened_for = archives;
    }
    return list;
}
inline const std::vector<std::vector<std::uint8_t>>& meshes_of(std::uint64_t arena) {
    if (const auto it = mesh_cache.find(arena); it != mesh_cache.end()) return it->second;
    auto& out = mesh_cache[arena];
    try {
        out = sa::load_park_model_collision(archive_list(), arena);
    } catch (const std::exception& e) { std::cout << "PARK model " << hex_id(arena) << " collision unreadable: " << e.what() << '\n'; }
    return out;
}
// A model's own collision (its RX2 ClusteredMesh objects) in model space: what AddPiece (0x828662B8) registers per committed piece in
// the collision world (user data = the piece), which the editor's providers pick through (0x8287C260 / 0x82882BC8). nullptr: none.
inline std::map<std::uint64_t, std::shared_ptr<const skate3::CollisionWorld>> local_cache;
inline const skate3::CollisionWorld* local_collision(std::uint64_t arena) {
    if (!arena) return nullptr;
    if (const auto it = local_cache.find(arena); it != local_cache.end()) return it->second.get();
    skate3::CollisionAsset asset;
    asset.name = hex_id(arena);
    for (const auto& mesh : meshes_of(arena)) {
        skate3::DecodeOptions keep; keep.include_surfaceless_meshes = true;
        const auto decoded = skate3::decode_rwcmset(sa::wrap_clustered_mesh_as_rwcmset(mesh, asset.name), keep);
        asset.triangles.insert(asset.triangles.end(), decoded.triangles.begin(), decoded.triangles.end());
    }
    std::shared_ptr<const skate3::CollisionWorld> world;
    if (!asset.triangles.empty()) world = std::make_shared<const skate3::CollisionWorld>(std::move(asset));
    return (local_cache[arena] = std::move(world)).get();
}
// The placement tests' model (park_validity.hpp): the RX2 bounds (0x00EB000D) and the own collision triangles, model space.
inline std::map<std::uint64_t, std::shared_ptr<const sa::ParkValidityModel>> validity_cache;
inline const sa::ParkValidityModel* validity_model(std::uint64_t arena) {
    if (!arena) return nullptr;
    if (const auto it = validity_cache.find(arena); it != validity_cache.end()) return it->second.get();
    auto model = std::make_shared<sa::ParkValidityModel>();
    model->bounds_min = {1e30f, 1e30f, 1e30f};
    model->bounds_max = {-1e30f, -1e30f, -1e30f};
    for (const auto& mesh : meshes_of(arena)) {
        skate3::DecodeOptions keep; keep.include_surfaceless_meshes = true;
        for (const auto& t : skate3::decode_rwcmset(sa::wrap_clustered_mesh_as_rwcmset(mesh, hex_id(arena)), keep).triangles) {
            sa::ParkValidityTriangle v;
            for (std::size_t k = 0; k < 3; ++k) {
                v.v[k] = {t.points[k].x, t.points[k].y, t.points[k].z};
                for (std::size_t a = 0; a < 3; ++a) {
                    model->bounds_min[a] = std::min(model->bounds_min[a], v.v[k][a]);
                    model->bounds_max[a] = std::max(model->bounds_max[a], v.v[k][a]);
                }
            }
            v.surface = t.surface;
            model->triangles.push_back(v);
        }
    }
    try {
        if (const auto b = sa::load_park_model_bounds(archive_list(), arena)) { model->bounds_min = (*b)[0]; model->bounds_max = (*b)[1]; }
    } catch (const std::exception&) {}
    if (model->bounds_min[0] > model->bounds_max[0]) model->bounds_min = model->bounds_max = {0.f, 0.f, 0.f};
    if (!model->triangles.empty()) { // the triangles' own box, once (park_validity world_bounds)
        model->triangles_min = model->triangles_max = model->triangles.front().v[0];
        for (const auto& t : model->triangles) for (const auto& p : t.v) for (std::size_t a = 0; a < 3; ++a) {
            model->triangles_min[a] = std::min(model->triangles_min[a], p[a]);
            model->triangles_max[a] = std::max(model->triangles_max[a], p[a]);
        }
        model->triangle_box = true;
    }
    return (validity_cache[arena] = std::move(model)).get();
}
// The snap points of a piece model (park_snap.hpp; type-8 locators), nullptr when it has none.
inline std::map<std::uint64_t, std::optional<sa::ParkSnapPoints>> snap_cache;
inline const sa::ParkSnapPoints* snap_points(std::uint64_t arena) {
    if (!arena) return nullptr;
    auto it = snap_cache.find(arena);
    if (it == snap_cache.end()) {
        std::optional<sa::ParkSnapPoints> points;
        try { points = sa::load_park_snap_points(archive_list(), arena); }
        catch (const std::exception& e) { std::cout << "PARK model " << hex_id(arena) << " snap points unreadable: " << e.what() << '\n'; }
        it = snap_cache.emplace(arena, std::move(points)).first;
    }
    return it->second ? &*it->second : nullptr;
}
// The spawner piece's recipe (0x82880708 stores the first static recipe whose ComponentName is "Spawner" in Cm+208).
inline std::optional<std::uint64_t> spawner_id() {
    for (const auto& r : recipes) if (r.terrain && r.category == "Spawner") return r.id;
    return std::nullopt;
}
// The visual types (remaining.md 1.1): collections of class 0x0BF4B510 (ECF326130BF4B510) whose attribute E110094B3121CE36 (the
// style string) is set, in vault order (INFERRED); label = ID_SKATEPARK_VISUALTYPE_<name field 551FA5F0841F22A9>.
inline std::vector<sa::ParkEditModel::VisualType> visual_types(const sa::AttribDatabase& db) {
    std::vector<sa::ParkEditModel::VisualType> out;
    for (const auto& c : db.collections()) {
        if (c.class_key != 0xECF326130BF4B510ull) continue;
        const auto style = db.resolve_field(c, 0xE110094B3121CE36ull);
        if (!style || !style->value || style->value->text().empty()) continue;
        std::string name;
        if (const auto f = db.resolve_field(c, 0x551FA5F0841F22A9ull); f && f->value) name = f->value->text();
        for (auto& ch : name) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        out.push_back({c.key, style->value->text(), "ID_SKATEPARK_VISUALTYPE_" + name});
    }
    return out;
}
// 0x82876E00 / 0x8287E6E8 / 0x82876CC0: the recipe row with the same ComponentName and the same model name minus its last "_suffix"
// whose style is `type` (static db first, then dynamic); nullptr when there is none (the piece is left alone).
inline const sa::DropperCatalogItem* style_sibling(const sa::ParkEditModel& model, const sa::DropperCatalogItem& of, int type) {
    const auto lower = [](std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; };
    const auto base = [&](const std::string& n) { const auto at = n.rfind('_'); return lower(at == std::string::npos ? n : n.substr(0, at)); };
    const auto component = lower(of.category), stem = base(of.name);
    for (const bool terrain : {true, false})
        for (const auto& r : recipes)
            if (r.terrain == terrain && lower(r.category) == component && base(r.name) == stem && model.style_of(r.name) == type) return &r;
    return nullptr;
}
// Block E (8286D410 read / 8286D338 write): u32 4, then per teleporter {start matrix, u8 flag, end matrix, u8 flag}, a matrix being
// 4 rows of 12 bytes (x, y, z axes, position), 98 bytes per slot; the writer allocates 524 bytes.
struct TeleportSlot { std::array<float, 16> start{}, end{}; bool start_set = false, end_set = false; };
inline std::array<TeleportSlot, 4> teleport_slots() {
    std::array<TeleportSlot, 4> out{};
    const auto& e = park.teleporters;
    const auto f32 = [&](std::size_t at) { return std::bit_cast<float>(std::uint32_t{e[at]} << 24 | std::uint32_t{e[at + 1]} << 16 | std::uint32_t{e[at + 2]} << 8 | e[at + 3]); };
    for (std::size_t i = 0; i < 4 && e.size() >= 4 + 98 * (i + 1); ++i) {
        const std::size_t at = 4 + 98 * i;
        for (std::size_t r = 0; r < 4; ++r)
            for (std::size_t k = 0; k < 3; ++k) { out[i].start[4 * r + k] = f32(at + 12 * r + 4 * k); out[i].end[4 * r + k] = f32(at + 49 + 12 * r + 4 * k); }
        out[i].start[15] = out[i].end[15] = 1.f;
        out[i].start_set = e[at + 48] != 0;
        out[i].end_set = e[at + 97] != 0;
    }
    return out;
}
inline void set_teleport_slots(const std::array<TeleportSlot, 4>& slots) {
    auto& e = park.teleporters;
    e.assign(524, 0);
    e[3] = 4;
    const auto put = [&](std::size_t at, float v) { const auto u = std::bit_cast<std::uint32_t>(v); for (int b = 0; b < 4; ++b) e[at + static_cast<std::size_t>(b)] = static_cast<std::uint8_t>(u >> (24 - 8 * b)); };
    for (std::size_t i = 0; i < 4; ++i) {
        const std::size_t at = 4 + 98 * i;
        for (std::size_t r = 0; r < 4; ++r)
            for (std::size_t k = 0; k < 3; ++k) { put(at + 12 * r + 4 * k, slots[i].start[4 * r + k]); put(at + 49 + 12 * r + 4 * k, slots[i].end[4 * r + k]); }
        e[at + 48] = slots[i].start_set ? 1 : 0;
        e[at + 97] = slots[i].end_set ? 1 : 0;
    }
}
inline bool advance_snap(const sa::DropperCatalogItem* r) { return r && r->advance_snap != 0 && r->advance_snap != 0xFF; } // row slot 2
// SkateParkView (0x827765C0): every committed terrain piece without IgnoreFuser is fused into one mesh, appended to the World's
// GroundPool; the dynamic objects keep their own meshes (DMOPool). `extra` = pieces being placed (ghosts, 0x828662B8 ghost = 1) get no
// collision. The pieces go to the bake in the view's list order (ParkState::view_order: the terrain hash walk of the last 828671C0,
// then later Adds): the weld keeps the lowest vertex index and the edge matcher is greedy in triangle order, so the order is part of
// the result. IgnoreFuser pieces (he_Bush, hc_Hedge, hd_Shrub; piece flag 2) are in the TerrainPool only (82776238; the fuse skips flag
// 2), and Island::InitWorld 82764FE8 gives SkaterGround (and DmoGround #1, PedestrianGround) the GroundPool collection alone: the skater
// rides through them, as do respawn / camera lines (flags 7 / 1). R (entry_exit.md 5.13 / 5.14). So they are NOT in `collision`; the
// props meet them through dmo_physics::terrain_pool (DmoGround #2) and flag-8 line tests through terrain_only_raycast below.
inline void rebuild_collision() {
    std::vector<skate3::ParkFusePiece> fuse;
    std::vector<skate3::Triangle> own;
    const auto own_mesh = [&](std::uint64_t arena, const sa::ParkRows& r) {
        for (const auto& mesh : meshes_of(arena)) {
            skate3::DecodeOptions keep; keep.include_surfaceless_meshes = true;
            for (auto t : skate3::decode_rwcmset(sa::wrap_clustered_mesh_as_rwcmset(mesh, hex_id(arena)), keep).triangles) {
                for (auto& p : t.points) {
                    const auto v = p;
                    p = {v.x * r[0][0] + v.y * r[1][0] + v.z * r[2][0] + r[3][0], v.x * r[0][1] + v.y * r[1][1] + v.z * r[2][1] + r[3][1],
                         v.x * r[0][2] + v.y * r[1][2] + v.z * r[2][2] + r[3][2]};
                }
                own.push_back(t);
            }
        }
    };
    std::size_t terrain_only = 0;
    for (const auto index : park.view_order()) {
        const auto& p = park.pieces[index];
        const auto arena = arena_of(p.id);
        if (!arena || (is_hidden && is_hidden(p.serial))) continue;
        const auto* r = recipe(p.id);
        if (r && r->ignore_fuser == 1) { ++terrain_only; continue; } // TerrainPool only (see above)
        for (const auto& mesh : meshes_of(arena)) fuse.push_back({mesh, p.rows});
    }
    object_ranges.clear();
    for (const auto& o : park.objects)
        if (const auto arena = arena_of(o.id); arena && !(is_hidden && is_hidden(o.serial))) {
            const auto first = own.size();
            own_mesh(arena, o.rows);
            object_ranges[o.serial] = {first, own.size()};
        }
    skate3::ParkFuseStats stats;
    collision = skate3::fuse_park_collision(fuse, 0.02f, &stats);
    for (auto& [serial, range] : object_ranges) { range.first += collision.size(); range.second += collision.size(); }
    collision.insert(collision.end(), own.begin(), own.end());
    std::cout << "PARK_COLLISION live park: " << park.pieces.size() << " pieces fused into " << stats.triangles << " triangles (" << stats.welded
              << " welded, " << stats.coincident << " coincident faces removed), " << own.size() << " object triangles, " << terrain_only
              << " IgnoreFuser pieces in the TerrainPool only\n";
}
// A line through the TerrainPool pieces that are not in the GroundPool (IgnoreFuser; the fused pieces' own meshes are the fused mesh's
// geometry): for line batches with flag 8 (the session-marker test 8286E308 flags 11, the snap rays mask -1). Nearest hit, in the
// piece's own model collision placed at its rows; `surface` = the hit triangle's surface word.
struct TerrainRayHit { float distance{}; skate3::Vec3 point{}, normal{}; std::uint32_t surface{}; };
inline std::optional<TerrainRayHit> terrain_only_raycast(skate3::Vec3 o, skate3::Vec3 d, float max_distance) {
    std::optional<TerrainRayHit> best;
    for (const auto& p : park.pieces) {
        if (is_hidden && is_hidden(p.serial)) continue;
        const auto* r = recipe(p.id);
        if (!r || r->ignore_fuser != 1) continue;
        const auto* local = local_collision(arena_of(p.id));
        if (!local) continue;
        const auto& w = p.rows; // rows are orthonormal: model = rows * (world - origin)
        const float rel[3]{o.x - w[3][0], o.y - w[3][1], o.z - w[3][2]}, dir[3]{d.x, d.y, d.z};
        const auto dot = [](const float* a, const std::array<float, 3>& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
        skate3::Vec3 ld{dot(dir, w[0]), dot(dir, w[1]), dot(dir, w[2])};
        const float len = std::sqrt(ld.x * ld.x + ld.y * ld.y + ld.z * ld.z);
        if (!(len > 0.f)) continue;
        ld = {ld.x / len, ld.y / len, ld.z / len}; // debug_raycast wants a unit direction (rows ~orthonormal: distances kept)
        const auto hit = local->debug_raycast({dot(rel, w[0]), dot(rel, w[1]), dot(rel, w[2])}, ld, best ? best->distance : max_distance, false);
        if (!hit || (best && hit->distance >= best->distance)) continue;
        const auto& n = hit->normal;
        best = TerrainRayHit{hit->distance, {o.x + d.x * hit->distance, o.y + d.y * hit->distance, o.z + d.z * hit->distance},
                             {n.x * w[0][0] + n.y * w[1][0] + n.z * w[2][0], n.x * w[0][1] + n.y * w[1][1] + n.z * w[2][1], n.x * w[0][2] + n.y * w[1][2] + n.z * w[2][2]},
                             local->asset().triangles[hit->triangle].surface};
    }
    return best;
}
// skate.Park item-state techniques of the drawn items (0x82869008 picks a technique for the 0x827A5A78 shader key from the
// presentation entity's state +548 = piece +228, set by item vt+76; the DMOs' cLivingWorldPresEntity::Update 0x827C1188 the same
// from its +608; research/park_editor/remaining.md 6.2): 0 / >= 6 `default` (DMOs: `skatepark` 0x935F85F9 in the editor),
// 1 `highlight` (hover and group members in normal mode, a held item without the validity check), 2 / 5 0x14D5E4F4
// `selectededges` (held valid / invalid: stencil 128, the edge outline), 3 `foreground` (held, catalogue UI hidden), 4 0x1202B885
// (`foreground` + stencil 128: held, catalogue UI shown; the masked FE blur leaves it sharp). `ghost` (piece +544 = opacity < 1)
// is not a state: SelectableTerrain vt+72 0x8287E480 sets 0.55 and nothing calls it with true (remaining.md 6.2.2).
enum class ItemTechnique : int { normal = 0, highlight = 1, outline = 2, foreground = 3, foreground_stencil = 4 };
inline ItemTechnique technique_of_state(int state) {
    switch (state) {
    case 1: return ItemTechnique::highlight;
    case 2: case 5: return ItemTechnique::outline;
    case 3: return ItemTechnique::foreground;
    case 4: return ItemTechnique::foreground_stencil;
    default: return ItemTechnique::normal;
    }
}
inline std::map<std::uint32_t, ItemTechnique> item_techniques; // placed piece / object serial -> technique (the editor sets it)
inline ItemTechnique ghost_technique = ItemTechnique::normal;  // the held items (one held state for all of them)

// The pieces' vertices for the dynamic props: the palette model placed with its rows (positions and normals), its materials, the
// piece's tint in the vertex (DebugViewer::park_tint_uv). `ghosts` (held pieces) are drawn the same way. Each item's indices go
// to its technique's range (render::DynamicPropRanges, after the indices already in `indices`) and its technique is in the vertex
// (lightmap_uv.y += 256 technique, map.frag park_technique).
inline std::size_t append_geometry(skate3::viewer::DebugViewer& viewer, std::vector<sa::SkateVertex>& vertices, std::vector<std::uint32_t>& indices,
                                   std::span<const sa::ParkPiece> ghosts = {}) {
    std::size_t drawn = 0;
    std::array<std::vector<std::uint32_t>, 5> by_technique; // ItemTechnique order: the draw ranges' order
    const auto add = [&](std::uint64_t id, const sa::ParkRows& r, std::array<float, 3> tint, ItemTechnique technique) {
        const auto arena = arena_of(id);
        const auto* model = arena ? viewer.park_model(arena) : nullptr;
        const auto base = arena ? viewer.park_material_base(arena) : std::nullopt;
        if (!model || !base) return;
        const auto uv = skate3::viewer::DebugViewer::park_tint_uv(tint);
        const auto first = static_cast<std::uint32_t>(vertices.size());
        for (auto v : model->geometry.vertices) {
            const float x = v.position[0], y = v.position[1], z = v.position[2], nx = v.normal[0], ny = v.normal[1], nz = v.normal[2];
            for (int k = 0; k < 3; ++k) {
                v.position[k] = x * r[0][static_cast<std::size_t>(k)] + y * r[1][static_cast<std::size_t>(k)] + z * r[2][static_cast<std::size_t>(k)] + r[3][static_cast<std::size_t>(k)];
                v.normal[k] = nx * r[0][static_cast<std::size_t>(k)] + ny * r[1][static_cast<std::size_t>(k)] + nz * r[2][static_cast<std::size_t>(k)];
            }
            if (v.material) v.material += *base;
            v.lightmap_uv[0] = uv[0]; v.lightmap_uv[1] = uv[1] + 256.f * static_cast<float>(static_cast<int>(technique));
            vertices.push_back(v);
        }
        auto& out = by_technique[static_cast<std::size_t>(technique)];
        for (const auto i : model->geometry.indices) out.push_back(first + i);
        ++drawn;
    };
    const auto technique = [](std::uint32_t serial) {
        const auto it = item_techniques.find(serial);
        return it == item_techniques.end() ? ItemTechnique::normal : it->second;
    };
    for (const auto& p : park.pieces) if (!(is_hidden && is_hidden(p.serial))) add(p.id, p.rows, p.tint, technique(p.serial));
    for (const auto& o : park.objects) if (!(is_hidden && is_hidden(o.serial))) add(o.id, o.rows, {1.f, 1.f, 1.f}, technique(o.serial));
    for (const auto& g : ghosts) add(g.id, g.rows, g.tint, ghost_technique);
    skate3::render::DynamicPropRanges ranges;
    std::array<std::uint32_t*, 5> starts{nullptr, &ranges.highlight_first, &ranges.outline_first, &ranges.foreground_first,
                                         &ranges.foreground_stencil_first};
    for (std::size_t t = 0; t < by_technique.size(); ++t) {
        if (starts[t]) *starts[t] = static_cast<std::uint32_t>(indices.size());
        indices.insert(indices.end(), by_technique[t].begin(), by_technique[t].end());
    }
    viewer.set_dynamic_prop_ranges(ranges);
    return drawn;
}

// The world attribute 0x3F13540A (u64, the empty shell world's id) that Save Park writes as the template id (0x825113D8);
// the low 32 bits of the field hash are what the code passes. Falls back to the collection key itself.
inline std::uint64_t world_park_id(const sa::AttribDatabase& db, const std::string& world) {
    const auto* c = db.find_collection("world", world);
    if (!c) return ~0ull;
    for (const auto& f : db.resolve_all(*c))
        if (f.value && static_cast<std::uint32_t>(f.value->field) == 0x3F13540Au && f.value->raw.size() >= 8) {
            std::uint64_t v = 0;
            for (int k = 0; k < 8; ++k) v = v << 8 | f.value->raw[static_cast<std::size_t>(k)];
            return v;
        }
    return sa::attrib_hash64(world);
}
} // namespace park_session
