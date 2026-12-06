#pragma once
// ==== online ==== custom items between players: this game's half (research/ONLINE.md "Custom items between players"; the wire and the
// container: online/ce_items.hpp; the server: the Rust port's docs/online/ce-items.md). DESIGN, this port's own (user 2026-12-04: "allows
// the custom cosmetics to load between clients including streaming meshes and textures if the client doesnt have it ... make sure the
// streaming of custom items are safe").
//
// Sending: the pack items this game's skater wears (its profile text's select lines name them by id) go as S3CI containers made from
// the pack's own files: its images decoded and block-compressed (BC1, or BC3 with alpha; at most 1024 a side, the maps 512), its meshes
// as read_custom_cosmetic_mesh reads them. Only this game's installed packs are sent (a received item is never passed on).
// Receiving: a container that passed decode_item (every count, range and index checked) is written out as a pack of one item, from the
// checked values only: PNGs this game encodes from the decoded blocks, a glTF binary this game writes from the checked arrays, an
// info.json of checked strings. The pack's own reader and builder then take it as they take an installed pack (assets/custom_cosmetics:
// apply_streamed_custom_cosmetics), so no decoder of this game ever reads a byte a stranger chose the layout of.
#include "skate3/assets/bc_encode.hpp"
#include "skate3/assets/cas_parts.hpp"
#include "skate3/assets/custom_cosmetics.hpp"
#include "skate3/io/long_path.hpp"
#include "skate3/online/ce_items.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <functional>
#include <future>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace online_items {

namespace net = skate3::online;
namespace items = skate3::online::items;
namespace assets = skate3::assets;

inline std::string hex16(std::uint64_t v) {
    char b[17];
    std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(v));
    return b;
}
inline std::string hash_text(const items::Hash& h) { return net::to_hex(h); }

// ---------------------------------------------------------------------------------------------------------------- sending

// The pack items a profile text's select lines name: a pack item's material (0xCE5C...) and a pack wear style's model (0xCE5E...).
inline std::vector<std::uint64_t> worn_pack_keys(std::string_view text) {
    std::vector<std::uint64_t> keys;
    const auto add = [&](std::uint64_t k) { if (std::find(keys.begin(), keys.end(), k) == keys.end()) keys.push_back(k); };
    std::size_t at = 0;
    while (at < text.size()) {
        const auto end = std::min(text.find('\n', at), text.size());
        const std::string_view line = text.substr(at, end - at);
        at = end + 1;
        if (!line.starts_with("select\t")) continue;
        std::vector<std::string_view> f;
        for (std::size_t p = 0; p <= line.size();) {
            const auto q = std::min(line.find('\t', p), line.size());
            f.push_back(line.substr(p, q - p));
            p = q + 1;
        }
        if (f.size() < 4) continue;
        const auto id = [](std::string_view s) { return std::strtoull(std::string(s).c_str(), nullptr, 16); };
        const std::uint64_t model = id(f[2]), material = id(f[3]);
        if (assets::is_custom_cosmetic_model(model)) add(model);
        if (assets::is_custom_cosmetic_material(material)) add(material);
    }
    return keys;
}

// This game's packs as their info.json wrote them (read once).
inline const std::vector<assets::CustomCosmeticPack>& local_packs() {
    static const std::vector<assets::CustomCosmeticPack> packs = [] {
        std::vector<assets::CustomCosmeticPack> out;
        const auto dir = assets::custom_cosmetics_dir();
        if (!dir.empty()) try { out = assets::read_custom_cosmetic_packs(dir); } catch (const std::exception&) {}
        return out;
    }();
    return packs;
}

