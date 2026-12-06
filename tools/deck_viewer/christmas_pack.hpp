// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// ==== christmas ==== The Christmas pack (docs/MODDING.md "Christmas", research/modding/CHRISTMAS.md): a plain .sce mod of type
// "christmas" that holds the decorations' models and where they stand:
//
//   info.json              "type": "christmas"
//   mod/models/christmas_tree.glb   the tree (a static glTF binary: positions, normals, UVs, base colour, alpha, emission; empty nodes
//                                   named "light..." mark its fairy lights, drawn as bulb cards; tools/christmas/make_tree_glb.py)
//   mod/textures/bulb_card.png      optional: a light bulb as a glowing card (white: the bulb's colour tints it; drawn added to the
//                                   picture, facing the camera); without it the game's own (default_card, tools/christmas/make_bulb_card.py)
//   mod/placements.txt              the trees and strings of lights (modding/include/skate3/modding/christmas.hpp)
//
// The launcher copies the enabled pack into gamedata\christmas\<id>; the playtest layout passes that folder as --christmas-dir. The
// game reads the first folder there (by name) whose info.json says "christmas". The tree's materials and textures are added to every
// world as it loads (DebugViewerOptions::decoration_shell); the trees and wires of the world the player is in are drawn from one buffer
// (VulkanRenderer::upload_decorations), rebuilt only when they change, each culled per frame. The bulbs are cards (user, 2026-12-06:
// "could we not render png cards for the bulbs instead of actual meshes and just billboard em"), built each frame for the bulbs in
// front of the camera (main.cpp, DebugViewer::set_decoration_cards): 6 vertices a bulb.
#include <skate3/assets/custom_cosmetics.hpp>
#include <skate3/assets/skate_map.hpp>
#include <skate3/io/long_path.hpp>
#include <skate3/modding/christmas.hpp>
#include <skate3/render/vk_renderer.hpp>
#include <skate3/replay/studio/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace skate3::viewer::christmas_pack {

namespace xm = skate3::modding::christmas;

// ---- a static .glb ----
struct GlbMaterial {
    std::string name;
    std::array<float, 4> base{1.f, 1.f, 1.f, 1.f}; // baseColorFactor (linear)
    int base_image = -1;                           // images[] index of baseColorTexture
    std::uint32_t alpha_mode = 0;                  // 0 opaque, 1 mask (BLEND is read as mask: decorations draw opaque or cut out)
    float cutoff = .5f;
    std::array<float, 3> emission{};               // emissiveFactor
    int emission_image = -1;
};
struct GlbModel {
    std::vector<assets::SkateVertex> vertices; // material: one-based into `materials` (0 = the default material)
    std::vector<std::uint32_t> indices;
    std::vector<GlbMaterial> materials;
    std::vector<std::optional<assets::SkateTexture>> images; // decoded embedded PNG / JPEG (nullopt: not readable)
    std::array<float, 3> min{}, max{};
    std::vector<std::array<float, 3>> lights; // empty nodes named "light..." (the model's fairy lights): where they are
};

namespace detail {
namespace json = skate3::replay::studio::json;
using Matrix = std::array<float, 16>; // column-major, as glTF

inline Matrix identity() { return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; }
inline Matrix multiply(const Matrix& a, const Matrix& b) {
    Matrix r{};
    for (int c = 0; c < 4; ++c)
        for (int row = 0; row < 4; ++row) {
            float s = 0.f;
            for (int k = 0; k < 4; ++k) s += a[k * 4 + row] * b[c * 4 + k];
            r[c * 4 + row] = s;
        }
    return r;
}
inline Matrix local(const json::Value& node) {
    if (const auto* m = node.get("matrix"); m && m->is_array() && m->a.size() == 16) {
        Matrix r{};
        for (int i = 0; i < 16; ++i) r[i] = static_cast<float>(m->a[i].n);
        return r;
    }
    const auto vec = [&](const char* key, std::array<float, 4> fallback, std::size_t n) {
        if (const auto* v = node.get(key); v && v->is_array() && v->a.size() == n)
            for (std::size_t i = 0; i < n; ++i) fallback[i] = static_cast<float>(v->a[i].n);
        return fallback;
    };
    const auto t = vec("translation", {0, 0, 0, 0}, 3), s = vec("scale", {1, 1, 1, 0}, 3), q = vec("rotation", {0, 0, 0, 1}, 4);
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    Matrix r{1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y), 0,
             2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x), 0,
             2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y), 0,
             t[0], t[1], t[2], 1};
    for (int c = 0; c < 3; ++c) for (int row = 0; row < 3; ++row) r[c * 4 + row] *= s[c];
    return r;
}

struct Reader {
    const json::Value& doc;
    std::span<const std::uint8_t> bin;
    // An accessor's elements as floats (normalized integers scaled to 0..1): `width` floats each.
    std::vector<float> floats(std::size_t accessor, std::size_t width) const {
        const auto& acc = doc.get("accessors")->a.at(accessor);
        const auto count = static_cast<std::size_t>(acc.number("count", 0));
        const auto type = static_cast<int>(acc.number("componentType", 0));
        const bool normalized = acc.boolean("normalized", false);
        const std::size_t size = type == 5126 || type == 5125 ? 4 : type == 5123 || type == 5122 ? 2 : type == 5121 || type == 5120 ? 1 : 0;
        if (!size || count > (8u << 20)) throw std::runtime_error("accessor " + std::to_string(accessor) + ": unsupported");
        const auto* view_index = acc.get("bufferView");
        std::vector<float> out(count * width, 0.f);
        if (!view_index) return out; // all zero (sparse accessors are not read)
        const auto& view = doc.get("bufferViews")->a.at(static_cast<std::size_t>(view_index->n));
        const std::size_t stride = static_cast<std::size_t>(view.number("byteStride", 0)) ? static_cast<std::size_t>(view.number("byteStride", 0)) : size * width;
        const std::size_t start = static_cast<std::size_t>(view.number("byteOffset", 0)) + static_cast<std::size_t>(acc.number("byteOffset", 0));
        const std::size_t view_end = static_cast<std::size_t>(view.number("byteOffset", 0)) + static_cast<std::size_t>(view.number("byteLength", 0));
        if (count && (start + stride * (count - 1) + size * width > std::min(view_end, bin.size())))
            throw std::runtime_error("accessor " + std::to_string(accessor) + " runs past its buffer");
        for (std::size_t i = 0; i < count; ++i)
            for (std::size_t k = 0; k < width; ++k) {
                const auto* p = bin.data() + start + stride * i + size * k;
                float v = 0.f;
                switch (type) {
                case 5126: std::memcpy(&v, p, 4); break;
                case 5125: { std::uint32_t u; std::memcpy(&u, p, 4); v = static_cast<float>(u); break; }
                case 5123: { std::uint16_t u; std::memcpy(&u, p, 2); v = normalized ? u / 65535.f : u; break; }
                case 5122: { std::int16_t u; std::memcpy(&u, p, 2); v = normalized ? std::max(u / 32767.f, -1.f) : u; break; }
                case 5121: v = normalized ? *p / 255.f : *p; break;
                case 5120: { const auto u = static_cast<std::int8_t>(*p); v = normalized ? std::max(u / 127.f, -1.f) : u; break; }
                }
                out[i * width + k] = std::isfinite(v) ? v : 0.f;
            }
        return out;
    }
    std::vector<std::uint32_t> indices(std::size_t accessor) const {
        const auto& acc = doc.get("accessors")->a.at(accessor);
        const auto type = static_cast<int>(acc.number("componentType", 0));
        const auto count = static_cast<std::size_t>(acc.number("count", 0));
        if (type != 5125 && type != 5123 && type != 5121) throw std::runtime_error("indices of an unsupported type");
        const auto* view_index = acc.get("bufferView");
        if (!view_index || count > (24u << 20)) throw std::runtime_error("indices unreadable");
        const auto& view = doc.get("bufferViews")->a.at(static_cast<std::size_t>(view_index->n));
        const std::size_t size = type == 5125 ? 4 : type == 5123 ? 2 : 1;
        const std::size_t start = static_cast<std::size_t>(view.number("byteOffset", 0)) + static_cast<std::size_t>(acc.number("byteOffset", 0));
        if (start + size * count > bin.size()) throw std::runtime_error("indices run past the buffer");
        std::vector<std::uint32_t> out(count);
        for (std::size_t i = 0; i < count; ++i) {
            const auto* p = bin.data() + start + size * i;
            if (size == 4) std::memcpy(&out[i], p, 4);
            else if (size == 2) { std::uint16_t u; std::memcpy(&u, p, 2); out[i] = u; }
            else out[i] = *p;
        }
        return out;
    }
};
} // namespace detail

