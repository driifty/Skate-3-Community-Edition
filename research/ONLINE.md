# Online play: a client of the Skate 2 Rust port's servers

HOST feature (not TU3's own online): user request 2026-11-15, "implement online that connects to the skate 2 rust
servers ... dont make a online server just make it so the client can connect to the skate 2 custom servers".
TU3's online needs EA's servers (gone) and is lockstep: every console simulates every skater from pad input
(research/ONLINE_SPEED.md). The Skate 2 Rust port (`../skate 2 rust rewrite`, GPL-3.0, `crates/skate2-net`,
`docs/online/implementation.md`) replaced that with a dedicated server and replay-frame netcode: each game simulates
only its own skater and sends it every tick; the others show it as a puppet. This port speaks that protocol as a
client, so its players meet in the same lobbies as that game's players.

## Parts

| Piece | Files |
| --- | --- |
| Wire layer (no game code): encryption, transport, messages, frame codec, threaded client | `online/` (`skate3_online`) |
| The release this build joins (build secret, default server, version string) | `online/src/release.cpp`, `online/tools/release_gen.cpp`, `online/CMakeLists.txt` |
| Interop check from the command line | `online/tools/online_probe.cpp` (`skate3_online_probe`) |
| Unit tests (`ctest -R online_net`) | `online/tests/online_net_tests.cpp` |
| The game's session, pose conversion, playout | `tools/deck_viewer/online_play.hpp` |
| Hooks | `tools/deck_viewer/main.cpp` (`==== online ====`), `tools/deck_viewer/playtest_config.hpp` |

`online/` is a C++ port of the client half of `skate2-net` (protocol 16, release 0.3.4): `crypto.rs`, `codec.rs`,
`range.rs`, `frames.rs`, `protocol.rs`, `transport.rs`, `client.rs`. The server half is not ported and nothing here
hosts games. The coding has to match bit for bit: the server decodes every run of frames and codes it again for each
receiver.

- **Encryption** (`crypto.cpp`): X25519 key exchange, HMAC-SHA256 handshake proofs keyed by the build secret,
  HKDF-SHA256 session keys salted with it, ChaCha20-Poly1305 on every datagram after the handshake (8 clear bytes, a
  4-byte counter, the body, a 16-byte tag; replay window 128). The primitives are written out (no crypto library) and
  checked against RFC 6234 / 4231 / 5869 / 8439 / 7748 vectors in the test.
- **Transport** (`transport.cpp`): UDP datagrams of at most 1200 bytes; a reliable channel (cumulative acks, resends,
  fragments of 1000 bytes) and an unreliable one (the frames).
- **Frames** (`frames.cpp`, `range.cpp`): each tick quantized, coded against frames the receiver acknowledged with the
  adaptive range coder; runs of three ticks ending in a sample (the tick with the pose).
- **Client** (`client.cpp`): the connection on its own thread (Winsock UDP), so the frame codec and the network never
  hold a simulation tick.

## The build secret (never committed, never printed)

A server takes only clients that prove they hold its release's build secret:
`SHA-256("skate2 release build\0" + release key (64 lowercase hex) + "\0" + release version)` (`apps/build_secret.rs`
in the Rust port). The release key is the Rust port maintainers' private `release-secret.txt`; the user supplied it and
`release-server.txt` (the default server) on 2026-11-15. They live in the ignored `private/online/` and are read at
BUILD time by `skate3_online_release_gen`, which writes `<build>/online/generated/online_release.inc` with only the
derived secret: the key itself never reaches the executable (as the Rust game's own executable carries only its
secret). Without the files the build works and gets the all-zero development secret, which no release server takes.

CMake cache: `SKATE3_ONLINE_RELEASE_VERSION` (0.3.4: raise it when the Rust port releases, its servers turn older
builds away), `SKATE3_ONLINE_GAME_VERSION` (`skate2-pc/0.1.0/net2`: the string players are matched on, the Rust
game's `GAME_VERSION`, which uses its core crate's version, not the release's), `SKATE3_ONLINE_KEY_DIR`.
The build prints the build id (`online: release 0.3.4, build 6342bfb2`); the server prints the same id at start.

## What the game does (v1)

- config.ini `online = on` (default off), `online_name`, `online_server`; or `--online`, `--online-name`,
  `--online-server`. A `--hidden` run stays offline unless `--online`.
- One session per process (`online_play::Session::instance()`), kept across map loads. On a district map (University,
  DownTown, Industrial) it asks for the lobby list and joins the fullest public online free skate at one of that
  district's locations, else matchmakes at the district's first location (which makes a public game). Leaving the map
  leaves the game. PROVISIONAL: the locations are the `freeskate_<district>_<area>` collection names typed into
  `online_play.hpp` (key = `attrib_hash64(name)`, the `challenges` collection key); not yet enumerated from db.big.
- Sends the local skater once a simulation tick (runs of three, 20 samples a second); `Busy` every 250 ms while no
  tick runs (pause, menus); the recipe (look) is sent empty: a Skate 2 game shows its default skater for one it cannot
  build.
- Shows up to seven other players on puppet slots reserved at viewer creation (copies of the player's own character
  bundle and the retail board: no remote look is built), each under its name in its player colour; hidden after three
  seconds without frames.
- Joins, leaves, chat lines and connection notices show as hudcentral messages.
- Freeskate activities and challenges are not played. A proposed activity is accepted and left as it loads
  (`LeaveChallenge`), because a proposal waits for every skater in the game's world: the other players can still play
  it and this game watches from the lobby.

## The pose on the wire

A frame is the Skate 2 replay recorder's: a 208-byte header (52 words; only words 32..51 travel: root rotation
quaternion, root world position, board speed, flags) and, on sample ticks, one local scale / rotation / translation
per bone of the Skate 2 skater's presentation hierarchy (148 bones, RIG_TPOSE of its SkaterPresentationDB), the hips
and the board (SKATEBOARD_ROOT) in the root's space, plus twist ratios, the camera, an audio record and a trick HUD
record.

COMPARED 2026-11-15 (both games' `data/anim/SkaterPresentationDB.abin`, read with this port's abin loader):

- Skate 2: 148 bones. Skate 3: 131.
- 127 are in both, in the same relative order, with the same parents and bit-identical RIG_TPOSE locals.
- Skate 3 only: LEFT/RIGHT SHOULDERHLP, LEFT/RIGHT UPLEGHLP (TU3's helper bones).
- Skate 2 only: HEADEND and twenty hair bones, at the end (wire indices 127..147).

So the wire's bone order is derived at run time from the retail Skate 3 skeleton (drop the four helper bones) and
checked against known Skate 2 indices (TRAJECTORY 0, HIPS 1, HEAD 8, SKATEBOARD_ROOT 25, RIGHTARMTWIST 70,
LEFTUPLEGTWIST 77). PROVISIONAL: the rest pose of the 21 bones Skate 3 lacks is typed into `online_play.hpp`
(`wire_extras`, Skate 2's RIG_TPOSE values): this game has to send something for them.

- **Sending**: each skin joint's world matrix (palette x inverse of its inverse bind) becomes its bone's local against
  its presentation parent; bones the skin has no joint for stay at bind. Root = the animation root
  (`roots.animation_to_world`); board bone = the deck body. Twist ratios = animation/twistbones (arm, forearm,
  forearm1, up-leg). Camera, audio record and HUD record are sent empty (accepted: no spectating view, no sound, no
  trick HUD of this player on other games).
- **Receiving**: rotations and translations from the wire on the presentation bind, the twist and helper bones made
  with TU3's own formulas (`presentation_helpers.hpp`, 82474A80) as the sender's game makes its own, hierarchy
  composed under the root, palette = bone world x the puppet skin's inverse bind. Playout: seven ticks behind the
  newest frame, advancing at 60 ticks a second and steered to that target; root and pose blended between the frames
  around the moment on show, never across a teleport flag.

## Not done / open

- NOT RUN against a Skate 2 Rust game: only against the Rust dedicated server (built locally from the same source
  with the release key) with this port's own clients. How a Skate 2 game draws this port's skater (bone frames, twist
  bones, the board's truck and wheel bones at bind) is INFERRED from the identical bind poses.
- No protocol field says which physics a player uses (the Rust port's `skate3_physics` flag is local only), so
  nothing is reported.
- Remote looks (recipes), remote sound (the audio record), the trick HUD record, spectating cameras, chat entry,
  the lobby browser / online menus, teleporting to the game's spawn point, challenges and activities.
- The puppets are copies of the player's own bundle; with puppets reserved the viewer cannot swap the player's
  character in place (`replace_character` refuses while extra actors exist).
- The puppet board is the rigid retail board on the SKATEBOARD_ROOT bone (trucks and wheels do not turn).
