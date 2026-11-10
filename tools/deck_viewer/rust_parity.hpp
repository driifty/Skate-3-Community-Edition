#pragma once
// ==== bug-scan ==== TU3 fixes made after the Rust reference recordings were taken (research/BUG_SCAN.md). The
// *_vs_rust differential tests replay those recordings word for word; each one sets only the switches whose old
// (Rust reference) behaviour its recording contains, so everything else in the recording is still compared exactly.
// Production code never sets them. Every switch has its own TU3 check in the same test executable.
namespace skate3::viewer::reference::rust_parity {
// air_reckoning.hpp / offboard_controller.hpp: Reckoning+1580 (the ground blend) cleared by the air, plant and biped
// reckoning updates (82D8DC24 / 82D8E234 / 82D8E450). true = keep the ground blend through them (Rust reference).
inline bool keep_ground_blend_in_air = false;
// ground_riding.hpp consider_pinning: the 82D39A30 exit bit. true = word bit 0 (Rust reference), false = bit 24.
inline bool pinning_exit_bit0 = false;
// plants.hpp Footplant::nearby_edge: true = the 3 cm height test against the entry contact (Rust reference),
// false = against the latest accepted contact (82D6FCEC).
inline bool footplant_entry_height = false;
// plants.hpp Handplant::ground_query: true = the if / else-if / else hint chain (Rust reference), false = 82D38520..860C.
inline bool handplant_hint_chain = false;
// respawn.hpp horizontal_spawn: true = Ri's yaw when At is near vertical (Rust reference), false = identity (82DB8A90).
inline bool spawn_ri_fallback = false;
// respawn.hpp Scene::edges: true = degenerate edges tested against their start (Rust reference), false = skipped (82BFB6F8).
inline bool respawn_degenerate_edges = false;
// respawn.hpp History::observe: true = category-8 ground checkpoints record the riding frame (Rust reference),
// false = the off-board frame (82BFB35C).
inline bool checkpoint_category8_riding_frame = false;
// air_trajectory.cpp: true = the grind lock (9653) from the winning candidate's own grind (Rust reference), false = the
// sticky 9652 byte && selected index 0 (82D68C80, 82D69D38, 82D679E4).
inline bool trajectory_lock_per_candidate = false;
// offboard_possession.hpp reset_for_teleport: true = the first pass's LetGo countdown (444 = 8) survives (Rust reference),
// false = TeleportPlayerNow's second Stop pass zeroes it (82DB8D6C..8DA4).
inline bool teleport_keeps_throw_countdown = false;
} // namespace skate3::viewer::reference::rust_parity
