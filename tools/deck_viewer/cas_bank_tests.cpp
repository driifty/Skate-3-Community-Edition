// ==== Create-A-Skater ==== the CAS animation banks decoded at run time (cas_bank.hpp) against the files the bakers wrote from them
// (tools/cas/bake_cas_clip.py -> private/cas/cas_edit_<gender>[_<posture>].clip, tools/cas/bake_gestures.py -> private/menu/cas/
// gestures/*.clip and posture_<gender>.casp), when those are present.
// Usage: skate3_cas_bank_tests <game data folder (anim/cac_edit_*.abin, big/miscload.big)> [repo root]
#include "cas_bank.hpp"
#include "skate3/assets/big_archive.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>

using skate3::viewer::host::CasAnimation;
using skate3::viewer::host::CasBank;
namespace fs = std::filesystem;
namespace anim = skate3::anim;

namespace {
int failures = 0;
void fail(const std::string& what) { ++failures; std::printf("FAIL %s\n", what.c_str()); }

std::vector<std::uint8_t> file_bytes(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
float sqt_diff(const anim::Sqt& a, const anim::Sqt& b) {
    float w = 0;
    for (int k = 0; k < 3; ++k) w = std::max({w, std::abs(a.translation[k] - b.translation[k]), std::abs(a.scale[k] - b.scale[k])});
    float dot = 0;
    for (int k = 0; k < 4; ++k) dot += a.rotation[k] * b.rotation[k];
    for (int k = 0; k < 4; ++k) w = std::max(w, std::abs(a.rotation[k] - (dot < 0 ? -b.rotation[k] : b.rotation[k])));
    return w;
}
bool bitwise(const anim::Sqt& a, const anim::Sqt& b) {
    for (int k = 0; k < 3; ++k)
        if (a.translation[k] != b.translation[k] || a.scale[k] != b.scale[k]) return false;
    for (int k = 0; k < 4; ++k) if (a.rotation[k] != b.rotation[k]) return false;
    return true;
}

// a version-1 CASC (gestures: no hierarchy)
struct Casc1 { std::uint32_t bones = 0, frames = 0; float fps = 0; std::vector<anim::Sqt> bind, samples; };
std::optional<Casc1> read_casc1(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    char magic[4]{};
    std::uint32_t version = 0;
    Casc1 c;
    if (!in.read(magic, 4) || std::string_view(magic, 4) != "CASC" || !in.read(reinterpret_cast<char*>(&version), 4) || version != 1) return std::nullopt;
    in.read(reinterpret_cast<char*>(&c.bones), 4);
    in.read(reinterpret_cast<char*>(&c.frames), 4);
    in.read(reinterpret_cast<char*>(&c.fps), 4);
    const auto sqt = [&] {
        float v[10]{};
        in.read(reinterpret_cast<char*>(v), sizeof v);
        anim::Sqt q;
        q.translation = {v[0], v[1], v[2], 1.f};
        q.rotation = {v[3], v[4], v[5], v[6]};
        q.scale = {v[7], v[8], v[9], 1.f};
        return q;
    };
    for (std::uint32_t b = 0; b < c.bones; ++b) c.bind.push_back(sqt());
    for (std::uint64_t i = 0; i < std::uint64_t(c.bones) * c.frames; ++i) c.samples.push_back(sqt());
    if (!in) return std::nullopt;
    return c;
}

struct Stats { std::size_t samples = 0, exact = 0; float worst = 0; };
void compare(const std::string& what, const std::vector<anim::Sqt>& baked, const std::vector<anim::Sqt>& live, Stats& s) {
    if (baked.size() != live.size()) { fail(what + ": " + std::to_string(baked.size()) + " vs " + std::to_string(live.size()) + " samples"); return; }
    for (std::size_t i = 0; i < baked.size(); ++i) {
        ++s.samples;
        if (bitwise(baked[i], live[i])) ++s.exact;
        s.worst = std::max(s.worst, sqt_diff(baked[i], live[i]));
    }
}
constexpr float kTolerance = 2e-6f; // float rounding between the Python decoder and the native one (reported, not hidden)
void report(const std::string& what, const Stats& s) {
    std::printf("%s: %zu samples, %zu bit-identical, max difference %.3g\n", what.c_str(), s.samples, s.exact, s.worst);
    if (s.worst > kTolerance) fail(what + ": samples differ by " + std::to_string(s.worst));
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: skate3_cas_bank_tests <game data folder> [repo root]\n"); return 2; }
    const fs::path data = argv[1], repo = argc > 2 ? fs::path(argv[2]) : fs::path();
    try {
        for (const char* gender : {"male", "female"}) {
            const auto path = data / "anim" / (std::string("cac_edit_") + gender + ".abin");
            if (!fs::exists(path)) { std::printf("SKIP %s not present\n", path.string().c_str()); continue; }
            const auto bank = CasBank::parse(file_bytes(path), path.filename().string());
            const auto bind = bank.pose_named("CAC_");
            if (!bind) { fail(path.string() + ": no CAC_ pose"); continue; }
            for (const char* posture : {"", "_stiff", "_slouch", "_buff"}) {
                std::string clip_name = "CAS_STAND";
                for (const char* p = posture; *p; ++p) clip_name += static_cast<char>(std::toupper(static_cast<unsigned char>(*p)));
                const auto live = bank.clip(clip_name, *bind);
                const auto baked_path = repo / "private" / "cas" / (std::string("cas_edit_") + gender + posture + ".clip");
                std::printf("LOOP cac_edit_%s %s: %u frames @ %g fps, bind %s\n", gender, clip_name.c_str(), live.frames, live.fps, bind->c_str());
                if (repo.empty() || !fs::exists(baked_path)) continue;
                const auto baked = CasAnimation::read(baked_path);
                if (baked.bones != live.bones || baked.frames != live.frames || baked.fps != live.fps) { fail(baked_path.string() + ": dimensions"); continue; }
                if (baked.parents != live.parents) fail(baked_path.string() + ": parents");
                if (baked.names != live.names)
                    for (std::size_t b = 0; b < baked.names.size(); ++b)
                        if (baked.names[b] != live.names[b]) { fail(baked_path.string() + ": bone " + std::to_string(b) + " " + baked.names[b] + " vs " + live.names[b]); break; }
                Stats s;
                compare(baked_path.filename().string() + " bind", baked.bind, live.bind, s);
                compare(baked_path.filename().string() + " samples", baked.samples, live.samples, s);
                report("LOOP " + baked_path.filename().string(), s);
            }
        }
        const auto misc_path = data / "big" / "miscload.big";
        if (!fs::exists(misc_path)) { std::printf("SKIP %s not present\n", misc_path.string().c_str()); }
        else {
            const skate3::assets::BigArchive misc(misc_path);
            Stats gestures;
            std::size_t files = 0, without_clip = 0;
            for (const auto& e : misc.entries()) {
                std::string p = e.path;
                for (auto& c : p) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (!p.starts_with("data/anim/gesture/cac_") || !p.ends_with(".abin")) continue;
                ++files;
                const auto stem = p.substr(p.rfind('/') + 1, p.size() - p.rfind('/') - 6);
                const auto bank = CasBank::parse(misc.read(e), stem);
                const bool female = stem.starts_with("cac_female_");
                const auto names = bank.clip_names();
                const auto baked_path = repo / "private" / "menu" / "cas" / "gestures" / (stem + ".clip");
                if (names.empty()) { ++without_clip; if (fs::exists(baked_path)) fail(stem + ": baked clip but the bank has none"); continue; }
                // bake_gestures.py: abin.clips[0] (the file's first clip record), bound to CAC_MALE / CAC_FEMALE exactly
                const auto bind = bank.pose_named(female ? "CAC_FEMALE" : "CAC_MALE", true);
                if (!bind) { fail(stem + ": no bind pose"); continue; }
                if (names.size() != 1) std::printf("GESTURE %s has %zu clips\n", stem.c_str(), names.size());
                const auto live = bank.clip(names.front(), *bind);
                if (repo.empty() || !fs::exists(baked_path)) continue;
                const auto baked = read_casc1(baked_path);
                if (!baked) { fail(baked_path.string() + ": unreadable"); continue; }
                if (baked->bones != live.bones || baked->frames != live.frames || baked->fps != live.fps) { fail(stem + ": dimensions"); continue; }
                compare(stem + " bind", baked->bind, live.bind, gestures);
                compare(stem + " samples", baked->samples, live.samples, gestures);
            }
            report("GESTURES " + std::to_string(files) + " files (" + std::to_string(without_clip) + " without a clip)", gestures);
            for (const char* gender : {"male", "female"}) {
                const auto* e = misc.find(std::string("data/anim/gesture/cac_") + gender + "_wave.abin");
                if (!e) { fail(std::string("no cac_") + gender + "_wave.abin"); continue; }
                const auto bank = CasBank::parse(misc.read(*e), "wave");
                std::vector<anim::Sqt> live;
                for (const char* name : {"POSTURE_STIFF_POSE", "POSTURE_SLOUCH_POSE", "POSTURE_BUFF_POSE"}) {
                    const auto p = bank.pose(name, true);
                    live.insert(live.end(), p.begin(), p.end());
                }
                const auto casp = repo / "private" / "menu" / "cas" / "gestures" / (std::string("posture_") + gender + ".casp");
                if (repo.empty() || !fs::exists(casp)) continue;
                std::ifstream in(casp, std::ios::binary);
                char magic[4]{};
                std::uint32_t head[3]{};
                in.read(magic, 4);
                in.read(reinterpret_cast<char*>(head), sizeof head);
                std::vector<anim::Sqt> baked(std::size_t(head[1]) * head[2]);
                for (auto& q : baked) {
                    float v[10]{};
                    in.read(reinterpret_cast<char*>(v), sizeof v);
                    q.translation = {v[0], v[1], v[2], 1.f};
                    q.rotation = {v[3], v[4], v[5], v[6]};
                    q.scale = {v[7], v[8], v[9], 1.f};
                }
                Stats s;
                compare(casp.filename().string(), baked, live, s);
                report("POSTURE " + casp.filename().string(), s);
            }
        }
    } catch (const std::exception& e) {
        fail(std::string("exception: ") + e.what());
    }
    if (failures) { std::printf("cas_bank_tests: %d failures\n", failures); return 1; }
    std::printf("cas_bank_tests: PASS\n");
    return 0;
}