// A pack image as one texture of the container: scaled to a power of two of at most `max_side`, BC1 (BC3 when any texel is not opaque).
inline bool encode_texture(const std::filesystem::path& file, std::uint8_t role, std::uint32_t max_side, items::Item& out, std::string& why) {
    auto full = assets::decode_image_file(file, 0, 0);
    if (!full || !full->width || !full->height) { why = "its picture " + file.filename().string() + " does not read"; return false; }
    const auto side = [&](std::uint32_t v) { std::uint32_t p = 4; while (p * 2 <= v && p * 2 <= max_side) p *= 2; return p; };
    const std::uint32_t w = side(full->width), h = side(full->height);
    std::optional<assets::SkateTexture> image;
    if (w == full->width && h == full->height) image = std::move(full);
    else image = assets::decode_image_file(file, w, h);
    if (!image || image->width != w || image->height != h || image->rgba.size() < std::size_t(w) * h * 4) { why = "its picture " + file.filename().string() + " does not scale"; return false; }
    bool alpha = false;
    for (std::size_t i = 3; i < std::size_t(w) * h * 4 && !alpha; i += 4) alpha = image->rgba[i] != 255;
    items::Item::Texture t;
    t.role = role;
    t.format = alpha ? items::Item::Bc3 : items::Item::Bc1;
    t.width = static_cast<std::uint16_t>(w);
    t.height = static_cast<std::uint16_t>(h);
    t.data = assets::bc::encode(image->rgba.data(), w, h, alpha);
    out.textures.push_back(std::move(t));
    return true;
}

// A pack mesh as one shape of the container (as read_custom_cosmetic_mesh reads it).
inline std::optional<items::Item::Shape> encode_shape(const std::filesystem::path& file, std::uint8_t role, std::string& why) {
    assets::CustomCosmeticMesh m;
    try { m = assets::read_custom_cosmetic_mesh(file); } catch (const std::exception& e) { why = "its mesh " + file.filename().string() + ": " + e.what(); return std::nullopt; }
    if (m.positions.empty() || m.positions.size() > items::MAX_VERTICES || m.indices.size() > items::MAX_INDICES) {
        why = "its mesh " + file.filename().string() + " has " + std::to_string(m.positions.size()) + " points and " + std::to_string(m.indices.size() / 3) +
              " triangles (65535 and 65536 at most go online)";
        return std::nullopt;
    }
    if (m.joints.size() > 255) { why = "its mesh " + file.filename().string() + " is skinned to more than 255 joints"; return std::nullopt; }
    items::Item::Shape s;
    s.role = role;
    const auto fine = [](const std::string& n) {
        return !n.empty() && n.size() <= items::MAX_JOINT_NAME && std::all_of(n.begin(), n.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; });
    };
    // a joint name the wire cannot carry is none of the game's (theirs are letters and digits): it stays a joint no game joint matches
    for (std::size_t j = 0; j < m.joints.size(); ++j) s.joints.push_back(fine(m.joints[j]) ? m.joints[j] : "unknown_" + std::to_string(j));
    const auto finite_within = [](float v, float limit) { return std::isfinite(v) && v >= -limit && v <= limit; };
    for (const auto& p : m.positions) for (float c : p) if (!finite_within(c, 8.f)) { why = "its mesh " + file.filename().string() + " reaches past 8 m"; return std::nullopt; }
    for (const auto& t : m.uvs) for (float c : t) if (!finite_within(c, 64.f)) { why = "its mesh " + file.filename().string() + " has UVs past 64"; return std::nullopt; }
    s.positions = m.positions;
    s.uvs = m.uvs;
    s.indices = m.indices;
    s.normals.reserve(m.normals.size());
    for (const auto& n : m.normals) s.normals.push_back({std::isfinite(n[0]) ? std::clamp(n[0], -1.f, 1.f) : 0.f, std::isfinite(n[1]) ? std::clamp(n[1], -1.f, 1.f) : 0.f,
                                                          std::isfinite(n[2]) ? std::clamp(n[2], -1.f, 1.f) : 0.f});
    if (!s.joints.empty()) {
        s.joint_index.resize(m.positions.size());
        s.weights.resize(m.positions.size());
        for (std::size_t i = 0; i < m.positions.size(); ++i)
            for (std::size_t k = 0; k < 4; ++k) {
                const int ji = i < m.joint_index.size() ? m.joint_index[i][k] : -1;
                const float w = i < m.weights.size() ? m.weights[i][k] : 0.f;
                s.joint_index[i][k] = static_cast<std::uint8_t>(ji >= 0 ? ji : 0);
                s.weights[i][k] = ji >= 0 && std::isfinite(w) ? std::clamp(w, 0.f, 1.f) : 0.f;
            }
    }
    return s;
}

