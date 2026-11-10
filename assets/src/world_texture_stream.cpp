// SPDX-License-Identifier: GPL-3.0-only
// See world_texture_stream.hpp (TU3 addresses there and in research/WORLD_STREAMING_TEXTURES.md).
#include "skate3/assets/world_texture_stream.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cctype>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <stdexcept>
#include <thread>

namespace skate3::assets {

std::string world_texture_key(std::string_view rx2_name) {
    std::string n(rx2_name);
    for (auto& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (n.size() > 8 && n.ends_with(".texture")) n.resize(n.size() - 8);
    return n;
}

namespace {

using Clock = std::chrono::steady_clock;
double ms_since(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

// The converter's texture id (prepare_hawaiian_dream._texture_id): the last "0x<16 hex>.Texture" in the arena bytes.
std::string texture_name_in(std::span<const std::uint8_t> bytes) {
    std::string last;
    static constexpr char suffix[] = ".Texture";
    for (std::size_t i = 18; i + 8 <= bytes.size(); ++i) {
        if (std::memcmp(bytes.data() + i, suffix, 8) != 0) continue;
        const std::size_t at = i - 18;
        if (bytes[at] != '0' || (bytes[at + 1] != 'x' && bytes[at + 1] != 'X')) continue;
        bool hex = true;
        for (std::size_t k = at + 2; k < i && hex; ++k) hex = std::isxdigit(bytes[k]) != 0;
        if (hex) last.assign(reinterpret_cast<const char*>(bytes.data() + at), 18);
    }
    return last.empty() ? std::string() : world_texture_key(last);
}

// The name and shape of an RX2 texture asset from its CPU section alone (header, dictionary, the 0x000200E8 texture object with its
// fetch constant: these all sit below the buffer base, docs/rendering/RX2_WORLD.md 2.2 / 2.7). One texture per asset in the world streams.
struct CpuTextureInfo { std::string key; bool cube = false; };
CpuTextureInfo cpu_texture_info(std::span<const std::uint8_t> cpu) {
    CpuTextureInfo info;
    info.key = texture_name_in(cpu);
    const auto u32 = [&](std::size_t o) -> std::uint32_t {
        if (o + 4 > cpu.size()) return 0;
        return std::uint32_t(cpu[o]) << 24 | std::uint32_t(cpu[o + 1]) << 16 | std::uint32_t(cpu[o + 2]) << 8 | cpu[o + 3];
    };
    const std::uint32_t count = u32(0x20), dict = u32(0x30);
    for (std::uint32_t i = 0; i < count && dict + 24ull * (i + 1) <= cpu.size(); ++i) {
        const std::size_t e = dict + 24ull * i;
        if (u32(e + 20) != 0x000200E8u) continue;
        const std::uint32_t ptr = u32(e);
        if (ptr + 28 + 24 > cpu.size()) continue;
        info.cube = info.cube || ((u32(ptr + 28 + 20) >> 9) & 3u) == 3u; // fetch w5 dimension 3
    }
    return info;
}

// ---- the stream index cache (HOST): slot headers and texture names, regenerated whenever the archive changes. Reading 13,700
// slot headers scattered over DownTown's 843 MB archive took 3.5 s cold; the cache makes later loads read only what they decode.
constexpr char kCacheMagic[8] = {'S', '3', 'W', 'S', 'I', '0', '0', '1'};
struct CacheWriter {
    std::vector<std::uint8_t> b;
    void u8(std::uint8_t v) { b.push_back(v); }
    void u32(std::uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(static_cast<std::uint8_t>(v >> (8 * i))); }
    void u64(std::uint64_t v) { u32(static_cast<std::uint32_t>(v)); u32(static_cast<std::uint32_t>(v >> 32)); }
    void str(const std::string& s) { u32(static_cast<std::uint32_t>(s.size())); b.insert(b.end(), s.begin(), s.end()); }
};
struct CacheReader {
    std::span<const std::uint8_t> b;
    std::size_t at = 0;
    void need(std::size_t n) { if (at + n > b.size()) throw std::runtime_error("stream index cache truncated"); }
    std::uint8_t u8() { need(1); return b[at++]; }
    std::uint32_t u32() { need(4); std::uint32_t v = 0; for (int i = 0; i < 4; ++i) v |= std::uint32_t(b[at++]) << (8 * i); return v; }
    std::uint64_t u64() { const std::uint64_t lo = u32(); return lo | (std::uint64_t(u32()) << 32); }
    std::string str() { const auto n = u32(); need(n); std::string s(reinterpret_cast<const char*>(b.data() + at), n); at += n; return s; }
};
void write_index(CacheWriter& w, const StreamSlotIndex& index) {
    w.str(index.stream);
    w.u32(static_cast<std::uint32_t>(index.cells.size()));
    for (const auto& c : index.cells) {
        w.str(c.stem);
        w.u32(static_cast<std::uint32_t>(c.assets.size()));
        for (const auto id : c.assets) w.u64(id);
    }
    w.u64(index.slots);
    w.u32(static_cast<std::uint32_t>(index.first.size()));
    for (const auto& [id, r] : index.first) {
        w.u64(id);
        w.u32(r.cell);
        w.u64(r.slot.offset);
        w.u32(r.slot.stored_size);
        w.u32(r.slot.header_size);
        w.u32(r.slot.stride);
        for (const auto v : r.slot.sections) w.u32(v);
        w.u32(r.asset_type);
        w.u32(r.total_size);
    }
}
StreamSlotIndex read_index(CacheReader& r) {
    StreamSlotIndex index;
    index.stream = r.str();
    index.cells.resize(r.u32());
    for (auto& c : index.cells) {
        c.stem = r.str();
        c.assets.resize(r.u32());
        for (auto& id : c.assets) id = r.u64();
    }
    index.slots = static_cast<std::size_t>(r.u64());
    const std::uint32_t n = r.u32();
    for (std::uint32_t i = 0; i < n; ++i) {
        StreamSlotRef ref;
        const std::uint64_t id = r.u64();
        ref.cell = r.u32();
        ref.slot.asset_id = id;
        ref.slot.offset = r.u64();
        ref.slot.stored_size = r.u32();
        ref.slot.header_size = r.u32();
        ref.slot.stride = r.u32();
        for (auto& v : ref.slot.sections) v = r.u32();
        ref.asset_type = r.u32();
        ref.total_size = r.u32();
        if (ref.cell >= index.cells.size()) throw std::runtime_error("stream index cache: bad cell");
        index.first.emplace(id, ref);
    }
    return index;
}
std::string cache_identity(const WorldArchive& world) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(world.big_path(), ec);
    const auto stamp = std::filesystem::last_write_time(world.big_path(), ec).time_since_epoch().count();
    return std::filesystem::absolute(world.big_path()).lexically_normal().string() + "|" + world.stream_directory() + "|" + world.district() + "|" +
           std::to_string(size) + "|" + std::to_string(stamp);
}

constexpr float kTexStreamRadius = 100.f;  // flt_8225185C[kStreamType_Texture] (image: {200, 100, 100} at 0x8225185C)
constexpr float kNeighbourShrink = 5.f;    // sub_8247CB80: R - 5
constexpr std::size_t kTexNearest = 4;     // FindCollections 8247B3A0: Tex lists cut to 4

struct Cell {
    std::uint32_t slots = ~0u;      // index into tex_index.cells
    StreamCollection c;
    std::array<float, 2> centre{};  // record +80 (cell AABB centre)
    int stream_order{};             // record +96: z/10 + 10000 x (sub_8247C888)
    std::vector<std::uint32_t> neighbours; // indices into cells
    std::vector<std::string> keys;  // its textures' keys (streamable ones)
    enum State { unloaded, loading, loaded } state = unloaded;
};

struct Request { std::uint32_t cell; float distance; int order; };

} // namespace

struct WorldTextureStream::Impl {
    std::unique_ptr<WorldArchive> world;
    WorldTextureStreamOptions options;
    StreamSlotIndex pres, tex;
    std::unordered_map<std::string, std::shared_ptr<const GpuTexture>> resident;
    struct Known { bool cube = false; };
    std::unordered_map<std::string, Known> known;  // every texture name of the streams (CPU sections)
    std::set<std::string, std::less<>> streamable;
    std::thread resident_job;
    mutable std::mutex resident_mutex;
    std::condition_variable resident_cv;
    bool resident_done = false;
    std::string resident_error;
    std::vector<Cell> cells;
    std::map<std::pair<long, long>, std::uint32_t> by_centre;
    float size = 100.f, origin = 0.f;
    Stats st;

    std::optional<std::array<float, 2>> focus;
    bool dirty = false;
    std::vector<std::uint32_t> wanted;      // the focus's list after the cut (nearest first)
    std::vector<Request> loads, unloads;    // ordered by stream order (AddLoadRequest / AddUnloadRequest)
    std::unordered_map<std::string, std::uint32_t> refs; // key -> loaded cells holding it
    std::unordered_map<std::string, std::uint64_t> streamed_size;
    std::unordered_map<std::string, std::shared_ptr<const GpuTexture>> streamed_high; // the copies swapped in now (current())

    // ---- the background loader (one request in flight, as UpdateAssetStreamManager)
    std::mutex mutex;
    std::condition_variable wake;
    std::optional<std::uint32_t> job;
    struct Result { std::uint32_t cell; std::vector<std::pair<std::string, std::shared_ptr<const GpuTexture>>> textures; double ms; std::string error; };
    std::optional<Result> done;
    std::optional<std::uint32_t> in_flight;
    bool quit = false;
    std::thread worker;

    std::shared_ptr<const GpuTexture> extract(std::span<const std::uint8_t> rx2, const Rx2Texture& t) const {
        auto g = std::make_shared<GpuTexture>(extract_xenos_texture(rx2, t));
        if (options.flip_rows) flip_texture_rows(*g);
        return g;
    }

    void load_cell_job(std::uint32_t cell_index, Result& r) {
        const auto began = Clock::now();
        const Cell& cell = cells[cell_index];
        const auto bytes = world->read_cell(tex, cell.slots);
        const SfilCell sfil = parse_sfil(bytes);
        const AtocTable& table = world->table("Tex"); // cached at construction
        std::unordered_map<std::uint64_t, const AtocRecord*> records;
        for (const auto& rec : table.records) records.emplace(rec.asset_id, &rec);
        for (const auto& e : sfil.entries) {
            const auto it = records.find(e.asset_id);
            if (it == records.end() || it->second->asset_type != kAtocTexture) continue;
            const auto data = decode_sfil_asset(bytes, e, it->second->total_size);
            const Rx2Arena arena = parse_rx2(data);
            for (const auto& t : arena.textures) {
                std::string key = world_texture_key(t.name);
                if (!streamable.count(key)) continue; // cube maps stay resident at their Tex copy
                r.textures.emplace_back(std::move(key), extract(data, t));
            }
        }
        r.ms = ms_since(began);
    }

    void run() {
        for (;;) {
            std::uint32_t cell;
            {
                std::unique_lock lock(mutex);
                wake.wait(lock, [&] { return quit || job.has_value(); });
                if (quit) return;
                cell = *job;
                job.reset();
            }
            Result r;
            r.cell = cell;
            try { load_cell_job(cell, r); } catch (const std::exception& e) { r.error = e.what(); }
            std::lock_guard lock(mutex);
            done = std::move(r);
        }
    }

    std::optional<std::uint32_t> cell_at(float x, float z) const {
        // sub_8247D9B0: idx = floor((p - (O - S/2)) / S), name coordinate = idx * S + O
        const auto coordinate = [&](float p) { return std::floor((p - (origin - size * 0.5f)) / size) * size + origin; };
        const auto it = by_centre.find({std::lround(coordinate(x)), std::lround(coordinate(z))});
        if (it == by_centre.end()) return std::nullopt;
        return it->second;
    }

    void evaluate() {
        dirty = false;
        std::vector<std::uint32_t> next;
        std::string focus_cell;
        if (focus) {
            if (const auto c = cell_at((*focus)[0], (*focus)[1])) {
                focus_cell = cells[*c].c.name;
                next = cells[*c].neighbours;
                const auto d2 = [&](std::uint32_t i) {
                    const float dx = cells[i].centre[0] - (*focus)[0], dz = cells[i].centre[1] - (*focus)[1];
                    return dx * dx + dz * dz;
                };
                std::stable_sort(next.begin(), next.end(), [&](std::uint32_t a, std::uint32_t b) { return d2(a) < d2(b); });
                if (next.size() > kTexNearest) next.resize(kTexNearest);
                // sub_8247DCF0: diff by id; new -> load (cancels a pending unload), dropped -> unload (cancels a pending load)
                for (const std::uint32_t i : next) {
                    const auto pending = std::find_if(loads.begin(), loads.end(), [&](const Request& q) { return q.cell == i; });
                    if (pending != loads.end()) { pending->distance = d2(i); continue; }
                    const auto un = std::find_if(unloads.begin(), unloads.end(), [&](const Request& q) { return q.cell == i; });
                    if (un != unloads.end()) { unloads.erase(un); continue; }
                    if (cells[i].state == Cell::unloaded) add_request(loads, {i, d2(i), cells[i].stream_order});
                }
            }
        }
        st.focus_cell = focus_cell;
        for (const std::uint32_t i : wanted) {
            if (std::find(next.begin(), next.end(), i) != next.end()) continue;
            const auto pending = std::find_if(loads.begin(), loads.end(), [&](const Request& q) { return q.cell == i; });
            if (pending != loads.end()) { loads.erase(pending); continue; }
            if (cells[i].state != Cell::unloaded) add_request(unloads, {i, 0.f, cells[i].stream_order});
        }
        wanted = std::move(next);
    }

    static void add_request(std::vector<Request>& v, Request r) { // insert before the first larger stream order (AddLoadRequest)
        const auto at = std::find_if(v.begin(), v.end(), [&](const Request& q) { return q.order > r.order; });
        v.insert(at, r);
    }

    void unload(std::uint32_t i, std::vector<Change>& changes) {
        Cell& cell = cells[i];
        if (cell.state != Cell::loaded) return;
        cell.state = Cell::unloaded;
        ++st.cell_unloads;
        for (const auto& key : cell.keys) {
            auto it = refs.find(key);
            if (it == refs.end() || it->second == 0) continue;
            if (--it->second == 0) {
                changes.push_back({key, nullptr});
                st.streamed_bytes -= streamed_size[key];
                streamed_size.erase(key);
                streamed_high.erase(key);
            }
        }
    }

    std::vector<Change> poll() {
        std::vector<Change> changes;
        std::optional<Result> finished;
        {
            std::lock_guard lock(mutex);
            if (done) { finished = std::move(done); done.reset(); }
        }
        if (finished) {
            in_flight.reset();
            Cell& cell = cells[finished->cell];
            st.last_cell_ms = finished->ms;
            if (!finished->error.empty()) {
                cell.state = Cell::unloaded; // LoadComplete never ran; the request comes back on the next evaluation
                dirty = true;
            } else {
                cell.state = Cell::loaded;
                ++st.cell_loads;
                cell.keys.clear();
                for (auto& [key, texture] : finished->textures) {
                    cell.keys.push_back(key);
                    if (refs[key]++ == 0) {
                        streamed_size[key] = texture->data.size();
                        streamed_high[key] = texture;
                        st.streamed_bytes += texture->data.size();
                        changes.push_back({key, std::move(texture)});
                    }
                }
                // unloaded while it was in flight: the unload request waits for it (UpdateAssetStreamManager's gates)
            }
        }
        if (dirty) evaluate();
        if (!in_flight) { // one request per update: unloads first (front = stream order), then the nearest load
            if (!unloads.empty()) {
                const Request r = unloads.front();
                unloads.erase(unloads.begin());
                unload(r.cell, changes);
            } else if (!loads.empty()) {
                const auto best = std::min_element(loads.begin(), loads.end(), [](const Request& a, const Request& b) { return a.distance < b.distance; });
                const std::uint32_t i = best->cell;
                loads.erase(best);
                cells[i].state = Cell::loading;
                in_flight = i;
                std::lock_guard lock(mutex);
                job = i;
                wake.notify_one();
            }
        }
        return changes;
    }

    bool focus_loaded() const {
        if (dirty || in_flight || !loads.empty() || !unloads.empty()) return false;
        for (const std::uint32_t i : wanted) if (cells[i].state != Cell::loaded) return false;
        return true;
    }
};

WorldTextureStream::WorldTextureStream(std::unique_ptr<WorldArchive> world, const WorldTextureStreamOptions& options) : impl_(std::make_unique<Impl>()) {
    Impl& m = *impl_;
    m.world = std::move(world);
    m.options = options;
    auto began = Clock::now();
    (void)m.world->table("Pres");
    (void)m.world->table("Tex");
    std::unordered_map<std::uint64_t, CpuTextureInfo> pres_info, tex_info;
    const std::string identity = cache_identity(*m.world);
    const std::filesystem::path cache_path = options.cache_dir.empty() ? std::filesystem::path{} :
        options.cache_dir / (m.world->district() + ".s3wsi");
    bool cached = false;
    if (!cache_path.empty()) try {
        std::ifstream in(cache_path, std::ios::binary);
        std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        CacheReader r{bytes};
        r.need(8);
        if (std::memcmp(bytes.data(), kCacheMagic, 8) == 0) {
            r.at = 8;
            if (r.str() == identity) {
                m.pres = read_index(r);
                m.tex = read_index(r);
                for (auto* map : {&pres_info, &tex_info}) {
                    const std::uint32_t n = r.u32();
                    for (std::uint32_t i = 0; i < n; ++i) {
                        const std::uint64_t id = r.u64();
                        CpuTextureInfo info;
                        info.key = r.str();
                        info.cube = r.u8() != 0;
                        map->emplace(id, std::move(info));
                    }
                }
                m.world->bind_entries(m.pres);
                m.world->bind_entries(m.tex);
                cached = true;
                m.st.index_cached = true;
            }
        }
    } catch (const std::exception&) { cached = false; m.pres = {}; m.tex = {}; pres_info.clear(); tex_info.clear(); }
    if (!cached) {
        m.pres = m.world->index_slots("Pres");
        m.tex = m.world->index_slots("Tex");
    }
    if (m.pres.cells.empty()) throw std::runtime_error("World textures: " + m.world->district() + " has no Pres stream");
    m.st.index_ms = ms_since(began);

    // Names and shapes from the CPU sections only (the RX2 header, dictionary, texture objects and reference names): fast, so the
    // converted package can skip the textures the originals replace while the texels decode in the background.
    began = Clock::now();
    std::vector<const StreamSlotRef*> pres_textures;
    for (const auto& [id, ref] : m.pres.first) if (ref.asset_type == kAtocTexture) pres_textures.push_back(&ref);
    std::sort(pres_textures.begin(), pres_textures.end(), [](const StreamSlotRef* a, const StreamSlotRef* b) {
        return a->cell != b->cell ? a->cell < b->cell : a->slot.offset < b->slot.offset; // file order
    });
    std::vector<const StreamSlotRef*> tex_textures;
    for (const auto& [id, ref] : m.tex.first) if (ref.asset_type == kAtocTexture) tex_textures.push_back(&ref);
    std::sort(tex_textures.begin(), tex_textures.end(), [](const StreamSlotRef* a, const StreamSlotRef* b) {
        return a->cell != b->cell ? a->cell < b->cell : a->slot.offset < b->slot.offset;
    });
    // read on `workers` threads (one open file each), in file order per thread
    const auto gather = [&](const StreamSlotIndex& index, const std::vector<const StreamSlotRef*>& refs) {
        std::vector<CpuTextureInfo> out(refs.size());
        std::atomic<std::size_t> next{0};
        std::vector<std::string> errors(std::max(1u, options.workers));
        const auto run = [&](unsigned w) {
            for (std::size_t i; (i = next++) < refs.size();) {
                try { out[i] = cpu_texture_info(m.world->read_asset(index, *refs[i], true)); }
                catch (const std::exception& e) { errors[w] = e.what(); }
            }
        };
        {
            std::vector<std::jthread> pool;
            for (unsigned w = 1; w < std::max(1u, options.workers); ++w) pool.emplace_back(run, w);
            run(0);
        }
        for (const auto& e : errors) if (!e.empty()) throw std::runtime_error("World textures: " + e);
        return out;
    };
    if (!cached) {
        const auto pi = gather(m.pres, pres_textures);
        for (std::size_t k = 0; k < pres_textures.size(); ++k) pres_info.emplace(pres_textures[k]->slot.asset_id, pi[k]);
        const auto ti = gather(m.tex, tex_textures);
        for (std::size_t k = 0; k < tex_textures.size(); ++k) tex_info.emplace(tex_textures[k]->slot.asset_id, ti[k]);
        if (!cache_path.empty()) try { // the index cache (regenerated whenever the archive changes)
            CacheWriter w;
            w.b.insert(w.b.end(), kCacheMagic, kCacheMagic + 8);
            w.str(identity);
            write_index(w, m.pres);
            write_index(w, m.tex);
            for (const auto* map : {&pres_info, &tex_info}) {
                w.u32(static_cast<std::uint32_t>(map->size()));
                for (const auto& [id, info] : *map) { w.u64(id); w.str(info.key); w.u8(info.cube ? 1 : 0); }
            }
            std::filesystem::create_directories(cache_path.parent_path());
            auto temp = cache_path;
            temp += ".tmp";
            { std::ofstream out(temp, std::ios::binary | std::ios::trunc); out.write(reinterpret_cast<const char*>(w.b.data()), static_cast<std::streamsize>(w.b.size())); }
            std::filesystem::rename(temp, cache_path);
        } catch (const std::exception&) {}
    }
    for (const StreamSlotRef* ref : pres_textures) {
        const auto it = pres_info.find(ref->slot.asset_id);
        if (it == pres_info.end() || it->second.key.empty()) continue;
        auto& known = m.known[it->second.key];
        known.cube = known.cube || it->second.cube;
    }
    std::unordered_map<std::uint64_t, std::string> tex_keys;
    std::vector<const StreamSlotRef*> cube_tex;
    for (std::size_t k = 0; k < tex_textures.size(); ++k) {
        const StreamSlotRef& ref = *tex_textures[k];
        const std::uint64_t id = ref.slot.asset_id;
        const auto found = tex_info.find(id);
        if (found == tex_info.end()) continue;
        const auto& info = found->second;
        if (info.key.empty()) continue;
        const auto pres = m.known.find(info.key);
        if (info.cube || (pres != m.known.end() && pres->second.cube)) { cube_tex.push_back(&ref); continue; } // resident at its Tex copy
        if (options.stream) m.streamable.insert(info.key);
        tex_keys.emplace(id, info.key);
    }
    m.st.names_ms = ms_since(began);

    // The resident copies, decoded on `workers` threads in the background (resident() waits for them): every Pres texture, then the
    // Tex copies of the cube maps where larger.
    m.resident_job = std::thread([&m, pres_textures, cube_tex] {
        const auto t0 = Clock::now();
        std::mutex out_mutex;
        std::vector<std::string> errors;
        std::atomic<std::size_t> next{0};
        const auto keep = [&](std::span<const std::uint8_t> data, bool only_larger) {
            const Rx2Arena arena = parse_rx2(data);
            for (const auto& t : arena.textures) {
                auto g = m.extract(data, t);
                std::lock_guard lock(out_mutex);
                auto& slot = m.resident[world_texture_key(t.name)];
                if (!slot || (std::uint64_t(g->width) * g->height > std::uint64_t(slot->width) * slot->height)) slot = std::move(g);
                (void)only_larger;
            }
        };
        const auto decode = [&] {
            for (std::size_t i; (i = next++) < pres_textures.size();) {
                try { keep(m.world->read_asset(m.pres, *pres_textures[i]), false); }
                catch (const std::exception& e) { std::lock_guard lock(out_mutex); errors.push_back(e.what()); }
            }
        };
        {
            std::vector<std::jthread> pool;
            for (unsigned w = 1; w < std::max(1u, m.options.workers); ++w) pool.emplace_back(decode);
            decode();
        }
        for (const StreamSlotRef* ref : cube_tex) {
            try { keep(m.world->read_asset(m.tex, *ref), true); }
            catch (const std::exception& e) { errors.push_back(e.what()); }
        }
        std::lock_guard lock(m.resident_mutex);
        if (!errors.empty()) m.resident_error = std::to_string(errors.size()) + " textures failed, first: " + errors.front();
        m.st.resident_textures = m.resident.size();
        for (const auto& [k, g] : m.resident) m.st.resident_bytes += g->data.size();
        m.st.resident_ms = ms_since(t0);
        m.resident_done = true;
        m.resident_cv.notify_all();
    });

    // Cells (.xss / .xsm), the grid (cStreamFile::Update: S = cell width, O = S/2 - |first min x| % S) and the neighbour lists.
    const std::string d = m.world->district();
    const auto xss = m.world->read_stream_file(d + "_Tex.xss");
    const auto collections = xss.empty() ? std::vector<StreamCollection>{} : parse_stream_collections(xss, m.world->read_stream_file(d + "_Tex.xsm"));
    std::unordered_map<std::string, std::uint32_t> slot_of;
    for (std::uint32_t i = 0; i < m.tex.cells.size(); ++i) slot_of.emplace(m.tex.cells[i].stem, i);
    for (const auto& c : collections) {
        if (c.flag) continue;
        const auto s = slot_of.find(c.name);
        if (s == slot_of.end()) continue;
        Cell cell;
        cell.slots = s->second;
        cell.c = c;
        cell.centre = {(c.cell_min[0] + c.cell_max[0]) * 0.5f, (c.cell_min[2] + c.cell_max[2]) * 0.5f};
        cell.stream_order = static_cast<int>(std::floor(cell.centre[1] + 0.5f)) / 10 + 10000 * static_cast<int>(std::floor(cell.centre[0] + 0.5f));
        for (const std::uint64_t id : m.tex.cells[s->second].assets)
            if (const auto k = tex_keys.find(id); k != tex_keys.end() && m.streamable.count(k->second)) cell.keys.push_back(k->second);
        m.cells.push_back(std::move(cell));
    }
    if (!m.cells.empty()) {
        m.size = m.cells.front().c.cell_max[0] - m.cells.front().c.cell_min[0];
        m.origin = m.size * 0.5f - std::fmod(std::fabs(m.cells.front().c.cell_min[0]), m.size);
        const float h = kTexStreamRadius - kNeighbourShrink;
        for (std::uint32_t i = 0; i < m.cells.size(); ++i) {
            Cell& c = m.cells[i];
            m.by_centre[{std::lround(c.centre[0]), std::lround(c.centre[1])}] = i;
            for (std::uint32_t j = 0; j < m.cells.size(); ++j) {
                const Cell& o = m.cells[j];
                if (o.c.cell_min[0] <= c.centre[0] + h && o.c.cell_max[0] >= c.centre[0] - h && o.c.cell_min[2] <= c.centre[1] + h &&
                    o.c.cell_max[2] >= c.centre[1] - h)
                    c.neighbours.push_back(j);
            }
        }
    }
    m.st.streamable_textures = m.streamable.size();
    m.st.tex_cells = m.cells.size();
    if (options.stream && !m.cells.empty()) m.worker = std::thread([&m] { m.run(); });
}

WorldTextureStream::~WorldTextureStream() {
    if (impl_ && impl_->resident_job.joinable()) impl_->resident_job.join();
    if (impl_ && impl_->worker.joinable()) {
        {
            std::lock_guard lock(impl_->mutex);
            impl_->quit = true;
        }
        impl_->wake.notify_all();
        impl_->worker.join();
    }
}

const std::string& WorldTextureStream::district() const { return impl_->world->district(); }

void WorldTextureStream::wait_resident() const {
    std::unique_lock lock(impl_->resident_mutex);
    impl_->resident_cv.wait(lock, [&] { return impl_->resident_done; });
    if (!impl_->resident_error.empty()) throw std::runtime_error("World textures: " + impl_->resident_error);
}

bool WorldTextureStream::known(std::string_view key, bool* cube) const {
    const auto it = impl_->known.find(std::string(key));
    if (it == impl_->known.end()) return false;
    if (cube) *cube = it->second.cube;
    return true;
}

std::shared_ptr<const GpuTexture> WorldTextureStream::resident(std::string_view key) const {
    wait_resident();
    const auto it = impl_->resident.find(std::string(key));
    return it == impl_->resident.end() ? nullptr : it->second;
}

bool WorldTextureStream::streamable(std::string_view key) const { return impl_->streamable.count(key) != 0; }

void WorldTextureStream::set_focus(float x, float z) {
    Impl& m = *impl_;
    if (m.focus && (*m.focus)[0] == x && (*m.focus)[1] == z) return; // MoveStreamFocus: dirty on any change
    m.focus = std::array<float, 2>{x, z};
    m.dirty = true;
}

std::optional<std::array<float, 2>> WorldTextureStream::focus() const { return impl_->focus; }

std::vector<WorldTextureStream::Change> WorldTextureStream::poll() {
    if (!impl_->worker.joinable()) return {};
    return impl_->poll();
}

std::vector<WorldTextureStream::Change> WorldTextureStream::load_focus_blocking(std::chrono::milliseconds timeout) {
    std::vector<Change> all;
    if (!impl_->worker.joinable()) return all;
    const auto until = Clock::now() + timeout;
    for (;;) {
        auto c = impl_->poll();
        all.insert(all.end(), std::make_move_iterator(c.begin()), std::make_move_iterator(c.end()));
        if (impl_->focus_loaded() || Clock::now() >= until) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1)); // sub_828A3708: SleepEx(1) between rounds
    }
    return all;
}

WorldTextureStream::Stats WorldTextureStream::stats() const {
    Stats s;
    {
        std::lock_guard lock(impl_->resident_mutex);
        s = impl_->st;
    }
    s.streamed_textures = impl_->streamed_size.size();
    s.wanted_cells = impl_->wanted.size();
    s.pending_loads = impl_->loads.size() + (impl_->in_flight ? 1 : 0);
    s.loaded_cells = 0;
    for (const auto& c : impl_->cells) s.loaded_cells += c.state == Cell::loaded;
    return s;
}

std::vector<WorldTextureStream::Change> WorldTextureStream::current() const {
    std::vector<Change> out;
    for (const auto& [key, high] : impl_->streamed_high) out.push_back({key, high});
    return out;
}

std::vector<std::string> WorldTextureStream::loaded_cells() const {
    std::vector<std::string> out;
    for (const auto& c : impl_->cells) if (c.state == Cell::loaded) out.push_back(c.c.name);
    return out;
}

} // namespace skate3::assets
