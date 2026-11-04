// C++ port of tools/ollie_pose_export/main.rs (same output, no Rust dependency).
// Per 60 Hz sample of each stock clip: the skeleton centre of mass (24 physics parts, box-volume
// weights) and the board part (part 0) transform, in animation space after the RIG_TPOSE add.
// No axis flip or COM-height correction; neutral posture; head_has_hat = false.
// Output S3POSE03, floats as raw hex bits:
//   CLIP <name> <fps> <frame count>
//   FRAME <com x y z> <board part: 3x3 basis then translation, 12 words>
//   PARTS <24 mapped physical parts x 16 words: rows X, Y, Z, translation>
// Usage: skate3_ollie_pose_export ASSET_ROOT DB.big PHYS_TPOSE.txt NEW_OUT CLIP...
//   ASSET_ROOT holds private/stock/data/anim/{OnBoard,OffBoard}.abin (the retail banks).
// The small helpers below copy the Rust reference's float operation order exactly
// (skate-core physics/skeleton_animation_record.rs and rigid_body/dynamic_update.rs):
// Rust mul_add is std::fma, plain * + - stay separate single-precision operations.
#include "skate3/anim/animation_banks.hpp"
#include "skate3/anim/animation_frames.hpp"
#include "skate3/anim/pose_math.hpp"
#include "skate3/anim/sqt.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/game_data.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Part = std::array<std::array<float, 4>, 4>; // Rust AnimationPartTransform: X, Y, Z, translation
using V = std::array<float, 4>;

bool iequal(const std::string& a, const std::string& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
           });
}
std::string hex(float v) {
    char buffer[9];
    std::snprintf(buffer, sizeof buffer, "%08x", std::bit_cast<std::uint32_t>(v));
    return buffer;
}
float f(std::uint32_t w) { return std::bit_cast<float>(w); }

// dynamic_update.rs quaternion_basis (sqrt(2) rounded to binary32, fused negative product).
std::array<V, 3> quaternion_basis(const V& q) {
    const float r2 = f(0x3FB504F3u);
    V s{q[0] * r2, q[1] * r2, q[2] * r2, q[3] * r2};
    V d;
    for (int i = 0; i < 4; ++i) d[i] = std::fma(-s[i], s[i], 0.5f);
    const V dp{d[1], d[2], d[0], d[0]}, sp{s[1], s[2], s[0], s[0]}, sw{s[2], s[0], s[1], s[0]};
    V diagonal, products, wprod, plus, minus;
    for (int i = 0; i < 4; ++i) {
        diagonal[i] = d[i] + dp[i];
        products[i] = s[i] * sp[i];
        wprod[i] = s[3] * sw[i];
        plus[i] = products[i] + wprod[i];
        minus[i] = products[i] - wprod[i];
    }
    return {V{diagonal[1], plus[0], minus[2], 0.f}, V{minus[0], diagonal[2], plus[1], 0.f},
            V{plus[2], minus[1], diagonal[0], 0.f}};
}

// skeleton_animation_record.rs physics_bone_frame.
Part physics_bone_frame(const V& quaternion, const V& translation) {
    const auto [ri, up, at] = quaternion_basis(quaternion);
    return {V{ri[0], ri[1], ri[2], at[2]}, V{up[0], up[1], up[2], up[0]}, V{at[0], at[1], at[2], ri[1]}, translation};
}

// skeleton_animation_record.rs transform_point.
V transform_point(const Part& t, const V& p) {
    V out;
    for (int i = 0; i < 4; ++i) {
        const float x = std::fma(t[0][i], p[0], t[3][i]);
        const float y = std::fma(t[1][i], p[1], x);
        out[i] = std::fma(t[2][i], p[2], y);
    }
    return out;
}

// skeleton_animation_record.rs map_animation_parts.
std::array<Part, 24> map_animation_parts(const std::vector<Part>& globals, const std::array<std::size_t, 24>& indices,
                                         const std::array<Part, 24>& physics) {
    std::array<Part, 24> out{};
    for (std::size_t part = 0; part < 24; ++part) {
        const Part& a = globals.at(indices[part]);
        const Part& p = physics[part];
        for (int column = 0; column < 4; ++column) {
            if (column == 3) { out[part][3] = transform_point(a, p[3]); continue; }
            for (int lane = 0; lane < 4; ++lane) {
                const float x = p[column][0] * a[0][lane];
                const float y = std::fma(p[column][1], a[1][lane], x);
                out[part][column][lane] = std::fma(p[column][2], a[2][lane], y);
            }
        }
    }
    return out;
}

