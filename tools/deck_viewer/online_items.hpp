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
#include "skate3/assets/local_cas_graphics.hpp" // ==== custom pictures online ====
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

// ---------------------------------------------------------------------------------------------------------------- full characters
// ==== full characters ==== (assets/full_character.hpp; user 2026-12-08: "for stream, limit it to a set amount of verts if its too many
// just load default skater") A character goes as ordinary S3CI version 1 items, so a server that checks items (the Rust port's
// check_item) takes them unchanged:
//   - its SKELETON: slot "CharacterSkeleton", model = the character's id (0xCE61...), material = how many parts follow, location
//     "female" / "male"; a 4 x 4 picture (an item needs one) and one mesh whose points are the joints: joints = their names, positions =
//     their rest positions, joint_index[0] = the parent (the joint itself for the root), one triangle (0, 0, 0).
//   - each PART (a material's triangles, 65536 at most a part): slot "CharacterPart", model = the character's id, material = the part's
//     key (0xCE62...), base_under_material = its index, location "opaque" / "mask" / "blend", cloth = the alpha cutoff (0 .. 0.5);
//     pictures: image = base colour (the colour factor in it), normal (glTF's, OpenGL: flag NormalOpenGl), roughness = occlusion /
//     roughness / metallic packed in R / G / B (the factors in it), emissive (the factor in it); one skinned mesh on every joint.
// The manifest carries the skeleton under the character's id and the parts under their keys. A receiver builds the character only once
// it holds every one of them, and only within the limits below (a modified sender gets the default skater too).
inline constexpr std::size_t character_stream_vertices = 50000; // the most a character streams; past it, others see the default skater
inline constexpr std::size_t character_stream_parts = 20;       // (the manifest's 24 items: the skeleton, the parts and a few board items)
inline constexpr std::uint64_t character_part_tag = 0xCE62ull << 48;
inline bool is_character_part_key(std::uint64_t key) { return (key >> 48) == 0xCE62u; }
inline std::uint64_t character_part_key(std::uint64_t character, std::size_t index) {
    std::uint64_t h = 0xcbf29ce484222325ull;
    for (const char c : hex16(character) + ':' + std::to_string(index)) { h ^= static_cast<unsigned char>(c); h *= 0x100000001b3ull; }
    return character_part_tag | (h & 0x0000FFFFFFFFFFFFull);
}
// The character a profile text names ("character" line), else 0.
inline std::uint64_t worn_character(std::string_view text) {
    for (std::size_t at = 0; at < text.size();) {
        const auto end = std::min(text.find('\n', at), text.size());
        const auto line = text.substr(at, end - at);
        at = end + 1;
        if (line.starts_with("character\t"))
            if (const auto id = assets::parse_full_character(line.substr(10))) return *id;
    }
    return 0;
}
// A string the container's rules allow (letters and digits and `extra`, `max` at most), others made '_'.
inline std::string wire_text(std::string_view s, std::string_view extra, std::size_t max, bool printable = false) {
    std::string out;
    for (const char c : s) {
        if (out.size() >= max) break;
        const auto u = static_cast<unsigned char>(c);
        const bool ok = printable ? u >= 0x20 && u <= 0x7E && c != '"' && c != '\\' : std::isalnum(u) || extra.find(c) != std::string_view::npos;
        out += ok ? c : '_';
    }
    return out.empty() && !printable ? std::string("x") : out;
}
// A picture as a container texture: a power of two of at most `max_side` (box-filtered down), BC1, or BC3 when any texel is not opaque.
inline items::Item::Texture wire_texture(const assets::SkateTexture& t, std::uint8_t role, std::uint32_t max_side) {
    assets::SkateTexture s = t;
    while (s.width > max_side || s.height > max_side || (s.width & (s.width - 1)) || (s.height & (s.height - 1)) || s.width < 4 || s.height < 4) {
        std::uint32_t w = 4, h = 4;
        while (w * 2 <= std::min(s.width, max_side)) w *= 2;
        while (h * 2 <= std::min(s.height, max_side)) h *= 2;
        if (w == s.width && h == s.height) break;
        assets::SkateTexture next;
        next.width = w;
        next.height = h;
        next.rgba.resize(std::size_t(w) * h * 4);
        for (std::uint32_t y = 0; y < h; ++y)
            for (std::uint32_t x = 0; x < w; ++x) { // the source texels this one covers, averaged
                const std::size_t x0 = std::size_t(x) * s.width / w, x1 = std::max<std::size_t>(x0 + 1, std::size_t(x + 1) * s.width / w);
                const std::size_t y0 = std::size_t(y) * s.height / h, y1 = std::max<std::size_t>(y0 + 1, std::size_t(y + 1) * s.height / h);
                for (std::size_t k = 0; k < 4; ++k) {
                    unsigned sum = 0, count = 0;
                    for (std::size_t sy = y0; sy < y1 && sy < s.height; ++sy)
                        for (std::size_t sx = x0; sx < x1 && sx < s.width; ++sx) { sum += s.rgba[(sy * s.width + sx) * 4 + k]; ++count; }
                    next.rgba[(std::size_t(y) * w + x) * 4 + k] = static_cast<std::uint8_t>(count ? sum / count : 255);
                }
            }
        s = std::move(next);
    }
    bool alpha = false;
    for (std::size_t i = 3; i < s.rgba.size() && !alpha; i += 4) alpha = s.rgba[i] != 255;
    items::Item::Texture out;
    out.role = role;
    out.format = alpha ? items::Item::Bc3 : items::Item::Bc1;
    out.width = static_cast<std::uint16_t>(s.width);
    out.height = static_cast<std::uint16_t>(s.height);
    out.data = assets::bc::encode(s.rgba.data(), s.width, s.height, alpha);
    return out;
}
// This game's character `id` as its containers (the skeleton first, then the parts) under their manifest keys, or none (and `why`).
inline std::optional<std::vector<std::pair<std::uint64_t, net::Bytes>>> make_character_items(std::uint64_t id, std::string& why) {
    const auto c = assets::full_character(id);
    if (!c) { why = "no pack of this game has that character"; return std::nullopt; }
    assets::FullCharacterGlb glb;
    try { glb = assets::read_full_character_glb(c->mesh); } catch (const std::exception& e) { why = e.what(); return std::nullopt; }
    if (glb.vertex_count() > character_stream_vertices) {
        why = "it has " + std::to_string(glb.vertex_count()) + " vertices (" + std::to_string(character_stream_vertices) + " at most go online): others see the default skater";
        return std::nullopt;
    }
    const auto pack = wire_text(c->pack, "_.-", items::MAX_STRING_PACK), key = wire_text(c->key, "_.-() ", items::MAX_STRING_KEY - 8);
    const auto name = wire_text(c->name, "", items::MAX_STRING_NAME, true);
    std::vector<std::pair<std::uint64_t, net::Bytes>> out;
    // its parts: each material's triangles, 65536 at most (and their points) a part
    std::vector<items::Item> parts;
    for (std::uint32_t m = 0; m < glb.materials.size(); ++m) {
        const auto& mat = glb.materials[m];
        std::vector<std::pair<std::size_t, std::uint32_t>> tris; // (primitive, first index)
        for (std::size_t p = 0; p < glb.primitives.size(); ++p)
            if (glb.primitives[p].material == m)
                for (std::uint32_t t = 0; t + 2 < glb.primitives[p].indices.size(); t += 3) tris.emplace_back(p, t);
        if (tris.empty()) continue;
        // the pictures, factors baked in (shared by the material's parts)
        std::vector<items::Item::Texture> textures;
        {
            assets::SkateTexture base;
            if (mat.base) base = *mat.base;
            else { base.width = base.height = 4; base.rgba.assign(64, 255); }
            for (std::size_t i = 0; i < base.rgba.size(); i += 4)
                for (std::size_t k = 0; k < 4; ++k) base.rgba[i + k] = static_cast<std::uint8_t>(std::clamp(base.rgba[i + k] * mat.colour[k] + .5f, 0.f, 255.f));
            textures.push_back(wire_texture(base, items::Item::Image, static_cast<std::uint32_t>(items::MAX_TEXTURE_SIDE)));
            if (mat.normal) textures.push_back(wire_texture(*mat.normal, items::Item::Normal, 512));
            assets::SkateTexture orm;
            orm.width = mat.metal_rough ? mat.metal_rough->width : mat.occlusion ? mat.occlusion->width : 4;
            orm.height = mat.metal_rough ? mat.metal_rough->height : mat.occlusion ? mat.occlusion->height : 4;
            orm.rgba.resize(std::size_t(orm.width) * orm.height * 4);
            for (std::uint32_t y = 0; y < orm.height; ++y)
                for (std::uint32_t x = 0; x < orm.width; ++x) {
                    const auto texel = [&](const std::optional<assets::SkateTexture>& t, std::size_t k) -> float {
                        if (!t || !t->width || !t->height) return 255.f;
                        const std::size_t sx = std::size_t(x) * t->width / orm.width, sy = std::size_t(y) * t->height / orm.height;
                        return t->rgba[(sy * t->width + sx) * 4 + k];
                    };
                    auto* o = &orm.rgba[(std::size_t(y) * orm.width + x) * 4];
                    o[0] = static_cast<std::uint8_t>(texel(mat.occlusion, 0));
                    o[1] = static_cast<std::uint8_t>(std::clamp(texel(mat.metal_rough, 1) * mat.roughness + .5f, 0.f, 255.f));
                    o[2] = static_cast<std::uint8_t>(std::clamp(texel(mat.metal_rough, 2) * mat.metallic + .5f, 0.f, 255.f));
                    o[3] = 255;
                }
            textures.push_back(wire_texture(orm, items::Item::Roughness, 512));
            if (mat.emissive || mat.emissive_factor != std::array<float, 3>{0, 0, 0}) {
                assets::SkateTexture e;
                if (mat.emissive) e = *mat.emissive;
                else { e.width = e.height = 4; e.rgba.assign(64, 255); }
                for (std::size_t i = 0; i < e.rgba.size(); i += 4)
                    for (std::size_t k = 0; k < 3; ++k) e.rgba[i + k] = static_cast<std::uint8_t>(std::clamp(e.rgba[i + k] * mat.emissive_factor[k] + .5f, 0.f, 255.f));
                textures.push_back(wire_texture(e, items::Item::Emissive, 512));
            }
        }
        for (std::size_t first = 0; first < tris.size(); first += items::MAX_INDICES / 3) {
            items::Item part;
            part.flags = items::Item::Pbr | (mat.normal ? items::Item::NormalOpenGl : 0);
            part.pack = pack;
            part.name = wire_text(mat.name, "", items::MAX_STRING_NAME, true);
            part.slot = "CharacterPart";
            part.location = mat.alpha == 1 ? "mask" : mat.alpha == 2 ? "blend" : "opaque";
            part.cloth = std::clamp(mat.cutoff, 0.f, 0.5f);
            part.model = id;
            part.textures = textures;
            items::Item::Shape s;
            s.role = items::Item::Mesh;
            for (const auto& j : glb.joints) s.joints.push_back(j.name);
            std::map<std::pair<std::size_t, std::uint32_t>, std::uint32_t> point; // (primitive, vertex) -> this part's
            const auto end = std::min(tris.size(), first + items::MAX_INDICES / 3);
            for (std::size_t t = first; t < end; ++t)
                for (std::uint32_t k = 0; k < 3; ++k) {
                    const auto& prim = glb.primitives[tris[t].first];
                    const auto v = prim.indices[tris[t].second + k];
                    auto [it, fresh] = point.emplace(std::pair{tris[t].first, v}, static_cast<std::uint32_t>(s.positions.size()));
                    if (fresh) {
                        if (s.positions.size() >= items::MAX_VERTICES) { why = "a material has more than 65535 points in one part"; return std::nullopt; }
                        for (const float x : prim.positions[v]) if (!(std::abs(x) <= 8.f)) { why = "it reaches past 8 m"; return std::nullopt; }
                        for (const float x : prim.uvs[v]) if (!(std::abs(x) <= 64.f)) { why = "it has UVs past 64"; return std::nullopt; }
                        s.positions.push_back(prim.positions[v]);
                        s.normals.push_back(prim.has_normals ? prim.normals[v] : std::array<float, 3>{0, 0, 0});
                        s.uvs.push_back(prim.uvs[v]);
                        s.joint_index.push_back(prim.joints[v]);
                        s.weights.push_back(prim.weights[v]);
                    }
                    s.indices.push_back(it->second);
                }
            part.meshes.push_back(std::move(s));
            parts.push_back(std::move(part));
        }
    }
    if (parts.empty()) { why = "it has no triangles"; return std::nullopt; }
    if (parts.size() > character_stream_parts) { why = "it makes " + std::to_string(parts.size()) + " parts (" + std::to_string(character_stream_parts) + " at most go online)"; return std::nullopt; }
    // the skeleton
    items::Item skeleton;
    skeleton.pack = pack;
    skeleton.key = key;
    skeleton.name = name;
    skeleton.slot = "CharacterSkeleton";
    skeleton.location = c->female ? "female" : "male";
    skeleton.model = id;
    skeleton.material = parts.size();
    {
        items::Item::Texture blank;
        blank.role = items::Item::Image;
        blank.format = items::Item::Bc1;
        blank.width = blank.height = 4;
        blank.data.assign(8, 0);
        skeleton.textures.push_back(std::move(blank));
        items::Item::Shape s;
        s.role = items::Item::Mesh;
        for (std::size_t j = 0; j < glb.joints.size(); ++j) {
            const auto& joint = glb.joints[j];
            for (const float x : joint.rest) if (!(std::abs(x) <= 8.f)) { why = "a bone is more than 8 m out"; return std::nullopt; }
            s.joints.push_back(joint.name);
            s.positions.push_back(joint.rest);
            s.normals.push_back({0, 1, 0});
            s.uvs.push_back({0, 0});
            s.joint_index.push_back({static_cast<std::uint8_t>(joint.parent < 0 ? j : static_cast<std::size_t>(joint.parent)), 0, 0, 0});
            s.weights.push_back({1, 0, 0, 0});
        }
        s.indices = {0, 0, 0};
        skeleton.meshes.push_back(std::move(s));
    }
    std::size_t total = 0;
    const auto add = [&](std::uint64_t k, const items::Item& item) {
        auto bytes = items::encode_item(item);
        if (bytes.size() > items::MAX_ITEM) throw std::runtime_error("a part is over 8 MiB (smaller pictures)");
        total += bytes.size();
        out.emplace_back(k, std::move(bytes));
    };
    try {
        add(id, skeleton);
        for (std::size_t i = 0; i < parts.size(); ++i) {
            parts[i].key = key + "." + std::to_string(i);
            parts[i].material = character_part_key(id, i);
            parts[i].base_under_material = i;
            add(parts[i].material, parts[i]);
        }
    } catch (const std::exception& e) { why = e.what(); return std::nullopt; }
    if (total > items::MAX_MANIFEST_BYTES) { why = "its items are over 32 MiB together"; return std::nullopt; }
    return out;
}
// A character from the items its player announced (every one checked by decode_item): the glb the builder takes. Throws naming what does
// not fit (a part of another character, a joint loop, past the limits a sender keeps to).
inline assets::FullCharacterGlb assemble_character(const items::Item& skeleton, const std::vector<const items::Item*>& parts) {
    if (skeleton.slot != "CharacterSkeleton" || skeleton.meshes.size() != 1) throw std::runtime_error("not a character's skeleton");
    const auto& sk = skeleton.meshes[0];
    const std::size_t n = sk.joints.size();
    if (!n || sk.positions.size() != n || sk.joint_index.size() != n) throw std::runtime_error("a skeleton whose points are not its joints");
    if (parts.empty() || parts.size() != skeleton.material || parts.size() > character_stream_parts) throw std::runtime_error("not every part came");
    assets::FullCharacterGlb glb;
    // the joints, parent first
    std::vector<std::int32_t> parent(n), order_of(n, -1);
    for (std::size_t j = 0; j < n; ++j) parent[j] = sk.joint_index[j][0] == j ? -1 : static_cast<std::int32_t>(sk.joint_index[j][0]);
    std::vector<std::size_t> order;
    for (std::size_t pass = 0; order.size() < n && pass <= n; ++pass)
        for (std::size_t j = 0; j < n; ++j)
            if (order_of[j] < 0 && (parent[j] < 0 || order_of[static_cast<std::size_t>(parent[j])] >= 0)) { order_of[j] = static_cast<std::int32_t>(order.size()); order.push_back(j); }
    if (order.size() != n) throw std::runtime_error("its bones loop");
    std::set<std::string> names;
    for (const auto j : order) {
        auto upper = sk.joints[j];
        for (auto& ch : upper) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        if (!names.insert(upper).second) throw std::runtime_error("two bones share a name");
        glb.joints.push_back({sk.joints[j], parent[j] < 0 ? -1 : order_of[static_cast<std::size_t>(parent[j])], sk.positions[j]});
    }
    std::size_t vertices = 0;
    for (const auto* part : parts) {
        if (!part || part->slot != "CharacterPart" || part->model != skeleton.model || part->meshes.size() != 1) throw std::runtime_error("a part of another character");
        const auto& s = part->meshes[0];
        if (s.joints != sk.joints) throw std::runtime_error("a part on another skeleton");
        vertices += s.positions.size();
        if (vertices > character_stream_vertices) throw std::runtime_error("more than " + std::to_string(character_stream_vertices) + " vertices");
        auto& mat = glb.materials.emplace_back();
        mat.name = part->name;
        mat.metallic = mat.roughness = 1.f; // (baked into the packed map)
        mat.alpha = part->location == "mask" ? 1 : part->location == "blend" ? 2 : 0;
        mat.cutoff = part->cloth > 0.f ? part->cloth : 0.5f;
        for (const auto& t : part->textures) {
            assets::SkateTexture rgba;
            rgba.width = t.width;
            rgba.height = t.height;
            rgba.rgba = assets::bc::decode(t.data.data(), t.width, t.height, t.format == items::Item::Bc3);
            if (t.role == items::Item::Image) mat.base = rgba;
            else if (t.role == items::Item::Normal) mat.normal = rgba;
            else if (t.role == items::Item::Roughness) { mat.metal_rough = rgba; mat.occlusion = std::move(rgba); }
            else if (t.role == items::Item::Emissive) { mat.emissive = std::move(rgba); mat.emissive_factor = {1, 1, 1}; }
        }
        auto& prim = glb.primitives.emplace_back();
        prim.material = static_cast<std::uint32_t>(glb.materials.size() - 1);
        prim.positions = s.positions;
        prim.uvs = s.uvs;
        prim.indices = s.indices;
        prim.has_normals = std::any_of(s.normals.begin(), s.normals.end(), [](const auto& v) { return v[0] != 0 || v[1] != 0 || v[2] != 0; });
        prim.normals = s.normals;
        for (auto& v : prim.normals) { const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 1e-6f) for (auto& c : v) c /= l; }
        prim.joints.resize(s.positions.size());
        prim.weights.resize(s.positions.size());
        for (std::size_t i = 0; i < s.positions.size(); ++i) {
            float total = 0;
            for (std::size_t k = 0; k < 4; ++k) total += s.weights[i][k];
            if (!(total > 0)) throw std::runtime_error("a point without bone weights");
            for (std::size_t k = 0; k < 4; ++k) {
                prim.joints[i][k] = static_cast<std::uint8_t>(order_of[s.joint_index[i][k]]);
                prim.weights[i][k] = s.weights[i][k] / total;
            }
        }
    }
    return glb;
}

