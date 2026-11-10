// SPDX-License-Identifier: GPL-3.0-only
// See cas_originals.hpp.
#include "skate3/assets/cas_originals.hpp"
#include "skate3/assets/rx2_world.hpp"
#include "skate3/assets/xenos_texture.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstring>
#include <span>
#include <exception>
#include <set>
#include <string_view>
#include <atomic>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace skate3::assets {
namespace {

std::string lower(std::string_view s) {
    std::string out(s);
    for (auto& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// The cas_db channel a bundle texture was taken from: the albedo (kind 0 here) and kind 5 the diffuse, 6 normal, 7 specular, 8
// alpha, 9 decal. Kinds 1 / 2 / 3 (the HOST normal / specular / params maps of skater-materials.s3matx: derived, none matches
// a game texture), 4 (native bank) and 10 (blank decal2) are not game textures.
const char* channel_of(std::uint32_t kind) {
    switch (kind) {
    case 0: case 5: return "diffuse";
    case 6: return "normal";
    case 7: return "specular";
    case 8: return "alpha";
    case 9: return "decal";
    default: return nullptr;
    }
}

// The first block and the middle block of the candidate's level 0 against the bundle's texels there.
bool blocks_match(std::span<const std::uint8_t> rx2, const Rx2Texture& tx, const SkateTexture& t) {
    try {
        const auto first = decode_xenos_block(rx2, tx, 0, 0);
        std::uint32_t d = 1;
        while (std::size_t(d) * d * 4 < first.size()) ++d;
        const std::uint32_t wb = (t.width + d - 1) / d, hb = (t.height + d - 1) / d;
        const std::array<std::array<std::uint32_t, 2>, 2> probes{{{0, 0}, {wb / 2, hb / 2}}};
        for (const auto& [bx, by] : probes) {
            const auto px = (bx == 0 && by == 0) ? first : decode_xenos_block(rx2, tx, bx, by);
            for (std::uint32_t y = 0; y < d; ++y)
                for (std::uint32_t x = 0; x < d; ++x) {
                    const std::uint32_t X = bx * d + x, Y = by * d + y;
                    if (X >= t.width || Y >= t.height) continue;
                    if (std::memcmp(px.data() + (std::size_t(y) * d + x) * 4, t.rgba.data() + (std::size_t(Y) * t.width + X) * 4, 4) != 0) return false;
                }
        }
        return true;
    } catch (const std::exception&) { return false; }
}

} // namespace

CasOriginalStats attach_cas_originals(const CasSources& src, SkaterModel* model, std::vector<MaterialMap>* maps) {
    const auto began = std::chrono::steady_clock::now();
    CasOriginalStats st;
    if (!src.db) return st;
    // slot -> channel -> candidate texture ids (every material variant the slot's models allow)
    std::unordered_map<std::string, std::unordered_map<std::string, std::set<std::uint64_t>>> candidates;
    for (const auto& [asset, m] : src.db->models)
        for (const auto& loop : m.material_loops)
            for (const auto variant : loop) {
                const auto mat = src.db->materials.find(variant);
                if (mat == src.db->materials.end()) continue;
                for (const auto& [channel, texture] : mat->second.textures) candidates[lower(m.slot)][lower(channel)].insert(texture);
            }
    // The jobs: one per bundle texture with a game channel; matched on worker threads (each candidate RX2 read at most once per
    // job, and skipped once its sizes are known not to fit).
    struct Job { SkateTexture* texture; std::string material; const char* channel; const std::set<std::uint64_t>* ids; };
    std::vector<Job> jobs;
    const auto add = [&](SkateTexture& t, std::string_view material, std::uint32_t kind) {
        const char* channel = channel_of(kind);
        if (!channel || t.original || t.width <= 1 || t.height <= 1 || t.rgba.size() != std::size_t(t.width) * t.height * 4) return;
        std::string slot(material);
        if (slot.starts_with("Retail_")) slot = slot.substr(7);
        const std::set<std::uint64_t>* ids = nullptr;
        if (const auto s = candidates.find(lower(slot)); s != candidates.end())
            if (const auto c = s->second.find(channel); c != s->second.end()) ids = &c->second;
        jobs.push_back({&t, std::string(material), channel, ids});
    };
    if (model)
        for (const auto& m : model->materials)
            if (m.albedo && m.albedo <= model->textures.size()) add(model->textures[m.albedo - 1], m.name, 0);
    if (maps)
        for (auto& m : *maps) add(m.texture, m.material, m.kind);
    st.textures = jobs.size();

    std::mutex mutex; // guards `sizes` and the stats
    std::unordered_map<std::uint64_t, std::vector<std::array<std::uint32_t, 2>>> sizes; // candidate -> its 2D textures' sizes
    std::atomic<std::size_t> next{0};
    const auto work = [&] {
        for (std::size_t j; (j = next++) < jobs.size();) {
            Job& job = jobs[j];
            SkateTexture& t = *job.texture;
            const std::array<std::uint32_t, 2> want{t.width, t.height};
            bool found = false;
            if (job.ids)
                for (const auto id : *job.ids) {
                    {
                        std::lock_guard lock(mutex);
                        if (const auto known = sizes.find(id); known != sizes.end() &&
                            std::find(known->second.begin(), known->second.end(), want) == known->second.end()) continue;
                    }
                    const auto bytes = src.read(cas_texture_path(id));
                    if (!bytes) { std::lock_guard lock(mutex); sizes[id]; continue; }
                    Rx2Arena arena;
                    try { arena = parse_rx2(*bytes); } catch (const std::exception&) { std::lock_guard lock(mutex); sizes[id]; continue; }
                    {
                        std::lock_guard lock(mutex);
                        auto& dims = sizes[id];
                        if (dims.empty()) {
                            ++st.candidates;
                            for (const auto& tx : arena.textures) if (tx.dimension != 3) dims.push_back({tx.width, tx.height});
                        }
                    }
                    for (const auto& tx : arena.textures) {
                        if (tx.dimension == 3 || tx.width != t.width || tx.height != t.height) continue;
                        if (!blocks_match(*bytes, tx, t)) continue; // two blocks first: most candidates differ there
                        try {
                            auto g = std::make_shared<GpuTexture>(extract_xenos_texture(*bytes, tx));
                            const bool same = decode_texture_level(*g, 0) == t.rgba;
                            std::lock_guard lock(mutex);
                            ++st.decoded;
                            if (!same) continue;
                            ++st.matched;
                            st.rgba_bytes += t.rgba.size();
                            st.original_bytes += g->data.size();
                            t.original = std::move(g);
                            t.rgba.clear();
                            t.rgba.shrink_to_fit();
                            found = true;
                            break;
                        } catch (const std::exception&) {}
                    }
                    if (found) break;
                }
            if (!found) {
                std::lock_guard lock(mutex);
                st.unmatched.push_back(job.material + " " + job.channel + " " + std::to_string(want[0]) + "x" + std::to_string(want[1]));
            }
        }
    };
    {
        const unsigned n = std::max(1u, std::min(8u, std::thread::hardware_concurrency()));
        std::vector<std::thread> pool;
        for (unsigned k = 1; k < n && k < jobs.size(); ++k) pool.emplace_back(work);
        work();
        for (auto& th : pool) th.join();
    }
    std::sort(st.unmatched.begin(), st.unmatched.end());
    st.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
    return st;
}

} // namespace skate3::assets