// Reads a static glTF binary (no skins or animation are used): every mesh node of the default scene, in world space (node transforms
// applied), its triangles, base colour, alpha and emission. Throws std::runtime_error on a file it cannot read.
inline GlbModel read_glb(const std::filesystem::path& path) {
    namespace json = detail::json;
    std::error_code ec;
    const auto size = skate3::io::file_size(path, ec);
    if (ec || size < 20 || size > (96u << 20)) throw std::runtime_error("not a readable .glb (missing or over 96 MiB)");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    {
        skate3::io::ifstream in(path, std::ios::binary);
        if (!in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size))) throw std::runtime_error("could not be read");
    }
    const auto u32 = [&](std::size_t at) { std::uint32_t v; std::memcpy(&v, bytes.data() + at, 4); return v; };
    if (u32(0) != 0x46546C67u || u32(4) != 2u) throw std::runtime_error("not a glTF 2.0 binary");
    std::string_view text;
    std::span<const std::uint8_t> bin;
    for (std::size_t at = 12; at + 8 <= bytes.size();) {
        const std::size_t length = u32(at), kind = u32(at + 4);
        if (at + 8 + length > bytes.size()) break;
        if (kind == 0x4E4F534Au && text.empty()) text = std::string_view(reinterpret_cast<const char*>(bytes.data() + at + 8), length);
        else if (kind == 0x004E4942u && bin.empty()) bin = std::span<const std::uint8_t>(bytes.data() + at + 8, length);
        at += 8 + ((length + 3) & ~std::size_t{3});
    }
    if (text.empty()) throw std::runtime_error("no JSON chunk");
    const json::Value doc = json::parse(text);
    if (!doc.is_object() || !doc.get("accessors") || !doc.get("meshes") || !doc.get("nodes")) throw std::runtime_error("no meshes");
    const detail::Reader reader{doc, bin};
    GlbModel model;
    // images (embedded bytes only), then materials
    std::vector<int> texture_image;
    if (const auto* textures = doc.get("textures"); textures && textures->is_array())
        for (const auto& t : textures->a) texture_image.push_back(static_cast<int>(t.number("source", -1)));
    if (const auto* images = doc.get("images"); images && images->is_array())
        for (const auto& image : images->a) {
            std::optional<assets::SkateTexture> decoded;
            if (const auto* view_index = image.get("bufferView")) {
                const auto& view = doc.get("bufferViews")->a.at(static_cast<std::size_t>(view_index->n));
                const auto start = static_cast<std::size_t>(view.number("byteOffset", 0)), length = static_cast<std::size_t>(view.number("byteLength", 0));
                if (start + length <= bin.size()) decoded = assets::decode_image_memory(bin.subspan(start, length));
                if (decoded) decoded->name = image.string("name", "image");
            }
            model.images.push_back(std::move(decoded));
        }
    const auto image_of = [&](const json::Value* ref) {
        if (!ref) return -1;
        const auto t = static_cast<int>(ref->number("index", -1));
        return t >= 0 && t < static_cast<int>(texture_image.size()) ? texture_image[static_cast<std::size_t>(t)] : -1;
    };
    if (const auto* materials = doc.get("materials"); materials && materials->is_array())
        for (const auto& m : materials->a) {
            GlbMaterial out;
            out.name = m.string("name", "material");
            if (const auto* pbr = m.get("pbrMetallicRoughness")) {
                if (const auto* f = pbr->get("baseColorFactor"); f && f->is_array() && f->a.size() == 4)
                    for (std::size_t i = 0; i < 4; ++i) out.base[i] = static_cast<float>(f->a[i].n);
                out.base_image = image_of(pbr->get("baseColorTexture"));
            }
            const auto mode = m.string("alphaMode", "OPAQUE");
            out.alpha_mode = mode == "OPAQUE" ? 0u : 1u;
            out.cutoff = static_cast<float>(m.number("alphaCutoff", mode == "BLEND" ? .45 : .5));
            if (const auto* f = m.get("emissiveFactor"); f && f->is_array() && f->a.size() == 3)
                for (std::size_t i = 0; i < 3; ++i) out.emission[i] = static_cast<float>(f->a[i].n);
            out.emission_image = image_of(m.get("emissiveTexture"));
            model.materials.push_back(std::move(out));
        }
    // nodes of the scene, depth first, with their transforms
    std::vector<std::pair<std::size_t, detail::Matrix>> stack;
    const auto& nodes = doc.get("nodes")->a;
    const auto* scenes = doc.get("scenes");
    const auto scene = static_cast<std::size_t>(doc.number("scene", 0));
    if (scenes && scenes->is_array() && scene < scenes->a.size()) {
        if (const auto* roots = scenes->a[scene].get("nodes"); roots && roots->is_array())
            for (auto it = roots->a.rbegin(); it != roots->a.rend(); ++it) stack.push_back({static_cast<std::size_t>(it->n), detail::identity()});
    } else for (std::size_t i = nodes.size(); i-- > 0;) stack.push_back({i, detail::identity()});
    model.min = {INFINITY, INFINITY, INFINITY};
    model.max = {-INFINITY, -INFINITY, -INFINITY};
    std::size_t visited = 0;
    while (!stack.empty()) {
        const auto [index, parent] = stack.back();
        stack.pop_back();
        if (index >= nodes.size() || ++visited > 100000) continue;
        const auto& node = nodes[index];
        const auto world = detail::multiply(parent, detail::local(node));
        if (const auto* children = node.get("children"); children && children->is_array())
            for (auto it = children->a.rbegin(); it != children->a.rend(); ++it) stack.push_back({static_cast<std::size_t>(it->n), world});
        const auto* mesh_index = node.get("mesh");
        if (!mesh_index) {
            if (node.string("name").rfind("light", 0) == 0 && model.lights.size() < 4096) model.lights.push_back({world[12], world[13], world[14]});
            continue;
        }
        const auto& mesh = doc.get("meshes")->a.at(static_cast<std::size_t>(mesh_index->n));
        const auto* primitives = mesh.get("primitives");
        if (!primitives || !primitives->is_array()) continue;
        for (const auto& primitive : primitives->a) {
            if (static_cast<int>(primitive.number("mode", 4)) != 4) continue; // triangles only
            const auto* attributes = primitive.get("attributes");
            const auto* position = attributes ? attributes->get("POSITION") : nullptr;
            if (!position) continue;
            const auto p = reader.floats(static_cast<std::size_t>(position->n), 3);
            const auto* normal_ref = attributes->get("NORMAL");
            const auto* uv_ref = attributes->get("TEXCOORD_0");
            const auto n = normal_ref ? reader.floats(static_cast<std::size_t>(normal_ref->n), 3) : std::vector<float>{};
            const auto uv = uv_ref ? reader.floats(static_cast<std::size_t>(uv_ref->n), 2) : std::vector<float>{};
            const std::size_t count = p.size() / 3;
            if (model.vertices.size() + count > (4u << 20)) throw std::runtime_error("more than 4 million vertices");
            auto idx = primitive.get("indices") ? reader.indices(static_cast<std::size_t>(primitive.get("indices")->n)) : std::vector<std::uint32_t>{};
            if (!primitive.get("indices")) for (std::uint32_t i = 0; i < count; ++i) idx.push_back(i);
            const auto material = static_cast<std::uint32_t>(primitive.number("material", -1) + 1); // one-based, 0 = default
            const auto first = static_cast<std::uint32_t>(model.vertices.size());
            for (std::size_t i = 0; i < count; ++i) {
                assets::SkateVertex v{};
                const float x = p[i * 3], y = p[i * 3 + 1], z = p[i * 3 + 2];
                for (int r = 0; r < 3; ++r) {
                    v.position[r] = world[r] * x + world[4 + r] * y + world[8 + r] * z + world[12 + r];
                    model.min[r] = std::min(model.min[r], v.position[r]);
                    model.max[r] = std::max(model.max[r], v.position[r]);
                }
                std::array<float, 3> nn{0.f, 1.f, 0.f};
                if (n.size() == p.size()) {
                    for (int r = 0; r < 3; ++r) nn[r] = world[r] * n[i * 3] + world[4 + r] * n[i * 3 + 1] + world[8 + r] * n[i * 3 + 2];
                    const float l = std::sqrt(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]);
                    if (l > 1e-8f) for (auto& c : nn) c /= l;
                }
                std::memcpy(v.normal, nn.data(), sizeof v.normal);
                if (uv.size() == count * 2) { v.uv[0] = uv[i * 2]; v.uv[1] = uv[i * 2 + 1]; }
                v.material = material;
                model.vertices.push_back(v);
            }
            for (std::size_t t = 0; t + 2 < idx.size(); t += 3) {
                if (idx[t] >= count || idx[t + 1] >= count || idx[t + 2] >= count) continue;
                model.indices.insert(model.indices.end(), {first + idx[t], first + idx[t + 1], first + idx[t + 2]});
            }
        }
    }
    if (model.indices.empty()) throw std::runtime_error("no triangles");
    return model;
}