// The container of this game's pack item `key` names, or none (and `why`).
inline std::optional<net::Bytes> make_item(std::uint64_t key, std::string& why) {
    std::string pack_id, entry_key;
    std::uint64_t model = 0, material = 0, under = 0;
    const bool wear = assets::is_custom_cosmetic_model(key);
    if (wear) {
        const auto* m = assets::custom_cosmetic_model(key);
        if (!m) { why = "no pack wear style of this game has that id"; return std::nullopt; }
        pack_id = m->pack; entry_key = m->key; model = m->base_model;
    } else if (const auto* c = assets::custom_cosmetic_by_material(key)) {
        pack_id = c->pack; entry_key = c->key; model = c->model; material = c->base_material; under = c->under_material;
    } else {
        why = "no pack item of this game has that id";
        return std::nullopt;
    }
    const assets::CustomCosmeticItem* raw = nullptr; // this game's packs only: a received item is not passed on
    for (const auto& pack : local_packs())
        if (pack.id == pack_id)
            for (const auto& item : pack.items)
                if (item.key == entry_key && item.wear_style == wear) raw = &item;
    if (!raw) { why = "its entry is not in this game's packs (" + pack_id + " \"" + entry_key + "\")"; return std::nullopt; }
    std::vector<items::Item::Shape> shapes;
    if (!raw->mesh.empty()) { auto s = encode_shape(raw->mesh, items::Item::Mesh, why); if (!s) return std::nullopt; shapes.push_back(std::move(*s)); }
    if (!raw->skin_mesh.empty()) { auto s = encode_shape(raw->skin_mesh, items::Item::SkinMesh, why); if (!s) return std::nullopt; shapes.push_back(std::move(*s)); }
    for (const std::uint32_t side : {1024u, 512u, 256u}) { // smaller pictures until the item fits one item's size
        items::Item it;
        it.pack = pack_id;
        it.key = entry_key;
        for (char c : raw->name.substr(0, items::MAX_STRING_NAME)) it.name += c >= 0x20 && c <= 0x7e && c != '"' && c != '\\' ? c : ' ';
        it.slot = raw->slot;
        it.location = raw->location;
        it.model = model;
        it.material = wear ? 0 : material;
        it.base_under_material = raw->base_under ? under : 0;
        it.cloth = std::clamp(raw->cloth, 0.f, 0.5f);
        it.flags = (raw->rope ? items::Item::Rope : 0) | (raw->over_clothes ? items::Item::OverClothes : 0) | (raw->base_under ? items::Item::BaseUnder : 0) |
                   (wear ? items::Item::WearStyle : 0) | (raw->pbr ? items::Item::Pbr : 0) | (raw->maps.normal_opengl ? items::Item::NormalOpenGl : 0);
        if (!wear) {
            if (!encode_texture(raw->image, items::Item::Image, side, it, why)) return std::nullopt;
            const std::pair<const std::filesystem::path*, std::uint8_t> maps[] = {{&raw->maps.normal, items::Item::Normal}, {&raw->maps.roughness, items::Item::Roughness},
                                                                                  {&raw->maps.metallic, items::Item::Metallic}, {&raw->maps.ao, items::Item::Ao},
                                                                                  {&raw->maps.emissive, items::Item::Emissive}};
            for (const auto& [file, role] : maps)
                if (!file->empty() && !encode_texture(*file, role, side / 2, it, why)) return std::nullopt;
        }
        it.meshes = shapes;
        try {
            return items::encode_item(it);
        } catch (const std::invalid_argument& e) {
            why = e.what();
            if (std::string_view(e.what()).find("size one item") == std::string_view::npos) return std::nullopt; // a rule, not the size
        }
    }
    why = "too large to go online even with its pictures at 256";
    return std::nullopt;
}

// ---------------------------------------------------------------------------------------------------------------- receiving

