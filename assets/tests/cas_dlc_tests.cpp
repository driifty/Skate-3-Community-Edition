// SPDX-License-Identifier: GPL-3.0-only
// ==== Create-A-Skater / DLC ==== the part data with the DLC packs (cas_sources.hpp) and the PORT POLICY code-gated unlocks
// (cas_unlock_policy.hpp), checked against the owned game data:
// - the cas_db TU3 picks: base only -> _000, with the packs -> the newest (_015 with Skate.Create); DlcID ownership (sub_825806C8);
// - PartDb built from the base cas_db equals tools/cas/cas_export.py's private/menu/cas/parts.txt row for row (when present);
// - every DLC part of an installed pack reads: its model RX2 (read_cas_part_geometry) and every texture (decode_cas_texture), its
//   thumbnail is in fedynamic.big or a pack; the recipe of a record wearing DLC parts builds with the DLC database only;
// - the DLC .unlock grants, the policy's unlocks and the parts they gate (Dr Pepper Cans, Window Shades, Robot ...).
// Usage: skate3_cas_dlc_tests <game data dir (big/, content/)> <DLC root (Xenia packs)> <repo dir>. Missing data skips (0).
#include "skate3/assets/cas_sources.hpp"
#include "skate3/assets/cas_unlock_policy.hpp"
#include "skate3/assets/create_skater.hpp"
#include "skate3/assets/native_unlock_save.hpp"
#include "skate3/assets/save_cac_recipe.hpp"
#include <cstdio>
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

        // ---- every DLC part of an installed pack reads
        std::map<std::string, std::array<std::size_t, 4>> per_dlc; // id -> {parts, owned, listable, listable with thumbnail}
        std::set<std::uint64_t> models_read, textures_read;
        std::size_t geometry_fail = 0, texture_fail = 0;
        const BigArchive fe(game / "big" / "fedynamic.big");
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
    } catch (const std::exception& e) {
        ++g_failures;
        std::printf("FAIL %s\n", e.what());
    }
    std::printf("cas_dlc: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
