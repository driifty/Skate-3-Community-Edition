#pragma once
// ==== Create-A-Skater ==== the set's skater assembled from the game's own part data (assets/cas_parts.hpp) and swapped in place
// (DebugViewer::replace_character), as TU3 builds the CAS character from its components: part models (RX2) and material
// textures read from data/content/createacharacter.big, native banks built per part, morphs applied to the live positions.
// Parts, textures and banks are cached for the session; a build runs on a worker thread; a morph-only change (same parts)
// gives new positions at once (DebugViewer::set_character_positions). Replaces tools/cas/cas_build.py for the set.
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/cas_parts.hpp"
#include "skate3/assets/cas_sources.hpp"
#include "skate3/assets/local_cas_graphics.hpp"
#include "skate3/assets/custom_cosmetics.hpp"
#include "skate3/assets/ropa.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <future>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace skate3::viewer::host {

class CasLiveSkater {
public:
    // CasSession::profile_text: the parts (after CASAssembler::Correct), morphs, tints and stamps.
    struct Request {
        struct Part { std::string slot; std::uint64_t asset = 0, material = 0; };
        struct Stamp {
            std::uint64_t material = 0;
            std::array<float, 4> placement{};
            int zone = 0;
            std::string local_png, file_revision;
        };
        std::vector<Part> parts;                                            // CasSession slot order
        assets::CasMorphValues morphs;
        std::map<std::string, std::array<std::array<float, 3>, 2>> tints;  // by slot
        std::map<std::string, bool> whole;                                  // by slot: the tint multiplies the whole item (HOST)
        std::map<std::string, Stamp> stamps;                                // by slot
        bool male = true;
        std::uint64_t revision = 0; // CasSession::revision it was made from (the host's shown_revision once displayed)
        std::string key; // everything but the morphs: equal keys = same parts, materials, tints and stamps
        std::string shape_key; // ==== hex colours ==== everything but the morphs and tints (equal: a recolour only, retinted())
    };
    static Request parse(std::string_view profile) {
        Request r;
        std::istringstream in{std::string(profile)};
        std::ostringstream key, shape;
        const auto hex = [](const std::string& s) { return static_cast<std::uint64_t>(std::stoull(s, nullptr, 16)); };
        for (std::string line; std::getline(in, line);) {
            std::vector<std::string> f;
            std::istringstream cells(line);
            for (std::string c; std::getline(cells, c, '\t');) f.push_back(c);
            if (f.empty()) continue;
            if (f[0] == "select" && f.size() >= 4) { r.parts.push_back({f[1], hex(f[2]), hex(f[3])}); key << line << '\n'; shape << line << '\n'; }
            else if (f[0] == "scalar" && f.size() >= 3 && f[1].starts_with("morphs.")) {
                const auto name = f[1].substr(7);
                const float v = std::stof(f[2]);
                r.morphs.targets[name] = v;
                if (name == "fat") r.morphs.fat = v;
                if (name == "thin") r.morphs.thin = v;
            } else if (f[0] == "tint" && f.size() >= 4) {
                auto& t = r.tints[f[1]];
                for (int k = 0; k < 2; ++k) sscanf_s(f[2 + k].c_str(), "%f,%f,%f", &t[k][0], &t[k][1], &t[k][2]);
                if (f.size() >= 5 && f[4] == "whole") r.whole[f[1]] = true; // ==== hex colours ==== (CasSession's profile text)
                key << line << '\n';
            } else if ((f[0] == "stamp" && f.size() >= 8) || (f[0] == "stamp_png" && f.size() >= 10)) {
                auto& stamp = r.stamps[f[1]];
                stamp = {hex(f[2]), {std::stof(f[3]), std::stof(f[4]), std::stof(f[5]), std::stof(f[6])}, std::stoi(f[7]), {}, {}};
                if (f[0] == "stamp_png") { stamp.local_png = f[8]; stamp.file_revision = f[9]; }
                key << line << '\n'; shape << line << '\n';
            } else if (f[0] == "male" && f.size() >= 2) { r.male = f[1] != "0"; key << line << '\n'; shape << line << '\n'; }
        }
        r.key = key.str();
        r.shape_key = shape.str();
        return r;
    }
    struct Built { assets::SkaterModel model; std::vector<assets::MaterialMap> maps; std::string key; std::uint64_t revision = 0; };