// A glTF binary of one shape: one primitive (positions, normals, UVs, and the skin's joints and weights when it has joints), indices,
// a skin whose joints are nodes named as the shape names them. Written from checked arrays only.
inline net::Bytes glb_of(const items::Item::Shape& s) {
    net::Bytes bin;
    const auto put = [&](const void* p, std::size_t n) { const auto* b = static_cast<const std::uint8_t*>(p); bin.insert(bin.end(), b, b + n); };
    struct View { std::size_t offset, length; };
    std::vector<View> views;
    const auto view = [&](const void* p, std::size_t n) { views.push_back({bin.size(), n}); put(p, n); };
    const std::size_t v = s.positions.size();
    view(s.positions.data(), v * 12);
    view(s.normals.data(), v * 12);
    view(s.uvs.data(), v * 8);
    const bool skinned = !s.joints.empty();
    if (skinned) { view(s.joint_index.data(), v * 4); view(s.weights.data(), v * 16); }
    view(s.indices.data(), s.indices.size() * 4);
    std::array<float, 3> lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (const auto& p : s.positions) for (int k = 0; k < 3; ++k) { lo[std::size_t(k)] = std::min(lo[std::size_t(k)], p[std::size_t(k)]); hi[std::size_t(k)] = std::max(hi[std::size_t(k)], p[std::size_t(k)]); }
    const auto num = [](float f) { char b[32]; std::snprintf(b, sizeof b, "%.9g", static_cast<double>(f)); return std::string(b); };
    std::string j = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"Skate 3 Community Edition online item\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0";
    if (skinned) j += ",\"skin\":0";
    j += "}";
    for (const auto& name : s.joints) j += ",{\"name\":\"" + name + "\"}"; // checked: letters, digits, '_'
    j += "],\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1,\"TEXCOORD_0\":2";
    if (skinned) j += ",\"JOINTS_0\":3,\"WEIGHTS_0\":4";
    j += "},\"indices\":" + std::to_string(skinned ? 5 : 3) + ",\"mode\":4}]}]";
    if (skinned) {
        j += ",\"skins\":[{\"joints\":[";
        for (std::size_t k = 0; k < s.joints.size(); ++k) j += (k ? "," : "") + std::to_string(k + 1);
        j += "]}]";
    }
    const auto accessor = [&](std::size_t view_index, std::size_t count, int type, const char* shape, std::string extra = {}) {
        return "{\"bufferView\":" + std::to_string(view_index) + ",\"componentType\":" + std::to_string(type) + ",\"count\":" + std::to_string(count) + ",\"type\":\"" + shape + "\"" + extra + "}";
    };
    j += ",\"accessors\":[" + accessor(0, v, 5126, "VEC3", ",\"min\":[" + num(lo[0]) + "," + num(lo[1]) + "," + num(lo[2]) + "],\"max\":[" + num(hi[0]) + "," + num(hi[1]) + "," + num(hi[2]) + "]") +
         "," + accessor(1, v, 5126, "VEC3") + "," + accessor(2, v, 5126, "VEC2");
    if (skinned) j += "," + accessor(3, v, 5121, "VEC4") + "," + accessor(4, v, 5126, "VEC4");
    j += "," + accessor(skinned ? 5 : 3, s.indices.size(), 5125, "SCALAR") + "],\"bufferViews\":[";
    for (std::size_t k = 0; k < views.size(); ++k) j += (k ? "," : "") + std::string("{\"buffer\":0,\"byteOffset\":") + std::to_string(views[k].offset) + ",\"byteLength\":" + std::to_string(views[k].length) + "}";
    j += "],\"buffers\":[{\"byteLength\":" + std::to_string(bin.size()) + "}]}";
    while (j.size() % 4) j += ' ';
    while (bin.size() % 4) bin.push_back(0);
    net::Writer w;
    w.u32(0x46546C67u);
    w.u32(2);
    w.u32(static_cast<std::uint32_t>(12 + 8 + j.size() + 8 + bin.size()));
    w.u32(static_cast<std::uint32_t>(j.size()));
    w.u32(0x4E4F534Au);
    w.raw(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(j.data()), j.size()));
    w.u32(static_cast<std::uint32_t>(bin.size()));
    w.u32(0x004E4942u);
    w.raw(bin);
    return w.take();
}

