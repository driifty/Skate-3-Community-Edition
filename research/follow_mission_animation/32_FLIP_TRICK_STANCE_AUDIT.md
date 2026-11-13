# 32 — How an AI skater and his body must react to flip tricks: goofy vs regular (data-driven audit, console harness, no game run)

2026-11-09/10. Everything here comes from running the stock Action / Motion graphs in the console harness (`skate3_npc_graph_smoke`, env `SMOKE_TRICK=<gesture>`, `SMOKE_GOOFY=1`, `SMOKE_NODM=1`, `SMOKE_FEET=1`) with the retail AI intent set (doc 25): `Trick` + gesture + `GestureSpeed` = `TrickHeight` = 1.0 (+ `DontMirrorTrick`) after the `AnticMag` = 1 / `AnticAngle` = 0 anticipation. Stance semantics from docs 22 / 26. Evidence: observed in the harness / stock XML unless stated.

## 1. The stance model
* `AnimationState` starts GOOFY: `natural_stance` 1, `mirrored` 0, `board_backward` (bit 31) 0. `set_natural_stance(0)` (REGULAR) toggles BOTH bits: mirrored 1 and bit 31 1 (harness: start `bb=1 m=1`). `board_flipped = bit31 != mirrored` is therefore false in both base states.
* Clips in the stock banks are authored for the GOOFY / un-mirrored actor. A regular rider is the same clips MIRRORED by the engine at the end of the pose evaluation (harness feet probe: right foot in front in both bases). Trick identity is stance-relative, so a mirrored B_KICKFLIP is a regular rider's kickflip.
* Roster: Reda is regular (doc 22 sec. 9); the character record's stance byte decides it for every follow-mission AI skater (`GetCACSettings 82590B50`).

