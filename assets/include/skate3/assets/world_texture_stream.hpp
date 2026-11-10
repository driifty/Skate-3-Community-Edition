// SPDX-License-Identifier: GPL-3.0-only
// World textures read from the original district streams, and TU3's texture streaming around the player.
//
// TU3 (research/WORLD_STREAMING_TEXTURES.md, RECOVERED unless marked):
//  - A district has three streams of 100 m cells: Pres (render: models and their textures; cells centred on 50 + 100k), Sim
//    (collision) and Tex (high-resolution copies of 689 of University's 2,046 textures, cells centred on 100k). Every Tex texture
//    has a Pres twin with the same name at 1/4 or 1/8 the width and its own mip chain (data).
//  - cAssetStreamSystem keeps one focus per stream type, all at the local skater (Pres_ / Sim_LocalPlayerStreamerController
//    8272AA88 / 8272AB80 -> cGameAssetManager::MoveStreamFocus 824787E8). The focus's cell (sub_8247D9B0: S = cell width,
//    O = S/2 - |first min x| % S) selects that cell's neighbour list, built once (sub_8247CB80): every cell whose AABB overlaps the
//    cell centre +- (R - 5) m, R = {200, 100, 100} for Pres / Sim / Tex (image 0x8225185C). FindCollections 8247B3A0 sorts it by
//    distance and keeps the 4 nearest for Tex. The old and new lists are diffed (sub_8247DCF0): new cells become load requests,
//    dropped cells unload requests, each cancelling a pending opposite request. UpdateAssetStreamManager 82479C30 starts one
//    request per call, unloads before loads, Tex last, nearest first (LoadBestCollection 824798C8) once in gameplay.
//  - Teleports / world loads pump the same loop until the focus is loaded (sub_828A3708); for Tex at least one cell (sub_8247C230).
//
// Port (HOST, labelled): the resident set is every texture's Pres copy (low resolution, its stored mips), plus the Tex copy of
// cube maps (not streamed here). The Tex cells near the focus replace their textures' Pres copies with the high-resolution ones,
// decoded on a background thread; the renderer uploads them over the following frames. INFERRED: a loaded Tex texture takes
// over from its Pres twin of the same name (the asset manager resolves the name to the newest copy).
#pragma once
#include "skate3/assets/rx2_world.hpp"
#include "skate3/assets/xenos_texture.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace skate3::assets {

// "0x842baac558703b91.Texture" (an RX2 reference name) -> "0x842baac558703b91" (the converted package's texture name).
std::string world_texture_key(std::string_view rx2_name);

struct WorldTextureStreamOptions {
    unsigned workers = 4;     // threads for the resident decode at load (the stream itself uses one, as TU3's one request)
    bool stream = true;       // false: resident Pres copies only (no Tex streaming)
    bool flip_rows = true;    // map_writer's row flip, so the converted UVs sample the originals as they did the converted texels
    // HOST: where the stream index cache lives (<district>.s3wsi: slot headers and texture names, keyed by the archive's path, size and
    // time); empty = no cache. Derived from the game's files only; delete it any time.
    std::filesystem::path cache_dir;
};

class WorldTextureStream {
public:
    // Reads the district's Pres textures (the resident copies) and indexes its Tex stream (cells, their textures' names) from the
    // slot headers. Throws std::runtime_error when the archive has no Pres stream.
    WorldTextureStream(std::unique_ptr<WorldArchive>, const WorldTextureStreamOptions& = {});
    ~WorldTextureStream();
    WorldTextureStream(const WorldTextureStream&) = delete;
    WorldTextureStream& operator=(const WorldTextureStream&) = delete;

    const std::string& district() const;
    // A texture of this district's streams (known before the texels are decoded); `cube`: a cube map (not streamed).
    bool known(std::string_view key, bool* cube = nullptr) const;
    // The resident copies decode in the background from construction; this waits for them (resident() does too). Throws on errors.
    void wait_resident() const;
    // The copy to upload at load: the Pres copy, or for cube maps the larger copy (the package's choice). nullptr when the name is
    // not a texture of this district's streams.
    std::shared_ptr<const GpuTexture> resident(std::string_view key) const;
    bool streamable(std::string_view key) const; // has a Tex copy that the stream swaps in

    // MoveStreamFocus: world x / z (metres). The set is recomputed on the next poll.
    void set_focus(float x, float z);
    std::optional<std::array<float, 2>> focus() const;

    // One change of a texture's GPU copy: `high` = the Tex copy to show, nullptr = back to the resident copy.
    struct Change {
        std::string key;
        std::shared_ptr<const GpuTexture> high;
    };
    // Main thread, once a frame: collects the finished background load, re-evaluates the focus, and starts at most one request
    // (an unload, else the nearest pending load). Returns the texture changes to apply.
    std::vector<Change> poll();
    // Teleport / first frame (TU3 sub_828A3708): pumps poll() until every wanted Tex cell is loaded (or `timeout`).
    std::vector<Change> load_focus_blocking(std::chrono::milliseconds timeout);

    struct Stats {
        std::size_t resident_textures{}, streamable_textures{}, tex_cells{};
        std::uint64_t resident_bytes{};       // Pres copies (+ cube Tex copies)
        std::uint64_t streamed_bytes{};       // Tex copies currently swapped in
        std::size_t streamed_textures{}, loaded_cells{}, wanted_cells{}, pending_loads{};
        std::size_t cell_loads{}, cell_unloads{};
        double index_ms{}, names_ms{}, resident_ms{}; // construction (index + names), background resident decode
        bool index_cached = false;
        double last_cell_ms{};                // last background cell load (read + decode)
        std::string focus_cell;
    };
    Stats stats() const;
    // The Tex cells loaded now (names), for logs / tests.
    std::vector<std::string> loaded_cells() const;
    // The high-resolution copies swapped in now (to give a renderer that re-uploaded the map the same state).
    std::vector<Change> current() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace skate3::assets