    // createacharacter: the game's data/content/createacharacter.big; game_data: a data folder holding big/db.big and
    // big/shaders_final.big (the bank inputs); repo_private: the checkout's private/.
    // ==== DLC ==== the parts come from the process-wide assets::cas_sources() (that big plus the installed DLC packs, the
    // newest cas_db TU3 picks: cas_sources.hpp), the same database Edit Skater's part list is built from.
    bool open(const std::filesystem::path& createacharacter, const std::filesystem::path& game_data, const std::filesystem::path& repo_private) {
        assets::set_cas_createacharacter(createacharacter);
        return open(assets::cas_sources(), game_data, repo_private);
    }
    bool open(std::shared_ptr<const assets::CasSources> sources, const std::filesystem::path& game_data, const std::filesystem::path& repo_private) {
        try {
            if (!sources || !sources->db) throw std::runtime_error("no cas_db recipe (createacharacter.big not found or unreadable)");
            sources_ = std::move(sources);
            db_ = sources_->db;
            banks_ = assets::load_cas_bank_context(game_data, repo_private);
            std::cout << "CAS_PARTS " << db_->models.size() << " models, " << db_->materials.size() << " materials from "
                      << sources_->archives.front()->path().string() << " + " << sources_->archives.size() - 1 << " DLC packs\n";
            return true;
        } catch (const std::exception& e) {
            std::cout << "CAS_PARTS unavailable: " << e.what() << '\n';
            sources_.reset(); db_.reset(); banks_.reset();
            return false;
        }
    }
    bool ready() const { return db_ && banks_; }
    const assets::CasBankContext* banks() const { return banks_.get(); } // ==== Free Play characters ==== marquee_skater.hpp builds pros with them
    bool busy() const { return job_.valid(); }
    std::shared_ptr<const assets::CasDb> db() const { return db_; } // ==== saves ==== Edit Skater's recipe rebuild (CasSession::recipe_db)

