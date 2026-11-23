// Online play: the release this executable plays with. See release.hpp.
#include "skate3/online/release.hpp"

#include "online_release.inc"

namespace skate3::online {

Build release_build() {
    return Build::from_hex(SKATE3_ONLINE_BUILD_SECRET).value_or(Build());
}

std::string_view release_version() { return SKATE3_ONLINE_RELEASE_VERSION; }
std::string_view default_server() { return SKATE3_ONLINE_DEFAULT_SERVER; }
std::string_view game_version() { return SKATE3_ONLINE_GAME_VERSION; }

} // namespace skate3::online
