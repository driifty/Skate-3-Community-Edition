// SPDX-License-Identifier: GPL-3.0-only
// ==== Create-A-Skater / DLC ==== the part data with the DLC packs (cas_sources.hpp) and the PORT POLICY code-gated unlocks
// (cas_unlock_policy.hpp), checked against the owned game data:
// - the cas_db TU3 picks: base only -> _000, with the packs -> the newest (_015 with Skate.Create); DlcID ownership (sub_825806C8);
// - PartDb built from the base cas_db equals tools/cas/cas_export.py's private/menu/cas/parts.txt row for row (when present);
// - TU3's own part table (PartDb::load_recipe over the base and DLC .recipe): the game's order, the .xml rows minus the two
//   pedestrian_low variants, every value equal once the compiled spellings and the load-time part hacks are allowed for, and a
//   thumbnail for every part a Merchandise grid shows;
// - every DLC part of an installed pack reads: its model RX2 (read_cas_part_geometry) and every texture (decode_cas_texture), its
//   thumbnail is in fedynamic.big or a pack; the recipe of a record wearing DLC parts builds with the DLC database only;
// - the DLC .unlock grants, the policy's unlocks and the parts they gate (Dr Pepper Cans, Window Shades, Robot ...).
// Usage: skate3_cas_dlc_tests <game data dir (big/, content/)> <DLC root (Xenia packs)> <repo dir>. Missing data skips (0).
#include "skate3/assets/cas_sources.hpp"
#include "skate3/assets/cas_unlock_policy.hpp"
#include "skate3/assets/create_skater.hpp"
#include "skate3/assets/native_unlock_save.hpp"
#include "skate3/assets/profile_save.hpp"
#include "skate3/assets/save_cac_recipe.hpp"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>

using namespace skate3::assets;
namespace fs = std::filesystem;

