# 08 — Retail animation asset audit and mapping

Map: **retail resource → retail state/facility → current CE resource → current runtime behaviour.** Clip names marked (src) were read from
`living_world_system.hpp`; their existence in the bank is guaranteed only where the code calls `has_clip` (noted), otherwise it is proven by past
runs of the PCU Tour route (`work/ftl-final-route-verify-20261103/run.log`, no clip errors). The abin stores clip names hashed, so a *full* clip
inventory needs `--lw-list-clips` (prints `LIVING_WORLD skater clips: …`) or the repo's bank loader (U-11); this audit did not obtain it (a
direct viewer launch without a full argument set exits "Bad deck profile header"; no production code was touched).

## 1. Formats and global facts (VERIFIED unless noted)
| Item | Fact | Source |
|---|---|---|
| `OnBoard.abin` | 10,783,864 B; 3,322 clips over both banks per `ANIMATION_GRAPH.md` (OnBoard+OffBoard), VBR compressed, clip metadata (attributes, blend spaces, selection spaces), mirror indices, per-clip fps, loop transform, channel weights | `ANIMATION_GRAPH.md`, `ANIMATION_DECODER.md`, `living_world.hpp` (`ClipFrames`) |
| `OffBoard.abin` | 3,982,936 B (walking/running/pushing-off-board clips) | file listing |
| Clip durations | `(frames−1)/fps`; fps per clip (`fps_bits`) | `ClipBank::duration` |
| Root motion | detached trajectory root (bone 0), `trajectory_delta` + loop transform on wrap | `ClipBank::root_motion` |
| Events/loop flags | loop transform stored; named events/footsteps are in clip metadata (not read by the NPC path) | `ANIMATION_GRAPH.md`, `PLAYER_FOOTSTEP_AUDIO.md` |
| Skeleton compat | NPC models bind by joint name to OnBoard bones (Reda: 24 direct, helpers/face/fingers by rule) | `FTL_LEADER.md` |
| Graph assets | `ActionGraph_OnBoard` 1,608 elements, `MotionGraph_OnBoard` 16,297 elements, `joystick/*.pat` (gesture patterns; player only) | `ANIMATION_GRAPH.md` |
| Line assets | `data/content/aipaths/AIPATH_Challenge_ch_<id>.rx2` (RW4 arena, `tAIPathData` 0x00EB0014) in `miscload.big` | `FTL_LEADER.md`, this audit |
| Attribute data | `db.big` `ai_skater/default` (38 fields), `ai_skater_profiles` (193 profiles, trick weights), `scoring_trick`, 15 motion-settings structs | `LIVING_WORLD.md` R7, `ANIMATION_GRAPH.md` |
| Trick names | TU3 scorable table `0x820862A8` (24-byte entries) | `FTL_LEADER.md` |

## 2. Required originals for faithful NPC animation
1. `OnBoard.abin` (+ `OffBoard.abin` for flag-0x08 samples) — already required by the player. 
2. `ActionGraph_OnBoard` / `MotionGraph_OnBoard` stategraphs + the compiled-graph equivalence already proven (`ANIMATION_GRAPH.md`). 
3. `db.big` motion/physics settings used by the graph conditions (`load_motion_settings`: 15 structs) — already loaded for the player.
4. Character model with the retail skeleton binding (leader: `giovanni_reda.s3skater`; PROVISIONAL producer).
5. `ai_skater/default` + `ai_skater_profiles` (turn 18°, push 40°, rubber band, trick weights).
6. Challenge line (`miscload.big` rx2) and the TU3 scorable table.
All are derivable from the user's ISO/XEX + TU3; items 4 and 6's name table currently depend on `private/` generators (installer manifest lists them as PROVISIONAL/scripted).

## 3. Resource → state → CE resource → CE behaviour

| Retail resource / facility (V as existence) | Retail state | CE resource (src) | CE behaviour / issue |
|---|---|---|---|
| `BTREE_RIDING` blend tree (OnBoard) | Riding / coast | `R_IDLE_RIDE_N_0_CYC` (leaf; relation to the tree is INFERRED) | looped, random start; no blend weights (D-03) |
| push clips `R_PUSHLSP_LSTR_N_0_{INTO,CYC2}` (low speed), `R_PUSHHSP_LSTR_N_0_…` (high speed), `R_PUSH_L_N_OUT_BACK`, `R_PUSH_H_N_OUT_BACK` | Push INTO/CYC/OUT | same (src) | CE picks HSP vs LSP at 6 m/s (HOST); only CYC2 used, no CYC1 alternation, no left/right push foot (D-04) |
| `B_BRAKE_INTO/CYC/OUT` (+mongo, skitch) | Brake | none | missing (D-05) |
| `B_BS/FS_KICKTURN`, `Turn`/`Carve` tree weights | Turn/KickTurn | none | missing (D-05) |
| Ollie/flip pop clips `<NAME>_{LOW,HIGH}_{G,A}` (+`_IN`,`_D` variants) | Trick states | built from scorable name: strip `_`, upper-case, `n_`→`N_`; requires all four `_LOW_G/_LOW_A/_HIGH_G/_HIGH_A` (`has_clip`) | name-derived INFERRED mapping; air half rate-fit (D-09); `leader_exact_pops` counts exact matches |
| Grabs `GR_GRAB_N_{BS,FS}_0_{INTO,CYC,OUT}`, `GR_MUTEGRAB…`, `GR_NOSEGRAB…`, `GR_TAILGRAB…`, `GR_STALEGRAB…`, `GR_SEATBELTGRAB…`, `GR_GROUND_N_BS_0_*` (has_clip checked) | RightAirGrab / RightGroundGrab trees | neutral upright leaves | tree twist/CoG/decel branches not evaluated (D-11) |
| Grinds `G_5050_FS_HI_0_CYC`, `G_NGRIND_BS_HI_0_CYC`, `G_50_BS_HI_0_CYC`, `G_CROOKS_FS_HI_0_CYC` (has_clip) | grind trees | single upright cyc, contact not simulated | D-11 |
| `R_SLIDE_FS_LSP_{INTO,CYC,OUT_000}` (has_clip) | powerslide | low-speed FS leaves | D-11 |
| `R_TURN_180SLIDE_FS_N_0_N` (has_clip) | FS revert | one-shot | D-11 |
| OffBoard.abin clips | OffBoard states | none | D-13 |
| Facial/hand streams (LEFTHAND, RIGHTHAND, FACE) in the 7 OnBoard ride/push clips | procedural hand/face | ignored | D-22 |
| `ai_skater_profiles` trick weights | ambient RandomSwap | uniform random flips | ambient-only deviation (leader keeps recorded trick) |
| `ai_skater/default` rubber band + turn + push | PathController | 0.125/5/15/−1 read; turn 18° and push 0.97/40° as **constants in `Policy`** | partially hard-coded (HOST) – should be read from db.big per the build rule |

## 4. Gaps for a searchable map
A complete table needs (U-11/U-01): (a) bank clip names → durations/fps/loop/root-motion speed (dump via `--lw-list-clips` + a small ClipBank tool); (b) graph state → clip/tree
references and transitions (dump from the decoded stategraph); (c) clip metadata events (footsteps). Both are offline, derivable from the user's own data, and fit in
`research/follow_mission_animation/tools/` as read-only scripts (listed in `13`, step R0).
