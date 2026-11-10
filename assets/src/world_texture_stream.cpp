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
    std::set<std::string, std::less<>> streamable;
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
    m.pres = m.world->index_slots("Pres");
    if (m.pres.cells.empty()) throw std::runtime_error("World textures: " + m.world->district() + " has no Pres stream");
    m.tex = m.world->index_slots("Tex");
    m.st.index_ms = ms_since(began);

    // The resident copies: every Pres texture asset, decoded on `workers` threads.
    began = Clock::now();
    std::vector<const StreamSlotRef*> pres_textures;
    for (const auto& [id, ref] : m.pres.first) if (ref.asset_type == kAtocTexture) pres_textures.push_back(&ref);
    std::sort(pres_textures.begin(), pres_textures.end(), [](const StreamSlotRef* a, const StreamSlotRef* b) {
        return a->cell != b->cell ? a->cell < b->cell : a->slot.offset < b->slot.offset; // file order
    });
    std::mutex out_mutex;
    std::vector<std::string> errors;
    std::atomic<std::size_t> next{0};
    const auto decode = [&] {
        for (std::size_t i; (i = next++) < pres_textures.size();) {
            try {
                const auto data = m.world->read_asset(m.pres, *pres_textures[i]);
                const Rx2Arena arena = parse_rx2(data);
                for (const auto& t : arena.textures) {
                    auto g = m.extract(data, t);
                    std::lock_guard lock(out_mutex);
                    auto& slot = m.resident[world_texture_key(t.name)];
                    if (!slot || std::uint64_t(g->width) * g->height > std::uint64_t(slot->width) * slot->height) slot = std::move(g);
                }
            } catch (const std::exception& e) {
                std::lock_guard lock(out_mutex);
                errors.push_back(e.what());
            }
        }
    };
    {
        std::vector<std::jthread> pool;
        for (unsigned w = 1; w < std::max(1u, options.workers); ++w) pool.emplace_back(decode);
        decode();
    }
    if (!errors.empty()) throw std::runtime_error("World textures: " + std::to_string(errors.size()) + " Pres textures failed, first: " + errors.front());

    // The Tex stream: each texture asset's name from its CPU section; cube maps load their Tex copy as resident (not streamed).
    std::unordered_map<std::uint64_t, std::string> tex_keys;
    for (const auto& [id, ref] : m.tex.first) {
        if (ref.asset_type != kAtocTexture) continue;
        std::string key = texture_name_in(m.world->read_asset(m.tex, ref, true));
        if (key.empty()) continue;
        const auto pres = m.resident.find(key);
        if (pres != m.resident.end() && pres->second->faces == 6) {
            const auto data = m.world->read_asset(m.tex, ref);
            for (const auto& t : parse_rx2(data).textures)
                if (world_texture_key(t.name) == key && t.width > pres->second->width) pres->second = m.extract(data, t);
            continue;
        }
        if (options.stream) m.streamable.insert(key);
        tex_keys.emplace(id, std::move(key));
    }
    m.st.resident_ms = ms_since(began);

    // Cells (.xss / .xsm), the grid (cStreamFile::Update: S = cell width, O = S/2 - |first min x| % S) and the neighbour lists.
    const std::string d = m.world->district();
    const auto collections = parse_stream_collections(m.world->read_stream_file(d + "_Tex.xss"), m.world->read_stream_file(d + "_Tex.xsm"));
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
    m.st.resident_textures = m.resident.size();
    m.st.streamable_textures = m.streamable.size();
    m.st.tex_cells = m.cells.size();
    for (const auto& [k, g] : m.resident) m.st.resident_bytes += g->data.size();
    if (options.stream && !m.cells.empty()) m.worker = std::thread([&m] { m.run(); });
}

WorldTextureStream::~WorldTextureStream() {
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

std::shared_ptr<const GpuTexture> WorldTextureStream::resident(std::string_view key) const {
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
    Stats s = impl_->st;
    s.streamed_textures = impl_->streamed_size.size();
    s.wanted_cells = impl_->wanted.size();
    s.pending_loads = impl_->loads.size() + (impl_->in_flight ? 1 : 0);
    s.loaded_cells = 0;
    for (const auto& c : impl_->cells) s.loaded_cells += c.state == Cell::loaded;
    return s;
}

std::vector<std::string> WorldTextureStream::loaded_cells() const {
    std::vector<std::string> out;
    for (const auto& c : impl_->cells) if (c.state == Cell::loaded) out.push_back(c.c.name);
    return out;
}

} // namespace skate3::assets
