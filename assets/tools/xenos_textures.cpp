// SPDX-License-Identifier: GPL-3.0-only
// skate3_xenos_textures: checks the original world textures of a district (Pres + Tex streams) against the Xenos layout
// (xenos_texture.hpp) and, optionally, against a converted .skate. Prints statistics only, never game bytes.
//
//   skate3_xenos_textures <data dir> <District> [--skate MAP.skate] [--verbose]
//
// Per texture: the computed layout must fit the BaseResource (and its end is compared with the resource size); the mip address
// word must equal the base slices' size; every level l >= 1 decoded must match the 2x2 box reduction of level l-1 (mean
// absolute error per channel, histogram). With --skate, level 0 of the chosen copy (Tex when a texture is in both streams,
// as the converter picks the larger one), rows flipped like map_writer, decoded with the reference decoder, must be
// byte-identical to the .skate's RGBA.
#include "skate3/assets/rx2_world.hpp"
#include "skate3/assets/skate_map.hpp"
#include "skate3/assets/world_district.hpp"
#include "skate3/assets/world_texture_stream.hpp"
#include "skate3/assets/xenos_texture.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <map>
#include <thread>
#include <string>
#include <unordered_map>
#include <vector>

using namespace skate3::assets;

namespace {

std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string skate_name(const std::string& rx2_name) { // "0x842baac558703b91.Texture" -> "0x842baac558703b91"
    std::string n = lower(rx2_name);
    if (n.size() > 8 && n.ends_with(".texture")) n.resize(n.size() - 8);
    return n;
}

double reduction_error(const GpuTexture& t, std::uint32_t level, std::uint32_t face) {
    const auto hi = decode_texture_level(t, level - 1, face), lo = decode_texture_level(t, level, face);
    const auto& H = t.levels[level - 1];
    const auto& L = t.levels[level];
    double sum = 0;
    std::size_t n = 0;
    for (std::uint32_t y = 0; y < L.height; ++y)
        for (std::uint32_t x = 0; x < L.width; ++x)
            for (unsigned c = 0; c < 3; ++c) { // RGB: DXT1 punch-through alpha makes A noisy
                double avg = 0;
                unsigned k = 0;
                for (unsigned dy = 0; dy < 2; ++dy)
                    for (unsigned dx = 0; dx < 2; ++dx) {
                        const std::uint32_t sx = std::min(2 * x + dx, H.width - 1), sy = std::min(2 * y + dy, H.height - 1);
                        avg += hi[(std::size_t(sy) * H.width + sx) * 4 + c];
                        ++k;
                    }
                sum += std::fabs(avg / k - lo[(std::size_t(y) * L.width + x) * 4 + c]);
                ++n;
            }
    return n ? sum / double(n) : 0.0;
}

// Pearson correlation of level l with the 2x2 reduction of level l-1 over RGB (a misplaced level decorrelates; a different
// authoring filter does not).
double reduction_correlation(const GpuTexture& t, std::uint32_t level, std::uint32_t face) {
    const auto hi = decode_texture_level(t, level - 1, face), lo = decode_texture_level(t, level, face);
    const auto& H = t.levels[level - 1];
    const auto& L = t.levels[level];
    double sa = 0, sb = 0, saa = 0, sbb = 0, sab = 0;
    std::size_t n = 0;
    for (std::uint32_t y = 0; y < L.height; ++y)
        for (std::uint32_t x = 0; x < L.width; ++x)
            for (unsigned c = 0; c < 3; ++c) {
                double avg = 0;
                for (unsigned dy = 0; dy < 2; ++dy)
                    for (unsigned dx = 0; dx < 2; ++dx)
                        avg += hi[(std::size_t(std::min(2 * y + dy, H.height - 1)) * H.width + std::min(2 * x + dx, H.width - 1)) * 4 + c];
                avg /= 4;
                const double b = lo[(std::size_t(y) * L.width + x) * 4 + c];
                sa += avg, sb += b, saa += avg * avg, sbb += b * b, sab += avg * b;
                ++n;
            }
    const double va = saa - sa * sa / double(n), vb = sbb - sb * sb / double(n);
    if (va < 1e-6 || vb < 1e-6) return 1.0; // flat levels
    return (sab - sa * sb / double(n)) / std::sqrt(va * vb);
}

struct Chosen { std::string stream; std::vector<std::uint8_t> rx2; Rx2Texture texture; };

// --search-tail: for an uncompressed tail level, the tail position (texels) whose stored texels best match the 2x2 reduction
// of the level above (as laid out by xenos_texture_layout). Endian-swapped payload `src`, layout `X`.
std::array<std::uint32_t, 4> best_tail_position(const GpuTexture& g, std::uint32_t level, const std::vector<std::uint8_t>& src,
                                                const XenosLevelLayout& X, std::uint32_t bpb) {
    const auto hi = decode_texture_level(g, level - 1, 0);
    const auto& H = g.levels[level - 1];
    const auto& L = g.levels[level];
    std::vector<double> want(std::size_t(L.width) * L.height * 3);
    for (std::uint32_t y = 0; y < L.height; ++y)
        for (std::uint32_t x = 0; x < L.width; ++x)
            for (unsigned c = 0; c < 3; ++c) {
                double avg = 0;
                for (unsigned dy = 0; dy < 2; ++dy)
                    for (unsigned dx = 0; dx < 2; ++dx)
                        avg += hi[(std::size_t(std::min(2 * y + dy, H.height - 1)) * H.width + std::min(2 * x + dx, H.width - 1)) * 4 + c];
                want[(std::size_t(y) * L.width + x) * 3 + c] = avg / 4;
            }
    GpuTexture one;
    one.format = g.format;
    one.levels = {GpuTextureLevel{L.width, L.height, 0, std::size_t(L.width) * L.height * bpb}};
    one.data.resize(one.levels[0].face_size);
    double best = 1e30;
    std::array<std::uint32_t, 4> at{};
    const unsigned bl = static_cast<unsigned>(std::countr_zero(bpb));
    const std::uint32_t rows = static_cast<std::uint32_t>(X.face_stride / (std::uint64_t(X.pitch_blocks) * bpb));
    for (std::uint32_t oy = 0; oy + L.height <= rows; ++oy)
        for (std::uint32_t ox = 0; ox + L.width <= X.pitch_blocks; ++ox) {
            for (std::uint32_t y = 0; y < L.height; ++y)
                for (std::uint32_t x = 0; x < L.width; ++x) {
                    const std::uint32_t px = ox + x, py = oy + y;
                    const std::uint32_t pitch = (X.pitch_blocks + 31u) & ~31u;
                    const std::uint32_t macro = ((px >> 5) + (py >> 5) * (pitch >> 5)) << (bl + 7);
                    const std::uint32_t micro = ((px & 7u) + ((py & 0xEu) << 2)) << bl;
                    const std::uint32_t off = macro + ((micro & ~0xFu) << 1) + (micro & 0xFu) + ((py & 1u) << 4);
                    const std::size_t a = X.offset + (((off & ~0x1FFu) << 3) + ((py & 16u) << 7) + ((off & 0x1C0u) << 2) +
                                                      (((((py & 8u) >> 2) + (px >> 3)) & 3u) << 6) + (off & 0x3Fu));
                    if (a + bpb <= src.size()) std::memcpy(one.data.data() + (std::size_t(y) * L.width + x) * bpb, src.data() + a, bpb);
                }
            const auto got = decode_texture_level(one, 0, 0);
            double e = 0;
            for (std::size_t i = 0; i < want.size(); ++i) e += std::fabs(want[i] - got[(i / 3) * 4 + i % 3]);
            if (ox == X.tail_x && oy == X.tail_y) at[3] = static_cast<std::uint32_t>(e / double(want.size()) * 100);
            if (e < best) best = e, at[0] = ox, at[1] = oy, at[2] = static_cast<std::uint32_t>(e / double(want.size()) * 100);
        }
    return at;
}

} // namespace