## 2. Which clip each gesture plays (harness matrix; the clip entered from the anticipation)
| gesture (recorded trick) | REGULAR base (mirrored), DontMirrorTrick | REGULAR, no DontMirrorTrick | GOOFY base, DontMirrorTrick | GOOFY, no DontMirrorTrick |
|---|---|---|---|---|
| Ollie | `B_OLLIE_G` | `B_OLLIE_G` | `B_OLLIE_G` | `B_OLLIE_G` |
| Nollie | `B_NOLLIE_G` | `B_NOLLIE_G` | `B_NOLLIE_G` | `B_NOLLIE_G` |
| Kickflip | `B_KICKFLIP_IN_G` | `B_HEELFLIP_IN_G` | `B_KICKFLIP_IN_G` | `B_KICKFLIP_IN_G` |
| Heelflip | `B_HEELFLIP_IN_G` | `B_KICKFLIP_IN_G` | `B_HEELFLIP_IN_G` | `B_HEELFLIP_IN_G` |
| PopShuvit | `B_POPSHUVIT_G` | `B_FSPOPSHUVIT_G` | `B_POPSHUVIT_G` | `B_POPSHUVIT_G` |
| FSPopShuvit | `B_FSPOPSHUVIT_G` | `B_POPSHUVIT_G` | `B_FSPOPSHUVIT_G` | `B_FSPOPSHUVIT_G` |
| VarialKickflip | `B_VARIALKICKFLIP_G` | `B_VARIALHEELFLIP_G` | `B_VARIALKICKFLIP_G` | `B_VARIALKICKFLIP_G` |
| VarialHeelflip | `B_VARIALHEELFLIP_G` | `B_VARIALKICKFLIP_G` | `B_VARIALHEELFLIP_G` | `B_VARIALHEELFLIP_G` |
| Hardflip | `B_HARDFLIP_G` | `B_INWARDHEELFLIP_G` | `B_HARDFLIP_G` | `B_HARDFLIP_G` |
| InwardHeelflip | `B_INWARDHEELFLIP_G` | `B_HARDFLIP_G` | `B_INWARDHEELFLIP_G` | `B_INWARDHEELFLIP_G` |
| 360PopShuvit | `B_360POPSHUVIT_G` | `B_FS360POPSHUVIT_G` | `B_360POPSHUVIT_G` | `B_360POPSHUVIT_G` |
| FS360PopShuvit | `B_FS360POPSHUVIT_G` | `B_360POPSHUVIT_G` | `B_FS360POPSHUVIT_G` | `B_FS360POPSHUVIT_G` |
| 360Flip | `B_360FLIP_G` | `B_LASERFLIP_G` | `B_360FLIP_G` | `B_360FLIP_G` |
| Laserflip | `B_LASERFLIP_G` | `B_360FLIP_G` | `B_LASERFLIP_G` | `B_LASERFLIP_G` |
| 360Hardflip | `B_360HARDFLIP_G` | `B_360INWARDHEELFLIP_G` | `B_360HARDFLIP_G` | `B_360HARDFLIP_G` |
| 360InwardHeelflip | `B_360INWARDHEELFLIP_G` | `B_360HARDFLIP_G` | `B_360INWARDHEELFLIP_G` | `B_360INWARDHEELFLIP_G` |
| N_Kickflip | `B_N_KICKFLIP_IN_G` | `B_N_HEELFLIP_IN_G` | `B_N_KICKFLIP_IN_G` | `B_N_KICKFLIP_IN_G` |
| N_Heelflip | `B_N_HEELFLIP_IN_G` | `B_N_KICKFLIP_IN_G` | `B_N_HEELFLIP_IN_G` | `B_N_HEELFLIP_IN_G` |
| N_PopShuvit | `B_N_POPSHUVIT_G` | `B_N_FSPOPSHUVIT_G` | `B_N_POPSHUVIT_G` | `B_N_POPSHUVIT_G` |
| N_FSPopShuvit | `B_N_FSPOPSHUVIT_G` | `B_N_POPSHUVIT_G` | `B_N_FSPOPSHUVIT_G` | `B_N_FSPOPSHUVIT_G` |
| N_VarialKickflip | `B_N_VARIALKICKFLIP_G` | `B_N_VARIALHEELFLIP_G` | `B_N_VARIALKICKFLIP_G` | `B_N_VARIALKICKFLIP_G` |
| N_VarialHeelflip | `B_N_VARIALHEELFLIP_G` | `B_N_VARIALKICKFLIP_G` | `B_N_VARIALHEELFLIP_G` | `B_N_VARIALHEELFLIP_G` |
| N_Hardflip | `B_N_HARDFLIP_G` | `B_N_INWARDHEELFLIP_G` | `B_N_HARDFLIP_G` | `B_N_HARDFLIP_G` |
| N_InwardHeelflip | `B_N_INWARDHEELFLIP_G` | `B_N_HARDFLIP_G` | `B_N_INWARDHEELFLIP_G` | `B_N_INWARDHEELFLIP_G` |
| N_360PopShuvit | `B_N_360POPSHUVIT_G` | `B_N_FS360POPSHUVIT_G` | `B_N_360POPSHUVIT_G` | `B_N_360POPSHUVIT_G` |
| N_FS360PopShuvit | `B_N_FS360POPSHUVIT_G` | `B_N_360POPSHUVIT_G` | `B_N_FS360POPSHUVIT_G` | `B_N_FS360POPSHUVIT_G` |
| N_360Flip | `B_N_360FLIP_G` | `B_N_LASERFLIP_G` | `B_N_360FLIP_G` | `B_N_360FLIP_G` |
| N_Laserflip | `B_N_LASERFLIP_G` | `B_N_360FLIP_G` | `B_N_LASERFLIP_G` | `B_N_LASERFLIP_G` |
| N_360Hardflip | `B_N_360HARDFLIP_G` | `B_N_360INWARDHEELFLIP_G` | `B_N_360HARDFLIP_G` | `B_N_360HARDFLIP_G` |
| N_360InwardHeelflip | `B_N_360INWARDHEELFLIP_G` | `B_N_360HARDFLIP_G` | `B_N_360INWARDHEELFLIP_G` | `B_N_360INWARDHEELFLIP_G` |

Reading:
* `DontMirrorTrick` = 1 (what retail AI always sends): the recorded trick plays its OWN clip in both stances (`Kickflip` -> `B_KICKFLIP_IN_*`, `PopShuvit` -> `B_POPSHUVIT_*`...), then the engine mirror makes it the regular rider's version.
* Without it, a MIRRORED (regular or switched) actor gets the SWITCH variant: the gesture's mirror partner (Kickflip <-> Heelflip, PopShuvit <-> FSPopShuvit, Hardflip <-> InwardHeelflip, 360Flip <-> Laserflip, Varial Kickflip <-> Varial Heelflip, 360 PopShuvit <-> FS360 PopShuvit, all `N_` pairs). The swap exists for the player: the stick direction is absolute, so the mirrored actor must play the opposite clip to keep the on-screen flick direction. Ollie and Nollie never swap.
* So for a follow-mission AI (recorded trick names are stance-relative scorables) `DontMirrorTrick` is what keeps the right trick for a regular rider: the L-42 intent set is right; a regular leader without it would do heelflips for kickflips.