    // A whole build on the worker thread (parts read once, then cached). The latest request wins: one still waiting is replaced.
    void submit(Request r) {
        if (!ready()) return;
        if (job_.valid()) { pending_ = std::move(r); return; }
        start(std::move(r));
    }
    std::optional<Built> take() {
        if (!job_.valid() || job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return std::nullopt;
        std::optional<Built> out;
        try { out = job_.get(); } catch (const std::exception& e) { std::cout << "CAS build failed: " << e.what() << '\n'; }
        if (pending_) { auto next = std::move(*pending_); pending_.reset(); start(std::move(next)); }
        return out;
    }
    // The shown skater's positions for new morph values; nothing when `r` changes more than the morphs.
    std::optional<std::vector<std::array<float, 3>>> morphed(const Request& r) {
        std::lock_guard lock(shown_mutex_);
        if (!shown_ || shown_key_ != r.key) return std::nullopt;
        std::vector<const assets::CasPartGeometry*> parts;
        for (const auto& p : shown_parts_) parts.push_back(p.get());
        assets::apply_cas_morphs(*shown_, parts, r.morphs);
        if (shown_request_) shown_request_->morphs = r.morphs; // retinted() compares against the shape on show
        std::vector<std::array<float, 3>> out(shown_->vertices.size());
        for (std::size_t i = 0; i < out.size(); ++i) out[i] = {shown_->vertices[i].position[0], shown_->vertices[i].position[1], shown_->vertices[i].position[2]};
        return out;
    }
    // ==== hex colours ==== (HOST, user 2026-11-28: "why is i lagging so much when applying the color ... just multiply it like the
    // customizable clothes") A recolour of the shown skater: `r` has its parts, stamps and gender and only other tints. The words of
    // the bank (or a PBR item's strip) each part whose tint changed takes (cas_part_tint_words: i_modulateColor1 / 2, the whole-item
    // tint), for DebugViewer::patch_character_maps; the shown state is then `r`'s. Nothing when `r` changes more than tints or a
    // build is under way (it would land with the old tints): the caller rebuilds instead.
    std::optional<std::vector<assets::MaterialMapPatch>> retinted(const Request& r) {
        if (!ready() || busy()) return std::nullopt;
        std::lock_guard lock(shown_mutex_);
        if (!shown_ || !shown_request_ || shown_request_->shape_key != r.shape_key) return std::nullopt;
        const auto& was = shown_request_->morphs; // a morph with it: the rebuild (the caller does not move the shape)
        if (was.fat != r.morphs.fat || was.thin != r.morphs.thin || was.targets != r.morphs.targets) return std::nullopt;
        std::vector<assets::MaterialMapPatch> out;
        for (const auto& p : r.parts) {
            const auto tint = tint_of(r, p.slot);
            const bool whole = tint && r.whole.contains(p.slot);
            if (tint == tint_of(*shown_request_, p.slot) && whole == (tint && shown_request_->whole.contains(p.slot))) continue;
            Geometry g;
            try { g = geometry(p); } catch (const std::exception&) { return std::nullopt; }
            auto patch = tint_patch(p, *g, tint, whole);
            if (!patch) return std::nullopt;
            out.push_back(std::move(*patch));
        }
        shown_request_->tints = r.tints;
        shown_request_->whole = r.whole;
        shown_request_->key = shown_key_ = r.key;
        return out;
    }
    // ==== online ==== another player's created skater (their profile text off the wire, tools/deck_viewer/online_looks.hpp):
    // the same build on the caller's thread, kept in memory. A part this game cannot read (a DLC pack that is not installed,
    // an id of another build) is left out instead of failing the skater, nothing is remembered for morphed(), and no cloth
    // is set up (extra actors are skinned rigidly). Throws when no part at all could be built.
    Built build_for_puppet(const Request& r) {
        if (!ready()) throw std::runtime_error("no Create-A-Skater data");
        return build(r, nullptr, true);
    }
    // The finished skater for outside the set (Finish): the request built synchronously and written as <out> + .native.s3matx
    // (an empty .materials.s3matx beside it, so the shared default-part maps never land on other parts).
    bool save(const Request& r, const std::filesystem::path& out) {
        if (!ready()) return false;
        try {
            auto built = build(r, nullptr);
            assets::save_skater_model(built.model, out);
            assets::ropa::save_cloth_sidecar(built.model, out); // ==== cloth / hair ==== its ROPA parts (ropa.hpp)
            const auto base = (out.parent_path() / out.stem()).string();
            assets::save_material_maps(built.maps, base + ".native.s3matx");
            assets::save_material_maps({}, base + ".materials.s3matx");
            // ==== Custom Cosmetics ==== what its pack items were built from (custom_cosmetics_build_current: the caches rebuild on a change)
            std::vector<std::uint64_t> materials;
            for (const auto& p : r.parts) materials.push_back(p.material);
            assets::save_custom_cosmetics_build_stamp(out, materials);
            return true;
        } catch (const std::exception& e) { std::cout << "CAS save failed: " << e.what() << '\n'; return false; }
    }

    // ==== retail direct ==== the request's board parts (SkateBoard / SkateTruck / SkateWheel, slot-name order) and each one's base
    // colour, for marquee_skater.hpp marquee_board_model: the default skater's board is the stock board (tools/retail_board_export.py
    // took the same three parts of SavedRecipeFallbackMale). Throws when a part cannot be read or there is none.
    struct BoardParts { std::vector<assets::CasPartGeometry> parts; std::vector<std::pair<std::string, assets::SkateTexture>> albedo; };
    BoardParts board_parts(const Request& r) {
        if (!ready()) throw std::runtime_error("no Create-A-Skater data");
        auto order = r.parts;
        std::sort(order.begin(), order.end(), [](const Request::Part& a, const Request::Part& b) { return a.slot < b.slot; });
        BoardParts out;
        for (const auto& p : order) {
            if (!board_slot(p.slot)) continue;
            const auto g = geometry(p);
            out.parts.push_back(*g);
            try {
                out.albedo.emplace_back("Retail_" + p.slot, material(r, p, *g)->albedo);
                std::vector<assets::MaterialMap> none;
                apply_tint(r, p, *g, none, 0, &out.albedo.back().second);
            }
            catch (const std::exception& e) { std::cout << "CAS material " << p.slot << ": " << e.what() << '\n'; }
        }
        if (out.parts.empty()) throw std::runtime_error("the skater has no board parts");
        return out;
    }

private:
    using Geometry = std::shared_ptr<const assets::CasPartGeometry>;
    static bool board_slot(std::string_view s) { return s == "SkateBoard" || s == "SkateTruck" || s == "SkateWheel"; }

    void start(Request r) { job_ = std::async(std::launch::async, [this, r = std::move(r)] { return build(r, &r); }); }

    std::vector<std::uint8_t> read(const std::string& path) {
        auto bytes = sources_->read(path); // the base big first, then the DLC packs (dlcbig:)
        if (!bytes) throw std::runtime_error("neither createacharacter.big nor a DLC pack has " + path);
        return std::move(*bytes);
    }
    Geometry geometry(const Request::Part& p) {
        {
            std::lock_guard lock(cache_mutex_);
            if (const auto it = geometry_.find(geometry_key(p)); it != geometry_.end()) return it->second;
        }
        const auto model = db_->models.find(p.asset);
        if (model == db_->models.end()) throw std::runtime_error("cas_db has no model " + std::to_string(p.asset));
        const auto bytes = read(assets::cas_model_path(model->second));
        auto g = std::make_shared<assets::CasPartGeometry>(assets::read_cas_part_geometry(bytes, p.slot));
        static const bool trace = [] { char* e = nullptr; std::size_t n = 0; const bool on = _dupenv_s(&e, &n, "SKATE3_CAS_TRACE") == 0 && e; std::free(e); return on; }();
        if (trace) { // diagnostic (SKATE3_CAS_TRACE=1): what a part's model and material hold
            std::ostringstream o;
            o << "CAS_TRACE " << p.slot << " model " << std::hex << p.asset << " material " << p.material << std::dec << " variant "
              << g->shader_variant << " matinst " << model->second.material_loops.size() << " character strings:";
            const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
            for (auto at = text.find("character."); at != std::string_view::npos; at = text.find("character.", at + 1)) {
                auto end = at + 10;
                while (end < text.size() && ((text[end] >= 'a' && text[end] <= 'z') || (text[end] >= '0' && text[end] <= '9') || text[end] == '_')) ++end;
                o << ' ' << text.substr(at + 10, end - at - 10) << '@' << at;
            }
            for (std::size_t k = 0; k < model->second.material_loops.size(); ++k) {
                o << " | matinst " << k << ':';
                for (const auto id : model->second.material_loops[k]) {
                    o << ' ' << std::hex << id << std::dec;
                    if (const auto m = db_->materials.find(id); m != db_->materials.end()) {
                        o << '(' << m->second.shader;
                        for (const auto& [channel, tid] : m->second.textures) o << ' ' << channel;
                        o << ')';
                    }
                }
            }
            std::cout << o.str() << '\n';
        }
        std::lock_guard lock(cache_mutex_);
        return geometry_.emplace(geometry_key(p), std::move(g)).first->second;
    }
    const assets::SkateTexture& texture(std::uint64_t id, const std::string& name) {
        {
            std::lock_guard lock(cache_mutex_);
            if (const auto it = textures_.find(id); it != textures_.end()) return *it->second;
        }
        std::shared_ptr<assets::SkateTexture> t;
        if (assets::is_custom_cosmetic_texture(id)) { // ==== Custom Cosmetics ==== (HOST) a pack item's image (custom_cosmetics.hpp)
            auto image = assets::load_custom_cosmetic_texture(id);
            if (!image) throw std::runtime_error("the custom cosmetic image for texture " + std::to_string(id) + " cannot be read");
            // the game's shading reads the diffuse alpha as gloss: the retail variant's (copy_custom_cosmetic_gloss), not the image's
            if (const auto* item = assets::custom_cosmetic_by_texture(id))
                if (const auto base = db_->materials.find(item->base_material); base != db_->materials.end())
                    for (const auto& [channel, retail] : base->second.textures)
                        if (channel == "diffuse" && !assets::is_custom_cosmetic_texture(retail)) {
                            assets::copy_custom_cosmetic_gloss(*image, texture(retail, name));
                            break;
                        }
            image->name = name;
            std::cout << "CUSTOM_COSMETICS " << name << ": " << image->width << " x " << image->height << '\n';
            t = std::make_shared<assets::SkateTexture>(std::move(*image));
        } else t = std::make_shared<assets::SkateTexture>(assets::decode_cas_texture(read(assets::cas_texture_path(id)), name));
        std::lock_guard lock(cache_mutex_);
        return *textures_.emplace(id, std::move(t)).first->second;
    }
    using Tint = std::optional<std::array<std::array<float, 3>, 2>>;
    static Tint tint_of(const Request& r, const std::string& slot) {
        const auto t = r.tints.find(slot);
        return t == r.tints.end() ? Tint{} : Tint{t->second};
    }
    // ==== hex colours ==== (HOST) the words a part's tint sets: a PBR pack item's strip word 5, else its bank's (cas_part_tint_words).
    // Nothing when the part's program is unknown.
    std::optional<assets::MaterialMapPatch> tint_patch(const Request::Part& p, const assets::CasPartGeometry& g, const Tint& tint, bool whole) const {
        const auto name = "Retail_" + p.slot;
        if (const auto* item = assets::custom_cosmetic_by_material(p.material); item && item->pbr)
            return assets::MaterialMapPatch{name, 11, {{assets::pbr_strip_tint_word, tint ? assets::host_tint_word((*tint)[0]) : 0u}}};
        auto words = assets::cas_part_tint_words(g.shader_variant, tint, whole, *banks_);
        if (words.empty()) return std::nullopt;
        return assets::MaterialMapPatch{name, 4, std::move(words)};
    }
    // The part's tint on a build's copies of its maps (from maps[first]) and its approximate base colour: the cached material is
    // untinted, so a new colour costs no material build (and no copy of the item's images per colour).
    void apply_tint(const Request& r, const Request::Part& p, const assets::CasPartGeometry& g, std::vector<assets::MaterialMap>& maps,
                    std::size_t first, assets::SkateTexture* albedo) const {
        const auto tint = tint_of(r, p.slot);
        if (!tint) return;
        if (const auto patch = tint_patch(p, g, tint, r.whole.contains(p.slot)))
            for (std::size_t i = first; i < maps.size(); ++i)
                if (maps[i].kind == patch->kind && maps[i].material == patch->material) assets::patch_material_map_words(maps[i].texture, patch->words);
        if (albedo && albedo->width) assets::tint_cas_albedo(*albedo, (*tint)[0]);
    }
    std::shared_ptr<const assets::CasPartMaterial> material(const Request& r, const Request::Part& p, const assets::CasPartGeometry& g) {
        // untinted (apply_tint gives a build its part's colour)
        std::ostringstream key;
        key << p.slot << ' ' << p.material << ' ' << g.shader_variant;
        const auto stamp = r.stamps.find(p.slot);
        if (stamp != r.stamps.end()) {
            const auto& s = stamp->second;
            key << " s" << s.material << ' ' << s.zone;
            for (const float v : s.placement) key << ' ' << v;
            if (!s.local_png.empty()) key << '\t' << s.local_png << '\t' << s.file_revision;
        }
        {
            std::lock_guard lock(cache_mutex_);
            if (const auto it = materials_.find(key.str()); it != materials_.end()) return it->second;
        }
        // ==== Custom Cosmetics PBR ==== (HOST) a pack item with its own maps: the host PBR material (map.frag's PBR branch), not a
        // translated TU3 program
        // ==== hex colours ==== (HOST) a pack item's colour multiplies its whole image on the GPU (the strip's / bank's whole-item
        // tint word, apply_tint), the program's colour mask white: the item's own colours until a colour is picked for it
        // (CasSession's profile text gives it no zone default)
        const auto* custom = assets::custom_cosmetic_by_material(p.material);
        if (custom && custom->pbr) {
            auto built = std::make_shared<const assets::CasPartMaterial>(assets::build_custom_cosmetic_pbr_material(*custom, p.slot));
            std::lock_guard lock(cache_mutex_);
            return materials_.emplace(key.str(), std::move(built)).first->second;
        }
        const auto m = db_->materials.find(p.material);
        if (m == db_->materials.end()) throw std::runtime_error("cas_db has no material " + std::to_string(p.material));
        assets::CasPartMaterialInput in;
        in.slot = p.slot;
        in.shader_variant = g.shader_variant;
        for (const auto& [channel, id] : m->second.textures) in.textures.emplace_back(channel, texture(id, "Retail_" + p.slot + "_" + channel));
        if (stamp != r.stamps.end() && !stamp->second.local_png.empty()) {
            const auto& s = stamp->second;
            if (auto texture = assets::load_local_cas_graphic(s.local_png)) {
                in.stamp = assets::CasStamp{std::move(*texture), s.placement, s.zone, true};
                std::cout << "CAS_GRAPHIC " << p.slot << " loaded " << s.local_png << '\n';
            } else std::cout << "CAS_GRAPHIC " << p.slot << " unavailable: " << s.local_png << '\n';
        } else if (stamp != r.stamps.end()) {
            const auto sm = db_->materials.find(stamp->second.material);
            if (sm != db_->materials.end())
                for (const auto& [channel, id] : sm->second.textures)
                    if (channel == "decal") { in.stamp = assets::CasStamp{texture(id, "stamp"), stamp->second.placement, stamp->second.zone}; break; }
        }
        auto built = std::make_shared<const assets::CasPartMaterial>(assets::build_cas_part_material(in, *banks_));
        std::lock_guard lock(cache_mutex_);
        return materials_.emplace(key.str(), std::move(built)).first->second;
    }
    // remember: the shown skater for morphed() (only for the set's builds)
    Built build(const Request& r, const Request* remember, bool puppet = false) {
        const auto began = std::chrono::steady_clock::now();
        std::vector<Geometry> parts;
        std::vector<const assets::CasPartGeometry*> raw;
        std::vector<assets::MaterialMap> maps;
        std::vector<std::pair<std::string, assets::SkateTexture>> albedo;
        std::vector<std::string> masked; // Retail_<slot> whose material binds an alpha map: MASK at 0.5 (glb_to_skater alphaMode)
        std::vector<std::uint8_t> ropa;  // ==== cloth / hair ==== per raw part: its material is a *_ropa effect (TU3 InitCloth)
        auto order = r.parts; // the old pipeline emitted the parts in slot-name order (its joint table follows it)
        std::sort(order.begin(), order.end(), [](const Request::Part& a, const Request::Part& b) { return a.slot < b.slot; });
        for (const auto& p : order) {
            if (board_slot(p.slot)) { // not part of the skinned skater (glb_to_skater skips Retail_Skate*), but the board draws with
                // these banks outside the set (the saved .native.s3matx carries them, as part_profiles did)
                if (puppet) continue; // ==== online ==== a puppet rides the shared board
                try {
                    const auto g = geometry(p);
                    const auto m = material(r, p, *g);
                    const auto first = maps.size();
                    maps.insert(maps.end(), m->maps.begin(), m->maps.end());
                    apply_tint(r, p, *g, maps, first, nullptr);
                } catch (const std::exception& e) { std::cout << "CAS material " << p.slot << ": " << e.what() << '\n'; }
                continue;
            }
            if (const auto m = db_->materials.find(p.material); m != db_->materials.end())
                for (const auto& [channel, id] : m->second.textures)
                    if (channel == "alpha") { masked.push_back("Retail_" + p.slot); break; }
            Geometry g;
            try { g = geometry(p); }
            catch (const std::exception& e) {
                if (!puppet) throw;
                std::cout << "CAS part " << p.slot << " left out of a puppet: " << e.what() << '\n';
                continue;
            }
            try {
                const auto m = material(r, p, *g);
                const auto first = maps.size();
                maps.insert(maps.end(), m->maps.begin(), m->maps.end());
                apply_tint(r, p, *g, maps, first, nullptr);
                // ==== Custom Cosmetics PBR ==== its maps carry the base colour (kind 12: attach_material_maps sets it), and its own
                // alpha decides the cutout: a pixel under half opacity is cut, as for a retail alpha map
                if (std::any_of(m->maps.begin(), m->maps.end(), [](const assets::MaterialMap& x) { return x.kind == 11; })) {
                    const auto name = "Retail_" + p.slot;
                    std::erase(masked, name);
                    for (std::size_t i = 3; i < m->albedo.rgba.size(); i += 4)
                        if (m->albedo.rgba[i] < 128) { masked.push_back(name); break; }
                } else {
                    albedo.emplace_back("Retail_" + p.slot, m->albedo);
                    apply_tint(r, p, *g, maps, maps.size(), &albedo.back().second);
                }
            } catch (const std::exception& e) { std::cout << "CAS material " << p.slot << ": " << e.what() << " (approximate shading)\n"; }
            const auto cm = db_->materials.find(p.material);
            // ==== undershirt ==== (HOST) the inner torso is never cloth (TU3's own is a plain cloth material): a T-shirt's picture
            // on it keeps it a rigid layer under the top, whatever that T-shirt's material is
            ropa.push_back(p.slot != "InnerTorso" && cm != db_->materials.end() && cm->second.shader.size() > 5 && cm->second.shader.ends_with("_ropa"));
            raw.push_back(g.get());
            parts.push_back(std::move(g));
        }
        if (puppet && raw.empty()) throw std::runtime_error("none of its parts could be read");
        if (puppet) std::fill(ropa.begin(), ropa.end(), std::uint8_t{0});
        Built out{assets::compose_cas_skater(raw, r.morphs, {}, ropa), std::move(maps), r.key, r.revision};
        for (auto& m : out.model.materials)
            if (std::find(masked.begin(), masked.end(), m.name) != masked.end()) { m.alpha_mode = 1; m.alpha_cutoff = .5f; }
        for (auto& [name, texture] : albedo) // the approximate path's base colour (the native path reads the banks)
            for (auto& m : out.model.materials)
                if (m.name == name && texture.width) { out.model.textures.push_back(texture); m.albedo = static_cast<std::uint32_t>(out.model.textures.size()); }
        if (remember) {
            std::lock_guard lock(shown_mutex_);
            shown_ = out.model; shown_->textures.clear();
            shown_parts_ = std::move(parts);
            shown_key_ = r.key;
            shown_request_ = r; // ==== hex colours ==== what retinted() recolours from
        }
        std::cout << "CAS_PARTS built " << raw.size() << " parts in "
                  << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count() << " ms\n";
        return out;
    }

    std::shared_ptr<const assets::CasSources> sources_;
    std::shared_ptr<const assets::CasDb> db_;
    assets::CasBankContextPtr banks_;
    std::mutex cache_mutex_;
    // ==== multi-select ==== (HOST) a ring worn as the slot's second is the same model under another part name ("Accessory_1"): the
    // part's material is named after its slot, so a geometry is kept per model and slot
    static std::string geometry_key(const Request::Part& p) { return std::to_string(p.asset) + ' ' + p.slot; }
    std::map<std::string, Geometry> geometry_;
    std::map<std::uint64_t, std::shared_ptr<const assets::SkateTexture>> textures_;
    std::map<std::string, std::shared_ptr<const assets::CasPartMaterial>> materials_;
    std::future<Built> job_;
    std::optional<Request> pending_;
    std::mutex shown_mutex_;
    std::optional<assets::SkaterModel> shown_;
    std::vector<Geometry> shown_parts_;
    std::string shown_key_;
    std::optional<Request> shown_request_;
};

} // namespace skate3::viewer::host