inline void write_file(const std::filesystem::path& path, std::span<const std::uint8_t> bytes) {
    skate3::io::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!out) throw std::runtime_error("cannot write " + path.filename().string());
}

// A checked container as a pack of one item in `dir` (its info.json, pictures and meshes written by this game), read back by the
// pack reader. Throws.
inline assets::CustomCosmeticPack write_item_pack(const items::Item& item, const std::filesystem::path& dir) {
    std::error_code ec;
    skate3::io::create_directories(dir, ec);
    static constexpr const char* texture_files[] = {"image.png", "normal.png", "roughness.png", "metallic.png", "ao.png", "emissive.png"};
    static constexpr const char* texture_fields[] = {"image_file", "normal_file", "roughness_file", "metallic_file", "ao_file", "emissive_file"};
    std::string e = "{\"id\":\"" + item.key + "\",\"name\":\"" + (item.name.empty() ? item.key : item.name) + "\",\"model\":\"0x" + hex16(item.model) + "\"";
    if (item.material) e += ",\"material\":\"0x" + hex16(item.material) + "\"";
    for (const auto& t : item.textures) {
        assets::SkateTexture png;
        png.name = texture_files[t.role];
        png.width = t.width;
        png.height = t.height;
        png.rgba = assets::bc::decode(t.data.data(), t.width, t.height, t.format == items::Item::Bc3);
        if (!assets::write_png_file(dir / texture_files[t.role], png)) throw std::runtime_error(std::string("cannot write ") + texture_files[t.role]);
        e += std::string(",\"") + texture_fields[t.role] + "\":\"" + texture_files[t.role] + "\"";
    }
    for (const auto& m : item.meshes) {
        const char* file = m.role == items::Item::Mesh ? "mesh.glb" : "skin.glb";
        write_file(dir / file, glb_of(m));
        e += std::string(",\"") + (m.role == items::Item::Mesh ? "mesh_file" : "skin_mesh_file") + "\":\"" + file + "\"";
    }
    const bool wear = item.has(items::Item::WearStyle);
    if (wear) e += ",\"wear_style\":true";
    else if (!item.mesh(items::Item::Mesh)) e += std::string(",\"shading\":\"") + (item.has(items::Item::Pbr) ? "pbr" : "game") + "\"";
    if (item.has(items::Item::NormalOpenGl)) e += ",\"normal_format\":\"opengl\"";
    if (item.cloth > 0.f) { char b[32]; std::snprintf(b, sizeof b, "%.6g", static_cast<double>(item.cloth)); e += std::string(",\"cloth\":") + b; }
    if (item.has(items::Item::Rope)) e += ",\"rope\":true";
    if (item.has(items::Item::OverClothes)) e += ",\"over_clothes\":true";
    if (item.has(items::Item::BaseUnder)) {
        e += ",\"base_under\":true";
        if (item.base_under_material) e += ",\"base_under_material\":\"0x" + hex16(item.base_under_material) + "\"";
    }
    if (!item.slot.empty()) e += ",\"slot\":\"" + item.slot + "\"";
    if (!item.location.empty()) e += ",\"location\":\"" + item.location + "\"";
    e += "}";
    const std::string json = "{\"id\":\"" + item.pack + "\",\"name\":\"" + item.pack + " (online)\",\"version\":\"1.0.0\",\"author\":\"online\",\"type\":\"cosmetics_texture\",\"cosmetic_data\":[" + e + "]}";
    write_file(dir / "info.json", std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(json.data()), json.size()));
    return assets::parse_custom_cosmetic_pack(json, dir);
}

// Whether `key` names an item of the pack `item` came from (pack id and entry), after it was applied.
inline bool key_is_item(std::uint64_t key, const items::Item& item) {
    if (assets::is_custom_cosmetic_model(key)) {
        const auto* m = assets::custom_cosmetic_model(key);
        return m && m->pack == item.pack && m->key == item.key;
    }
    const auto* c = assets::custom_cosmetic_by_material(key);
    return c && c->pack == item.pack && c->key == item.key;
}

