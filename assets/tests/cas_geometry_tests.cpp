// SPDX-License-Identifier: GPL-3.0-only
// ==== Create-A-Skater ==== geometry check (assets/include/skate3/assets/cas_parts.hpp): every private/cas/test-reference/
// <name>.txt profile (the deck viewer's flat profile, `corrected`, so the old worker builds exactly its parts) is composed in
// C++ from createacharacter.big and compared with <name>.s3skater, which the old pipeline built from it
// (tools/cas/cas_build.py: customisation_worker.build -> character.glb -> tools/glb_to_skater.py --skinned-character
// --native-frames). Parts go in sorted slot order, as SkeletonSet.renderable_meshes emits its meshes.
// Usage: skate3_cas_geometry_tests <game data dir holding content/createacharacter.big> <repo dir>. Missing data skips (0).
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/cas_parts.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>

using namespace skate3::assets;
namespace fs = std::filesystem;

namespace {
using Clock = std::chrono::steady_clock;
double ms_since(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

std::string upper(std::string s) {
    for (auto& c : s) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return s;
}

struct Profile {
    std::vector<std::pair<std::string, std::uint64_t>> parts; // slot, asset id
    std::map<std::string, std::uint64_t> material;             // slot -> cas_db material id
    CasMorphValues morphs;
    bool corrected = false;
};
// tools/cas/cas_build.py load_profile (the fields geometry reads).
Profile load_profile(const fs::path& path) {
    Profile p;
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> f;
        std::stringstream ss(line);
        for (std::string field; std::getline(ss, field, '\t');) f.push_back(field);
        if (f.empty()) continue;
        if (f[0] == "select" && f.size() >= 4) {
            p.parts.emplace_back(f[1], std::stoull(f[2], nullptr, 16));
            p.material[f[1]] = std::stoull(f[3], nullptr, 16);
        }
        else if (f[0] == "scalar" && f.size() >= 3 && f[1].starts_with("morphs.")) {
            const auto key = f[1].substr(7);
            const float v = std::stof(f[2]);
            if (key == "fat") p.morphs.fat = v;
            else if (key == "thin") p.morphs.thin = v;
            p.morphs.targets[key] = v;
        } else if (f[0] == "corrected") p.corrected = true;
    }
    std::sort(p.parts.begin(), p.parts.end());
    return p;
}

struct Diff {
    double position = 0, frame = 0, uv = 0, weight = 0, bind = 0;
    std::size_t joint_names = 0, joint_parents = 0, influence_names = 0, materials = 0;
    bool joint_order_same = true;
};

// The joint's parent name ("" for a root).
std::string parent_name(const SkaterModel::Skin& s, std::size_t j) {
    const auto p = s.joint_parents[j];
    return p < 0 ? std::string() : upper(s.joint_names[static_cast<std::size_t>(p)]);
}

bool compare(const SkaterModel& got, const SkaterModel& ref, Diff& d, std::string& why) {
    if (got.vertices.size() != ref.vertices.size() || got.indices.size() != ref.indices.size() ||
        got.materials.size() != ref.materials.size()) {
        why = "counts: vertices " + std::to_string(got.vertices.size()) + " / " + std::to_string(ref.vertices.size()) + ", indices " +
              std::to_string(got.indices.size()) + " / " + std::to_string(ref.indices.size()) + ", materials " +
              std::to_string(got.materials.size()) + " / " + std::to_string(ref.materials.size());
        return false;
    }
    for (std::size_t m = 0; m < ref.materials.size(); ++m) d.materials += got.materials[m].name != ref.materials[m].name;
    if (got.indices != ref.indices) { why = "index buffer differs"; return false; }
    if (!got.skin || !ref.skin) { why = "missing skin"; return false; }
    const auto& gs = *got.skin;
    const auto& rs = *ref.skin;
    std::map<std::string, std::size_t> got_joint;
    for (std::size_t j = 0; j < gs.joint_names.size(); ++j) got_joint.emplace(upper(gs.joint_names[j]), j);
    d.joint_order_same = gs.joint_names == rs.joint_names;
    if (gs.joint_names.size() != rs.joint_names.size()) d.joint_names += 1;
    for (std::size_t j = 0; j < rs.joint_names.size(); ++j) {
        const auto it = got_joint.find(upper(rs.joint_names[j]));
        if (it == got_joint.end()) { ++d.joint_names; continue; }
        d.joint_parents += parent_name(gs, it->second) != parent_name(rs, j);
        for (unsigned k = 0; k < 16; ++k)
            d.bind = std::max(d.bind, double(std::abs(gs.inverse_bind[it->second][k] - rs.inverse_bind[j][k])));
    }
    for (std::size_t i = 0; i < ref.vertices.size(); ++i) {
        const auto& a = got.vertices[i];
        const auto& b = ref.vertices[i];
        if (a.material != b.material) { why = "vertex " + std::to_string(i) + " material differs"; return false; }
        float az, bz;
        std::memcpy(&az, a.tangent_frame, 4);
        std::memcpy(&bz, b.tangent_frame, 4);
        for (unsigned k = 0; k < 3; ++k) {
            d.position = std::max(d.position, double(std::abs(a.position[k] - b.position[k])));
            d.frame = std::max(d.frame, double(std::abs(a.normal[k] - b.normal[k])));
        }
        d.frame = std::max({d.frame, double(std::abs(a.decal_uv[0] - b.decal_uv[0])), double(std::abs(a.decal_uv[1] - b.decal_uv[1])),
                            double(std::abs(az - bz))});
        for (unsigned k = 0; k < 2; ++k)
            d.uv = std::max({d.uv, double(std::abs(a.uv[k] - b.uv[k])), double(std::abs(a.lightmap_uv[k] - b.lightmap_uv[k]))});
        for (unsigned k = 0; k < 4; ++k) {
            d.weight = std::max(d.weight, double(std::abs(gs.weights[i][k] - rs.weights[i][k])));
            if (rs.weights[i][k] > 0.f)
                d.influence_names += upper(gs.joint_names[gs.joints[i][k]]) != upper(rs.joint_names[rs.joints[i][k]]);
        }
    }
    const bool ok = d.position <= 1e-4 && d.frame <= 1e-5 && d.uv <= 1e-5 && d.weight <= 1e-6 && d.bind <= 1e-6 &&
                    !d.joint_names && !d.joint_parents && !d.influence_names && !d.materials;
    if (!ok) why = "values outside tolerance";
    return ok;
}

bool identical(const SkaterModel& a, const SkaterModel& b) {
    if (a.vertices.size() != b.vertices.size() || a.indices != b.indices || a.materials.size() != b.materials.size() ||
        a.native_frames != b.native_frames || !a.skin || !b.skin)
        return false;
    if (std::memcmp(a.vertices.data(), b.vertices.data(), a.vertices.size() * sizeof(SkateVertex)) != 0) return false;
    for (std::size_t m = 0; m < a.materials.size(); ++m)
        if (a.materials[m].name != b.materials[m].name || a.materials[m].albedo != b.materials[m].albedo ||
            a.materials[m].alpha_mode != b.materials[m].alpha_mode || a.materials[m].alpha_cutoff != b.materials[m].alpha_cutoff)
            return false;
    const auto& x = *a.skin;
    const auto& y = *b.skin;
    return x.joint_names == y.joint_names && x.joint_parents == y.joint_parents && x.inverse_bind == y.inverse_bind &&
           x.joints == y.joints && x.weights == y.weights;
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: skate3_cas_geometry_tests <game data dir> <repo dir>\n");
        return 2;
    }
    const fs::path big_path = fs::path(argv[1]) / "content" / "createacharacter.big";
    const fs::path refs = fs::path(argv[2]) / "private" / "cas" / "test-reference";
    if (!fs::is_regular_file(big_path)) {
        std::printf("SKIP: no %s\n", big_path.string().c_str());
        return 0;
    }
    std::vector<fs::path> profiles;
    if (fs::is_directory(refs))
        for (const auto& e : fs::directory_iterator(refs))
            if (e.path().extension() == ".txt" && fs::is_regular_file(fs::path(e.path()).replace_extension(".s3skater")))
                profiles.push_back(e.path());
    std::sort(profiles.begin(), profiles.end());
    if (profiles.empty()) {
        std::printf("SKIP: no reference profiles in %s (generate them with tools/cas/cas_build.py <name>.txt <name>.s3skater)\n",
                    refs.string().c_str());
        return 0;
    }
    int failures = 0;
    try {
        const BigArchive archive(big_path);
        const BigEntry* xml = nullptr;
        for (const auto& e : archive.entries()) {
            std::string p = e.path;
            for (auto& c : p) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (p.find("recipe/createacharacter/cas_db_") != std::string::npos && p.ends_with(".xml")) xml = &e;
        }
        if (!xml) throw std::runtime_error("no cas_db xml in createacharacter.big");
        const auto xml_bytes = archive.read(*xml);
        const auto db = parse_cas_db(std::string_view(reinterpret_cast<const char*>(xml_bytes.data()), xml_bytes.size()));

        // ---- every cas_db part model through the reader (what the old path would refuse is refused here too)
        std::map<std::uint64_t, CasPartGeometry> cache;
        std::map<std::string, int> refused;
        double read_ms = 0, convert_ms = 0, worst_convert = 0;
        std::size_t read_ok = 0, worst_vertices = 0;
        std::string worst_slot;
        std::map<std::string, std::size_t> morph_names;
        for (const auto& [id, model] : db.models) {
            const auto* entry = archive.find(cas_model_path(model));
            if (!entry) { ++refused["RX2 not in the archive"]; continue; }
            auto t = Clock::now();
            const auto bytes = archive.read(*entry);
            read_ms += ms_since(t);
            t = Clock::now();
            try {
                auto part = read_cas_part_geometry(bytes, model.slot);
                const double ms = ms_since(t);
                convert_ms += ms;
                if (ms > worst_convert) worst_convert = ms, worst_vertices = part.model.vertices.size(), worst_slot = model.slot;
                for (const auto& m : part.morphs) {
                    auto key = m.name.starts_with("fat") ? std::string("fat*") : m.name.starts_with("thin") ? std::string("thin*") : m.name;
                    if (key.starts_with("global_")) key = key.substr(0, key.find('_', 7)) + "_*";
                    ++morph_names[key];
                }
                cache.emplace(id, std::move(part));
                ++read_ok;
            } catch (const std::exception& e) {
                std::string what = e.what();
                what = what.substr(what.find(": ") + 2);
                if (const auto r = what.find(" Retail_"); r != std::string::npos) what.resize(r);
                ++refused[model.slot + ": " + what];
            }
        }
        std::printf("parts: %zu / %zu cas_db part models read; reading the RX2 from the BIG %.3f ms + converting %.3f ms per part"
                    " (mean); slowest convert %.3f ms (%s, %zu vertices)\n",
                    read_ok, db.models.size(), read_ms / double(db.models.size()), convert_ms / double(std::max<std::size_t>(read_ok, 1)),
                    worst_convert, worst_slot.c_str(), worst_vertices);
        for (const auto& [what, n] : refused) std::printf("  refused %3d  %s\n", n, what.c_str());
        std::printf("  morph targets:");
        for (const auto& [name, n] : morph_names) std::printf(" %s x%zu", name.c_str(), n);
        std::printf("\n");

        // ---- the references
        std::vector<std::pair<std::string, SkaterModel>> composed_skaters;
        for (const auto& path : profiles) {
            const auto name = path.stem().string();
            const auto profile = load_profile(path);
            if (!profile.corrected) std::printf("WARN %s: profile is not `corrected`; the old worker may have changed its parts\n", name.c_str());
            std::vector<const CasPartGeometry*> parts;
            std::string missing;
            for (const auto& [slot, id] : profile.parts) {
                const auto it = cache.find(id);
                if (it == cache.end() || it->second.slot != slot) missing += " " + slot;
                else parts.push_back(&it->second);
            }
            if (!missing.empty()) {
                std::printf("FAIL %s: parts not read:%s\n", name.c_str(), missing.c_str());
                ++failures;
                continue;
            }
            SkaterModel got;
            double best = 1e30, total = 0;
            constexpr int runs = 20;
            for (int r = 0; r < runs; ++r) {
                const auto t = Clock::now();
                got = compose_cas_skater(parts, profile.morphs);
                const double ms = ms_since(t);
                best = std::min(best, ms), total += ms;
            }
            const auto ref = load_skater_model(fs::path(path).replace_extension(".s3skater"));
            Diff d;
            std::string why;
            const bool ok = compare(got, ref, d, why);
            failures += !ok;
            std::printf("%s %s: %zu vertices, %zu indices, %zu materials, %zu joints (order %s); max |dposition| %.3g, |dT/B| %.3g,"
                        " |duv| %.3g, |dweight| %.3g, |dinverse bind| %.3g; joint names/parents/influence names off %zu/%zu/%zu,"
                        " material names off %zu%s%s\n",
                        ok ? "PASS" : "FAIL", name.c_str(), got.vertices.size(), got.indices.size(), got.materials.size(),
                        got.skin ? got.skin->joint_names.size() : 0, d.joint_order_same ? "same" : "differs", d.position, d.frame,
                        d.uv, d.weight, d.bind, d.joint_names, d.joint_parents, d.influence_names, d.materials,
                        why.empty() ? "" : "; ", why.c_str());
            std::printf("  compose (whole skater from read parts): best %.3f ms, mean %.3f ms over %d runs\n", best, total / runs, runs);
            // Not geometry (the material half sets these): the reference's albedo is its base colour texture and its alpha
            // mode MASK exactly when the part's cas_db material binds an 'alpha' channel (customisation_worker.build).
            std::size_t alpha_rule = 0;
            for (const auto& m : ref.materials) {
                const auto it = profile.material.find(m.name.substr(7));
                const auto mat = it == profile.material.end() ? db.materials.end() : db.materials.find(it->second);
                const bool alpha = mat != db.materials.end() &&
                                   std::any_of(mat->second.textures.begin(), mat->second.textures.end(),
                                               [](const auto& t) { return t.first == "alpha"; });
                alpha_rule += (m.alpha_mode == 1) != alpha;
            }
            std::printf("  %s reference alpha mode == (cas_db material has an alpha channel) for %zu / %zu materials\n",
                        alpha_rule ? "FAIL" : "PASS", ref.materials.size() - alpha_rule, ref.materials.size());
            failures += alpha_rule != 0;

            // apply_cas_morphs on a skater composed without morphs gives what compose gives with them.
            CasMorphValues zero;
            for (const auto& [key, v] : profile.morphs.targets) zero.targets[key] = 0.f;
            auto rebaked = compose_cas_skater(parts, zero);
            double displaced = 0; // what this profile's morphs move (a control on the position comparison)
            for (std::size_t i = 0; i < got.vertices.size(); ++i)
                for (unsigned k = 0; k < 3; ++k)
                    displaced = std::max(displaced, double(std::abs(got.vertices[i].position[k] - rebaked.vertices[i].position[k])));
            const auto t = Clock::now();
            apply_cas_morphs(rebaked, parts, profile.morphs);
            const double apply_ms = ms_since(t);
            const bool apply_ok = identical(rebaked, got);
            failures += !apply_ok;
            std::printf("  %s apply_cas_morphs == compose (%.3f ms); the morphs move vertices up to %.4f m\n",
                        apply_ok ? "PASS" : "FAIL", apply_ms, displaced);

            // save_skater_model -> load_skater_model round trip.
            const auto temp = fs::temp_directory_path() / ("skate3_cas_geometry_" + name + ".s3skater");
            const auto ts = Clock::now();
            save_skater_model(got, temp);
            const double save_ms = ms_since(ts);
            const auto back = load_skater_model(temp);
            fs::remove(temp);
            const bool trip = identical(back, got);
            failures += !trip;
            std::printf("  %s S3SKTR06 save / load round trip (save %.3f ms)\n", trip ? "PASS" : "FAIL", save_ms);
            composed_skaters.emplace_back(name, std::move(got));
        }

        // ---- joint_order keeps a live table: each skater composed on the first one's joints keeps those indices, appends
        // its own, and every influence still names the same joint.
        if (composed_skaters.size() > 1) {
            const auto& base = *composed_skaters.front().second.skin;
            for (std::size_t s = 1; s < composed_skaters.size(); ++s) {
                const auto profile = load_profile(refs / (composed_skaters[s].first + ".txt"));
                std::vector<const CasPartGeometry*> parts;
                for (const auto& [slot, id] : profile.parts) parts.push_back(&cache.at(id));
                const auto kept = compose_cas_skater(parts, profile.morphs, base.joint_names);
                const auto& plain = composed_skaters[s].second;
                bool ok = kept.skin && std::equal(base.joint_names.begin(), base.joint_names.end(), kept.skin->joint_names.begin()) &&
                          kept.vertices.size() == plain.vertices.size() &&
                          std::memcmp(kept.vertices.data(), plain.vertices.data(), plain.vertices.size() * sizeof(SkateVertex)) == 0;
                for (std::size_t i = 0; ok && i < plain.vertices.size(); ++i)
                    for (unsigned k = 0; k < 4; ++k)
                        if (plain.skin->weights[i][k] > 0.f &&
                            upper(kept.skin->joint_names[kept.skin->joints[i][k]]) != upper(plain.skin->joint_names[plain.skin->joints[i][k]]))
                            ok = false;
                for (std::size_t j = 0; ok && j < kept.skin->joint_names.size(); ++j) {
                    const auto it = std::find(plain.skin->joint_names.begin(), plain.skin->joint_names.end(), kept.skin->joint_names[j]);
                    if (it == plain.skin->joint_names.end()) continue; // a kept joint this skater does not use
                    const auto p = static_cast<std::size_t>(it - plain.skin->joint_names.begin());
                    ok = parent_name(*kept.skin, j) == parent_name(*plain.skin, p) &&
                         kept.skin->inverse_bind[j] == plain.skin->inverse_bind[p];
                }
                failures += !ok;
                std::printf("%s joint_order: %s on %s's %zu joints -> %zu joints\n", ok ? "PASS" : "FAIL",
                            composed_skaters[s].first.c_str(), composed_skaters.front().first.c_str(), base.joint_names.size(),
                            kept.skin ? kept.skin->joint_names.size() : 0);
            }
        }
    } catch (const std::exception& e) {
        std::printf("FAIL: %s\n", e.what());
        return 1;
    }
    std::printf(failures ? "cas_geometry_tests: %d failure(s)\n" : "cas_geometry_tests: all passed\n", failures);
    return failures ? 1 : 0;
}
