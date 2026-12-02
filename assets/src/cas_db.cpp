// SPDX-License-Identifier: GPL-3.0-only
// ==== Create-A-Skater ==== the cas_db recipe (data/content/recipe/createacharacter/cas_db_*.xml in createacharacter.big):
// which RX2 holds each part model's LOD 0 and which textures each material variant binds. Scanned the way
// tools/cas/cas_export.py scans it (the file is machine written: one element per tag, double-quoted attributes).
#include "skate3/assets/cas_parts.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace skate3::assets {
namespace {

// The value of attribute `name` inside the tag text `tag` ("<lod idx=\"0\" arenaid=\"0x..\">"), empty when absent.
std::string_view attribute(std::string_view tag, std::string_view name) {
    for (std::size_t at = tag.find(name); at != std::string_view::npos; at = tag.find(name, at + 1)) {
        if (at == 0 || tag[at - 1] != ' ') continue;
        const auto eq = at + name.size();
        if (eq + 1 >= tag.size() || tag[eq] != '=' || tag[eq + 1] != '"') continue;
        const auto end = tag.find('"', eq + 2);
        if (end == std::string_view::npos) return {};
        return tag.substr(eq + 2, end - eq - 2);
    }
    return {};
}
std::uint64_t hex_id(std::string_view v) {
    if (v.starts_with("0x") || v.starts_with("0X")) v.remove_prefix(2);
    if (v.empty() || v.size() > 16) throw std::runtime_error("cas_db: bad id");
    std::uint64_t out = 0;
    for (const char c : v) {
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) throw std::runtime_error("cas_db: bad id");
        out = out << 4 | static_cast<std::uint64_t>(d);
    }
    return out;
}
// The opening tags named `name` between `from` and `to` (positions of their '<').
template <class F> void each_tag(std::string_view xml, std::string_view name, std::size_t from, std::size_t to, F&& f) {
    const std::string open = "<" + std::string(name);
    for (std::size_t at = xml.find(open, from); at != std::string_view::npos && at < to; at = xml.find(open, at + 1)) {
        const char next = at + open.size() < xml.size() ? xml[at + open.size()] : '\0';
        if (next != ' ' && next != '>' && next != '/') continue;
        const auto close = xml.find('>', at);
        if (close == std::string_view::npos) break;
        f(at, xml.substr(at, close - at + 1));
    }
}
std::size_t end_of(std::string_view xml, std::string_view name, std::size_t at) {
    const auto end = xml.find("</" + std::string(name) + ">", at);
    return end == std::string_view::npos ? xml.size() : end;
}
// The <ud n="cas"> block of the element at `at` (before `end`): <cas.Name value="..." /> -> Name.
void read_attributes(std::string_view xml, std::size_t at, std::size_t end, std::unordered_map<std::string, std::string>& out) {
    const auto ud = xml.find("<ud", at);
    if (ud == std::string_view::npos || ud >= end) return;
    const auto ud_end = std::min(end_of(xml, "ud", ud), end);
    for (auto tag = xml.find("<cas.", ud); tag != std::string_view::npos && tag < ud_end; tag = xml.find("<cas.", tag + 1)) {
        const auto close = xml.find('>', tag);
        if (close == std::string_view::npos) break;
        const auto text = xml.substr(tag, close - tag + 1);
        const auto name_end = text.find_first_of(" />");
        out.emplace(std::string(text.substr(5, name_end - 5)), std::string(attribute(text, "value")));
    }
    // ==== foreign cosmetics ==== Skate 1's <FE.Name value="..."/> (kept with the "FE." prefix)
    for (auto tag = xml.find("<FE.", ud); tag != std::string_view::npos && tag < ud_end; tag = xml.find("<FE.", tag + 1)) {
        const auto close = xml.find('>', tag);
        if (close == std::string_view::npos) break;
        const auto text = xml.substr(tag, close - tag + 1);
        const auto name_end = text.find_first_of(" />");
        out.emplace(std::string(text.substr(1, name_end - 1)), std::string(attribute(text, "value")));
    }
}

} // namespace

