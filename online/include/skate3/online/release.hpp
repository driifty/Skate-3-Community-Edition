#pragma once
// Online play: the Skate 2 Rust port release this executable was built to play with (online/CMakeLists.txt,
// skate3_online_release_gen): its build secret, its default server and the version string players are matched on.
#include "skate3/online/crypto.hpp"

#include <string_view>

namespace skate3::online {

// The build the executable carries: a release's when private/online/release-secret.txt was there at build time, else
// the development build, which no release server takes.
Build release_build();
std::string_view release_version();  // "0.3.5"
std::string_view default_server();   // "host:port"
// The build string players are matched on: the Rust game's own, so this game shares its lobbies.
std::string_view game_version();

} // namespace skate3::online