// ---------------------------------------------------------------------------------------------------------------- custom pictures
// ==== custom pictures online ==== (user 2026-12-10: "the clients aren't streaming the custom images just the custom textures attempt to
// do this without modifying wispps server") A picture of the player's (Custom Logos: a logo, a deck or hat graphic, a tattoo, the grip;
// a PNG / JPEG, or a moving GIF / MP4) goes as an ordinary S3CI version 1 item, so the server's check_item (the Rust port's 0.3.7) takes
// it unchanged:
//   slot "CustomPicture", model = its key (0xCE63...: from the look's reference and revision, so a receiver finds it from the look's
//   stamp_png line), pack "custom-pictures", key = the file's name, location "still" / "moving";
//   a still: one picture (image role), its sheet as this game fits it (a clear border), 1024 a side;
//   a moving one: its frames sampled every frame_ms, side x side each, laid out in rows on up to six 1024 x 1024 pages (texture roles
//   0..pages-1 in turn); material = the frame count, base_under_material = frame_ms | side << 16 | pages << 32.
// A receiver checks every one of these (picture_frames) before a frame is cut out, and draws the picture under a name of its own
// ("<hash>.png" / "<hash>.gif", assets::set_streamed_cas_graphic), never a file of its own the look names.
inline constexpr std::uint64_t picture_tag = 0xCE63ull << 48;
inline constexpr std::uint32_t picture_page = 1024;
inline bool is_picture_key(std::uint64_t key) { return (key >> 48) == 0xCE63u; }
inline std::uint64_t picture_key(std::string_view reference, std::string_view revision) {
    std::uint64_t h = 0xcbf29ce484222325ull;
    const auto mix = [&](std::string_view s) { for (const char c : s) { h ^= static_cast<unsigned char>(c); h *= 0x100000001b3ull; } };
    mix(reference);
    mix("\t");
    mix(revision);
    return picture_tag | (h & 0x0000FFFFFFFFFFFFull);
}
struct WornPicture {
    std::uint64_t key = 0;
    std::string reference, revision;
    bool operator==(const WornPicture&) const = default;
};
// The fields of a profile text line.
inline std::vector<std::string_view> line_fields(std::string_view line) {
    std::vector<std::string_view> f;
    for (std::size_t p = 0; p <= line.size();) {
        const auto q = std::min(line.find('\t', p), line.size());
        f.push_back(line.substr(p, q - p));
        p = q + 1;
    }
    return f;
}
// The player's own pictures a look's stamp_png lines name (each once): "stamp_png <slot> <material> <4 numbers> <zone> <reference> <revision>".
inline std::vector<WornPicture> worn_pictures(std::string_view text) {
    std::vector<WornPicture> out;
    for (std::size_t at = 0; at < text.size();) {
        const auto end = std::min(text.find('\n', at), text.size());
        const auto line = text.substr(at, end - at);
        at = end + 1;
        if (!line.starts_with("stamp_png\t")) continue;
        const auto f = line_fields(line);
        if (f.size() != 10 || !f[8].starts_with(assets::local_cas_graphic_prefix) || !assets::is_local_cas_graphic(f[8])) continue;
        // (not the deck's or the grip's: another player's puppet rides the shared board, CasLiveSkater "a puppet rides the shared
        // board", so no game would draw them; the line stays in the look for when it does)
        if (f[1] == "SkateBoard" || f[1] == "GripGraphic") continue;
        WornPicture p{picture_key(f[8], f[9]), std::string(f[8]), std::string(f[9])};
        if (std::none_of(out.begin(), out.end(), [&](const WornPicture& o) { return o.key == p.key; })) out.push_back(std::move(p));
    }
    return out;
}
// The frame size and interval a moving picture of `ms` goes with: 512 a side while 24 frames hold it at 24 a second, else 256 while 96
// frames hold it at 12 a second or more, else 128 (384 frames, 8 a second at least: a longer one is cut there).
struct PictureTiming { std::uint32_t side = 0, frame_ms = 0; std::size_t max_frames = 0; };
inline PictureTiming picture_timing(std::uint32_t ms) {
    PictureTiming t;
    if (ms <= 24 * 42) t.side = 512, t.frame_ms = 42;
    else if (ms <= 96 * 83) t.side = 256, t.frame_ms = std::max<std::uint32_t>(42, (ms + 95) / 96);
    else t.side = 128, t.frame_ms = std::clamp<std::uint32_t>((ms + 383) / 384, 42, 125);
    const std::size_t across = picture_page / t.side;
    t.max_frames = across * across * items::MAX_TEXTURES;
    return t;
}
// The container of a picture of this game's, or none (and `why`).
inline std::optional<net::Bytes> make_picture_item(const WornPicture& p, std::string& why) {
    if (!p.reference.starts_with(assets::local_cas_graphic_prefix) || !assets::is_local_cas_graphic(p.reference) ||
        assets::local_cas_graphic_path(p.reference).empty()) {
        why = "no picture of this game's has that name";
        return std::nullopt;
    }
    items::Item it;
    it.pack = "custom-pictures";
    it.key = wire_text(p.reference.substr(assets::local_cas_graphic_prefix.size()), "_.-() ", items::MAX_STRING_KEY);
    it.slot = "CustomPicture";
    it.model = p.key;
    if (!assets::is_local_cas_video(p.reference)) {
        const auto sheet = assets::load_local_cas_graphic(p.reference, picture_page, picture_page);
        if (!sheet) { why = "it does not open"; return std::nullopt; }
        it.location = "still";
        it.textures.push_back(wire_texture(*sheet, items::Item::Image, picture_page));
    } else {
        const auto ms = assets::local_cas_movie_ms(p.reference).value_or(10000);
        const auto timing = picture_timing(ms);
        const auto movie = assets::sample_local_cas_movie(p.reference, timing.side, timing.frame_ms, static_cast<std::uint32_t>(timing.max_frames));
        if (!movie || movie->frames.empty()) { why = "its frames do not decode (" + assets::local_cas_graphic_problem(assets::local_cas_graphic_path(p.reference)) + ")"; return std::nullopt; }
        const std::size_t across = picture_page / timing.side, per_page = across * across, n = movie->frames.size();
        const std::size_t pages = (n + per_page - 1) / per_page;
        it.location = "moving";
        it.material = n;
        it.base_under_material = std::uint64_t(timing.frame_ms) | (std::uint64_t(timing.side) << 16) | (std::uint64_t(pages) << 32);
        for (std::size_t page = 0; page < pages; ++page) {
            assets::SkateTexture sheet;
            sheet.width = sheet.height = picture_page;
            sheet.rgba.assign(std::size_t(picture_page) * picture_page * 4, 0);
            for (std::size_t k = 0; k < per_page && page * per_page + k < n; ++k) {
                const auto& frame = movie->frames[page * per_page + k];
                if (frame.width != timing.side || frame.height != timing.side || frame.rgba.size() != std::size_t(timing.side) * timing.side * 4) continue;
                const std::size_t x0 = (k % across) * timing.side, y0 = (k / across) * timing.side;
                for (std::uint32_t y = 0; y < timing.side; ++y)
                    std::copy_n(frame.rgba.data() + std::size_t(y) * timing.side * 4, std::size_t(timing.side) * 4,
                                sheet.rgba.data() + ((y0 + y) * picture_page + x0) * 4);
            }
            it.textures.push_back(wire_texture(sheet, static_cast<std::uint8_t>(page), picture_page));
        }
    }
    try {
        auto bytes = items::encode_item(it);
        if (bytes.size() > items::MAX_ITEM) { why = "over 8 MiB"; return std::nullopt; }
        return bytes;
    } catch (const std::exception& e) {
        why = e.what();
        return std::nullopt;
    }
}
// A received picture's frames (its item checked by decode_item), each its own sheet; none (and `why`) when anything is not as a sender of
// this build makes it: another slot or key, a frame count, size, interval or page count out of range, pages that are not 1024 square.
struct PictureFrames { assets::StreamedCasGraphic graphic; bool moving = false; };
inline std::optional<PictureFrames> picture_frames(const items::Item& item, std::uint64_t key, std::string& why) {
    if (item.slot != "CustomPicture" || item.model != key || !is_picture_key(key) || !item.meshes.empty()) { why = "not the picture it was worn as"; return std::nullopt; }
    const auto rgba = [](const items::Item::Texture& t) {
        auto s = std::make_shared<assets::SkateTexture>();
        s->width = t.width;
        s->height = t.height;
        s->rgba = assets::bc::decode(t.data.data(), t.width, t.height, t.format == items::Item::Bc3);
        return s;
    };
    PictureFrames out;
    if (item.location == "still") {
        if (item.textures.size() != 1 || item.textures[0].role != items::Item::Image || item.material || item.base_under_material) { why = "a still that is not one picture"; return std::nullopt; }
        out.graphic.frames.push_back(rgba(item.textures[0]));
        return out;
    }
    if (item.location != "moving") { why = "neither still nor moving"; return std::nullopt; }
    const std::uint64_t b = item.base_under_material;
    const auto frame_ms = static_cast<std::uint32_t>(b & 0xFFFF), side = static_cast<std::uint32_t>((b >> 16) & 0xFFFF);
    const auto pages = static_cast<std::size_t>((b >> 32) & 0xFF);
    const auto n = static_cast<std::size_t>(item.material);
    if ((b >> 40) || frame_ms < 20 || frame_ms > 1000 || (side != 128 && side != 256 && side != 512) || pages < 1 || pages > items::MAX_TEXTURES ||
        item.textures.size() != pages) { why = "its frame size, interval or pages out of range"; return std::nullopt; }
    const std::size_t across = picture_page / side, per_page = across * across;
    if (n < 1 || n > pages * per_page || n <= (pages - 1) * per_page) { why = "its frame count does not fit its pages"; return std::nullopt; }
    std::vector<const items::Item::Texture*> by_role(pages, nullptr);
    for (const auto& t : item.textures) {
        if (t.role >= pages || by_role[t.role] || t.width != picture_page || t.height != picture_page) { why = "a page out of place"; return std::nullopt; }
        by_role[t.role] = &t;
    }
    out.moving = true;
    out.graphic.frame_ms = frame_ms;
    for (std::size_t page = 0; page < pages; ++page) {
        const auto sheet = rgba(*by_role[page]);
        for (std::size_t k = 0; k < per_page && page * per_page + k < n; ++k) {
            auto frame = std::make_shared<assets::SkateTexture>();
            frame->width = frame->height = side;
            frame->rgba.resize(std::size_t(side) * side * 4);
            const std::size_t x0 = (k % across) * side, y0 = (k / across) * side;
            for (std::uint32_t y = 0; y < side; ++y)
                std::copy_n(sheet->rgba.data() + ((y0 + y) * picture_page + x0) * 4, std::size_t(side) * 4, frame->rgba.data() + std::size_t(y) * side * 4);
            out.graphic.frames.push_back(std::move(frame));
        }
    }
    return out;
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
    // ==== full characters ==== what a player announced (null: nothing)
    const std::vector<items::ItemRef>* worn_by(std::uint64_t user) const {
        const auto it = wearing_.find(user);
        return it == wearing_.end() ? nullptr : &it->second;
    }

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
