// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "skate3/assets/skate_map.hpp"
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::assets {

// Host-only stamp references stored in the existing user-generated stamp field.
// Keep the historical prefix so existing saved PNGs continue to load.
inline constexpr std::string_view local_cas_graphic_prefix = "local-png:";
// HOST (mod system: game.cas.set_custom_logos): the Custom Logos picker is shown in Edit Skater's graphic categories only while a
// mod has it on (off = retail). Takes effect the next time Edit Skater opens.
bool local_cas_graphics_enabled();
void set_local_cas_graphics_enabled(bool);
bool is_local_cas_graphic(std::string_view reference);
bool is_local_cas_video(std::string_view reference);
std::filesystem::path local_cas_graphic_path(std::string_view reference);
std::vector<std::string> local_cas_graphics();
std::string local_cas_graphic_revision(std::string_view reference);
std::optional<SkateTexture> load_local_cas_graphic(std::string_view reference,
                                                    std::uint32_t width = 0, std::uint32_t height = 0);
std::optional<std::string> import_local_cas_graphic(const std::filesystem::path& picked);
bool delete_local_cas_graphic(std::string_view reference);
bool read_local_cas_unlimited_scaling();
bool write_local_cas_unlimited_scaling(bool enabled);

// Windows video decoding runs on a worker. Only the latest frame is kept.
std::optional<SkateTexture> local_cas_video_poster(const std::filesystem::path&, std::uint32_t width, std::uint32_t height);
class LocalCasVideo {
public:
    LocalCasVideo(std::string reference, std::uint32_t width, std::uint32_t height);
    ~LocalCasVideo();
    LocalCasVideo(const LocalCasVideo&) = delete;
    LocalCasVideo& operator=(const LocalCasVideo&) = delete;
    std::shared_ptr<const SkateTexture> latest() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace skate3::assets