CasDb parse_cas_db(std::string_view xml) {
    CasDb db;
    each_tag(xml, "mat", 0, xml.size(), [&](std::size_t at, std::string_view tag) {
        const auto id = attribute(tag, "id");
        if (id.empty()) return;
        auto& m = db.materials[hex_id(id)];
        m.shader = std::string(attribute(tag, "type"));
        const auto mat_end = end_of(xml, "mat", at);
        each_tag(xml, "sp", at, mat_end, [&](std::size_t, std::string_view sp) {
            const auto texture = attribute(sp, "id");
            if (!texture.empty()) m.textures.emplace_back(std::string(attribute(sp, "chn")), hex_id(texture));
        });
        read_attributes(xml, at, mat_end, m.attributes);
    });
    each_tag(xml, "comp", 0, xml.size(), [&](std::size_t at, std::string_view tag) {
        const std::string slot(attribute(tag, "n"));
        each_tag(xml, "mod", at, end_of(xml, "comp", at), [&](std::size_t mod_at, std::string_view mod) {
            const auto id = attribute(mod, "id");
            if (id.empty()) return;
            CasDbModel model{slot, hex_id(id), 0, {}, std::string(attribute(mod, "n")), {}, {}};
            const auto mod_end = end_of(xml, "mod", mod_at);
            read_attributes(xml, mod_at, std::min(xml.find("<lod", mod_at), mod_end), model.attributes);
            each_tag(xml, "lod", mod_at, mod_end, [&](std::size_t lod_at, std::string_view lod) {
                auto& l = model.lods.emplace_back();
                l.index = std::atoi(std::string(attribute(lod, "idx")).c_str());
                l.id = hex_id(attribute(lod, "id"));
                l.arena = hex_id(attribute(lod, "arenaid"));
                const auto lod_end = end_of(xml, "lod", lod_at);
                each_tag(xml, "matinst", lod_at, lod_end, [&](std::size_t inst_at, std::string_view) {
                    auto& inst = l.instances.emplace_back();
                    each_tag(xml, "matvar", inst_at, end_of(xml, "matinst", inst_at), [&](std::size_t, std::string_view var) {
                        const auto v = attribute(var, "id");
                        if (!v.empty()) inst.emplace_back(hex_id(v), std::string(attribute(var, "n")));
                    });
                });
            });
            const auto lod0 = std::find_if(model.lods.begin(), model.lods.end(), [](const CasDbModel::Lod& l) { return l.index == 0; });
            if (lod0 == model.lods.end()) return;
            model.lod0_arena = lod0->arena;
            for (const auto& inst : lod0->instances) {
                auto& loop = model.material_loops.emplace_back();
                for (const auto& v : inst) loop.push_back(v.first);
            }
            if (!db.models.contains(model.asset_id)) db.model_order.push_back(model.asset_id);
            db.models.insert_or_assign(model.asset_id, std::move(model));
        });
    });
    if (db.models.empty() || db.materials.empty()) throw std::runtime_error("cas_db: no models / materials");
    return db;
}

std::string cas_model_path(const CasDbModel& m) {
    char id[24];
    std::snprintf(id, sizeof id, "0x%016llx", static_cast<unsigned long long>(m.lod0_arena));
    // ==== marquee items ==== a path_dir that starts "data/" is the whole folder (a part of marquee.big: data/content/marquee/model/...)
    if (m.path_dir.starts_with("data/")) return m.path_dir + "/" + id + ".rx2";
    return "data/content/createacharacter/model/" + (m.path_dir.empty() ? "cas_db/" + m.slot : m.path_dir) + "/" + id + ".rx2";
}
std::string cas_texture_path(std::uint64_t texture) {
    char id[24];
    std::snprintf(id, sizeof id, "0x%016llx", static_cast<unsigned long long>(texture));
    return std::string("data/content/createacharacter/texture/") + id + ".rx2";
}

} // namespace skate3::assets