// ---- the pack ----
struct Pack {
    std::filesystem::path folder;
    std::string id, name, version;
    std::filesystem::path tree;       // mod/models/christmas_tree.glb
    std::filesystem::path card;       // mod/textures/bulb_card.png (empty: the game's own card)
    std::string placements;           // mod/placements.txt (empty when it has none)
};

// The folders a game looks in: the ones it was given (--christmas-dir; the playtest layout passes gamedata\christmas), else `christmas`
// beside the exe (where the build copies the pack) and local\christmas.
inline std::vector<std::filesystem::path> roots(const std::vector<std::filesystem::path>& given, const std::filesystem::path& exe_dir) {
    if (!given.empty()) return given;
    std::vector<std::filesystem::path> r;
    if (!exe_dir.empty()) r.push_back(exe_dir / "christmas");
    r.push_back(std::filesystem::path("local") / "christmas");
    return r;
}

namespace detail {
inline std::string read_text(const std::filesystem::path& file, std::size_t most) {
    std::error_code ec;
    if (!skate3::io::is_regular_file(file, ec) || skate3::io::file_size(file, ec) > most) return {};
    skate3::io::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
inline std::optional<Pack> read(const std::filesystem::path& folder, std::string& problem) {
    std::error_code ec;
    json::Value info;
    try {
        info = json::parse(read_text(folder / "info.json", 1u << 20));
    } catch (const std::exception& e) { problem = "info.json " + std::string(e.what()); return std::nullopt; }
    if (!info.is_object() || info.string("type") != "christmas") return std::nullopt;
    Pack p;
    p.folder = folder;
    p.id = info.string("id", folder.filename().string());
    p.name = info.string("name", p.id);
    p.version = info.string("version");
    const auto models = folder / "mod" / "models";
    if (skate3::io::is_regular_file(models / "christmas_tree.glb", ec)) p.tree = models / "christmas_tree.glb";
    if (skate3::io::is_regular_file(folder / "mod" / "textures" / "bulb_card.png", ec)) p.card = folder / "mod" / "textures" / "bulb_card.png";
    p.placements = read_text(folder / "mod" / "placements.txt", 16u << 20);
    if (p.tree.empty()) problem = "mod/models needs christmas_tree.glb";
    return p;
}
} // namespace detail

// Finds the Christmas pack once a process (the first call's folders count). nullopt without one.
inline const std::optional<Pack>& load(const std::vector<std::filesystem::path>& folders) {
    static const std::optional<Pack> found = [&]() -> std::optional<Pack> {
        for (const auto& root : folders) {
            std::error_code ec;
            if (root.empty() || !skate3::io::is_directory(root, ec)) continue;
            std::vector<std::filesystem::path> candidates;
            if (skate3::io::is_regular_file(root / "info.json", ec)) candidates.push_back(root);
            std::vector<std::filesystem::path> sub;
            for (skate3::io::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
                std::error_code fe;
                if (skate3::io::is_directory(it->path(), fe)) sub.push_back(it->path());
            }
            std::sort(sub.begin(), sub.end());
            candidates.insert(candidates.end(), sub.begin(), sub.end());
            for (const auto& folder : candidates) {
                std::string problem;
                auto pack = detail::read(folder, problem);
                if (!problem.empty()) std::cout << "CHRISTMAS pack " << folder.filename().string() << ": " << problem << '\n';
                if (!pack) continue;
                std::cout << "CHRISTMAS pack \"" << pack->name << "\" " << pack->version << " from " << folder.string() << '\n';
                return pack;
            }
        }
        std::cout << "CHRISTMAS no Christmas pack (install Christmas.sce in the launcher): no decorations\n";
        return std::nullopt;
    }();
    return found;
}

// ---- the models in the world ----
// The pack's models made ready for the renderer: `shell` holds their textures and materials (merged into each world as it loads, after
// which the world's material ids of shell material k are base + k); the vertices below use the shell's one-based material ids.
struct Decor {
    assets::SkateMap shell;
    std::vector<assets::SkateVertex> tree_vertices;
    std::vector<std::uint32_t> tree_indices;
    // what a tree casts its shadow with (HOST): its lit triangles (no glowing ones: the garland's bulbs sit inside the tree), and of a
    // cut-out material (the needle cards) every other pair; about half the tree, drawn once per shadow tile
    std::vector<std::uint32_t> tree_shadow_indices;
    float tree_height = 2.9f;
    std::vector<std::array<float, 3>> tree_lights; // the tree's fairy lights (model space): bulb cards on every tree
    std::uint32_t wire = 0;        // the wire's material (shell id)
    std::uint32_t star = 0;        // the card tree's star (shell id, glowing gold)
    assets::SkateTexture card;     // a bulb's card (RGBA, white: tinted by the bulb's colour, added to the picture)
    struct CardTreeModel {          // the fir of the pine texture's cards (make_card_tree, below), built once
        std::vector<assets::SkateVertex> vertices;
        std::vector<std::uint32_t> indices;
        std::vector<std::array<float, 3>> lights;
    } card_tree;
};

// ---- the trees, Skate 3's way ----
// User, 2026-12-06: "use skate 3s existing ways of building trees in the map and its textures with the alphas". University's hill pines
// (RECOVERED, data: material sur_Foliage_LongTree_01_D, effect environmentsimple.alphatest) are a bark trunk and alpha-tested branch
// cards over ONE texture, 0x00007dc803e3870a: the bark in the strip u 0 .. 0.255, one pine branch sprig in u 0.28 .. 1 hanging from its
// stem at (0.617, 0) to v 0.98 (512 x 512 in the Tex stream, 64 x 64 resident). The Christmas tree is built the same way, from that
// texture (read at run time: DebugViewerOptions::decoration_tree_texture), in a fir's shape: a tapered trunk, whorls of crossed drooping
// branch cards shorter towards the top, a glowing star and fairy lights. HOST: the shape and its numbers.
struct RetailTreeTexture {
    const char* district;
    const char* key;
    float x, z;   // where a pine stands (the Tex cell there holds the texture)
    float cutoff; // the alpha test
};
inline constexpr RetailTreeTexture kPineTexture{"University", "0x00007dc803e3870a", -606.f, -910.f, .5f};

struct CardTree {
    std::vector<assets::SkateVertex> vertices; // material 1: the pine texture's material; 2: the star
    std::vector<std::uint32_t> indices;
    std::vector<std::array<float, 3>> lights;  // the fairy lights (model space)
    float height = 2.9f;
};

// The fir, 2.9 m to the top of the star at scale 1, standing on its origin (deterministic: a fixed seed).
inline CardTree make_card_tree() {
    CardTree t;
    std::uint32_t seed = 20261206u;
    const auto random = [&] { seed = seed * 1664525u + 1013904223u; return static_cast<float>(seed >> 8) / 16777216.f; }; // 0..1
    const auto add = [&](const std::array<float, 3>& p, const std::array<float, 3>& n, float u, float v, std::uint32_t material) {
        assets::SkateVertex out{};
        for (int k = 0; k < 3; ++k) { out.position[k] = p[static_cast<std::size_t>(k)]; out.normal[k] = n[static_cast<std::size_t>(k)]; }
        out.uv[0] = u;
        out.uv[1] = v;
        out.material = material;
        t.vertices.push_back(out);
        return static_cast<std::uint32_t>(t.vertices.size() - 1);
    };
    const auto norm = [](std::array<float, 3> a) {
        const float l = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
        if (l > 1e-6f) for (auto& c : a) c /= l;
        return a;
    };
    constexpr float H = 2.75f, kTop = .96f;                     // the foliage to H * kTop; the star above
    constexpr float kBarkU = .25f, kSprigLeft = .285f, kSprigRight = .995f, kStemU = .617f, kSprigBottom = .975f;
    // the trunk: 7 sides, tapering, the bark strip round it (v repeats every 1.2 m)
    {
        constexpr int sides = 7;
        const float r0 = .075f, r1 = .02f, y1 = H * .9f;
        for (int k = 0; k < sides; ++k) {
            const float a0 = 6.2831853f * k / sides, a1 = 6.2831853f * (k + 1) / sides;
            const float u0 = kBarkU * k / sides, u1 = kBarkU * (k + 1) / sides;
            const std::array<float, 3> n0{std::cos(a0), 0.f, std::sin(a0)}, n1{std::cos(a1), 0.f, std::sin(a1)};
            const auto b0 = add({r0 * n0[0], 0.f, r0 * n0[2]}, n0, u0, 0.f, 1), b1 = add({r0 * n1[0], 0.f, r0 * n1[2]}, n1, u1, 0.f, 1);
            const auto t0 = add({r1 * n0[0], y1, r1 * n0[2]}, n0, u0, y1 / 1.2f, 1), t1 = add({r1 * n1[0], y1, r1 * n1[2]}, n1, u1, y1 / 1.2f, 1);
            t.indices.insert(t.indices.end(), {b0, t0, b1, b1, t0, t1});
        }
    }
    // a branch card: its stem at `at`, hanging along `along` for `length`, `across` its width's direction
    const auto card = [&](const std::array<float, 3>& at, const std::array<float, 3>& along, const std::array<float, 3>& across, float length) {
        const float width = length * (kSprigRight - kSprigLeft) / kSprigBottom;
        const float left = width * (kStemU - kSprigLeft) / (kSprigRight - kSprigLeft), right = width - left;
        // foliage normals: out from the trunk and up (soft, round lighting rather than the flat card's)
        const auto normal = [&](const std::array<float, 3>& p) { return norm({p[0], .55f * std::sqrt(p[0] * p[0] + p[2] * p[2]) + .2f, p[2]}); };
        std::array<std::array<float, 3>, 4> c{};
        for (int k = 0; k < 3; ++k) {
            const auto i = static_cast<std::size_t>(k);
            c[0][i] = at[i] - across[i] * left;
            c[1][i] = at[i] + across[i] * right;
            c[2][i] = at[i] + along[i] * length + across[i] * right;
            c[3][i] = at[i] + along[i] * length - across[i] * left;
        }
        const auto v0 = add(c[0], normal(c[0]), kSprigLeft, 0.f, 1), v1 = add(c[1], normal(c[1]), kSprigRight, 0.f, 1);
        const auto v2 = add(c[2], normal(c[2]), kSprigRight, kSprigBottom, 1), v3 = add(c[3], normal(c[3]), kSprigLeft, kSprigBottom, 1);
        t.indices.insert(t.indices.end(), {v0, v1, v2, v0, v2, v3});
    };
    // the whorls: from 0.3 H up, branch reach shrinking towards the top, the lower ones drooping more
    constexpr int whorls = 15;
    const float y0 = H * .28f, y1 = H * .9f, reach0 = 1.05f, reach1 = .2f;
    for (int w = 0; w < whorls; ++w) {
        const float s = static_cast<float>(w) / (whorls - 1); // 0 bottom .. 1 top
        const float y = y0 + (y1 - y0) * s;
        const float reach = reach0 + (reach1 - reach0) * std::pow(s, .85f);
        const int branches = static_cast<int>(std::lround(8.f - 4.f * s));
        const float turn = 2.39996f * static_cast<float>(w); // the golden angle a whorl
        for (int b = 0; b < branches; ++b) {
            const float a = turn + 6.2831853f * (b + .3f * (random() - .5f)) / branches;
            const float droop = (.62f - .3f * s) + .12f * (random() - .5f); // radians below level
            const float length = reach * (.9f + .2f * random());
            const std::array<float, 3> out{std::cos(a), 0.f, std::sin(a)};
            const std::array<float, 3> along = norm({out[0] * std::cos(droop), -std::sin(droop) + .15f, out[2] * std::cos(droop)});
            const std::array<float, 3> side{-out[2], 0.f, out[0]};
            // the crossed card: across the branch, and up through it
            std::array<float, 3> up{along[1] * side[2] - along[2] * side[1], along[2] * side[0] - along[0] * side[2], along[0] * side[1] - along[1] * side[0]};
            up = norm(up);
            const std::array<float, 3> at{out[0] * .03f, y + .04f * (random() - .5f), out[2] * .03f};
            card(at, along, side, length);
            card(at, along, up, length * .85f);
        }
    }
    // the top: three short sprigs pointing up round the leader
    for (int k = 0; k < 3; ++k) {
        const float a = 2.094f * k + .4f;
        const std::array<float, 3> along = norm({.25f * std::cos(a), -1.f, .25f * std::sin(a)});
        const std::array<float, 3> side{-std::sin(a), 0.f, std::cos(a)};
        card({0.f, H * kTop, 0.f}, along, side, .5f); // hanging down from the top: the sprig's stem at the tip
    }
    // the star (glowing, both faces) on the tip
    {
        const float cy = H * kTop + .12f, outer = .13f, inner = .055f, depth = .022f;
        std::array<std::array<float, 3>, 10> ring{};
        for (int k = 0; k < 10; ++k) {
            const float a = 1.5707963f + 6.2831853f * k / 10.f, r = k % 2 == 0 ? outer : inner;
            ring[static_cast<std::size_t>(k)] = {r * std::cos(a), cy + r * std::sin(a), 0.f};
        }
        for (const float side : {1.f, -1.f}) {
            const auto centre = add({0.f, cy, depth * side}, {0.f, 0.f, side}, .5f, .5f, 2);
            for (int k = 0; k < 10; ++k) {
                const auto a = add(ring[static_cast<std::size_t>(k)], {0.f, 0.f, side}, .5f, .5f, 2);
                const auto b = add(ring[static_cast<std::size_t>((k + 1) % 10)], {0.f, 0.f, side}, .5f, .5f, 2);
                if (side > 0.f) t.indices.insert(t.indices.end(), {centre, a, b}); else t.indices.insert(t.indices.end(), {centre, b, a});
            }
        }
        t.height = cy + outer;
    }
    // the fairy lights: a spiral round the cone, just inside its reach
    constexpr int lights = 40;
    for (int k = 0; k < lights; ++k) {
        const float s = (k + .5f) / lights;
        const float y = y0 + (y1 - y0) * s;
        const float reach = (reach0 + (reach1 - reach0) * std::pow(s, .85f)) * .62f + .05f;
        const float a = 6.2831853f * 4.5f * s + .4f;
        t.lights.push_back({reach * std::cos(a), y - .12f, reach * std::sin(a)});
    }
    return t;
}

// A bulb's card and its glow, in kCardHalf x 2 metres: the bulb (a C9 glass, 1.0) a little below the middle, where it hangs from the wire,
// in a soft halo that fades out before the card's edge. tools/christmas/make_bulb_card.py writes the same picture as a PNG.
inline constexpr float kCardHalf = .16f;    // half the card's size (metres)
inline constexpr float kTreeCardHalf = .085f; // a tree's fairy light's card (at scale 1: it grows with the tree)
inline constexpr float kCardDrop = .045f;   // the card's middle below the wire
inline constexpr float kCardStrength = 1.6f; // the bulb colour's multiplier (the bulb clips to its colour, the halo carries it) ...
inline constexpr float kCardLuma = .45f;    // ... lowered for a colour brighter than this (a white bulb would glow twice a red one's)
inline std::array<float, 3> card_colour(const std::array<float, 3>& c) {
    const float luma = .2126f * c[0] + .7152f * c[1] + .0722f * c[2];
    const float k = kCardStrength * std::min(1.f, kCardLuma / std::max(luma, 1e-3f));
    return {c[0] * k, c[1] * k, c[2] * k};
}
inline assets::SkateTexture default_card(std::uint32_t size = 128) {
    assets::SkateTexture t;
    t.name = "christmas:bulb_card";
    t.width = t.height = size;
    t.rgba.resize(std::size_t(size) * size * 4);
    for (std::uint32_t py = 0; py < size; ++py)
        for (std::uint32_t px = 0; px < size; ++px) {
            const float x = (px + .5f) / size * 2.f - 1.f, y = 1.f - (py + .5f) / size * 2.f; // -1..1, y up
            const float bx = x / .13f, by = (y + .05f) / .22f;
            const float bulb = std::clamp((1.f - std::sqrt(bx * bx + by * by)) / .25f, 0.f, 1.f);
            const float r = std::sqrt(x * x + y * y);
            const float halo = (.5f * std::exp(-(r / .25f) * (r / .25f)) + .12f * std::exp(-(r / .6f) * (r / .6f))) *
                               std::clamp((1.f - r) / .15f, 0.f, 1.f);
            const auto v = static_cast<std::uint8_t>(std::lround(std::clamp(bulb + halo, 0.f, 1.f) * 255.f));
            auto* out = &t.rgba[(std::size_t(py) * size + px) * 4];
            out[0] = out[1] = out[2] = out[3] = v;
        }
    return t;
}

namespace detail {
// The game's textures store the square root of linear light (custom_map.cpp colour_texture).
inline std::uint32_t colour_texture(assets::SkateMap& shell, const std::array<float, 4>& c, const std::string& name) {
    assets::SkateTexture t;
    t.name = name;
    t.width = t.height = 1;
    for (int i = 0; i < 3; ++i) t.rgba.push_back(static_cast<std::uint8_t>(std::lround(std::clamp(std::sqrt(std::max(c[i], 0.f)), 0.f, 1.f) * 255.f)));
    t.rgba.push_back(static_cast<std::uint8_t>(std::lround(std::clamp(c[3], 0.f, 1.f) * 255.f)));
    shell.textures.push_back(std::move(t));
    return static_cast<std::uint32_t>(shell.textures.size());
}
inline std::uint32_t white(assets::SkateMap& shell) {
    for (std::size_t i = 0; i < shell.textures.size(); ++i) if (shell.textures[i].name == "christmas:white") return static_cast<std::uint32_t>(i + 1);
    return colour_texture(shell, {1.f, 1.f, 1.f, 1.f}, "christmas:white");
}
// A glowing material: the custom maps' emission (custom_map.cpp): the retail lit signs' program incandescent.default, i_diffuse = the
// glow scaled so its brightest channel reaches full brightness (the program brightens about 4x), unlit, bright by day and night, and it
// blooms (host_emissive keeps it out of the sky tint, Dynamic Lighting and the lamp light).
constexpr float kIncandescentGain = 4.f;
inline std::uint32_t glow_material(assets::SkateMap& shell, const std::string& name, std::uint32_t texture) {
    assets::SkateMaterial m;
    m.name = name;
    m.colour = {1.f, 1.f, 1.f};
    m.roughness = 1.f;
    m.textures[0] = texture;
    m.textures[1] = white(shell);
    m.emissive = 1.f;
    m.host_emissive = true;
    assets::RetailMaterial retail;
    retail.shader = "incandescent.default";
    retail.bindings.push_back({"diffuse", m.textures[0], 0, false, false});
    retail.bindings.push_back({"lightmap", m.textures[1], 1, true, true});
    m.retail = std::move(retail);
    shell.materials.push_back(std::move(m));
    return static_cast<std::uint32_t>(shell.materials.size());
}
inline std::uint32_t glow_colour(assets::SkateMap& shell, const std::array<float, 3>& c, const std::string& name) {
    const float peak = std::max({c[0], c[1], c[2], 1e-6f});
    const float k = 1.f / (peak * kIncandescentGain);
    return glow_material(shell, name, colour_texture(shell, {c[0] * k, c[1] * k, c[2] * k, 1.f}, name + ":glow"));
}
// A lit material, as the object dropper's props: the sun + ambient path (no lightmap), its base colour texture (or colour), cut out by
// its alpha when the model says MASK.
inline std::uint32_t lit_material(assets::SkateMap& shell, const std::string& name, std::uint32_t texture, std::uint32_t alpha_mode, float cutoff) {
    assets::SkateMaterial m;
    m.name = name;
    m.colour = {1.f, 1.f, 1.f};
    m.roughness = .85f;
    m.textures[0] = texture;
    m.alpha_mode = alpha_mode;
    m.alpha_cutoff = cutoff;
    m.host_dynamic_lit = true;
    shell.materials.push_back(std::move(m));
    return static_cast<std::uint32_t>(shell.materials.size());
}
// A model's materials into the shell; returns each model material's shell id (index 0: the default material).
inline std::vector<std::uint32_t> add_materials(assets::SkateMap& shell, GlbModel& model, const std::string& prefix) {
    std::vector<std::uint32_t> image_ids(model.images.size(), 0);
    const auto image = [&](int i) -> std::uint32_t {
        if (i < 0 || i >= static_cast<int>(model.images.size()) || !model.images[static_cast<std::size_t>(i)]) return 0;
        auto& id = image_ids[static_cast<std::size_t>(i)];
        if (!id) {
            auto t = *model.images[static_cast<std::size_t>(i)];
            t.name = prefix + ":" + t.name;
            shell.textures.push_back(std::move(t));
            id = static_cast<std::uint32_t>(shell.textures.size());
        }
        return id;
    };
    std::vector<std::uint32_t> ids{lit_material(shell, prefix + ":default", colour_texture(shell, {.8f, .8f, .8f, 1.f}, prefix + ":default"), 0, .5f)};
    for (const auto& m : model.materials) {
        const std::string name = prefix + ":" + m.name;
        const bool emissive = m.emission_image >= 0 || std::max({m.emission[0], m.emission[1], m.emission[2]}) > 0.f;
        if (emissive) {
            if (const auto src = image(m.emission_image)) {
                // an image on the emission: a copy scaled as the custom maps' (stored values are the square root of the light)
                auto t = shell.textures[src - 1];
                t.name = name + ":emission";
                const float peak = std::max({m.emission[0], m.emission[1], m.emission[2], 1e-6f});
                for (std::size_t i = 0; i + 3 < t.rgba.size(); i += 4)
                    for (std::size_t c = 0; c < 3; ++c)
                        t.rgba[i + c] = static_cast<std::uint8_t>(std::lround(std::clamp(t.rgba[i + c] * std::sqrt(m.emission[c] / peak / kIncandescentGain), 0.f, 255.f)));
                shell.textures.push_back(std::move(t));
                ids.push_back(glow_material(shell, name, static_cast<std::uint32_t>(shell.textures.size())));
            } else ids.push_back(glow_colour(shell, m.emission, name));
            continue;
        }
        std::uint32_t texture = image(m.base_image);
        const bool tinted = m.base[0] != 1.f || m.base[1] != 1.f || m.base[2] != 1.f;
        if (texture && tinted) { // the factor multiplies the image: a tinted copy
            auto t = shell.textures[texture - 1];
            t.name = name + ":tinted";
            for (std::size_t i = 0; i + 3 < t.rgba.size(); i += 4)
                for (std::size_t c = 0; c < 3; ++c) t.rgba[i + c] = static_cast<std::uint8_t>(std::lround(t.rgba[i + c] * std::sqrt(std::clamp(m.base[c], 0.f, 1.f))));
            shell.textures.push_back(std::move(t));
            texture = static_cast<std::uint32_t>(shell.textures.size());
        }
        if (!texture) texture = colour_texture(shell, m.base, name);
        ids.push_back(lit_material(shell, name, texture, m.alpha_mode, m.cutoff));
    }
    return ids;
}
} // namespace detail

// Reads the pack's tree and bulb card into a Decor. Throws std::runtime_error ("tree: ...") when the tree cannot be read.
inline std::shared_ptr<const Decor> build(const Pack& pack) {
    auto decor = std::make_shared<Decor>();
    auto& shell = decor->shell;
    shell.name = "christmas";
    const auto take = [&](const std::filesystem::path& file, const char* what, std::vector<assets::SkateVertex>& vertices,
                          std::vector<std::uint32_t>& indices) {
        GlbModel model;
        try { model = read_glb(file); } catch (const std::exception& e) { throw std::runtime_error(std::string(what) + ": " + e.what()); }
        const auto ids = detail::add_materials(shell, model, std::string("christmas:") + what);
        for (auto& v : model.vertices) v.material = v.material < ids.size() ? ids[v.material] : ids[0];
        vertices = std::move(model.vertices);
        indices = std::move(model.indices);
        return model;
    };
    const auto tree = take(pack.tree, "tree", decor->tree_vertices, decor->tree_indices);
    decor->tree_height = std::max(tree.max[1], .1f);
    decor->tree_lights = tree.lights;
    {
        std::map<std::uint32_t, std::size_t> seen; // per material: its triangles so far
        for (std::size_t t = 0; t + 2 < decor->tree_indices.size(); t += 3) {
            const auto material = decor->tree_vertices[decor->tree_indices[t]].material;
            if (!material || material > shell.materials.size()) continue;
            const auto& m = shell.materials[material - 1];
            if (m.host_emissive) continue;
            const auto n = seen[material]++;
            if (m.alpha_mode == 1 && (n / 2) % 2 == 1) continue;
            decor->tree_shadow_indices.insert(decor->tree_shadow_indices.end(),
                                              {decor->tree_indices[t], decor->tree_indices[t + 1], decor->tree_indices[t + 2]});
        }
    }
    decor->wire = detail::lit_material(shell, "christmas:wire", detail::colour_texture(shell, {.012f, .035f, .015f, 1.f}, "christmas:wire"), 0, .5f);
    decor->star = detail::glow_colour(shell, {1.f, .75f, .22f}, "christmas:star");
    std::optional<assets::SkateTexture> card;
    if (!pack.card.empty()) {
        std::error_code ec;
        const bool big = skate3::io::file_size(pack.card, ec) > (4u << 20);
        if (!big) card = assets::decode_image_file(pack.card, 0, 0);
        if (card && (card->width > 512 || card->height > 512)) card = assets::decode_image_file(pack.card, 256, 256);
        if (!card) std::cout << "CHRISTMAS mod/textures/bulb_card.png could not be read (over 4 MiB, or not a PNG): the game's own card\n";
    }
    decor->card = card ? std::move(*card) : default_card();
    decor->card.name = "christmas:bulb_card";
    {
        auto ct = make_card_tree();
        decor->card_tree = {std::move(ct.vertices), std::move(ct.indices), std::move(ct.lights)};
    }
    std::cout << "CHRISTMAS models: tree " << decor->tree_vertices.size() << " vertices / " << decor->tree_indices.size() / 3 << " triangles ("
              << decor->tree_shadow_indices.size() / 3 << " cast shadows, " << decor->tree_height << " m, " << decor->tree_lights.size()
              << " fairy lights; the pine-card fir " << decor->card_tree.vertices.size() << " vertices / " << decor->card_tree.indices.size() / 3
              << " triangles, " << decor->card_tree.lights.size() << " lights), bulb card " << decor->card.width << " x " << decor->card.height << (card ? " (the pack's)" : " (the game's)")
              << "; " << shell.materials.size() << " materials, " << shell.textures.size() << " textures\n";
    return decor;
}

// ---- one world's decorations as geometry ----
inline constexpr float kWireRadius = .006f;
inline constexpr float kBulbSpacing = .3f;

struct Geometry {
    std::vector<assets::SkateVertex> vertices;
    std::vector<std::uint32_t> indices;
    // each tree and each wire: its index range and world bounds, culled against the view and the shadow tiles every
    // frame (VulkanRenderer::upload_decorations); the trees cast shadows
    std::vector<skate3::render::DecorationPart> parts;
    std::size_t trees = 0, wires = 0, bulbs = 0;
    // each bulb's card (the strings' and the trees' fairy lights): its middle (world metres), colour (card_colour of the palette's) and
    // half its size
    struct Card {
        xm::Point at;
        std::array<float, 3> colour;
        float half = kCardHalf;
    };
    std::vector<Card> cards;
};

// A string's whole wire, pin to pin, as one polyline (each wire a catenary sampled about every 20 cm).
inline std::vector<xm::Point> string_line(const xm::LightString& s) {
    std::vector<xm::Point> line;
    for (std::size_t i = 1; i < s.pins.size(); ++i) {
        const auto& a = s.pins[i - 1].at;
        const auto& b = s.pins[i].at;
        const float d = std::sqrt((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]) + (b[2] - a[2]) * (b[2] - a[2]));
        const auto part = xm::catenary(a, b, s.pins[i].slack, std::clamp(static_cast<int>(d / .2f), 4, 400));
        line.insert(line.end(), part.begin() + (line.empty() ? 0 : 1), part.end());
    }
    return line;
}