// ---------------------------------------------------------------------------------------------------------------- the exchange

// What goes on between this game and the server for custom items in one game. Main thread (Session).
class Exchange {
public:
    struct Local { std::uint64_t key = 0; items::Hash hash{}; std::shared_ptr<const net::Bytes> bytes; };
    struct Ready { items::Hash hash{}; std::uint64_t key = 0; items::Item item; };

    void set_cache_dir(std::filesystem::path dir) { dir_ = std::move(dir); }
    const std::filesystem::path& cache_dir() const { return dir_; }
    // Whether this game has the item a key names (its own packs, or one received and applied): set by the game.
    void set_known(std::function<bool(std::uint64_t)> known) { known_ = std::move(known); }

    // ---- this game's own
    void set_local(std::vector<Local> local) { local_ = std::move(local); }
    std::vector<items::ItemRef> local_refs() const {
        std::vector<items::ItemRef> refs;
        for (const auto& l : local_) refs.push_back({l.key, l.hash, static_cast<std::uint32_t>(l.bytes->size())});
        return refs;
    }
    // The manifest to send when it differs from the one this game last sent in this game (none before any item is worn).
    std::optional<net::Bytes> manifest_due() const {
        const auto refs = local_refs();
        if (refs == sent_) return std::nullopt;
        return items::manifest_message(refs);
    }
    void manifest_sent() { sent_ = local_refs(); }
    std::shared_ptr<const net::Bytes> upload(const items::Hash& hash) const {
        for (const auto& l : local_) if (l.hash == hash) return l.bytes;
        return nullptr;
    }