## 3. What the BOARD does (harness stance bits after landing)
| trick family | `board_backward` (bit 31) change | consequence |
|---|---|---|
| Ollie, Nollie, Kickflip, Heelflip, 360 Flip, Laserflip, 360 Hardflip, 360 Inward Heelflip (and N_ variants) | none | board returns to its starting orientation, no stance / flag change |
| 360 Pop Shuvit, FS 360 Pop Shuvit (and N_) | none (two flips cancel) | same |
| **Pop Shuvit, FS Pop Shuvit, Varial Kickflip / Heelflip, Hardflip, Inward Heelflip (and N_ pop shuvits)** | **toggles once**, in BOTH bases (regular 1 -> 0, goofy 0 -> 1) | a 180-degree board rotation: `board_flipped` becomes true, the effective board Z (deck Z negated while flipped) points along the travel again, so the rider is NOT fakie; mirrored is unchanged |

This matches the recorded lines: the node flag bit 0 (`board_flipped`, doc 22 sec. 1) toggles in the air exactly at the pop shuvits of PCU Tour (line frames 510 / 792 / 1038 / 2085 = PopShuvit, N_PopShuvit, PopShuvit, FSPopShuvit; 1263 = the revert).

## 4. What the BODY does
* The body pose in the air is the graph's `B_<TRICK>_IN_A` / `OUT1` clip; for a regular rider it is mirrored; the harness shows the feet keep the same front foot through riding -> anticipation -> flip -> landing in every gesture, with and without `DontMirrorTrick` (`SMOKE_FEET`): **the body never changes stance during a flip**.
* The skeleton root faces the travel direction throughout (no body spin for flips and 180 shuvits: the board turns under the rider; the recorded skater quaternion moves 2-12 degrees per node while the recorded board rotates 38-145 degrees per node on a kickflip).
* The recorded SKATER quaternion embeds the recorded actor's mirrored state (doc 22 / L-46): in stretches where the recorded actor was mirrored it is the board frame turned 180 degrees. The body placement must stay continuous through takeoff and landing (the L-46 continuity rule); the extra 180-degree root turn belongs to the engine's mirrored-root rule (`GetEffectiveRoot 82BE3650`) and applies exactly while the graph shows its own pose (L-43).
* After a 180 shuvit the line's flag bit 0 stays set until the next toggle: the board is reversed, the rider is not fakie, the stance does not change, and the graph's `Switch` state (B_SWITCH) must NOT fire (it needs `IsRidingFakie`, which is false).

## 5. What a correct follow-mission AI needs (matches L-42 / L-46)
1. Natural stance from the character record (regular / goofy) -> `set_natural_stance` once at spawn.
2. `AnticMag` = 1 / `AnticAngle` = 0 (pi for nollies) through the impending window, then `Trick` + gesture + `GestureSpeed` = `TrickHeight` = 1 + `DontMirrorTrick`; hold `HoldPattern` (and `Trick`, doc 25) in the air.
3. Board = the recorded board quaternion (it carries the spin and the 180 toggles); body = graph pose placed with a root continuous through takeoff / landing.
4. Fakie = deck velocity against the EFFECTIVE (flipped) deck Z only; push never while fakie.
5. Goofy characters: identical, un-mirrored base; the same intents; the push foot flips (`RightPush` regular un-mirrored, `LeftPush` goofy / mirrored, doc 22 sec. 10 / harness `SMOKE_FOOT`).

## 6. Open
* Whether retail's AI actors really run the character's natural stance through `SkaterAnim::Initialize` (the Lua `GetIfSkaterIsRegularStance` suggests so), and the exact moment retail toggles a stance after a 180 shuvit for an AI (harness: never, because the effective deck Z keeps the rider forward).
* The hold intents the retail AI writes while a flip is in the air (`SetPerFrameAerialTrickIntents`: `Trick` + `HoldPattern`; CE holds `HoldPattern` + `DontMirrorTrick`).