namespace {
int g_failures = 0;
void check(bool ok, const std::string& what) {
    if (!ok) { ++g_failures; std::printf("FAIL %s\n", what.c_str()); }
}
std::string row_text(const cac::PartDb& db, const cac::Part& p) {
    std::string s = std::string(cac::slot_name(p.slot)) + ' ' + p.model + ' ' + p.material + ' ' + std::to_string(p.cost) + ' ' + p.thumbnail;
    for (const auto f : p.flags) s += ' ' + std::to_string(f);
    for (int k = 0; k < cac::field_count; ++k) s += '|' + db.string(p.fields[static_cast<std::size_t>(k)]);
    for (const auto& st : p.stamp) for (const float v : st) s += ' ' + std::to_string(v);
    return s;
}
} // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 4) { std::printf("usage: skate3_cas_dlc_tests <game data> <dlc root> <repo>\n"); return 2; }
    const fs::path game = argv[1], dlc = argv[2], repo = argv[3];
    const auto cac_big = game / "content" / "createacharacter.big";
    const auto packs = dlc_bigs_in(dlc);
    std::error_code ec;
    if (!fs::exists(cac_big, ec) || packs.empty()) { std::printf("SKIP: no createacharacter.big or no DLC packs\n"); return 0; }
    try {
        // ---- the database TU3 picks
        const auto base = open_cas_sources(cac_big, {});
        check(base->recipes.size() == 1 && base->version() == 0, "base only: one cas_db, version 0");
        const auto all = open_cas_sources(cac_big, packs);
        std::printf("packs: %zu, cas_db files:", all->archives.size() - 1);
        for (const auto& r : all->recipes) std::printf(" %s", r.name.c_str());
        std::printf("; loaded %s\n", all->recipes[static_cast<std::size_t>(all->chosen)].name.c_str());
        check(all->version() == all->recipes.back().version, "the newest cas_db is loaded");
        for (const int id : {1, 4}) check(!all->dlc_owned(id), "DlcID " + std::to_string(id) + " is never owned (no pack ships that cas_db)");
        for (const auto& r : all->recipes) check(all->dlc_owned(r.version), "DlcID " + std::to_string(r.version) + " owned");
        check(!base->dlc_owned(10) && base->dlc_owned(0), "base only owns no DLC version");

        // ---- PartDb from the base cas_db == parts.txt
        cac::PartDb from_base, from_txt, from_dlc;
        check(from_base.load(*base->db), "PartDb from the base cas_db");
        if (from_txt.load(repo / "private/menu/cas/parts.txt")) {
            check(from_txt.parts.size() == from_base.parts.size(), "parts.txt row count " + std::to_string(from_txt.parts.size()) + " vs " +
                                                                    std::to_string(from_base.parts.size()));
            std::size_t same = 0;
            for (std::size_t i = 0; i < std::min(from_txt.parts.size(), from_base.parts.size()); ++i) {
                const auto a = row_text(from_txt, from_txt.parts[i]), b = row_text(from_base, from_base.parts[i]);
                if (a == b) ++same;
                else if (same + 10 > i) std::printf("  row %zu differs:\n    txt %s\n    db  %s\n", i, a.c_str(), b.c_str());
            }
            check(same == from_txt.parts.size(), "PartDb from the base cas_db equals parts.txt (" + std::to_string(same) + " rows equal)");
            std::printf("parts.txt: %zu of %zu rows equal to the cas_db build\n", same, from_txt.parts.size());
        } else std::printf("skip the parts.txt comparison (no private/menu/cas/parts.txt)\n");
        std::vector<int> mounted;
        for (const auto& r : all->recipes) mounted.push_back(r.version);
        check(from_dlc.load(*all->db, mounted, all->version()), "PartDb from the DLC cas_db");
        std::printf("DLC part database: %zu parts (base %zu)\n", from_dlc.parts.size(), from_base.parts.size());

        // ---- TU3's own part table (the .recipe, CACPartDB::Initialize) against the .xml rows
        const BigArchive fe(game / "big" / "fedynamic.big");
        for (const auto* src : {base.get(), all.get()}) {
            const auto& name = src->recipes[static_cast<std::size_t>(src->chosen)].name;
            check(src->part_recipe != nullptr, name + ".recipe read");
            if (!src->part_recipe) continue;
            std::vector<int> m;
            for (const auto& r : src->recipes) m.push_back(r.version);
            cac::PartDb xml_rows, table;
            xml_rows.load(*src->db, m, src->version());
            try { check(table.load_recipe(*src->part_recipe, m, src->version()), name + ".recipe part table"); }
            catch (const std::exception& e) { check(false, name + ".recipe part table: " + e.what()); continue; }
            std::printf("%s.recipe: %zu parts (.xml rows %zu)\n", name.c_str(), table.parts.size(), xml_rows.parts.size());
            // the game's order: PARTSLOT ascending, then model and material descending (GetPart's binary search)
            bool ordered = true;
            for (std::size_t i = 1; i < table.parts.size(); ++i) {
                const auto& a = table.parts[i - 1];
                const auto& b = table.parts[i];
                ordered = ordered && (a.slot < b.slot || (a.slot == b.slot && (a.model > b.model || (a.model == b.model && a.material > b.material))));
            }
            check(ordered, name + ": table order is slot, then model / material descending");
            // the .xml-only rows: the two pedestrian_low variants (the white "Stripes" jacket in Jackets, a female head)
            std::vector<std::string> xml_only;
            for (const auto& p : xml_rows.parts)
                if (!table.find(p.model, p.material)) {
                    const auto mat = src->db->materials.find(std::stoull(p.material, nullptr, 16));
                    xml_only.push_back(xml_rows.text(p, cac::model_name) + "/" + xml_rows.text(p, cac::material_variant_name) + " (" +
                                       (mat == src->db->materials.end() ? std::string("?") : mat->second.shader) + ")");
                }
            std::size_t table_only = 0;
            for (const auto& p : table.parts) table_only += xml_rows.find(p.model, p.material) ? 0 : 1;
            std::printf("  .xml rows TU3 has no part for:");
            for (const auto& x : xml_only) std::printf(" %s", x.c_str());
            std::printf("\n");
            check(table_only == 0, name + ": every table part is in the .xml");
            check(xml_only == std::vector<std::string>{"female_thin_head/lambert1 (pedestrian_low)", "windbreaker_closed_male/defaultShadingGroup1 (pedestrian_low)"} ||
                      xml_only == std::vector<std::string>{"windbreaker_closed_male/defaultShadingGroup1 (pedestrian_low)", "female_thin_head/lambert1 (pedestrian_low)"},
                  name + ": the .xml's extra rows are the two pedestrian_low variants");
            // every value equal, given the .xml's spellings ("on" / "off" / "no" are compiled to "1" / "0", "&amp;" unescaped) and the
            // load-time part hacks (heads / hairs without a hairline style get "0", the Holborn tees "analog", the Bloodshed deck's unlock)
            std::map<std::string, std::size_t> differ;
            std::size_t hacked = 0;
            for (const auto& t : table.parts) {
                const auto* x = xml_rows.find(t.model, t.material);
                if (!x) continue;
                if (x->slot != t.slot) ++differ["slot"];
                if (x->cost != t.cost) ++differ["cost"];
                for (std::size_t s = 0; s < t.stamp.size(); ++s)
                    for (std::size_t c = 0; c < 4; ++c)
                        if (std::abs(x->stamp[s][c] - t.stamp[s][c]) > 1e-5f) { ++differ["stamp"]; s = t.stamp.size() - 1; break; }
                if (x->thumbnail != t.thumbnail) ++differ["thumbnail"];
                for (int f = 0; f < cac::flag_count; ++f) if (x->flag(static_cast<cac::Flag>(f)) != t.flag(static_cast<cac::Flag>(f))) ++differ["flag " + std::to_string(f)];
                for (int f = 0; f < cac::field_count; ++f) {
                    std::string v = xml_rows.string(x->fields[static_cast<std::size_t>(f)]);
                    for (std::size_t at; (at = v.find("&amp;")) != std::string::npos;) v.replace(at, 5, "&");
                    if (v == "on") v = "1";
                    if (v == "off" || v == "no") v = "0";
                    const bool hairline = (t.slot == cac::hair && f == cac::requires_hairline_shadow_style) || (t.slot == cac::rostral && f == cac::hairline_shadow_style);
                    if (hairline && v.empty()) v = "0";
                    const auto material_low = std::stoull(t.material.substr(8), nullptr, 16);
                    if (t.slot == cac::outer_torso && f == cac::manufacturer_id && (material_low == 1521031 || material_low == 132646)) { v = "analog"; ++hacked; }
                    if (t.slot == cac::skate_board && f == cac::unlock && t.model.ends_with("8b8359da") && material_low == 0x80127) { v = "cac_dlc_unlock_dark_clothing_pack"; ++hacked; }
                    if (v != table.string(t.fields[static_cast<std::size_t>(f)])) ++differ["field " + std::to_string(f)];
                }
            }
            for (const auto& [what, n] : differ) std::printf("  %zu rows differ in %s\n", n, what.c_str());
            check(differ.empty(), name + ": the table's values equal the .xml rows' (spellings and part hacks aside)");
            check(hacked == (src == all.get() ? 5u : 4u), name + ": part hacks applied (4 Holborn tees, + the Bloodshed deck with the DLC)");
            // every part a Merchandise grid shows has its thumbnail (GetThumbnailPath, fedynamic.big or a pack): one per wear-style group
            // (its IsDefaultWearStyle member, else the first), not IsUsedInGame, owned, in a grid's slot and filter
            const auto shown_in_grid = [&](const cac::PartDb& db, const cac::Part& p) {
                if (p.flag(cac::is_used_in_game) || !db.dlc_owned(p)) return false;
                switch (p.slot) {
                case cac::outer_torso: return !db.text(p, cac::top_type).empty();
                case cac::sock: return db.text(p, cac::sock_style) != "tiny";
                case cac::hat: case cac::pants: case cac::feet: case cac::glasses: case cac::wrist_item: case cac::skate_board:
                case cac::skate_truck: case cac::skate_wheel: return true;
                default: return false;
                }
            };
            const auto missing_thumbs = [&](const cac::PartDb& db) {
                std::vector<std::string> out;
                std::set<std::pair<int, std::uint16_t>> groups;
                for (const auto& p : db.parts) {
                    if (!shown_in_grid(db, p)) continue;
                    if (const auto g = db.wear_style_group(p); g != cac::missing16) {
                        int shown = -1; // PruneWearStyles: the group's IsDefaultWearStyle member, else its first
                        for (const int i : db.wear_style_parts(p)) {
                            const auto& q = db.parts[static_cast<std::size_t>(i)];
                            if (!shown_in_grid(db, q)) continue;
                            if (q.flag(cac::is_default_wear_style)) { shown = i; break; }
                            if (shown < 0) shown = i;
                        }
                        if (shown != p.index) continue;
                    }
                    for (const char* g : {"male/", "female/"}) {
                        auto t = p.thumbnail;
                        if (t.starts_with("*/")) {
                            if (db.gender(p) != cac::PartDb::unisex && (db.gender(p) == cac::PartDb::male) != (std::string_view(g) == "male/")) continue;
                            t = g + t.substr(2);
                        } else if (std::string_view(g) == "female/") continue;
                        const auto path = "data/fe/cas/" + t + ".rx2";
                        if (!fe.find(path) && !src->read_dlc(path)) out.push_back(t);
                    }
                }
                return out;
            };
            const auto table_missing = missing_thumbs(table), xml_missing = missing_thumbs(xml_rows);
            std::printf("  grid parts without a thumbnail: table %zu, .xml rows %zu", table_missing.size(), xml_missing.size());
            for (const auto& t : xml_missing) std::printf(" [%s]", t.c_str());
            std::printf("\n");
            check(table_missing.empty(), name + ": every part a grid shows from TU3's table has its thumbnail");

            // ==== undershirt ==== (HOST) the retail inner torsos (one male, one female T-shirt mesh) and the tops that ask for one
            const auto text_of = [&](const cac::Part& p, cac::Field f) { return table.string(p.fields[static_cast<std::size_t>(f)]); };
            check(table.by_slot[cac::inner_torso].size() == 2, name + ": two retail InnerTorso parts");
            const int white_male = table.undershirt_default(true), white_female = table.undershirt_default(false);
            check(white_male >= 0 && white_female >= 0 && white_male != white_female, name + ": a default InnerTorso part for each gender");
            std::size_t need_inner = 0, need_male = 0, unmatched = 0;
            for (const int i : table.by_slot[cac::outer_torso]) {
                const auto& p = table.parts[static_cast<std::size_t>(i)];
                if (p.fields[cac::inner_cut_type_required] == cac::missing16) continue;
                ++need_inner;
                const bool male = table.gender(p) == cac::PartDb::male;
                need_male += male ? 1 : 0;
                const auto& white = table.parts[static_cast<std::size_t>(male ? white_male : white_female)];
                if (white.fields[cac::inner_cut_type] != p.fields[cac::inner_cut_type_required]) ++unmatched;
            }
            std::printf("  %zu tops ask for an inner torso (%zu male); %zu without a retail inner torso of that cut\n", need_inner, need_male, unmatched);
            check(need_inner > 0 && unmatched == 0, name + ": every top that asks for an inner torso has the retail one of its cut");
            std::size_t eligible = 0, with_inner = 0, bad = 0;
            std::set<std::pair<std::string, std::string>> pictures; // (inner model, material): the wear styles of one shirt share a material
            const auto before = table.parts.size();
            const auto added = table.add_undershirt_parts();
            for (const auto& p : table.parts) {
                if (p.slot != cac::outer_torso || !table.undershirt_eligible(p)) continue;
                ++eligible;
                const auto* u = table.undershirt(p);
                if (!u) continue;
                ++with_inner;
                const auto& white = table.parts[static_cast<std::size_t>(table.gender(p) == cac::PartDb::male ? white_male : white_female)];
                pictures.insert({u->model, u->material});
                const auto* source = table.undershirt_source(*u);
                if (u->slot != cac::inner_torso || u->model != white.model || u->material != p.material || !source || source->material != p.material ||
                    u->fields[cac::inner_cut_type] != white.fields[cac::inner_cut_type] || u->flag(cac::is_default))
                    ++bad;
            }
            std::printf("  %zu plain T-shirts (of %zu top parts), %zu pictures, %zu undershirt parts added\n", eligible, table.by_slot[cac::outer_torso].size(), pictures.size(), added);
            check(eligible > 0 && with_inner == eligible && added == pictures.size() && table.parts.size() == before + added && bad == 0,
                  name + ": every plain T-shirt has an InnerTorso part: the retail model and cut with the T-shirt's material");
            check(table.add_undershirt_parts() == 0 && table.parts.size() == before + added, name + ": adding the undershirt parts again adds none");
            check(text_of(table.parts[static_cast<std::size_t>(white_male)], cac::inner_cut_type) == "under open long sleeve", name + ": the male inner cut");
            // ==== take pants off ==== (HOST) the white retro shorts the Pants list's remove entry puts on (sub_825FB8C8's fallback ids), both genders
            const auto* shorts_m = table.find("a0e50e9ccc8ba75b", "00000c7f03e38817");
            const auto* shorts_f = table.find("ddc34edd2879190d", "000023ad03e38817");
            check(shorts_m && shorts_f && shorts_m->slot == cac::pants && shorts_f->slot == cac::pants && table.gender(*shorts_m) != cac::PartDb::female &&
                      table.gender(*shorts_f) != cac::PartDb::male,
                  name + ": the retro shorts the pants' remove entry puts on exist, one per gender");
        }

        // ---- every DLC part of an installed pack reads
        std::map<std::string, std::array<std::size_t, 4>> per_dlc; // id -> {parts, owned, listable, listable with thumbnail}
        std::set<std::uint64_t> models_read, textures_read;
        std::size_t geometry_fail = 0, texture_fail = 0;
        const auto has_thumb = [&](const cac::Part& p) {
            auto t = p.thumbnail;
            if (t.starts_with("*/")) t = (from_dlc.gender(p) == cac::PartDb::female ? "female/" : "male/") + t.substr(2);
            const auto path = "data/fe/cas/" + t + ".rx2";
            return fe.find(path) != nullptr || all->read_dlc(path).has_value();
        };
        for (const auto& p : from_dlc.parts) {
            const auto& id = from_dlc.text(p, cac::dlc_id);
            if (id.empty()) continue;
            auto& c = per_dlc[id];
            ++c[0];
            if (!from_dlc.dlc_owned(p)) continue;
            ++c[1];
            if (!p.flag(cac::is_used_in_game)) { ++c[2]; c[3] += has_thumb(p) ? 1 : 0; }
            const auto model_id = std::stoull(p.model, nullptr, 16), material_id = std::stoull(p.material, nullptr, 16);
            const auto& model = all->db->models.at(model_id);
            if (models_read.insert(model_id).second) {
                const auto bytes = all->read(cas_model_path(model));
                if (!bytes) { ++geometry_fail; std::printf("  missing model %s (%s)\n", cas_model_path(model).c_str(), model.name.c_str()); }
                else try { (void)read_cas_part_geometry(*bytes, model.slot); }
                catch (const std::exception& e) { ++geometry_fail; std::printf("  model %s: %s\n", model.name.c_str(), e.what()); }
            }
            const auto mat = all->db->materials.find(material_id);
            if (mat == all->db->materials.end()) { ++texture_fail; continue; }
            for (const auto& [channel, texture] : mat->second.textures) {
                if (!textures_read.insert(texture).second) continue;
                const auto bytes = all->read(cas_texture_path(texture));
                if (!bytes) { ++texture_fail; std::printf("  missing texture %s (%s)\n", cas_texture_path(texture).c_str(), channel.c_str()); continue; }
                try { (void)decode_cas_texture(*bytes, channel); }
                catch (const std::exception& e) { ++texture_fail; std::printf("  texture %s: %s\n", cas_texture_path(texture).c_str(), e.what()); }
            }
        }
        for (const auto& [id, c] : per_dlc)
            std::printf("DlcID %s: %zu parts, %zu of installed packs, %zu listable, %zu of those with a thumbnail\n", id.c_str(), c[0], c[1], c[2], c[3]);
        std::printf("DLC files: %zu models and %zu textures read, %zu / %zu failures\n", models_read.size(), textures_read.size(), geometry_fail, texture_fail);
        check(geometry_fail == 0 && texture_fail == 0, "every installed DLC part's model and textures read");

        // ---- a record wearing DLC parts: its recipe needs the DLC database
        auto record = CacRecordData::fresh(true);
        for (const auto& p : from_dlc.parts) { // the base default parts, then one listable DLC part per slot it has
            if (!p.flag(cac::is_default) || !from_dlc.text(p, cac::dlc_id).empty() || from_dlc.gender(p) == cac::PartDb::female) continue;
            auto& slot = record.installed[static_cast<std::size_t>(p.slot)];
            if (!slot.valid()) slot = {std::stoull(p.model, nullptr, 16), std::stoull(p.material, nullptr, 16)};
        }
        std::vector<std::string> worn;
        for (const int s : {cac::outer_torso, cac::hat, cac::glasses})
            for (const auto& p : from_dlc.parts)
                if (p.slot == s && !from_dlc.text(p, cac::dlc_id).empty() && from_dlc.dlc_owned(p) && !p.flag(cac::is_used_in_game) &&
                    from_dlc.gender(p) != cac::PartDb::female) {
                    record.installed[static_cast<std::size_t>(s)] = {std::stoull(p.model, nullptr, 16), std::stoull(p.material, nullptr, 16)};
                    worn.push_back(from_dlc.text(p, cac::model_name) + "/" + from_dlc.text(p, cac::material_variant_name) + " (DlcID " +
                                   from_dlc.text(p, cac::dlc_id) + ")");
                    break;
                }
        const auto with_dlc = build_cac_recipe(record, *all->db);
        const auto with_base = build_cac_recipe(record, *base->db);
        std::printf("recipe of a record wearing");
        for (const auto& w : worn) std::printf(" %s", w.c_str());
        std::printf(": DLC cas_db %s (%zu bytes), base cas_db %s\n", with_dlc ? "built" : "FAILED", with_dlc ? with_dlc->size() : 0, with_base ? "built" : "unresolved");
        check(with_dlc.has_value() && !with_base.has_value(), "a DLC part's recipe builds with the DLC database only");

        // ---- unlocks: the DLC grants and the PORT POLICY
        std::printf("DLC unlock grants (%zu):\n", all->dlc_unlocks.size());
        for (const auto& line : all->dlc_unlock_lines) std::printf("  %s\n", line.c_str());
        CasSession session;
        session.sources = all;
        for (const auto& u : cac::kCodeGatedCasUnlocks) {
            check(session.unlocked(unlock_clothing_sponsor, u.unlock), std::string("policy unlock ") + std::string(u.unlock));
            std::printf("PORT POLICY %.*s (%.*s, %.*s):\n", static_cast<int>(u.unlock.size()), u.unlock.data(), static_cast<int>(u.entitlement.size()),
                        u.entitlement.data(), static_cast<int>(u.flow.size()), u.flow.data());
            std::size_t n = 0;
            for (const auto& p : from_dlc.parts)
                if (from_dlc.text(p, cac::sponsor_unlock) == u.unlock) {
                    ++n;
                    std::printf("  %-10s %s %s / %s (%s)%s\n", cac::slot_name(p.slot), p.model.c_str(), from_dlc.text(p, cac::model_name).c_str(),
                                from_dlc.text(p, cac::material_variant_name).c_str(), from_dlc.text(p, cac::gender).c_str(), p.flag(cac::is_used_in_game) ? " [in-game twin]" : "");
                }
            check(n > 0, std::string("parts carry ") + std::string(u.unlock));
        }
        check(!session.unlocked(unlock_clothing_sponsor, "cac_dlc_first_gear_pack_inventory"), "first gear pack stays locked (no code gates it)");
        check(!session.unlocked(unlock_clothing_sponsor, "cac_throwback_pack_inventory"), "throwback pack stays locked (cheat code, no parts)");

        // ---- undershirt (HOST): an open jacket shows the T-shirt picked under it, the choice rides along under a top that needs no
        // inner torso, and Finish keeps it (the saved skater reads back with it)
        {
            const auto dir = fs::temp_directory_path() / "skate3_undershirt_test";
            fs::remove_all(dir, ec);
            fs::create_directories(dir, ec);
            cac::Record saved;
            std::string tee_name, jacket_name;
            {
                ProfileSave profile;
                profile.open(dir);
                CasSession s;
                s.sources = all;
                s.recipe_db = all->db;
                s.db_big = game / "big" / "db.big";
                s.data_dir = repo / "private/menu/cas";
                s.record_path = dir / "record.txt";
                s.profile = &profile;
                check(s.ensure_loaded(), "undershirt: the session loads from the game's data");
                if (s.loaded) {
                    const auto& db = s.parts;
                    const auto my_gender = db.gender(db.parts[static_cast<std::size_t>(s.record.installed[cac::arm])]);
                    int jacket = -1, plain_top = -1, tee = -1;
                    for (const int i : db.by_slot[cac::outer_torso]) {
                        const auto& p = db.parts[static_cast<std::size_t>(i)];
                        if (p.flag(cac::is_skinned) || p.flag(cac::is_used_in_game) || db.gender(p) != my_gender) continue;
                        if (jacket < 0 && p.fields[cac::inner_cut_type_required] != cac::missing16) jacket = i;
                        if (plain_top < 0 && p.fields[cac::inner_cut_type_required] == cac::missing16 && !p.flag(cac::is_colourizable) &&
                            db.text(p, cac::top_type) != "tshirt") plain_top = i;
                        if (tee < 0 && db.undershirt(p) && !db.text(p, cac::material_variant_name).empty()) tee = i;
                    }
                    check(jacket >= 0 && plain_top >= 0 && tee >= 0, "undershirt: a jacket, another top and a T-shirt of the skater's gender");
                    if (jacket >= 0 && plain_top >= 0 && tee >= 0) {
                        const auto* u = db.undershirt(db.parts[static_cast<std::size_t>(tee)]);
                        const int white = db.undershirt_default(s.record.male);
                        const auto line = [&](const cac::Part& inner) { return "select\tInnerTorso\t" + inner.model + "\t" + inner.material + "\n"; };
                        tee_name = db.text(db.parts[static_cast<std::size_t>(tee)], cac::model_name) + "/" +
                                   db.text(db.parts[static_cast<std::size_t>(tee)], cac::material_variant_name);
                        jacket_name = db.text(db.parts[static_cast<std::size_t>(jacket)], cac::model_name);
                        s.record.installed[cac::outer_torso] = jacket;
                        s.record.installed[cac::inner_torso] = white;
                        check(s.profile_text().find(line(db.parts[static_cast<std::size_t>(white)])) != std::string::npos,
                              "undershirt: an open jacket shows the retail white inner torso by default");
                        s.record.installed[cac::inner_torso] = u->index;
                        check(s.profile_text().find(line(*u)) != std::string::npos, "undershirt: an open jacket shows the picked T-shirt's picture");
                        check(s.profile_text(true).find(line(*u)) != std::string::npos, "undershirt: it is the same going into the game");
                        s.record.installed[cac::outer_torso] = plain_top;
                        check(s.profile_text().find("select\tInnerTorso\t") == std::string::npos, "undershirt: a top that needs no inner torso hides it");
                        check(s.record.installed[cac::inner_torso] == u->index, "undershirt: the choice stays in the record");
                        s.record.installed[cac::outer_torso] = jacket;
                        saved = s.record;
                        s.save_record();
                    }
                }
            }
            ProfileSave again;
            again.open(dir);
            check(again.from_file(), "undershirt: Finish wrote SKATER.P");
            CasSession s2;
            s2.sources = all;
            s2.recipe_db = all->db;
            s2.db_big = game / "big" / "db.big";
            s2.data_dir = repo / "private/menu/cas";
            s2.record_path = dir / "missing.txt";
            s2.profile = &again;
            if (s2.ensure_loaded() && s2.from_save && saved.installed[cac::inner_torso] >= 0) {
                check(s2.record.installed[cac::inner_torso] == saved.installed[cac::inner_torso],
                      "undershirt: the saved skater reads back with the same undershirt");
                const auto& r = s2.record.installed[cac::inner_torso] >= 0 ? s2.parts.parts[static_cast<std::size_t>(s2.record.installed[cac::inner_torso])] : s2.parts.parts[0];
                const auto* source = s2.parts.undershirt_source(r);
                std::printf("undershirt: %s under %s, saved and read back (%s)\n", tee_name.c_str(), jacket_name.c_str(),
                            source ? s2.parts.text(*source, cac::model_name).c_str() : "?");
            } else if (saved.installed[cac::inner_torso] >= 0) check(false, "undershirt: the saved skater did not load back");
            fs::remove_all(dir, ec);
        }

        // ---- multi-select (HOST): rings and necklaces can be worn several at once; the first is the save's, the others ride in the
        // readable record; a top that takes the necklace off takes all of them off; Finish keeps them and a record.txt of another save adds none
        {
            const auto dir = fs::temp_directory_path() / "skate3_multi_test";
            fs::remove_all(dir, ec);
            fs::create_directories(dir, ec);
            cac::Record saved;
            std::vector<int> rings, necklaces;
            std::string ring2_model, ring2_material;
            const auto setup = [&](CasSession& s, ProfileSave& profile, const fs::path& record_path) {
                s.sources = all;
                s.recipe_db = all->db;
                s.db_big = game / "big" / "db.big";
                s.data_dir = repo / "private/menu/cas";
                s.record_path = record_path;
                s.profile = &profile;
            };
            {
                ProfileSave profile;
                profile.open(dir);
                CasSession s;
                setup(s, profile, dir / "record.txt");
                check(s.ensure_loaded(), "multi-select: the session loads from the game's data");
                if (s.loaded) {
                    const auto& db = s.parts;
                    const auto usable = [&](const cac::Part& p) {
                        return !p.flag(cac::is_used_in_game) && db.dlc_owned(p) && (s.record.male ? db.gender(p) != cac::PartDb::female : db.gender(p) != cac::PartDb::male);
                    };
                    for (const int i : db.by_slot[cac::accessory]) if (usable(db.parts[static_cast<std::size_t>(i)])) rings.push_back(i);
                    for (const int i : db.by_slot[cac::jewellery]) if (usable(db.parts[static_cast<std::size_t>(i)])) necklaces.push_back(i);
                    int plain_top = -1, no_necklace_top = -1;
                    for (const int i : db.by_slot[cac::outer_torso]) {
                        const auto& p = db.parts[static_cast<std::size_t>(i)];
                        if (p.flag(cac::is_skinned) || p.flag(cac::is_used_in_game) || !usable(p) || p.fields[cac::inner_cut_type_required] != cac::missing16) continue;
                        if (p.flag(cac::is_necklace_removed)) { if (no_necklace_top < 0) no_necklace_top = i; }
                        else if (plain_top < 0 && !p.flag(cac::is_colourizable)) plain_top = i;
                    }
                    std::printf("multi-select: %zu rings, %zu necklaces\n", rings.size(), necklaces.size());
                    check(rings.size() >= 3 && necklaces.size() >= 2 && plain_top >= 0 && no_necklace_top >= 0,
                          "multi-select: rings, necklaces and tops with and without a necklace in the part table");
                    if (rings.size() >= 3 && necklaces.size() >= 2 && plain_top >= 0 && no_necklace_top >= 0) {
                        const auto line = [&](const std::string& slot, int part) {
                            const auto& p = db.parts[static_cast<std::size_t>(part)];
                            return "select\t" + slot + "\t" + p.model + "\t" + p.material + "\n";
                        };
                        const auto has = [&](const std::string& text, const std::string& slot, int part) { return text.find(line(slot, part)) != std::string::npos; };
                        s.record.installed[cac::outer_torso] = plain_top;
                        s.record.set_worn(cac::accessory, {rings[0], rings[1], rings[2]});
                        s.record.set_worn(cac::jewellery, {necklaces[0], necklaces[1]});
                        auto text = s.profile_text(true);
                        check(has(text, "Accessory", rings[0]) && has(text, "Accessory_1", rings[1]) && has(text, "Accessory_2", rings[2]),
                              "multi-select: three rings are three parts of the built skater");
                        check(has(text, "Jewellery", necklaces[0]) && has(text, "Jewellery_1", necklaces[1]), "multi-select: two necklaces");
                        auto ring_list = s.record.worn(cac::accessory); // the first one off: the next takes its place
                        ring_list.erase(ring_list.begin());
                        s.record.set_worn(cac::accessory, ring_list);
                        check(s.record.installed[cac::accessory] == rings[1] && s.record.extras[cac::accessory] == std::vector<int>{rings[2]},
                              "multi-select: turning the first ring off promotes the next");
                        s.record.set_worn(cac::accessory, {rings[0], rings[1], rings[2]});
                        s.record.installed[cac::outer_torso] = no_necklace_top; // IsNecklaceRemoved
                        text = s.profile_text(true);
                        check(text.find("select\tJewellery") == std::string::npos && has(text, "Accessory_2", rings[2]),
                              "multi-select: a top that takes the necklace off takes every necklace off, the rings stay");
                        s.record.installed[cac::outer_torso] = plain_top;
                        s.record.set_worn(cac::accessory, {rings[0]});
                        s.preview = rings[1]; // a ring previewed in its list is worn with the others
                        text = s.profile_text(true);
                        check(has(text, "Accessory", rings[0]) && has(text, "Accessory_1", rings[1]), "multi-select: a previewed ring is worn with the others");
                        s.preview = -1;
                        s.record.set_worn(cac::accessory, {rings[0], rings[1], rings[2]});
                        ring2_model = db.parts[static_cast<std::size_t>(rings[2])].model;
                        ring2_material = db.parts[static_cast<std::size_t>(rings[2])].material;
                        saved = s.record;
                        s.save_record();
                    }
                }
            }
            if (rings.size() >= 3 && necklaces.size() >= 2) {
                ProfileSave again;
                again.open(dir);
                CasSession s2;
                setup(s2, again, dir / "record.txt");
                if (s2.ensure_loaded() && s2.from_save) {
                    check(s2.record.worn(cac::accessory) == saved.worn(cac::accessory) && s2.record.worn(cac::jewellery) == saved.worn(cac::jewellery),
                          "multi-select: Finish keeps the rings and necklaces worn (the first in SKATER.P, the rest in the readable record)");
                    std::printf("multi-select: read back %zu rings, %zu necklaces\n", s2.record.worn(cac::accessory).size(), s2.record.worn(cac::jewellery).size());
                } else check(false, "multi-select: the saved skater did not load back");
                // a record.txt of another save (its first ring is not the save's): its extras are not worn
                std::string other;
                {
                    std::ifstream in(dir / "record.txt");
                    for (std::string l; std::getline(in, l);) {
                        if (!l.empty() && l.back() == '\r') l.pop_back();
                        if (l.starts_with("part\tAccessory\t")) l = "part\tAccessory\t" + ring2_model + "\t" + ring2_material; // not the save's first ring
                        other += l + "\n";
                    }
                }
                std::ofstream(dir / "other.txt") << other;
                ProfileSave again2;
                again2.open(dir);
                CasSession s3;
                setup(s3, again2, dir / "other.txt");
                if (s3.ensure_loaded() && s3.from_save)
                    check(s3.record.worn(cac::accessory).size() == 1 && s3.record.worn(cac::jewellery) == saved.worn(cac::jewellery),
                          "multi-select: a record.txt whose first ring is not the save's adds no rings (the necklaces, which match, stay)");
                else check(false, "multi-select: the skater did not load with another record.txt");

                // ==== skater setups ==== (Swap Skater) a setup carries the stacked rings / necklaces: the host text is saved with the
                // CAC record, builds the setup's model with them, and swapping it in restores them (and rewrites record.txt)
                ProfileSave again3;
                again3.open(dir);
                CasSession s4;
                setup(s4, again3, dir / "record.txt");
                if (s4.ensure_loaded() && s4.from_save) {
                    const auto host = s4.saved_host_text();
                    const auto data = s4.slot_record(0);
                    check(host.find("extra\tAccessory\t") != std::string::npos && host.find("extra\tJewellery\t") != std::string::npos && host.find("truck") == std::string::npos &&
                              host.find("morph") == std::string::npos,
                          "skater setups: the host text holds the stacked rings / necklaces (and no more than the profile save lacks)");
                    check(data.has_value(), "skater setups: the profile holds the skater to save");
                    if (data) {
                        const auto with = s4.record_text(*data, host), without = s4.record_text(*data);
                        check(with && with->find("select\tAccessory_1\t") != std::string::npos && with->find("select\tAccessory_2\t") != std::string::npos &&
                                  with->find("select\tJewellery_1\t") != std::string::npos,
                              "skater setups: a setup's model is built with its stacked rings and necklaces");
                        check(without && without->find("Accessory_1") == std::string::npos, "skater setups: an older setup (no host text) builds with the first ring only");
                        const auto coloured = s4.record_text(*data, host + "colour\t13\t#112233\n");
                        check(coloured && coloured->find("colour\t13\t#112233\n") != std::string::npos, "skater setups: a setup's shop-item colours are applied too");
                        // swap it in over another record.txt (the last skater's): the readable mirror is rewritten for the swapped-in skater
                        CasSession s5;
                        ProfileSave again4;
                        again4.open(dir);
                        setup(s5, again4, dir / "swapped.txt");
                        if (s5.ensure_loaded()) {
                            check(s5.record.worn(cac::accessory).size() == 1, "skater setups: with another record.txt the skater starts with one ring");
                            check(s5.swap_in(*data, host), "skater setups: the swap is written to the profile");
                            check(s5.record.worn(cac::accessory) == saved.worn(cac::accessory) && s5.record.worn(cac::jewellery) == saved.worn(cac::jewellery),
                                  "skater setups: swapping a setup in wears its stacked items");
                            check(s5.saved_host_text() == host, "skater setups: record.txt now describes the swapped-in skater");
                            // ==== cigarette smoke ==== (2026-12-06) a setup's Smoke Off comes with it (its host text's "smoke" line) and is
                            // kept in record.txt; a setup without the line smokes
                            check(s5.swap_in(*data, host + "smoke\t0\n") && !s5.record.smoke && s5.saved_host_text().find("smoke\t0\n") != std::string::npos,
                                  "cigarette smoke: a setup's Smoke Off is swapped in and kept in record.txt");
                            check(s5.swap_in(*data, host) && s5.record.smoke && s5.saved_host_text() == host, "cigarette smoke: a setup without the line smokes");
                            ProfileSave again5;
                            again5.open(dir);
                            CasSession s6;
                            setup(s6, again5, dir / "swapped.txt");
                            check(s6.ensure_loaded() && s6.record.worn(cac::accessory) == saved.worn(cac::accessory) && s6.record.worn(cac::jewellery) == saved.worn(cac::jewellery),
                                  "skater setups: the swapped-in stacked items load back");
                            check(s6.swap_in(*data), "skater setups: an older setup swaps in");
                            check(s6.record.worn(cac::accessory).size() == 1 && s6.saved_host_text().find("extra\t") == std::string::npos,
                                  "skater setups: an older setup (no host text) wears one ring and clears the readable record's extras");
                            // ==== tattoos ==== (stacked tattoos, 2026-12-03) a setup whose upper zone wears its own tattoo (in the record)
                            // and two more (the host text): they come with it, and only while its own tattoo is the one they were worn with
                            auto inked = *data;
                            std::erase_if(inked.custom.stamps, [](const CacCustomizations::Stamp& st) { return st.key == 3; });
                            CacCustomizations::Stamp own;
                            own.path = "tattoo_test";
                            own.stamp_material = 0x00000000DEADBEEFull;
                            own.key = 3;
                            inked.custom.stamps.push_back(own);
                            const std::string inked_host = host + "stamp\t3\ttattoo_test\t00000000deadbeef\n" +
                                                           "tattoo\t1\t2\t0.5\t3\t0.3\t0.4\t00000000deadbee1\ttattoo_two\n" +
                                                           "tattoo\t1\t3\t0\t2\t0.5\t0.5\t00000000deadbee2\ttattoo_three\n";
                            const std::vector<cac::Record::Tattoo> two{{1, 2, {.5f, 3.f, .3f, .4f}, "tattoo_two", "00000000deadbee1"},
                                                                       {1, 3, {0.f, 2.f, .5f, .5f}, "tattoo_three", "00000000deadbee2"}};
                            check(s6.swap_in(inked, inked_host) && s6.record.tattoos == two && s6.record.stamp(3) && s6.record.stamp(3)->path == "tattoo_test",
                                  "skater setups: swapping a setup in wears its stacked tattoos");
                            const auto inked_saved = s6.saved_host_text();
                            check(inked_saved.find("tattoo\t1\t2\t") != std::string::npos && inked_saved.find("tattoo\t1\t3\t") != std::string::npos &&
                                      inked_saved.find("stamp\t3\ttattoo_test\t") != std::string::npos,
                                  "skater setups: the host text holds the stacked tattoos and the zone's own one");
                            ProfileSave again6;
                            again6.open(dir);
                            CasSession s7;
                            setup(s7, again6, dir / "swapped.txt");
                            check(s7.ensure_loaded() && s7.record.tattoos == two, "skater setups: the swapped-in stacked tattoos load back");
                            check(s7.swap_in(*data, inked_saved) && s7.record.tattoos.empty(),
                                  "skater setups: stacked tattoos are not worn by a skater whose own tattoo is not the one they were worn with");
                        } else check(false, "skater setups: the swap session did not load");
                    }
                } else check(false, "skater setups: the skater did not load for the setup checks");
            }
            fs::remove_all(dir, ec);
        }

        // ---- a woman with her top off (user 2026-12-03: "taking your shirt off when female puts the male arms on"): the bare torso
        // and the arms Correct gives her are a woman's, with and without an undershirt picked before
        {
            const auto dir = fs::temp_directory_path() / "skate3_topless_test";
            fs::remove_all(dir, ec);
            fs::create_directories(dir, ec);
            ProfileSave profile;
            profile.open(dir);
            CasSession s;
            // as the game opens it: the marquee items too (and Skate 2 / Skate 1's when SKATE2_DATA / SKATE1_DATA set them up)
            const ForeignCasPaths game_paths{};
            const auto with_foreign = open_cas_sources(cac_big, packs, &game_paths);
            s.sources = with_foreign;
            s.recipe_db = with_foreign->db;
            s.db_big = game / "big" / "db.big";
            s.data_dir = repo / "private/menu/cas";
            s.record_path = dir / "record.txt";
            s.profile = &profile;
            check(s.ensure_loaded(), "topless: the session loads from the game's data");
            if (s.loaded) {
                const auto& db = s.parts;
                s.new_player(false);
                const auto describe = [&](const char* what, const cac::Record& r) {
                    std::string text;
                    for (const int slot : {cac::outer_torso, cac::inner_torso, cac::arm}) {
                        const int i = r.installed[static_cast<std::size_t>(slot)];
                        text += std::string(" ") + cac::slot_name(slot) + "=";
                        if (i < 0) { text += "-"; continue; }
                        const auto& p = db.parts[static_cast<std::size_t>(i)];
                        text += db.text(p, cac::model_name) + "/" + db.text(p, cac::material_variant_name) + "(" + db.text(p, cac::gender) + ")";
                    }
                    std::printf("topless %s:%s\n", what, text.c_str());
                };
                const auto arms_female = [&](const cac::Record& r) {
                    const int a = r.installed[cac::arm];
                    return a >= 0 && db.gender(db.parts[static_cast<std::size_t>(a)]) == cac::PartDb::female;
                };
                describe("new woman", s.built());
                check(arms_female(s.built()), "topless: a new woman has a woman's arms");
                int tee = -1, jacket = -1;
                for (const int i : db.by_slot[cac::outer_torso]) {
                    const auto& p = db.parts[static_cast<std::size_t>(i)];
                    if (p.flag(cac::is_skinned) || p.flag(cac::is_used_in_game) || db.gender(p) != cac::PartDb::female) continue;
                    if (tee < 0 && db.text(p, cac::top_type) == "tshirt" && p.fields[cac::inner_cut_type_required] == cac::missing16) tee = i;
                    if (jacket < 0 && p.fields[cac::inner_cut_type_required] != cac::missing16) jacket = i;
                }
                const auto torso_female = [&](const cac::Record& r) {
                    const int t = r.installed[cac::outer_torso];
                    return t >= 0 && db.gender(db.parts[static_cast<std::size_t>(t)]) == cac::PartDb::female;
                };
                if (tee >= 0) {
                    s.record.installed[cac::outer_torso] = tee;
                    s.record = s.built();
                    describe("tee", s.record);
                    check(s.bare_torso(), "topless: the bare torso is found");
                    describe("tee off", s.built());
                    check(torso_female(s.built()), "topless: her top off, her bare torso (arms included) is a woman's");
                    describe("tee off, going into the game", s.built(true));
                    check(torso_female(s.built(true)) && s.built(true).installed[cac::arm] < 0, "topless: in the game too (the in-game twins)");
                    // the arms Correct left are a man's (as under a man's top: a Skate 2 / marquee one), then the top comes off
                    int male_arm = -1;
                    for (const int i : db.by_slot[cac::arm])
                        if (db.gender(db.parts[static_cast<std::size_t>(i)]) == cac::PartDb::male && db.parts[static_cast<std::size_t>(i)].source == CosmeticSource::skate3) { male_arm = i; break; }
                    s.record.topless = false;
                    s.record.installed[cac::outer_torso] = tee;
                    s.record.installed[cac::arm] = male_arm;
                    check(male_arm >= 0 && s.bare_torso(), "topless: the bare torso is found with a man's arms in the record");
                    describe("tee off, a man's arms before", s.built());
                    check(torso_female(s.built()), "topless: her top off after a man's arms, her bare torso is still a woman's");
                    // and a record that already holds a man's bare torso (a save made so) is corrected to hers
                    int male_bare = -1;
                    for (const int i : db.by_slot[cac::outer_torso]) {
                        const auto& p = db.parts[static_cast<std::size_t>(i)];
                        if (p.flag(cac::is_skinned) && p.source == CosmeticSource::skate3 && db.gender(p) == cac::PartDb::male) { male_bare = i; break; }
                    }
                    s.record.installed[cac::outer_torso] = male_bare;
                    s.record.topless = true;
                    describe("a man's bare torso in her record", s.built());
                    check(male_bare >= 0 && torso_female(s.built()), "topless: a man's bare torso in her record is built as hers");
                }
                if (jacket >= 0) { // an open jacket over the undershirt, then the jacket off
                    s.record.topless = false;
                    s.record.installed[cac::outer_torso] = jacket;
                    s.record = s.built();
                    describe("open jacket", s.record);
                    check(s.bare_torso(), "topless: the bare torso is found after a jacket");
                    describe("jacket off", s.built());
                    // on another game's body (the Body row): her top off
                    for (const auto body : s.body_sources()) {
                        if (body == CosmeticSource::skate3) continue;
                        auto keep = s.record;
                        s.record.topless = false;
                        s.record.installed[cac::outer_torso] = tee;
                        const bool set = s.set_body(body);
                        s.record = s.built();
                        describe((std::string(cosmetic_source_key(body)) + " body, tee").c_str(), s.record);
                        const bool bare = s.bare_torso();
                        describe((std::string(cosmetic_source_key(body)) + " body, tee off").c_str(), s.built());
                        const int t = s.built().installed[cac::outer_torso];
                        check(set && bare && t >= 0 && db.gender(db.parts[static_cast<std::size_t>(t)]) != cac::PartDb::male,
                              std::string("topless: on the ") + cosmetic_source_key(body) + " body her top off, not a man's torso");
                        s.record = keep;
                        s.set_body(CosmeticSource::skate3);
                    }
                    { // which tops a woman can wear leave a man's arms (the record's arms the remove entry used to follow)
                        std::map<std::string, int> by_source;
                        std::string sample;
                        for (const int i : db.by_slot[cac::outer_torso]) {
                            const auto& p = db.parts[static_cast<std::size_t>(i)];
                            if (p.flag(cac::is_skinned) || p.flag(cac::is_used_in_game) || db.gender(p) == cac::PartDb::male) continue;
                            auto r = s.record;
                            r.topless = false;
                            r.installed[cac::outer_torso] = i;
                            std::swap(s.record, r);
                            const auto b = s.built();
                            std::swap(s.record, r);
                            const int a = b.installed[cac::arm];
                            if (a >= 0 && db.gender(db.parts[static_cast<std::size_t>(a)]) == cac::PartDb::male) {
                                ++by_source[std::string(cosmetic_source_key(p.source))];
                                if (sample.size() < 200) sample += " " + db.text(p, cac::model_name);
                            }
                        }
                        std::string text;
                        for (const auto& [k, n] : by_source) text += " " + k + "=" + std::to_string(n);
                        std::printf("topless: tops she can wear that leave a man's arms:%s;%s\n", text.empty() ? " none" : text.c_str(), sample.c_str());
                    }
                    // (the bare torsos are whole-torso meshes with the arms: Correct gives no arms part with one, a man's or a woman's)
                    check(torso_female(s.built()) && s.built().installed[cac::arm] < 0, "topless: her jacket off, her own bare torso and arms");
                }
            }
            fs::remove_all(dir, ec);
        }
    } catch (const std::exception& e) {
        ++g_failures;
        std::printf("FAIL %s\n", e.what());
    }
    std::printf("cas_dlc: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
