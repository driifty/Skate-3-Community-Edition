#pragma once

#include <cstdint>
#include <string>

namespace skate3::viewer {

enum class StartupEditorRoute : std::uint8_t {
    customize,
    presets,
    play_skate_3,
};

// Snapshot passed from first-run setup to the editor/gameplay integration point.
// This is host state, not a retail save format.
struct StartupEditorHandoff {
    StartupEditorRoute route{StartupEditorRoute::customize};
    std::string profile_name;
    std::string team_name;
    std::uint64_t team_logo_id{};
    int difficulty{};
    int camera_height{};
};

} // namespace skate3::viewer