// SkeletonAnimationMasses::from_bone_data + normalize (82BE4900 / 82BEBAA8 order).
std::array<float, 24> fractional_masses(const std::array<V, 24>& sizes, const std::array<std::uint32_t, 24>& shapes) {
    std::array<float, 24> w{};
    for (std::size_t i = 0; i < 24; ++i)
        w[i] = (i == 0 || shapes[i] >= 3) ? 0.f : (sizes[i][0] * sizes[i][1]) * sizes[i][2];
    float total = 0.f;
    for (std::size_t i = 0; i < 24; ++i) total = (i % 8 == 0 || i % 8 == 7) ? w[i] + total : total + w[i];
    const float reciprocal = 1.f / total;
    for (auto& v : w) v = v * reciprocal;
    return w;
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 6) {
            std::cerr << "Usage: skate3_ollie_pose_export ASSET_ROOT DB.big PHYS_TPOSE.txt NEW_OUT CLIP...\n";
            return 2;
        }
        if (std::filesystem::exists(argv[4])) throw std::runtime_error("Refusing existing output");
        using namespace skate3::anim;
        const auto banks = AnimationBanks::load(argv[1]);
        const auto frames = AnimationFrames::from_banks(banks);
        const auto db = skate3::assets::load_attrib_database(argv[2]);

        struct Bone { std::string name; std::array<std::uint32_t, 28> words{}; };
        std::vector<Bone> bones;
        std::ifstream tpose(argv[3]);
        for (std::string line; std::getline(tpose, line);) {
            std::istringstream fields(line);
            std::string tag;
            Bone b;
            std::uint64_t offset{};
            if (!(fields >> tag) || tag != "BONE") continue;
            fields >> b.name >> offset;
            for (auto& w : b.words) { std::string h; fields >> h; w = static_cast<std::uint32_t>(std::stoul(h, nullptr, 16)); }
            bones.push_back(std::move(b));
        }
        if (bones.size() != 24) throw std::runtime_error("PHYS_TPOSE must have 24 bones");
        if (!iequal(bones[0].name, "Skateboard_Root")) throw std::runtime_error("part 0 must be the board");

        const auto* skeleton_bones = db.find_collection("physics_skeleton_bones", "default");
        if (!skeleton_bones) throw std::runtime_error("db.big has no physics_skeleton_bones/default");
        std::array<std::size_t, 24> indices{};
        std::array<Part, 24> physics{};
        std::array<V, 24> sizes{};
        std::array<std::uint32_t, 24> shapes{};
        for (std::size_t part = 0; part < 24; ++part) {
            const auto& b = bones[part];
            const auto hit = std::find_if(frames.bone_names.begin(), frames.bone_names.end(),
                                          [&](const std::string& n) { return iequal(n, b.name); });
            if (hit == frames.bone_names.end()) throw std::runtime_error("bone " + b.name + " not in the hierarchy");
            indices[part] = static_cast<std::size_t>(hit - frames.bone_names.begin());
            physics[part] = physics_bone_frame(V{f(b.words[12]), f(b.words[13]), f(b.words[14]), f(b.words[15])},
                                               V{f(b.words[16]), f(b.words[17]), f(b.words[18]), f(b.words[19])});
            sizes[part] = V{f(b.words[8]), f(b.words[9]), f(b.words[10]), 0.f};
            const auto field = db.resolve_field(*skeleton_bones, "PART_" + b.name);
            if (!field || !field->value) throw std::runtime_error("db.big has no PART_" + b.name);
            std::vector<std::uint8_t> raw;
            if (field->value->array) for (const auto& item : field->value->array->items) raw.insert(raw.end(), item.begin(), item.end());
            else raw.assign(field->value->raw.begin(), field->value->raw.end());
            if (raw.size() < 16) throw std::runtime_error("PART_" + b.name + " is shorter than 4 words");
            shapes[part] = (std::uint32_t(raw[12]) << 24) | (std::uint32_t(raw[13]) << 16) | (std::uint32_t(raw[14]) << 8) | raw[15];
        }
        const auto weights = fractional_masses(sizes, shapes);

        const auto& bind = frames.named_pose("RIG_TPOSE");
        if (bind.samples.size() != frames.parents.size()) throw std::runtime_error("RIG_TPOSE size mismatch");
        std::string out = "S3POSE03\nREFERENCE RIG_TPOSE\nSOURCE " + frames.source_sha256 + "\n";
        for (int c = 5; c < argc; ++c) {
            const std::string name = argv[c];
            const auto& clip = frames.clip(name);
            const float fps = f(clip.fps_bits);
            const std::size_t count = clip.frame_count();
            const auto samples = static_cast<std::size_t>(std::floor((static_cast<float>(count - 1) / fps) * 60.f)) + 1;
            out += "CLIP " + name + " " + hex(60.f) + " " + std::to_string(samples) + "\n";
            for (std::size_t k = 0; k < samples; ++k) {
                const auto selection = select_frames(static_cast<float>(k) / 60.f, fps, count, true, 0.f);
                std::vector<Part> globals;
                globals.reserve(clip.frames[0].size());
                for (std::size_t b = 0; b < clip.frames[0].size(); ++b) {
                    const Sqt motion = sample_key_vbr(sqt_from_words(clip.frames[selection.first][b]),
                                                      sqt_from_words(clip.frames[selection.second][b]), selection);
                    globals.push_back(sqt_to_matrix(add(motion, sqt_from_words(bind.samples[b]), true)));
                }
                compose_hierarchy_in_place(frames.parents, 0, globals);
                const auto parts = map_animation_parts(globals, indices, physics);
                V com{};
                for (std::size_t p = 0; p < 24; ++p)
                    for (int lane = 0; lane < 4; ++lane) com[lane] = std::fma(parts[p][3][lane], weights[p], com[lane]);
                const auto& b0 = parts[0];
                const float frame_words[] = {com[0], com[1], com[2], b0[0][0], b0[0][1], b0[0][2], b0[1][0], b0[1][1],
                                             b0[1][2], b0[2][0], b0[2][1], b0[2][2], b0[3][0], b0[3][1], b0[3][2]};
                out += "FRAME";
                for (const float v : frame_words) out += " " + hex(v);
                out += "\nPARTS";
                for (const auto& m : parts)
                    for (const auto& row : m)
                        for (const float v : row) out += " " + hex(v);
                out += "\n";
            }
        }
        std::ofstream(argv[4], std::ios::binary) << out;
        std::cout << "Exported " << (argc - 5) << " clips\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
}