// `base` is added to every material id (the world's id of shell material 0, DebugViewer::decoration_material_base).
// `tree_material`: the world's id of the pine texture's material (DebugViewer::decoration_tree_material): the trees are the card fir;
// nullopt: the pack's tree model.
inline Geometry geometry(const Decor& decor, const xm::World& world, std::uint32_t base, std::optional<std::uint32_t> tree_material = std::nullopt) {
    Geometry g;
    const auto put = [&](const std::vector<assets::SkateVertex>& model, const std::vector<std::uint32_t>& indices, float yaw, float scale,
                         const xm::Point& at) {
        const float c = std::cos(yaw), s = std::sin(yaw);
        const auto first = static_cast<std::uint32_t>(g.vertices.size());
        for (auto v : model) {
            const float x = v.position[0] * scale, y = v.position[1] * scale, z = v.position[2] * scale;
            v.position[0] = x * c + z * s + at[0];
            v.position[1] = y + at[1];
            v.position[2] = -x * s + z * c + at[2];
            const float nx = v.normal[0], nz = v.normal[2];
            v.normal[0] = nx * c + nz * s;
            v.normal[2] = -nx * s + nz * c;
            v.material += base;
            g.vertices.push_back(v);
        }
        for (const auto i : indices) g.indices.push_back(first + i);
    };
    // a part: the indices and vertices added since (first_index, first_vertex), bounded by those vertices
    const auto part = [&](std::size_t first_index, std::size_t first_vertex, bool caster) {
        if (g.indices.size() <= first_index || g.vertices.size() <= first_vertex) return;
        skate3::render::DecorationPart p;
        p.first = static_cast<std::uint32_t>(first_index);
        p.count = static_cast<std::uint32_t>(g.indices.size() - first_index);
        p.minimum = {INFINITY, INFINITY, INFINITY};
        p.maximum = {-INFINITY, -INFINITY, -INFINITY};
        for (std::size_t v = first_vertex; v < g.vertices.size(); ++v)
            for (int r = 0; r < 3; ++r) {
                p.minimum[r] = std::min(p.minimum[r], g.vertices[v].position[r]);
                p.maximum[r] = std::max(p.maximum[r], g.vertices[v].position[r]);
            }
        p.caster = caster;
        g.parts.push_back(p);
    };
    std::vector<std::pair<std::size_t, std::uint32_t>> tree_parts; // (part, first vertex) of each tree: their shadow ranges go last
    // the card fir: its vertices' material 1 = the pine texture's (an id relative to base, as put adds base), 2 = the star
    std::vector<assets::SkateVertex> fir;
    const bool card_tree = tree_material && *tree_material > base && !decor.card_tree.vertices.empty();
    if (card_tree) {
        fir = decor.card_tree.vertices;
        for (auto& v : fir) v.material = v.material == 1 ? *tree_material - base : decor.star;
    }
    const auto& tree_vertices = card_tree ? fir : decor.tree_vertices;
    const auto& tree_indices = card_tree ? decor.card_tree.indices : decor.tree_indices;
    const auto& tree_lights = card_tree ? decor.card_tree.lights : decor.tree_lights;
    for (const auto& t : world.trees) {
        const auto first_index = g.indices.size(), first_vertex = g.vertices.size();
        put(tree_vertices, tree_indices, t.yaw * 3.14159265f / 180.f, t.scale, t.at);
        part(first_index, first_vertex, true);
        if (g.parts.size() && g.parts.back().first == first_index) tree_parts.push_back({g.parts.size() - 1, static_cast<std::uint32_t>(first_vertex)});
        // its fairy lights, in the multicolour palette (each tree starting at another colour)
        const float yaw = t.yaw * 3.14159265f / 180.f, cy = std::cos(yaw), sy = std::sin(yaw);
        const auto multi = xm::palette(xm::Colours::multi);
        for (std::size_t k = 0; k < tree_lights.size(); ++k) {
            const auto& l = tree_lights[k];
            const float x = l[0] * t.scale, y = l[1] * t.scale, z = l[2] * t.scale;
            g.cards.push_back({{x * cy + z * sy + t.at[0], y + t.at[1], -x * sy + z * cy + t.at[2]},
                               card_colour(multi[(k + g.trees) % multi.size()]), std::clamp(kTreeCardHalf * t.scale, .05f, .25f)});
        }
        ++g.trees;
    }
    for (const auto& s : world.strings) {
        // each wire (pin to pin) on its own: a part of its own for culling; the bulbs' colours run on along the string
        const auto colours = xm::palette(s.colours);
        std::uint32_t colour_at = 0;
        for (std::size_t w = 1; w < s.pins.size(); ++w) {
            const auto first_index = g.indices.size(), first_vertex = g.vertices.size();
            const auto line = string_line({s.colours, {s.pins[w - 1], s.pins[w]}});
            if (line.size() < 2) continue;
            // the wire: a thin tube, 5 sides
            constexpr int sides = 5;
            const auto first = static_cast<std::uint32_t>(g.vertices.size());
            for (std::size_t i = 0; i < line.size(); ++i) {
                const auto& a = line[i == 0 ? 0 : i - 1];
                const auto& b = line[i + 1 < line.size() ? i + 1 : i];
                std::array<float, 3> t{b[0] - a[0], b[1] - a[1], b[2] - a[2]};
                const float tl = std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
                if (tl > 1e-6f) for (auto& c : t) c /= tl;
                std::array<float, 3> side{t[2], 0.f, -t[0]}; // horizontal, across the wire
                float sl = std::sqrt(side[0] * side[0] + side[2] * side[2]);
                if (sl < 1e-4f) { side = {1.f, 0.f, 0.f}; sl = 1.f; }
                for (auto& c : side) c /= sl;
                const std::array<float, 3> up{t[1] * side[2] - t[2] * side[1], t[2] * side[0] - t[0] * side[2], t[0] * side[1] - t[1] * side[0]};
                for (int k = 0; k < sides; ++k) {
                    const float angle = 6.2831853f * static_cast<float>(k) / sides;
                    const float ca = std::cos(angle), sa = std::sin(angle);
                    assets::SkateVertex v{};
                    for (int r = 0; r < 3; ++r) {
                        v.normal[r] = side[r] * ca + up[r] * sa;
                        v.position[r] = line[i][r] + v.normal[r] * kWireRadius;
                    }
                    v.uv[0] = static_cast<float>(i);
                    v.material = decor.wire + base;
                    g.vertices.push_back(v);
                }
            }
            for (std::uint32_t i = 0; i + 1 < line.size(); ++i)
                for (std::uint32_t k = 0; k < sides; ++k) {
                    const std::uint32_t a = first + i * sides + k, b = first + i * sides + (k + 1) % sides;
                    const std::uint32_t c = a + sides, d = b + sides;
                    g.indices.insert(g.indices.end(), {a, c, b, b, c, d});
                }
            ++g.wires;
            // the bulbs, hanging straight down from the wire, every kBulbSpacing, in the string's colours
            for (const auto& at : xm::along(line, kBulbSpacing)) {
                const auto& colour = colours[colour_at % colours.size()];
                g.cards.push_back({{at[0], at[1] - kCardDrop, at[2]}, card_colour(colour), kCardHalf});
                ++colour_at;
                ++g.bulbs;
            }
            part(first_index, first_vertex, false);
        }
    }
    if (!card_tree && !decor.tree_shadow_indices.empty()) // (the card fir casts whole: it is light already)
        for (const auto& [index, first_vertex] : tree_parts) {
            auto& p = g.parts[index];
            p.shadow_first = static_cast<std::uint32_t>(g.indices.size());
            for (const auto i : decor.tree_shadow_indices) g.indices.push_back(first_vertex + i);
            p.shadow_count = static_cast<std::uint32_t>(g.indices.size()) - p.shadow_first;
        }
    return g;
}

} // namespace skate3::viewer::christmas_pack
