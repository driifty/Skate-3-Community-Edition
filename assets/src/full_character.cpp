// SPDX-License-Identifier: GPL-3.0-only
// ==== full characters ==== (full_character.hpp) the registry, the skater built from a character's glb, and the per-frame retarget.
#include "skate3/assets/full_character.hpp"

#include <algorithm>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <unordered_map>

namespace skate3::assets {
namespace {

using V3 = std::array<float, 3>;
V3 sub3(const V3& a, const V3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
float dot3(const V3& a, const V3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
V3 cross3(const V3& a, const V3& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
V3 unit3(const V3& a) {
    const float l = std::sqrt(dot3(a, a));
    return l > 1e-12f ? V3{a[0] / l, a[1] / l, a[2] / l} : V3{0, 0, 0};
}
std::string upper(std::string_view s) {
    std::string out(s);
    for (auto& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}
// the translation of an affine matrix's inverse (column-major): where the joint of an inverse bind sits at rest
V3 bind_position(const std::array<float, 16>& ib) {
    const float a = ib[0], b = ib[4], c = ib[8], d = ib[1], e = ib[5], f = ib[9], g = ib[2], h = ib[6], i = ib[10];
    const float det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
    if (std::abs(det) < 1e-12f) return {0, 0, 0};
    const float inv[9] = {(e * i - f * h) / det, (c * h - b * i) / det, (b * f - c * e) / det,
                          (f * g - d * i) / det, (a * i - c * g) / det, (c * d - a * f) / det,
                          (d * h - e * g) / det, (b * g - a * h) / det, (a * e - b * d) / det}; // row-major inverse of the 3 x 3
    const V3 t{ib[12], ib[13], ib[14]};
    return {-(inv[0] * t[0] + inv[1] * t[1] + inv[2] * t[2]), -(inv[3] * t[0] + inv[4] * t[1] + inv[5] * t[2]),
            -(inv[6] * t[0] + inv[7] * t[1] + inv[8] * t[2])};
}
// a native-frame vertex's normal: N = T x B (T in `normal`, B in decal_uv and the tangent_frame bytes)
V3 frame_normal(const SkateVertex& v) {
    float bz = 0;
    std::memcpy(&bz, v.tangent_frame, sizeof bz);
    return cross3({v.normal[0], v.normal[1], v.normal[2]}, {v.decal_uv[0], v.decal_uv[1], bz});
}
// how a mesh's triangles turn about its normals: positive counter-clockwise
double winding(const std::vector<V3>& p, const std::vector<std::uint32_t>& idx, const std::vector<V3>& n) {
    double sum = 0;
    for (std::size_t t = 0; t + 2 < idx.size(); t += 3) {
        const auto& a = p[idx[t]];
        sum += dot3(cross3(sub3(p[idx[t + 1]], a), sub3(p[idx[t + 2]], a)), n[idx[t]]);
    }
    return sum;
}
std::uint64_t fnv1a64(std::string_view s) {
    std::uint64_t h = 0xcbf29ce484222325ull;
    for (const char c : s) { h ^= static_cast<unsigned char>(c); h *= 0x100000001b3ull; }
    return h;
}
// a map resampled to w x h (nearest texel; the maps are smooth and the sizes powers of two)
SkateTexture resampled(const SkateTexture& t, std::uint32_t w, std::uint32_t h) {
    if (t.width == w && t.height == h) return t;
    SkateTexture out;
    out.width = w;
    out.height = h;
    out.rgba.resize(std::size_t(w) * h * 4);
    for (std::uint32_t y = 0; y < h; ++y)
        for (std::uint32_t x = 0; x < w; ++x) {
            const std::size_t sx = std::min<std::size_t>(t.width - 1, std::size_t(x) * t.width / w);
            const std::size_t sy = std::min<std::size_t>(t.height - 1, std::size_t(y) * t.height / h);
            std::memcpy(&out.rgba[(std::size_t(y) * w + x) * 4], &t.rgba[(sy * t.width + sx) * 4], 4);
        }
    return out;
}
SkateTexture solid(std::array<float, 4> c) {
    SkateTexture t;
    t.width = t.height = 4;
    t.rgba.resize(64);
    for (std::size_t i = 0; i < 64; i += 4)
        for (std::size_t k = 0; k < 4; ++k) t.rgba[i + k] = static_cast<std::uint8_t>(std::clamp(c[k], 0.f, 1.f) * 255.f + .5f);
    return t;
}

struct Registry {
    std::mutex mutex;
    std::vector<FullCharacter> list;
};
Registry& registry() {
    static Registry r;
    return r;
}
} // namespace

std::uint64_t full_character_id(std::string_view pack, std::string_view key) {
    return full_character_tag | (fnv1a64(std::string(pack) + '\n' + std::string(key)) & 0x0000FFFFFFFFFFFFull);
}
std::optional<std::uint64_t> parse_full_character(std::string_view hex) {
    if (hex.starts_with("0x")) hex.remove_prefix(2);
    if (hex.size() != 16) return std::nullopt;
    std::uint64_t v = 0;
    for (const char c : hex) {
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return std::nullopt;
        v = v << 4 | static_cast<std::uint64_t>(d);
    }
    return is_full_character(v) ? std::optional(v) : std::nullopt;
}
void set_full_characters(std::vector<FullCharacter> list) {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    r.list = std::move(list);
}
std::vector<FullCharacter> full_characters() {
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    return r.list;
}
std::optional<FullCharacter> full_character(std::uint64_t id) {
    if (!is_full_character(id)) return std::nullopt;
    auto& r = registry();
    std::lock_guard lock(r.mutex);
    for (const auto& c : r.list) if (c.id == id) return c;
    return std::nullopt;
}

std::size_t FullCharacterGlb::vertex_count() const {
    std::size_t n = 0;
    for (const auto& p : primitives) n += p.positions.size();
    return n;
}
std::size_t FullCharacterGlb::triangle_count() const {
    std::size_t n = 0;
    for (const auto& p : primitives) n += p.indices.size() / 3;
    return n;
}

FullCharacterBuild build_full_character(const FullCharacterGlb& g, const SkaterModel& reference, std::string_view what) {
    const std::string where = "the character \"" + std::string(what) + "\": ";
    if (!reference.skin || reference.skin->inverse_bind.size() != reference.skin->joint_names.size())
        throw std::runtime_error(where + "the game's skater has no skin to stand on");
    const auto& ref = *reference.skin;
    std::unordered_map<std::string, std::size_t> ref_of;
    for (std::size_t j = 0; j < ref.joint_names.size(); ++j) ref_of.emplace(upper(ref.joint_names[j]), j);
    const std::size_t n = g.joints.size();
    if (!n || n > full_character_max_joints) throw std::runtime_error(where + "its skeleton has " + std::to_string(n) + " joints (1 .. 255)");

    FullCharacterBuild out;
    auto& skin = out.model.skin.emplace();
    skin.joint_names.resize(n);
    skin.joint_parents.resize(n);
    skin.inverse_bind.resize(n);
    skin.rest.resize(n);
    skin.driven.resize(n);
    for (std::size_t j = 0; j < n; ++j) {
        const auto& joint = g.joints[j];
        const auto parent = joint.parent;
        if (parent >= static_cast<std::int32_t>(j)) throw std::runtime_error(where + "its joints are not parent first");
        skin.joint_names[j] = joint.name;
        skin.joint_parents[j] = parent;
        skin.rest[j] = joint.rest;
        const auto game = ref_of.find(upper(joint.name));
        if (game != ref_of.end()) {
            if (parent >= 0 && !skin.driven[static_cast<std::size_t>(parent)])
                throw std::runtime_error(where + "\"" + joint.name + "\" is one of the game's bones, but it hangs under the added bone \"" +
                                         g.joints[static_cast<std::size_t>(parent)].name + "\" (the game's bones must stay under the game's)");
            skin.driven[j] = 1;
            skin.inverse_bind[j] = ref.inverse_bind[game->second];
            ++out.driven;
            const auto d = sub3(joint.rest, bind_position(ref.inverse_bind[game->second]));
            if (dot3(d, d) > 0.005f * 0.005f) ++out.moved;
        } else {
            if (parent < 0)
                throw std::runtime_error(where + "its root bone \"" + joint.name + "\" is not one of the game's bones (an added bone must hang under one)");
            skin.driven[j] = 0;
            skin.inverse_bind[j] = skin.inverse_bind[static_cast<std::size_t>(parent)]; // rides its parent (until the retarget places it)
            ++out.extra;
        }
    }
    if (!out.driven) throw std::runtime_error(where + "none of its bones is one of the game's (name them as the game's skeleton does)");

    // the triangles of every primitive, one material per glb material used
    std::vector<V3> p, nrm;
    std::vector<std::array<float, 2>> uv;
    std::vector<std::uint32_t> idx, material;
    std::vector<std::array<std::uint8_t, 4>> vj;
    std::vector<std::array<float, 4>> vw;
    std::vector<int> slot_of(g.materials.size(), -1);
    std::vector<std::uint32_t> used; // glb material of each model material
    for (const auto& prim : g.primitives) {
        if (prim.material >= g.materials.size()) throw std::runtime_error(where + "a primitive names a material it has not");
        if (slot_of[prim.material] < 0) { slot_of[prim.material] = static_cast<int>(used.size()); used.push_back(prim.material); }
        const auto first = static_cast<std::uint32_t>(p.size());
        std::vector<V3> pn(prim.positions.size(), V3{0, 0, 0});
        if (prim.has_normals) pn = prim.normals;
        else { // smooth normals from the faces (glTF's counter-clockwise front)
            for (std::size_t t = 0; t + 2 < prim.indices.size(); t += 3) {
                const auto& a = prim.positions[prim.indices[t]];
                const auto f = cross3(sub3(prim.positions[prim.indices[t + 1]], a), sub3(prim.positions[prim.indices[t + 2]], a));
                for (int c = 0; c < 3; ++c) for (int k = 0; k < 3; ++k) pn[prim.indices[t + std::size_t(c)]][std::size_t(k)] += f[std::size_t(k)];
            }
            for (auto& v : pn) v = unit3(v);
        }
        for (std::size_t i = 0; i < prim.positions.size(); ++i) {
            p.push_back(prim.positions[i]);
            nrm.push_back(pn[i]);
            uv.push_back(prim.uvs[i]);
            vj.push_back(prim.joints[i]);
            vw.push_back(prim.weights[i]);
            material.push_back(static_cast<std::uint32_t>(slot_of[prim.material]) + 1);
        }
        for (const auto v : prim.indices) idx.push_back(first + v);
    }
    if (idx.size() < 3) throw std::runtime_error(where + "it has no triangles");
    // the game's front faces: the reference skater's turning (glTF's is counter-clockwise; flipped when the game's differs)
    {
        std::vector<V3> rp, rn;
        for (const auto& v : reference.vertices) { rp.push_back({v.position[0], v.position[1], v.position[2]}); rn.push_back(frame_normal(v)); }
        if (!rp.empty() && (winding(p, idx, nrm) >= 0) != (winding(rp, reference.indices, rn) >= 0))
            for (std::size_t t = 0; t + 2 < idx.size(); t += 3) std::swap(idx[t + 1], idx[t + 2]);
    }
    // native frames (T from the UVs, B = N x T, so the game's N = T x B is the mesh's normal), as the packs' meshes have them
    std::vector<V3> tangent(p.size(), V3{0, 0, 0});
    for (std::size_t t = 0; t + 2 < idx.size(); t += 3) {
        const auto a = idx[t], b = idx[t + 1], c = idx[t + 2];
        const auto e1 = sub3(p[b], p[a]), e2 = sub3(p[c], p[a]);
        const float du1 = uv[b][0] - uv[a][0], dv1 = uv[b][1] - uv[a][1], du2 = uv[c][0] - uv[a][0], dv2 = uv[c][1] - uv[a][1];
        const float det = du1 * dv2 - du2 * dv1;
        if (std::abs(det) < 1e-12f) continue;
        const float r = 1.f / det;
        const V3 tt{(e1[0] * dv2 - e2[0] * dv1) * r, (e1[1] * dv2 - e2[1] * dv1) * r, (e1[2] * dv2 - e2[2] * dv1) * r};
        for (const auto v : {a, b, c}) for (int k = 0; k < 3; ++k) tangent[v][std::size_t(k)] += tt[std::size_t(k)];
    }
    auto& model = out.model;
    model.native_frames = true;
    model.vertices.resize(p.size());
    skin.joints = std::move(vj);
    skin.weights = std::move(vw);
    for (std::size_t i = 0; i < p.size(); ++i) {
        auto& v = model.vertices[i];
        const auto& N = nrm[i];
        V3 T = sub3(tangent[i], {N[0] * dot3(N, tangent[i]), N[1] * dot3(N, tangent[i]), N[2] * dot3(N, tangent[i])});
        if (dot3(T, T) < 1e-12f) T = std::abs(N[1]) < 0.9f ? cross3({0, 1, 0}, N) : cross3({1, 0, 0}, N);
        T = unit3(T);
        const auto B = cross3(N, T);
        for (int k = 0; k < 3; ++k) { v.position[k] = p[i][std::size_t(k)]; v.normal[k] = T[std::size_t(k)]; }
        v.uv[0] = uv[i][0];
        v.uv[1] = uv[i][1];
        v.lightmap_uv[0] = uv[i][0];
        v.lightmap_uv[1] = uv[i][1];
        v.decal_uv[0] = B[0];
        v.decal_uv[1] = B[1];
        std::memcpy(v.tangent_frame, &B[2], sizeof(float));
        v.material = material[i];
    }
    model.indices = std::move(idx);

    // the materials: the host PBR shading (map kinds 11 strip, 12 base colour, 13 normal, 14 occlusion / roughness / metallic, 15 emissive)
    for (std::size_t m = 0; m < used.size(); ++m) {
        const auto& src = g.materials[used[m]];
        const std::string name = "Retail_FullCharacter" + std::to_string(m);
        SkaterMaterial sm{name, 0, static_cast<std::uint32_t>(std::clamp(src.alpha, 0, 2)), src.cutoff, 0, 0, 0, 0, false, false, true};
        SkateTexture base = src.base ? *src.base : solid(src.colour);
        if (src.base && src.colour != std::array<float, 4>{1, 1, 1, 1})
            for (std::size_t i = 0; i < base.rgba.size(); i += 4)
                for (std::size_t k = 0; k < 4; ++k) base.rgba[i + k] = static_cast<std::uint8_t>(std::clamp(base.rgba[i + k] * src.colour[k] + .5f, 0.f, 255.f));
        std::uint32_t flags = 4; // the occlusion / roughness / metallic map (always: the factors fill what no image gives)
        SkateTexture orm;
        orm.width = base.width;
        orm.height = base.height;
        orm.rgba.resize(std::size_t(orm.width) * orm.height * 4);
        const auto mr = src.metal_rough ? std::optional(resampled(*src.metal_rough, orm.width, orm.height)) : std::nullopt;
        const auto ao = src.occlusion ? std::optional(resampled(*src.occlusion, orm.width, orm.height)) : std::nullopt;
        for (std::size_t i = 0; i < orm.rgba.size(); i += 4) {
            orm.rgba[i] = ao ? ao->rgba[i] : 255;
            orm.rgba[i + 1] = static_cast<std::uint8_t>(std::clamp((mr ? mr->rgba[i + 1] : 255.f) * src.roughness + .5f, 0.f, 255.f));
            orm.rgba[i + 2] = static_cast<std::uint8_t>(std::clamp((mr ? mr->rgba[i + 2] : 255.f) * src.metallic + .5f, 0.f, 255.f));
            orm.rgba[i + 3] = 255;
        }
        if (src.normal) flags |= 1u | 2u; // glTF normal maps are OpenGL style (green up)
        std::optional<SkateTexture> emissive;
        if (src.emissive || src.emissive_factor != V3{0, 0, 0}) {
            emissive = src.emissive ? *src.emissive : solid({1, 1, 1, 1});
            for (std::size_t i = 0; i < emissive->rgba.size(); i += 4)
                for (std::size_t k = 0; k < 3; ++k)
                    emissive->rgba[i + k] = static_cast<std::uint8_t>(std::clamp(emissive->rgba[i + k] * src.emissive_factor[k] + .5f, 0.f, 255.f));
            flags |= 8u;
        }
        std::array<std::uint32_t, pbr_strip_words> words{};
        words[0] = pbr_strip_magic;
        words[1] = flags;
        words[4] = std::bit_cast<std::uint32_t>(1.0f);
        SkateTexture strip;
        strip.width = pbr_strip_words;
        strip.height = 1;
        strip.rgba.resize(std::size_t(pbr_strip_words) * 4);
        for (std::size_t i = 0; i < words.size(); ++i) for (int b = 0; b < 4; ++b) strip.rgba[i * 4 + std::size_t(b)] = std::uint8_t(words[i] >> (8 * b));
        const auto add = [&](std::uint32_t kind, SkateTexture t, const char* suffix) {
            t.name = name + suffix;
            out.maps.push_back({name, kind, std::move(t)});
        };
        add(11, std::move(strip), "_params");
        base.name = name + "_base";
        model.textures.push_back(base); // the approximate path's base colour
        sm.albedo = static_cast<std::uint32_t>(model.textures.size());
        add(12, std::move(base), "_base");
        if (src.normal) add(13, *src.normal, "_normal");
        add(14, std::move(orm), "_orm");
        if (emissive) add(15, std::move(*emissive), "_emissive");
        model.materials.push_back(std::move(sm));
    }
    std::cout << "FULL_CHARACTER \"" << what << "\": " << model.vertices.size() << " vertices, " << model.indices.size() / 3 << " triangles, "
              << model.materials.size() << " materials; " << out.driven << " game bones (" << out.moved << " moved), " << out.extra << " added\n";
    return out;
}

void retarget_full_character_poses(const SkaterModel::Skin& skin, std::span<std::array<float, 16>> poses) {
    const std::size_t n = skin.joint_names.size();
    if (!n || skin.rest.size() != n || skin.driven.size() != n || skin.joint_parents.size() != n || poses.size() < n) return;
    // parents before children (a skin renumbered onto a live joint table keeps no order: DebugViewer::replace_character)
    std::vector<std::size_t> order;
    order.reserve(n);
    {
        std::vector<char> done(n, 0);
        for (std::size_t pass = 0; order.size() < n && pass <= n; ++pass)
            for (std::size_t j = 0; j < n; ++j) {
                const auto parent = skin.joint_parents[j];
                if (done[j] || (parent >= 0 && (static_cast<std::size_t>(parent) >= n || !done[static_cast<std::size_t>(parent)]))) continue;
                done[j] = 1;
                order.push_back(j);
            }
        if (order.size() != n) return; // a loop: the poses stay the game's
    }
    std::vector<V3> placed(n);
    std::vector<std::array<float, 9>> turn(n); // column-major 3 x 3
    for (const auto j : order) {
        const auto parent = skin.joint_parents[j];
        auto& S = poses[j];
        if (parent < 0 || skin.driven[j]) turn[j] = {S[0], S[1], S[2], S[4], S[5], S[6], S[8], S[9], S[10]};
        else turn[j] = turn[static_cast<std::size_t>(parent)];
        const auto& R = turn[j];
        const auto& r = skin.rest[j];
        if (parent < 0) {
            placed[j] = {S[0] * r[0] + S[4] * r[1] + S[8] * r[2] + S[12], S[1] * r[0] + S[5] * r[1] + S[9] * r[2] + S[13],
                         S[2] * r[0] + S[6] * r[1] + S[10] * r[2] + S[14]};
        } else {
            const auto pi = static_cast<std::size_t>(parent);
            const auto& Rp = turn[pi];
            const auto d = sub3(r, skin.rest[pi]);
            placed[j] = {placed[pi][0] + Rp[0] * d[0] + Rp[3] * d[1] + Rp[6] * d[2], placed[pi][1] + Rp[1] * d[0] + Rp[4] * d[1] + Rp[7] * d[2],
                         placed[pi][2] + Rp[2] * d[0] + Rp[5] * d[1] + Rp[8] * d[2]};
        }
        const V3 rr{R[0] * r[0] + R[3] * r[1] + R[6] * r[2], R[1] * r[0] + R[4] * r[1] + R[7] * r[2], R[2] * r[0] + R[5] * r[1] + R[8] * r[2]};
        S = {R[0], R[1], R[2], 0.f, R[3], R[4], R[5], 0.f, R[6], R[7], R[8], 0.f, placed[j][0] - rr[0], placed[j][1] - rr[1], placed[j][2] - rr[2], 1.f};
    }
}

} // namespace skate3::assets
