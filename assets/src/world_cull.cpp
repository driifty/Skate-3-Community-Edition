// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/assets/world_cull.hpp"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstring>
#include <stdexcept>
#include <string>
#include <thread>

namespace skate3::assets {
namespace {

struct Reader {
    std::span<const std::uint8_t> b;
    std::uint32_t u32(std::uint64_t at) const {
        if (at + 4 > b.size()) throw std::runtime_error("WORLD_CULL: read past the CPU section");
        return std::uint32_t(b[at]) << 24 | std::uint32_t(b[at + 1]) << 16 | std::uint32_t(b[at + 2]) << 8 | std::uint32_t(b[at + 3]);
    }
    std::uint16_t u16(std::uint64_t at) const {
        if (at + 2 > b.size()) throw std::runtime_error("WORLD_CULL: read past the CPU section");
        return static_cast<std::uint16_t>(std::uint32_t(b[at]) << 8 | b[at + 1]);
    }
    float f32(std::uint64_t at) const { return std::bit_cast<float>(u32(at)); }
};

struct Entry { std::uint32_t ptr{}, size{}, type{}; };

constexpr std::uint32_t kModelData = 0x00EB0001;   // pegasus::tRModelData
constexpr std::uint32_t kOptiMesh = 0x00EB0023;    // pegasus::tROptiMeshData (rx2_world.hpp kRx2MeshDescriptor)
constexpr std::uint32_t kAntiFrustum = 0x00EB0025; // pegasus::tAntiFrustumData (ProcessAntiFrustumData 82C9B690)

std::vector<Entry> dictionary(const Reader& r) {
    // RW4 arena header (rx2_world.hpp Rx2Header): +0x20 dictionary entry count, +0x30 dictionary offset; 24-byte entries
    // {ptr, reloc, size, alignment, type index, type id}.
    const std::uint32_t count = r.u32(0x20), offset = r.u32(0x30);
    if (count > 1u << 20) throw std::runtime_error("WORLD_CULL: implausible dictionary");
    std::vector<Entry> out(count);
    for (std::uint32_t i = 0; i < count; ++i) out[i] = {r.u32(offset + 24ull * i), r.u32(offset + 24ull * i + 8), r.u32(offset + 24ull * i + 20)};
    return out;
}

} // namespace

void parse_world_cull_asset(std::span<const std::uint8_t> cpu, std::uint64_t asset_id, std::uint32_t model, std::uint32_t tree,
                            WorldCullData& out, bool& model_found, bool& quads_found, bool& several_models) {
    model_found = quads_found = several_models = false;
    if (cpu.size() < 0x60 || std::memcmp(cpu.data(), "\x89RW4", 4) != 0) return;
    const Reader r{cpu};
    const auto recs = dictionary(r);
    const auto at = [&](std::uint32_t index, std::uint32_t type) -> const Entry& {
        if (index >= recs.size() || recs[index].type != type) throw std::runtime_error("WORLD_CULL: dictionary reference of the wrong type");
        return recs[index];
    };
    // Anti-frustum quads: AABB (32 B), u32 count (+0x20), rel offset (+0x24), then count x 4 vec4 world-space vertices (w 0).
    for (const Entry& e : recs) {
        if (e.type != kAntiFrustum) continue;
        const std::uint32_t count = r.u32(e.ptr + 0x20u);
        const std::uint64_t base = std::uint64_t(e.ptr) + r.u32(e.ptr + 0x24u);
        for (std::uint32_t k = 0; k < count; ++k) {
            WorldCurtainQuad q;
            q.tree = tree;
            q.asset = asset_id;
            for (std::uint32_t v = 0; v < 4; ++v)
                for (std::uint32_t c = 0; c < 3; ++c) q.v[v][c] = r.f32(base + 64ull * k + 16ull * v + 4ull * c);
            out.curtains.push_back(q);
            quads_found = true;
        }
    }
    std::size_t models = 0;
    const Entry* m = nullptr;
    for (const Entry& e : recs)
        if (e.type == kModelData) { ++models; m = &e; }
    if (models != 1) { several_models = models > 1; return; }
    const std::uint64_t o = m->ptr;
    const std::uint32_t meshes = r.u16(o + 0x32), islands = r.u16(o + 0x36);
    const std::uint64_t table = o + r.u32(o + 0x24), boxes = o + r.u32(o + 0x38), areas = o + r.u32(o + 0x3C);
    // The 4-lane groups of DoFrustumCulling over the model's island list (count rounded up to 4 by the ctor 82791CF8): a group is
    // area-tested when any of its area.w is nonzero; lanes past the last island read the bytes after the array (0 beyond the section).
    const std::uint32_t padded = (islands + 3u) & ~3u;
    std::vector<bool> group_tested(padded / 4, false);
    for (std::uint32_t k = 0; k < padded; ++k) {
        const std::uint64_t w = areas + 16ull * k + 12;
        const float value = w + 4 <= cpu.size() ? r.f32(w) : 0.f;
        if (value != 0.f) group_tested[k / 4] = true;
    }
    // The converter numbers meshes in TOC order of their records (mdl_parser: the i-th declaration / VB / IB; the same order as the
    // 0x00EB0023 records); the island arrays run in mesh-table order. Both orders agree in the retail data (render-cull-islands.md 2).
    std::vector<std::uint32_t> toc_rank(recs.size(), 0);
    for (std::uint32_t i = 0, rank = 0; i < recs.size(); ++i)
        if (recs[i].type == kOptiMesh) toc_rank[i] = rank++;
    std::uint32_t first = 0;
    for (std::uint32_t k = 0; k < meshes; ++k) {
        const std::uint32_t mesh_ref = r.u32(table + 8ull * k);
        const Entry& mesh = at(mesh_ref, kOptiMesh);
        const std::uint64_t q = mesh.ptr;
        const std::uint32_t n = r.u32(q + 0x38);
        const std::uint64_t params = q + r.u32(q + 0x44);
        WorldIslandMesh wm;
        wm.asset_id = asset_id;
        wm.mesh_index = toc_rank[mesh_ref];
        wm.model = model;
        // The index buffer object (0x000200EB): count at +0x20; its data is the base resource named at +0x18 (rx2_world.hpp
        // Rx2IndexBuffer), else the dictionary entry before it (the converter's reading).
        const std::uint32_t ib_index = r.u32(q + 0x30);
        const Entry& ib = at(ib_index, kRx2IndexBuffer);
        const std::uint32_t base_index = r.u32(ib.ptr + 0x18u);
        const Entry* base = base_index < recs.size() && recs[base_index].type == kRx2BaseResource ? &recs[base_index]
                          : ib_index > 0 && recs[ib_index - 1].type == kRx2BaseResource ? &recs[ib_index - 1] : nullptr;
        std::uint32_t count = r.u32(ib.ptr + 0x20u);
        if (base) count = std::min(count, base->size / 2u);
        wm.converter_indices = count - count % 3u;
        for (std::uint32_t j = 0; j < n; ++j) {
            const std::uint32_t g = first + j;
            if (g >= islands) throw std::runtime_error("WORLD_CULL: mesh islands exceed the model's");
            WorldIslandMesh::Island island;
            island.start_index = r.u32(params + 16ull * j + 8);
            island.index_count = r.u32(params + 16ull * j + 12);
            for (std::uint32_t c = 0; c < 3; ++c) {
                island.minimum[c] = r.f32(boxes + 32ull * g + 4ull * c);
                island.maximum[c] = r.f32(boxes + 32ull * g + 16 + 4ull * c);
            }
            for (std::uint32_t c = 0; c < 4; ++c) island.area[c] = r.f32(areas + 16ull * g + 4ull * c);
            island.area_tested = group_tested[g / 4];
            wm.islands.push_back(island);
        }
        first += n;
        out.meshes.push_back(std::move(wm));
    }
    if (first != islands) throw std::runtime_error("WORLD_CULL: mesh island counts do not add up to the model's");
    model_found = true;
}

void WorldCullCollector::add(std::string_view stream, const AtocRecord& record, std::span<const std::uint8_t> bytes) {
    if (stream != "Pres" || (record.asset_type != kAtocModel && record.asset_type != kAtocSimulation)) return;
    Result r;
    try {
        std::span<const std::uint8_t> cpu = bytes;
        if (bytes.size() >= 0x48 && std::memcmp(bytes.data(), "\x89RW4", 4) == 0) {
            const std::uint32_t base = Reader{bytes}.u32(0x44); // the GPU data's base = the CPU section's size (rx2_world.hpp Rx2Header)
            if (base > 0 && base < bytes.size()) cpu = bytes.first(base);
        }
        parse_world_cull_asset(cpu, record.asset_id, 0, 0, r.data, r.model, r.quads, r.several);
    } catch (const std::exception& e) {
        r.error = e.what();
    }
    std::lock_guard lock(mutex_);
    results_.emplace(record.asset_id, std::move(r));
}

WorldCullData WorldCullCollector::finish(const AtocTable& pres, std::string district) {
    WorldCullData out;
    out.district = std::move(district);
    std::lock_guard lock(mutex_);
    std::uint32_t model = 0, tree = 0;
    for (const AtocRecord& rec : pres.records) {
        const auto it = results_.find(rec.asset_id);
        if (it == results_.end()) continue;
        Result& r = it->second;
        if (!r.error.empty()) throw std::runtime_error(r.error);
        ++out.assets_read;
        if (r.several) ++out.skipped_models;
        if (r.model) {
            for (auto& m : r.data.meshes) {
                m.model = model;
                out.meshes.push_back(std::move(m));
            }
            ++model;
        }
        if (r.quads) {
            for (auto& q : r.data.curtains) {
                q.tree = tree;
                out.curtains.push_back(q);
            }
            ++tree;
        }
        results_.erase(it); // an asset id listed twice in the table counts once
    }
    out.models = model;
    return out;
}

WorldCullData read_world_cull_data(WorldArchive& archive, unsigned workers) {
    using clock = std::chrono::steady_clock;
    const auto started = clock::now();
    const AtocTable& table = archive.table("Pres");
    if (table.records.empty()) throw std::runtime_error("WORLD_CULL: " + archive.district() + " has no Pres stream");
    const StreamSlotIndex index = archive.index_slots("Pres");
    const double index_ms = std::chrono::duration<double, std::milli>(clock::now() - started).count();
    // Model and simulation assets (anti-frustum data sits in both; render-cull-antifrustum.md 2), CPU sections only.
    std::vector<std::pair<const AtocRecord*, const StreamSlotRef*>> refs;
    for (const AtocRecord& rec : table.records) {
        if (rec.asset_type != kAtocModel && rec.asset_type != kAtocSimulation) continue;
        if (const auto it = index.first.find(rec.asset_id); it != index.first.end()) refs.emplace_back(&rec, &it->second);
    }
    WorldCullCollector collector;
    std::atomic<std::size_t> next{0};
    std::mutex error_mutex;
    std::string error;
    const auto work = [&] {
        for (std::size_t i; (i = next.fetch_add(1)) < refs.size();) {
            try {
                const auto cpu = archive.read_asset(index, *refs[i].second, true);
                collector.add("Pres", *refs[i].first, cpu);
            } catch (const std::exception& e) {
                std::lock_guard lock(error_mutex);
                if (error.empty()) error = e.what();
            }
        }
    };
    std::vector<std::thread> threads;
    for (unsigned t = 1; t < std::max(1u, workers); ++t) threads.emplace_back(work);
    work();
    for (auto& t : threads) t.join();
    if (!error.empty()) throw std::runtime_error(error);
    WorldCullData out = collector.finish(table, archive.district());
    out.index_ms = index_ms;
    out.read_ms = std::chrono::duration<double, std::milli>(clock::now() - started).count() - index_ms;
    return out;
}

} // namespace skate3::assets