int main(int argc, char** argv) try {
    if (argc < 3) {
        std::fprintf(stderr, "usage: skate3_xenos_textures <data dir> <District> [--skate MAP.skate] [--verbose]\n");
        return 2;
    }
    std::filesystem::path skate_path;
    bool verbose = false, search_tail = false;
    std::map<std::string, std::size_t> tail_checks;
    for (int i = 3; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--skate" && i + 1 < argc) skate_path = argv[++i];
        else if (a == "--verbose") verbose = true;
        else if (a == "--search-tail") search_tail = true;
        else if (a == "--stream" && i + 1 < argc) { // X0,Z0:X1,Z1:...  focus path, 5 m steps (WorldTextureStream only)
            auto archive = std::make_unique<WorldArchive>(argv[1], argv[2]);
            DistrictLoadOptions textures_only;
            textures_only.models = false;
            textures_only.collision = false;
            const auto t_resident = std::chrono::steady_clock::now();
            auto district = load_district(*archive, textures_only); // the Pres copies (the resident set), as the viewer reads them
            const double resident_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_resident).count();
            WorldTextureStream stream(std::move(archive), std::move(district.textures));
            auto s = stream.stats();
            std::printf("STREAM %s resident_ms %.1f resident %zu (%.1f MB, %zu cubes) tex_cells %zu cells_ms %.1f\n", stream.district().c_str(),
                        resident_ms, s.resident_textures, s.resident_bytes / 1048576.0, s.cube_textures, s.tex_cells, s.cells_ms);
            std::vector<std::array<float, 2>> path;
            std::string text = argv[++i];
            for (std::size_t at = 0; at < text.size();) {
                const auto end = std::min(text.find(':', at), text.size());
                const std::string p = text.substr(at, end - at);
                const auto comma = p.find(',');
                path.push_back({std::stof(p.substr(0, comma)), std::stof(p.substr(comma + 1))});
                at = end + 1;
            }
            const auto t0 = std::chrono::steady_clock::now();
            stream.set_focus(path.front()[0], path.front()[1]);
            auto first = stream.load_focus_blocking(std::chrono::milliseconds(10000));
            s = stream.stats();
            std::printf("STREAM blocking at %.0f,%.0f: %zu changes, %zu cells (%s), streamed %.1f MB, %.1f ms\n", path.front()[0], path.front()[1], first.size(),
                        s.loaded_cells, s.focus_cell.c_str(), s.streamed_bytes / 1048576.0,
                        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
            for (std::size_t k = 1; k < path.size(); ++k) {
                const float dx = path[k][0] - path[k - 1][0], dz = path[k][1] - path[k - 1][1];
                const int steps = std::max(1, static_cast<int>(std::sqrt(dx * dx + dz * dz) / 5.f));
                for (int n = 1; n <= steps; ++n) {
                    stream.set_focus(path[k - 1][0] + dx * n / steps, path[k - 1][1] + dz * n / steps);
                    for (int frame = 0; frame < 10; ++frame) { // ~5 m per 10 frames: 30 m/s at 60 Hz
                        const auto c = stream.poll();
                        std::size_t in = 0, out = 0;
                        for (const auto& ch : c) (ch.high ? in : out) += 1;
                        if (!c.empty()) {
                            s = stream.stats();
                            std::printf("STREAM at %.0f,%.0f cell %s: +%zu -%zu textures, loaded %zu wanted %zu pending %zu, streamed %.1f MB, last cell %.1f ms\n",
                                        path[k - 1][0] + dx * n / steps, path[k - 1][1] + dz * n / steps, s.focus_cell.c_str(), in, out, s.loaded_cells,
                                        s.wanted_cells, s.pending_loads, s.streamed_bytes / 1048576.0, s.last_cell_ms);
                        }
                        std::this_thread::sleep_for(std::chrono::milliseconds(16));
                    }
                }
            }
            s = stream.stats();
            std::printf("STREAM done: cell loads %zu unloads %zu\n", s.cell_loads, s.cell_unloads);
            return 0;
        }
        else throw std::runtime_error("unknown option " + a);
    }
    const auto began = std::chrono::steady_clock::now();
    WorldArchive world(argv[1], argv[2]);
    std::map<std::string, std::size_t> formats;
    std::map<int, std::size_t> error_histogram; // floor(mean error) -> levels
    std::map<int, std::size_t> correlation_histogram; // levels with error > 12: floor(10 r) -> levels
    std::size_t textures = 0, levels = 0, size_exact = 0, size_short = 0, failures = 0, bad_levels = 0;
    std::uint64_t gpu_bytes[2] = {}, original_bytes[2] = {};
    std::unordered_map<std::string, Chosen> chosen;
    double worst = 0;
    std::string worst_name;
    for (const char* stream : {"Pres", "Tex"}) {
        const int si = std::string(stream) == "Tex";
        world.for_each_asset(stream, kAtocTexture, [&](const StreamAsset& a) {
            Rx2Arena arena;
            try { arena = parse_rx2(a.data); } catch (const std::exception& e) { ++failures; std::printf("FAIL parse %016llx: %s\n", (unsigned long long)a.asset_id, e.what()); return; }
            for (const auto& t : arena.textures) {
                ++textures;
                try {
                    std::uint64_t end = 0;
                    (void)xenos_texture_layout(t, &end);
                    (end == t.data_size ? size_exact : size_short) += 1;
                    if (verbose && end != t.data_size)
                        std::printf("SIZE %s %s %ux%u fmt %u levels %u: layout %llu resource %u\n", stream, t.name.c_str(), t.width, t.height,
                                    t.format, ((t.fetch[4] >> 6) & 15u) + 1, (unsigned long long)end, t.data_size);
                    const GpuTexture g = extract_xenos_texture(a.data, t);
                    formats[std::string(stream) + " " + gpu_format_name(g.format)] += 1;
                    if (search_tail && gpu_format_block_dim(g.format) == 1 && g.faces == 1) {
                        const auto layout = xenos_texture_layout(t);
                        std::vector<std::uint8_t> src(a.data.begin() + std::ptrdiff_t(t.data_offset), a.data.begin() + std::ptrdiff_t(t.data_offset + t.data_size));
                        if (t.endian == 1) for (std::size_t i = 0; i + 1 < src.size(); i += 2) std::swap(src[i], src[i + 1]);
                        else if (t.endian == 2) for (std::size_t i = 0; i + 3 < src.size(); i += 4) { std::swap(src[i], src[i + 3]); std::swap(src[i + 1], src[i + 2]); }
                        for (std::uint32_t l = 1; l < g.levels.size(); ++l) {
                            if (!layout[l].packed) continue;
                            const auto best = best_tail_position(g, l, src, layout[l], gpu_format_block_bytes(g.format));
                            const bool same = best[0] == layout[l].tail_x && best[1] == layout[l].tail_y;
                            // a 1x1 / 2x2 level matches many texels of a flat texture: only levels of 16+ texels whose formula
                            // position is clearly worse (error above 2x the best + 1) count as a layout miss
                            const bool small = std::uint64_t(g.levels[l].width) * g.levels[l].height < 16;
                            const bool miss = !same && !small && best[3] > 2 * best[2] + 100;
                            tail_checks[small ? "formula-or-ambiguous (< 16 texels)" : miss ? "other (layout miss)" : "formula"] += 1;
                            if (miss && verbose)
                                std::printf("TAIL %s %ux%u %s level %u: formula (%u,%u) err*100 %u, best (%u,%u) err*100 %u\n", t.name.c_str(), t.width, t.height,
                                            gpu_format_name(g.format), l, layout[l].tail_x, layout[l].tail_y, best[3], best[0], best[1], best[2]);
                        }
                    }
                    gpu_bytes[si] += g.data.size();
                    original_bytes[si] += t.data_size;
                    for (std::uint32_t l = 1; l < g.levels.size(); ++l)
                        for (std::uint32_t f = 0; f < g.faces; ++f) {
                            ++levels;
                            const double e = reduction_error(g, l, f);
                            error_histogram[static_cast<int>(std::floor(e))] += 1;
                            if (e > 12.0) {
                                ++bad_levels;
                                const double r = reduction_correlation(g, l, f);
                                correlation_histogram[static_cast<int>(std::floor(r * 10.0))] += 1;
                                if (verbose) std::printf("MIP %s %s %ux%u %s level %u face %u error %.2f correlation %.3f\n", stream, t.name.c_str(), t.width, t.height, gpu_format_name(g.format), l, f, e, r);
                            }
                            if (e > worst) { worst = e; worst_name = t.name + " level " + std::to_string(l); }
                        }
                    const std::string key = skate_name(t.name);
                    auto it = chosen.find(key);
                    // the converter keeps the larger copy (prepare_hawaiian_dream.py: width * height)
                    if (it == chosen.end() || std::uint64_t(t.width) * t.height > std::uint64_t(it->second.texture.width) * it->second.texture.height)
                        chosen[key] = Chosen{stream, a.data, t};
                } catch (const std::exception& e) {
                    ++failures;
                    std::printf("FAIL %s %s: %s\n", stream, t.name.c_str(), e.what());
                }
            }
        });
    }
    std::printf("textures %zu (layout size exact %zu, smaller than resource %zu), failures %zu\n", textures, size_exact, size_short, failures);
    for (const auto& [k, v] : tail_checks) std::printf("  uncompressed tail levels, best match at the %s position: %zu\n", k.c_str(), v);
    for (const auto& [k, v] : formats) std::printf("  format %s: %zu\n", k.c_str(), v);
    std::printf("mip levels checked %zu, mean error > 12: %zu, worst %.2f (%s)\n", levels, bad_levels, worst, worst_name.c_str());
    for (const auto& [k, v] : error_histogram) std::printf("  error [%d, %d): %zu\n", k, k + 1, v);
    for (const auto& [k, v] : correlation_histogram) std::printf("  error > 12, correlation [%.1f, %.1f): %zu\n", k / 10.0, (k + 1) / 10.0, v);
    std::printf("bytes Pres %.1f MB (resource %.1f MB), Tex %.1f MB (resource %.1f MB)\n", gpu_bytes[0] / 1048576.0, original_bytes[0] / 1048576.0,
                gpu_bytes[1] / 1048576.0, original_bytes[1] / 1048576.0);
    std::uint64_t chosen_bytes = 0;
    for (const auto& [k, c] : chosen) chosen_bytes += extract_xenos_texture(c.rx2, c.texture).data.size();
    std::printf("unique names %zu, chosen (larger copy) %.1f MB with all stored mips\n", chosen.size(), chosen_bytes / 1048576.0);

    if (!skate_path.empty()) {
        const SkateMap map = load_skate_map(skate_path);
        std::size_t identical = 0, different = 0, missing = 0, size_mismatch = 0;
        for (const auto& st : map.textures) {
            const auto it = chosen.find(lower(st.name));
            if (it == chosen.end()) { ++missing; if (verbose) std::printf("MISSING %s\n", st.name.c_str()); continue; }
            GpuTexture g = extract_xenos_texture(it->second.rx2, it->second.texture);
            flip_texture_rows(g);
            std::vector<std::uint8_t> rgba;
            for (std::uint32_t f = 0; f < g.faces; ++f) { const auto face = decode_texture_level(g, 0, f); rgba.insert(rgba.end(), face.begin(), face.end()); }
            if (st.width != g.width || st.height != g.height * g.faces) { ++size_mismatch; if (verbose) std::printf("SIZEDIFF %s\n", st.name.c_str()); continue; }
            if (rgba == st.rgba) ++identical;
            else {
                ++different;
                std::size_t n = 0, maxd = 0;
                for (std::size_t i = 0; i < rgba.size(); ++i) { const std::size_t dd = std::size_t(std::abs(int(rgba[i]) - int(st.rgba[i]))); n += dd != 0; maxd = std::max(maxd, dd); }
                if (verbose || different <= 10) std::printf("DIFF %s %s %ux%u: %zu bytes differ, max %zu\n", st.name.c_str(), it->second.stream.c_str(), st.width, st.height, n, maxd);
            }
        }
        std::printf("skate %s: textures %zu, level 0 identical %zu, different %zu, size mismatch %zu, not in the streams %zu\n",
                    skate_path.filename().string().c_str(), map.textures.size(), identical, different, size_mismatch, missing);
    }
    std::printf("elapsed_ms %lld\n", (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count());
    return failures ? 1 : 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