    // ---- other players'
    void manifest(std::uint64_t user, const std::vector<items::ItemRef>& refs) {
        wearing_[user] = refs;
        for (const auto& ref : refs) {
            if ((known_ && known_(ref.key)) || done_.contains(ref.hash) || failed_.contains(ref.hash) || incoming_.contains(ref.hash)) continue;
            if (from_cache(ref)) continue;
            incoming_[ref.hash] = Incoming{ref.size, {}, ref.key};
            requests_.push_back(items::request_message(ref.hash));
            std::cout << "ONLINE custom item: asking for " << hash_text(ref.hash).substr(0, 8) << " (" << ref.size << " bytes, worn as 0x" << hex16(ref.key) << ")\n";
        }
    }
    void chunk(const items::ServerItemMessage& m) {
        const auto it = incoming_.find(m.hash);
        if (it == incoming_.end()) return;
        Incoming& in = it->second;
        if (m.total != in.size || m.offset != in.data.size() || m.data.size() > in.size - in.data.size()) { fail(m.hash, "a chunk out of place"); return; }
        in.data.insert(in.data.end(), m.data.begin(), m.data.end());
        if (in.data.size() < in.size) return;
        Incoming done = std::move(in);
        incoming_.erase(it);
        if (net::sha256(done.data) != m.hash) { fail(m.hash, "its bytes are not the announced item"); return; }
        try {
            ready_.push_back(Ready{m.hash, done.key, items::decode_item(done.data)});
        } catch (const std::exception& e) {
            fail(m.hash, std::string("refused: ") + e.what());
            return;
        }
        done_.insert(m.hash);
        if (!dir_.empty()) {
            std::error_code ec;
            skate3::io::create_directories(dir_, ec);
            try { write_file(dir_ / (hash_text(m.hash) + ".s3ci"), done.data); } catch (const std::exception&) {}
        }
        std::cout << "ONLINE custom item: " << hash_text(m.hash).substr(0, 8) << " received and checked (" << done.data.size() << " bytes)\n";
    }
    // The server ended a request without the item: its owner left, it was busy (an owner uploads four at once), or the item was
    // refused. Asked again after 5, 10 and 15 s while a player still wears it (a refused one is refused again at once).
    void unavailable(const items::Hash& hash) {
        if (!incoming_.erase(hash)) return;
        auto& retry = retries_[hash];
        ++retry.attempts;
        if (retry.attempts > 3) {
            failed_.insert(hash);
            std::cout << "ONLINE custom item: " << hash_text(hash).substr(0, 8) << " is not available (its owner left, or the server refused it)\n";
            return;
        }
        retry.at = now_ + 5.0 * retry.attempts;
        std::cout << "ONLINE custom item: " << hash_text(hash).substr(0, 8) << " not available yet: asking again in " << 5 * retry.attempts << " s\n";
    }
    // The session's clock (seconds): the retries that are due are asked again.
    void tick(double now) {
        now_ = now;
        for (auto& [hash, retry] : retries_) {
            if (retry.at <= 0 || now < retry.at || incoming_.contains(hash) || failed_.contains(hash) || done_.contains(hash)) continue;
            retry.at = 0;
            for (const auto& [user, refs] : wearing_)
                for (const auto& ref : refs)
                    if (ref.hash == hash && !incoming_.contains(hash) && !(known_ && known_(ref.key))) {
                        incoming_[hash] = Incoming{ref.size, {}, ref.key};
                        requests_.push_back(items::request_message(hash));
                    }
        }
    }
    void leave(std::uint64_t user) { wearing_.erase(user); }
    // A new game (joined, or left): what was asked for ends with it; received items stay.
    void new_game() {
        wearing_.clear();
        incoming_.clear();
        failed_.clear();
        retries_.clear();
        sent_.clear();
    }
    std::vector<net::Bytes> take_requests() { return std::exchange(requests_, {}); }
    std::vector<Ready> take_ready() { return std::exchange(ready_, {}); }
    // The players wearing an item of this key.
    std::vector<std::uint64_t> wearers(std::uint64_t key) const {
        std::vector<std::uint64_t> users;
        for (const auto& [user, refs] : wearing_)
            for (const auto& r : refs) if (r.key == key) { users.push_back(user); break; }
        return users;
    }
    void mark_failed(const items::Hash& hash) { failed_.insert(hash); done_.erase(hash); }

private:
    struct Incoming { std::uint32_t size = 0; net::Bytes data; std::uint64_t key = 0; };
    // An item received in an earlier session: read again and checked as if it had just come.
    bool from_cache(const items::ItemRef& ref) {
        if (dir_.empty()) return false;
        const auto file = dir_ / (hash_text(ref.hash) + ".s3ci");
        std::error_code ec;
        if (!skate3::io::exists(file) || skate3::io::file_size(file, ec) != ref.size || ec) return false;
        net::Bytes bytes(ref.size);
        {
            skate3::io::ifstream in(file, std::ios::binary);
            in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            if (!in) return false;
        }
        if (net::sha256(bytes) != ref.hash) { skate3::io::remove(file, ec); return false; }
        try {
            ready_.push_back(Ready{ref.hash, ref.key, items::decode_item(bytes)});
        } catch (const std::exception&) {
            skate3::io::remove(file, ec);
            return false;
        }
        done_.insert(ref.hash);
        std::cout << "ONLINE custom item: " << hash_text(ref.hash).substr(0, 8) << " from this game's cache\n";
        return true;
    }
    void fail(const items::Hash& hash, const std::string& why) {
        incoming_.erase(hash);
        failed_.insert(hash);
        std::cout << "ONLINE custom item: " << hash_text(hash).substr(0, 8) << " " << why << ": not used\n";
    }

    std::filesystem::path dir_;
    std::function<bool(std::uint64_t)> known_;
    std::vector<Local> local_;
    std::vector<items::ItemRef> sent_;
    std::map<std::uint64_t, std::vector<items::ItemRef>> wearing_;
    std::map<items::Hash, Incoming> incoming_;
    std::set<items::Hash> done_, failed_;
    struct Retry { int attempts = 0; double at = 0; };
    std::map<items::Hash, Retry> retries_;
    double now_ = 0;
    std::vector<net::Bytes> requests_;
    std::vector<Ready> ready_;
};

} // namespace online_items
