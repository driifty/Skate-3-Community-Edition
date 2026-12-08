// SPDX-License-Identifier: GPL-3.0-only
// ==== Export Assets ==== (asset_export.hpp) an Edit Skater item's model as a .glb or an .obj.
#include "skate3/assets/asset_export.hpp"
#include "skate3/assets/cas_parts.hpp"
#include "skate3/assets/custom_cosmetics.hpp"
#include "skate3/io/long_path.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <iterator>
#include <optional>
#include <sstream>
#include <stdexcept>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h> // GetCurrentProcessId

namespace skate3::assets {
namespace {

using V3 = std::array<float, 3>;

std::string lower(std::string_view s) {
    std::string out(s);
    for (auto& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}
std::string trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return std::string(s);
}
std::optional<std::uint64_t> parse_hex(std::string_view s) {
    if (s.starts_with("0x") || s.starts_with("0X")) s.remove_prefix(2);
    if (s.empty() || s.size() > 16) return std::nullopt;
    std::uint64_t v = 0;
    for (const char c : s) {
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return std::nullopt;
        v = v * 16 + static_cast<std::uint64_t>(d);
    }
    return v;
}
std::string hex16(std::uint64_t v) {
    std::ostringstream s;
    s << "0x" << std::hex << std::setw(16) << std::setfill('0') << v;
    return s.str();
}
bool has_diffuse(const CasDbMaterial& m) {
    return std::any_of(m.textures.begin(), m.textures.end(), [](const auto& t) { return t.first == "diffuse"; });
}
V3 sub3(const V3& a, const V3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V3 cross3(const V3& a, const V3& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
float dot3(const V3& a, const V3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
V3 unit3(V3 a) {
    const float l = std::sqrt(dot3(a, a));
    if (l > 1e-12f) for (auto& c : a) c /= l;
    return a;
}
// A native-frame vertex's normal: cross(T, B) (T in `normal`, B in decal_uv + the tangent_frame bytes; custom_cosmetics.cpp frame_normal).
V3 frame_normal(const SkateVertex& v) {
    float bz;
    std::memcpy(&bz, v.tangent_frame, sizeof bz);
    return unit3(cross3({v.normal[0], v.normal[1], v.normal[2]}, {v.decal_uv[0], v.decal_uv[1], bz}));
}
// A file name part from the model's name: letters, digits, '_' and '-'.
std::string file_safe(std::string_view s) {
    std::string out;
    for (const char c : s) out += std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' ? c : '_';
    return out.empty() ? std::string("model") : out;
}
std::vector<std::uint8_t> read_file(const std::filesystem::path& p) {
    skate3::io::ifstream in(p, std::ios::binary);
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
void write_file(const std::filesystem::path& p, std::string_view bytes) {
    std::error_code ec;
    if (p.has_parent_path()) skate3::io::create_directories(p.parent_path(), ec);
    skate3::io::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("cannot write " + p.string());
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!out) throw std::runtime_error("cannot write " + p.string());
}

struct Mesh {
    std::vector<V3> position, normal;
    std::vector<std::array<float, 2>> uv;
    std::vector<std::uint32_t> indices;
};

// `variant`: set when the id given is a variant's (custom_cosmetics.cpp's variant_as_model): the model whose LOD 0 offers it
const CasDbModel* find_model(const CasDb& db, const std::string& part, std::uint64_t& id, std::uint64_t& variant) {
    if (part.starts_with("0x")) {
        const auto want = parse_hex(part);
        if (!want) throw std::runtime_error("\"" + part + "\" is not a 0x model id");
        if (const auto m = db.models.find(*want); m != db.models.end()) { id = *want; return &m->second; }
        for (const auto k : db.model_order) {
            const auto& m = db.models.at(k);
            for (const auto& l : m.lods)
                if (l.index == 0)
                    for (const auto& inst : l.instances)
                        for (const auto& [v, n] : inst)
                            if (v == *want) { id = k; variant = v; return &m; }
        }
        throw std::runtime_error("the game data has no model or variant " + part + " (a Skate 1 / Skate 2 item needs that game set up in the launcher)");
    }
    std::vector<std::string_view> names;
    for (const auto& a : custom_cosmetic_aliases())
        if (a.alias == part) names.assign(a.models.begin(), a.models.end());
    const bool alias = !names.empty();
    if (!alias) names.push_back(part);
    for (const auto name : names)
        for (const auto k : db.model_order) {
            const auto& m = db.models.at(k);
            if (lower(m.name) == name) { id = k; return &m; }
        }
    throw std::runtime_error(alias ? "the alias \"" + part + "\" names no model this game's data has"
                                   : "\"" + part + "\" is not an alias, a model name or an item code (0x<model>:0x<variant>)");
}

std::string json_floats(const V3& v) {
    std::ostringstream s;
    s << std::setprecision(9) << '[' << v[0] << ',' << v[1] << ',' << v[2] << ']';
    return s.str();
}
std::string json_text(std::string_view t) {
    std::string out = "\"";
    for (const char c : t) {
        if (c == '"' || c == '\\') out += '\\';
        if (static_cast<unsigned char>(c) < 0x20) continue;
        out += c;
    }
    return out + '"';
}

void write_glb(const std::filesystem::path& out, const std::string& name, const Mesh& mesh, const std::vector<std::uint8_t>& png) {
    std::string bin;
    const auto view = [&](const void* data, std::size_t bytes) {
        while (bin.size() % 4) bin += '\0';
        const std::size_t offset = bin.size();
        bin.append(static_cast<const char*>(data), bytes);
        return std::pair<std::size_t, std::size_t>{offset, bytes};
    };
    const auto pos = view(mesh.position.data(), mesh.position.size() * sizeof(V3));
    const auto nrm = view(mesh.normal.data(), mesh.normal.size() * sizeof(V3));
    const auto tex = view(mesh.uv.data(), mesh.uv.size() * sizeof(float) * 2);
    const auto idx = view(mesh.indices.data(), mesh.indices.size() * sizeof(std::uint32_t));
    std::pair<std::size_t, std::size_t> img{};
    if (!png.empty()) img = view(png.data(), png.size());
    while (bin.size() % 4) bin += '\0';
    V3 lo{INFINITY, INFINITY, INFINITY}, hi{-INFINITY, -INFINITY, -INFINITY};
    for (const auto& p : mesh.position)
        for (std::size_t k = 0; k < 3; ++k) { lo[k] = std::min(lo[k], p[k]); hi[k] = std::max(hi[k], p[k]); }
    const std::size_t n = mesh.position.size();
    std::ostringstream j;
    j << R"({"asset":{"version":"2.0","generator":"Skate 3 Community Edition - Export Assets"},"scene":0,"scenes":[{"nodes":[0]}],)"
      << R"("nodes":[{"mesh":0,"name":)" << json_text(name) << "}],"
      << R"("meshes":[{"name":)" << json_text(name)
      << R"(,"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":0}]}],)"
      << R"("materials":[{"name":)" << json_text(name + "_material") << R"(,"pbrMetallicRoughness":{)"
      << (png.empty() ? "" : R"("baseColorTexture":{"index":0},)") << R"("metallicFactor":0,"roughnessFactor":1}}],)";
    if (!png.empty())
        j << R"("samplers":[{"magFilter":9729,"minFilter":9987,"wrapS":10497,"wrapT":10497}],"textures":[{"sampler":0,"source":0}],)"
          << R"("images":[{"bufferView":4,"mimeType":"image/png","name":)" << json_text(name + "_diffuse") << "}],";
    j << R"("accessors":[)"
      << R"({"bufferView":0,"componentType":5126,"count":)" << n << R"(,"type":"VEC3","min":)" << json_floats(lo) << R"(,"max":)" << json_floats(hi) << "},"
      << R"({"bufferView":1,"componentType":5126,"count":)" << n << R"(,"type":"VEC3"},)"
      << R"({"bufferView":2,"componentType":5126,"count":)" << n << R"(,"type":"VEC2"},)"
      << R"({"bufferView":3,"componentType":5125,"count":)" << mesh.indices.size() << R"(,"type":"SCALAR"}],)";
    j << R"("bufferViews":[)"
      << R"({"buffer":0,"byteOffset":)" << pos.first << R"(,"byteLength":)" << pos.second << R"(,"target":34962},)"
      << R"({"buffer":0,"byteOffset":)" << nrm.first << R"(,"byteLength":)" << nrm.second << R"(,"target":34962},)"
      << R"({"buffer":0,"byteOffset":)" << tex.first << R"(,"byteLength":)" << tex.second << R"(,"target":34962},)"
      << R"({"buffer":0,"byteOffset":)" << idx.first << R"(,"byteLength":)" << idx.second << R"(,"target":34963})";
    if (!png.empty()) j << R"(,{"buffer":0,"byteOffset":)" << img.first << R"(,"byteLength":)" << img.second << "}";
    j << R"(],"buffers":[{"byteLength":)" << bin.size() << "}]}";
    std::string json = j.str();
    while (json.size() % 4) json += ' ';
    std::string file;
    const auto u32 = [&](std::uint32_t v) { for (int k = 0; k < 4; ++k) file += static_cast<char>((v >> (8 * k)) & 0xFF); };
    u32(0x46546C67u); // "glTF"
    u32(2);
    u32(static_cast<std::uint32_t>(12 + 8 + json.size() + 8 + bin.size()));
    u32(static_cast<std::uint32_t>(json.size()));
    u32(0x4E4F534Au); // "JSON"
    file += json;
    u32(static_cast<std::uint32_t>(bin.size()));
    u32(0x004E4942u); // "BIN\0"
    file += bin;
    write_file(out, file);
}

void write_obj(const std::filesystem::path& out, const std::string& name, const Mesh& mesh, const std::filesystem::path* texture) {
    const auto mtl = std::filesystem::path(out).replace_extension(".mtl");
    {
        std::ostringstream m;
        m << "# Skate 3 Community Edition - Export Assets\nnewmtl " << name << "_material\nKa 0 0 0\nKd 1 1 1\nKs 0 0 0\nd 1\nillum 1\n";
        if (texture) m << "map_Kd " << texture->filename().string() << '\n';
        write_file(mtl, m.str());
    }
    std::ostringstream o;
    o << std::setprecision(7) << "# Skate 3 Community Edition - Export Assets\nmtllib " << mtl.filename().string() << "\no " << name << '\n';
    for (const auto& p : mesh.position) o << "v " << p[0] << ' ' << p[1] << ' ' << p[2] << '\n';
    for (const auto& t : mesh.uv) o << "vt " << t[0] << ' ' << 1.f - t[1] << '\n'; // OBJ's v runs up the image
    for (const auto& n : mesh.normal) o << "vn " << n[0] << ' ' << n[1] << ' ' << n[2] << '\n';
    o << "usemtl " << name << "_material\ns 1\n";
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        o << 'f';
        for (std::size_t c = 0; c < 3; ++c) { const auto v = mesh.indices[t + c] + 1; o << ' ' << v << '/' << v << '/' << v; }
        o << '\n';
    }
    write_file(out, o.str());
}

} // namespace

std::string AssetExportResult::summary() const {
    std::ostringstream s;
    s << model_name << " (" << slot << ", " << hex16(model) << ':' << hex16(variant) << "): " << vertices << " vertices, " << triangles
      << " triangles" << (textured ? ", textured" : ", no texture");
    if (!pack_mesh.empty()) s << ", the pack's mesh " << pack_mesh.filename().string();
    for (const auto& f : files) s << " | " << f.string();
    return s.str();
}

AssetExportResult export_cas_asset(const CasSources& sources, std::string_view ref_in, AssetExportFormat format, std::filesystem::path out) {
    if (!sources.db) throw std::runtime_error("the game's Create-A-Skater data is not loaded");
    const CasDb& db = *sources.db;
    const std::string ref = lower(trim(ref_in));
    if (ref.empty()) throw std::runtime_error("type an alias (skateboard, cigarette, backpack ...) or an item code 0x<model>:0x<variant>");
    std::string model_part = ref, variant_part;
    if (const auto colon = ref.find(':'); colon != std::string::npos) {
        model_part = trim(std::string_view(ref).substr(0, colon));
        variant_part = trim(std::string_view(ref).substr(colon + 1));
    }
    AssetExportResult result;
    std::uint64_t variant_of_id = 0;
    const CasDbModel* model = find_model(db, model_part, result.model, variant_of_id);
    result.model_name = model->name;
    result.slot = model->slot;

    // the variant: the one asked for (one of LOD 0's), else the first of the first material loop with a diffuse map
    std::vector<std::uint64_t> offered;
    for (const auto& l : model->lods)
        if (l.index == 0) for (const auto& inst : l.instances) for (const auto& [v, n] : inst) offered.push_back(v);
    for (const auto& loop : model->material_loops) offered.insert(offered.end(), loop.begin(), loop.end());
    if (variant_of_id && (variant_part.empty() || parse_hex(variant_part) == variant_of_id)) {
        result.variant = variant_of_id;
    } else if (!variant_part.empty()) {
        const auto want = parse_hex(variant_part);
        if (!want) throw std::runtime_error("\"" + variant_part + "\" is not a 0x variant id");
        if (std::find(offered.begin(), offered.end(), *want) == offered.end())
            throw std::runtime_error(variant_part + " is not one of " + model->name + "'s variants");
        result.variant = *want;
    } else {
        for (const auto v : offered) {
            const auto m = db.materials.find(v);
            if (m != db.materials.end() && has_diffuse(m->second)) { result.variant = v; break; }
        }
    }

    // the shape: LOD 0 in its bind pose
    const auto path = cas_model_path(*model);
    const auto rx2 = sources.read(path);
    if (!rx2) throw std::runtime_error("the game data has no part file " + path + " for " + model->name);
    const CasPartGeometry retail = read_cas_part_geometry(*rx2, model->slot, false);
    // a pack's shape (asset_export.hpp): a mesh wear style's .glb on the base model's frames, an item's own mesh on its base model,
    // as CasLiveSkater::geometry builds them (no cloth: the bind pose)
    std::optional<CasPartGeometry> pack;
    if (const auto shape = custom_cosmetic_shape(result.model, result.variant)) {
        const CasPartGeometry* bones[] = {&retail};
        pack = build_custom_cosmetic_geometry(shape->mesh, shape->name, retail, bones, custom_cosmetic_model(result.model) != nullptr);
        result.pack_mesh = shape->mesh;
    }
    const CasPartGeometry& part = pack ? *pack : retail;
    const auto& vertices = part.model.vertices;
    if (vertices.empty() || part.model.indices.size() < 3) throw std::runtime_error(model->name + " has no triangles");
    Mesh mesh;
    mesh.indices = part.model.indices;
    for (const auto i : mesh.indices)
        if (i >= vertices.size()) throw std::runtime_error(model->name + "'s part file has an index outside its vertices");
    for (const auto& v : vertices) {
        mesh.position.push_back({v.position[0], v.position[1], v.position[2]});
        mesh.uv.push_back({v.uv[0], v.uv[1]});
    }
    // normals: the authored ones, else the tangent frame's, else the faces'
    const bool authored = part.authored_normal.size() == vertices.size();
    std::vector<V3> faces(vertices.size(), V3{0, 0, 0});
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        const auto& a = mesh.position[mesh.indices[t]];
        const auto f = cross3(sub3(mesh.position[mesh.indices[t + 1]], a), sub3(mesh.position[mesh.indices[t + 2]], a));
        for (std::size_t c = 0; c < 3; ++c) for (std::size_t k = 0; k < 3; ++k) faces[mesh.indices[t + c]][k] += f[k];
    }
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        V3 n = authored ? unit3(part.authored_normal[i]) : frame_normal(vertices[i]);
        if (dot3(n, n) < 0.5f) n = unit3(faces[i]);
        mesh.normal.push_back(n);
    }
    // counter-clockwise front faces (glTF's, OBJ's): flipped when the part's turn the other way about its normals
    double turning = 0;
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        const auto& a = mesh.position[mesh.indices[t]];
        turning += dot3(cross3(sub3(mesh.position[mesh.indices[t + 1]], a), sub3(mesh.position[mesh.indices[t + 2]], a)), mesh.normal[mesh.indices[t]]);
    }
    if (turning < 0)
        for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) std::swap(mesh.indices[t + 1], mesh.indices[t + 2]);
    result.vertices = vertices.size();
    result.triangles = mesh.indices.size() / 3;

    // the variant's diffuse texture
    std::optional<SkateTexture> diffuse;
    if (const auto m = db.materials.find(result.variant); result.variant && m != db.materials.end())
        for (const auto& [channel, id] : m->second.textures) {
            if (channel != "diffuse") continue;
            if (is_custom_cosmetic_texture(id)) { diffuse = load_custom_cosmetic_texture(id); break; } // a pack item's image
            if (const auto bytes = sources.read(cas_texture_path(id))) try {
                diffuse = decode_cas_texture(*bytes, model->name + "_diffuse");
            } catch (const std::exception&) {}
            break;
        }

    const std::string name = file_safe(model->name);
    out.replace_extension(format == AssetExportFormat::glb ? ".glb" : ".obj");
    // the .obj's texture beside it; the .glb's through a file of its own in the temp folder (one beside the .glb would be an .obj's)
    std::error_code temp_ec;
    const std::filesystem::path png_path = format == AssetExportFormat::obj
        ? std::filesystem::path(out).replace_filename(out.stem().string() + "_diffuse.png")
        : std::filesystem::temp_directory_path(temp_ec) / ("skate3_export_" + hex16(result.model) + "_" + std::to_string(GetCurrentProcessId()) + ".png");
    bool textured = false;
    if (diffuse) textured = write_png_file(png_path, *diffuse);
    if (format == AssetExportFormat::glb) {
        std::vector<std::uint8_t> png;
        if (textured) {
            png = read_file(png_path);
            std::error_code ec;
            skate3::io::remove(png_path, ec);
        }
        write_glb(out, name, mesh, png);
        result.textured = !png.empty();
        result.files.push_back(out);
    } else {
        write_obj(out, name, mesh, textured ? &png_path : nullptr);
        result.textured = textured;
        result.files.push_back(out);
        result.files.push_back(std::filesystem::path(out).replace_extension(".mtl"));
        if (textured) result.files.push_back(png_path);
    }
    return result;
}

} // namespace skate3::assets
