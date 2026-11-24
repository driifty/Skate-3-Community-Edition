// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== saves ==== The port's player profile: one SKATER.P in the game's own format (research/SAVE_FORMAT.md), so a save from the
// game (Xbox ALIAS_SKATER package, Xbox SKATER.P, PS3 SKATER.P) loads straight in, and what the port writes stays a real save.
// Components the port understands are read and written through typed codecs (save_components.hpp, save_cac.hpp); every other
// byte is kept exactly as read. A profile folder without a save starts from the skeleton the game itself would load (the version
// group, then every registry group in order, empty: each savable keeps its defaults) and gets SKATER.P on its first write.
#include "skate3/assets/memcard_save.hpp"
#include "skate3/assets/native_challenge_status_save.hpp"
#include "skate3/assets/native_unlock_save.hpp"
#include "skate3/assets/save_cac.hpp"
#include "skate3/assets/stats_backend.hpp"
#include <filesystem>
#include <functional>
#include <optional>

namespace skate3::assets {

// Group / leaf tags of the components (research/SAVE_FORMAT.md "The component tree"; the full list: save_component_table()).
namespace save_tag {
inline constexpr std::uint32_t unlocks_group = 0xA87DCAF2u, unlocks = 0xDC90B828u;
inline constexpr std::uint32_t cac_group = 0x00009946u, cac = 0x631BF1BCu;
inline constexpr std::uint32_t profile_group = 0xE9F3BBB9u, online_group = 0xBDF5EEA4u, stats_group = 0xF20E404Au;
inline constexpr std::uint32_t dynamic_objects_group = 0x1CF68BAEu, challenge_group = 0x34DD3DFDu;
inline constexpr std::uint32_t career_group = 0x710A6B95u, challenge_status = 0xCF5EA754u;
} // namespace save_tag

// MEMCARD_ROOT as MemcardProfile::GenerateSaveData 8251AC60 lays it out with no data: the version group (the 0x401 leaf) and the
// eight registry groups, empty.
MemcardSave make_profile_skeleton();

class ProfileSave {
public:
    // Reads <dir>/SKATER.P, else an Xbox package <dir>/ALIAS_SKATER (its SKATER.P is unwrapped; the port writes SKATER.P next
    // to it). Neither: the skeleton. A file that does not decode is reported and left untouched (the profile starts from the
    // skeleton and its first write goes to SKATER.P.port-new instead of over it).
    void open(const std::filesystem::path& dir);
    bool from_file() const { return from_file_; }       // a real save was read
    const std::filesystem::path& path() const { return path_; }
    const std::string& problem() const { return problem_; } // why the save on disk was not used ("" when fine)

    MemcardSave& save() { return save_; }
    const MemcardSave& save() const { return save_; }
    // The registry group (not the version group, which shares the unlocks tag) and a leaf inside it; nullptr when absent.
    MemcardChunk* group(std::uint32_t group_tag);
    const MemcardChunk* group(std::uint32_t group_tag) const;
    const MemcardChunk* leaf(std::uint32_t group_tag, std::uint32_t tag) const;
    // The leaf `tag` in registry group `group_tag`, created when missing: a missing group goes in at its registry position, a
    // missing leaf at its loader position inside the group (save_component_table order), since the game's loader is lock step /
    // forward-only (research/SAVE_PROFILE_AND_CONTAINER.md section 5).
    MemcardChunk& ensure_component(std::uint32_t group_tag, std::uint32_t tag, std::uint32_t version);

    // The components with typed codecs that something in the port reads or writes directly (the rest: save_hooks.hpp).
    std::optional<NativeUnlockChunk> unlocks() const;
    void set_unlocks(const NativeUnlockChunk&);
    std::optional<NativeChallengeStatusChunk> challenge_status() const;
    void set_challenge_status(const NativeChallengeStatusChunk&);
    std::optional<CacBackEndData> skaters() const;      // CACBackEnd::Data (throws when the component is malformed)
    void set_skaters(const CacBackEndData&);

    void configure_statistics(StatsDefinitions definitions);
    StatsBackend& statistics() { return stats_; }
    const StatsBackend& statistics() const { return stats_; }

    void mark_dirty() { dirty_ = true; }
    bool dirty() const { return dirty_; }
    // Writes SKATER.P (Xbox layout: the MC02 wrapper, like the game's own Xbox saves) atomically, if anything changed. The
    // before-write hook runs first (it may change components and mark the save dirty).
    bool write();
    // TU3 runs every savable's SaveData in each profile save (SaveLoadManager::SaveCommands 825244D0, the profile case): e.g.
    // DynamicObjectsBackEnd::SaveData 82510698 writes the live persistence table of the open world's props at that moment. The
    // host sets one hook that fills the components it keeps live (any ProfileSave; nullptr: none).
    static void set_before_write(std::function<void(ProfileSave&)> hook);
    // ==== demo files ==== while frozen, write() writes nothing (and reports false): a demo being played is somebody's
    // recorded run, not the player's session, and must leave the player's save as it is.
    static void set_frozen(bool frozen);
    // Profile writes so far in this process (any ProfileSave). Each write also calls save_icon::notify_write(), which the host
    // turns into the game's save icon (assets/save_icon_state.hpp, assets/save_indicator.hpp).
    static std::uint64_t write_count();

private:
    MemcardSave save_ = make_profile_skeleton();
    StatsBackend stats_;
    std::filesystem::path dir_, path_;
    std::string problem_;
    bool from_file_ = false, dirty_ = false, write_aside_ = false;
};

} // namespace skate3::assets
