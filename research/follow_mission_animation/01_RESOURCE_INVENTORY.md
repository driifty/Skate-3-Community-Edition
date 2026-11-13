# 01 — Resource and architecture inventory

## 1. Authoritative source root — VERIFIED

| Item | Value |
|---|---|
| Source root | `G:\Skate 3 recomp\skate3-cpp-playtest` (git worktree, branch `main`, HEAD `29d6cc5` 2026-11-04 "Retail scoring, mission telemetry, audio, HUD and tooling work") |
| Working tree | dirty (119 entries at audit start: mission audit docs/CSVs, `missions/`, `tools/deck_viewer/main.cpp`, `tools/mission_data/*`, `viewer/examples/mission_host.hpp`, …). **Preserved untouched.** |
| Latest build (output, not source) | `work/audio-focus-build/tools/deck_viewer/Release/skate3_deck_viewer.exe`, 2026-11-07 03:03; `main.cpp` 2026-11-07 02:24; AI sources `living_world*.hpp`, `challenge_ai_lines.hpp` 2026-11-03 22:11 and **identical to HEAD** → the exe contains the code audited here |
| Not authoritative | `G:\Skate 3 recomp\skate3-cpp-renderer`, `skate3-cpp`, `skate3-build-inputs*` (older trees), `Skate 3 recomp` Rust tree (reference only), `work/**` (build output and run logs) |
| Hard rule | `AGENTS.md` "BUILD FROM THE USER'S OWN GAME": everything the build needs must be producible from the user's ISO/`default.xex` + TU3. IDA/Rust/captures are research aids. This audit changes nothing in production. |

## 2. Source components (current C++)

| Area | Files |
|---|---|
| NPC/AI skater runtime | `tools/deck_viewer/living_world.hpp` (clip bank, `Pedestrian`, `AiPaths`, `sample_path`), `living_world_system.hpp` (`System`, `AiSlot`, `update_ai`, tricks, leader), `living_world_nav.hpp` (pedestrian navmesh; not skater) |
| Challenge lines / leader data | `tools/deck_viewer/challenge_ai_lines.hpp` (`load_challenge_lines`, `load_scorables`, `apply_scorables`), `follow_trail.hpp`, `indicator_spline.hpp` |
| Mission glue | `tools/deck_viewer/main.cpp` (leader block ≈4905-4955, update/pose ≈7239-7257, reset 5909), `viewer/examples/mission_host.hpp`, `missions/` |
| Player skater (reference for parity) | `tools/deck_viewer/graph_skater.{hpp,cpp}`, `animation/{common,data,graph,playback,input,host}`, `include/skate3/deck_lab.hpp` (physics lab), `foot_ik.hpp`, `skeleton_*.hpp`, `presentation_pose.hpp` |
| Data producers | `tools/livingworld/*` (AI path pack/convert), `tools/cas/convert_fingers.py` (leader model), `tools/mission_data/*` (mission export), `tools/installer_manifest.json` |
| Existing research | `research/FTL_LEADER.md`, `FTL_MISSIONS_GUIDE.md`, `LIVING_WORLD.md` (R7 AI skaters), `ANIMATION_GRAPH.md`, `MISSION_SYSTEM_AUDIT.md` (indexed, not re-read), `MISSIONS.md`, `UNIVERSITY_MISSIONS.md`, `SCORING_INTEGRATION.md`, `CHALLENGE_TYPES_AND_PROGRESSION.md`, `PARTIAL_DEBUG_SYMBOLS.md`, `ANIMATION_DECODER.md` |

## 3. Retail resources available locally

| Resource | Location | Status for this audit |
|---|---|---|
| Mapped candidate TU3 image | `private/menu/tu3-mapped.bin` (18,546,688 B @ `0x82000000`); second copy `private/symbol-research/symbols-tu3-mapped.bin` | read directly (disassembly, constants, vtables) |
| Symbol names (user's partial-debug IDB) | `private/symbol-research/fast-names.json` (59,309 names); IDB `G:\Skate 3 recomp\s3 partial debug symbols\sk83_tu3.i64` (+`_base.i64`) | names only; **IDA 9.5 headless was not used**: the repo records that the installed IDA 9.5 library exits during initialisation on this database (`PARTIAL_DEBUG_SYMBOLS.md`, `private/symbol-research/idalib-probe.log`); offline name export + the repo's own PPC lister were sufficient |
| PPC/VMX128 lister | `work/ppc-listing-build/Release/skate3_ppc_listing.exe` (`tools/ppc_listing`) | used (scalar flow/offsets/constants only) |
| Retail game data | `G:\Skate 3 recomp\data` (`big/miscload.big` … ) | `AIPATH_Challenge_ch_*.rx2` parsed (6 FTL files) |
| Stock animation data | `private/stock/data/anim/OnBoard.abin` (10.8 MB), `OffBoard.abin` (4 MB), `private/stock/data/state/{Action,Motion}Graph_OnBoard.{stategraph,xml}` | strings sampled; clip names are hashed in the abin and resolved by the repo loader |
| Mission/DB export | `private/mission-data/` (`collections.jsonl`, `logic/bytecode/*.txt` 2,895 chunks) | attribute values and Lua census read |
| Leader model | `private/npcs/leaders/giovanni_reda.s3skater` (101 joints, finger rig) | exists; producer is PROVISIONAL (needs sibling recomp tree: `installer_manifest.json`) |
| Ambient AI models / packed district lines | `private/livingworld/aiskaters/*.s3skater`, `private/livingworld/*.s3aipath` | **absent in this checkout** (only `*.regions.json` present) → ambient AI skaters cannot be run here without regenerating (`tools/livingworld/convert_aiskaters.py`, `pack_aipaths.py`); leader mode reads its lines straight from `miscload.big` and is unaffected |
| Past run evidence | `work/ftl-final-route-verify-20261103/` (`run.log`, 3 PNG), `work/reda-parity-audit-20261103-0{1,2}/`, `work/ftl-animation-*-20261103/` | logs read; no retail capture exists |
| Retail video/capture | none for follow-mission locomotion. Repo parent holds `Release 2026.10.2x … DVR.mp4` and `basical character animations 2026-10-26.mp4` (player references, not opened) | **retail NPC captures are missing** → see `12_VALIDATION_TEST_PLAN.md` |

## 4. Audit tooling added (non-invasive, in `research/follow_mission_animation/tools/`)

| Tool | Purpose |
|---|---|
| `retail_lookup.py` | `names` (symbol regex), `list` (disassemble a range → ignored dir), `calls` (named direct callees), `xref` (lis/addi + pointer refs), `str`, `word` |
| `dump_retail_ai_listings.ps1` | regenerates the 13 PathController/Actor/ModuleAI listings used here |
| `challenge_line_stats.py` | speed / heading-rate / spacing / flag / event statistics of retail challenge lines (needs the sibling BIG reader via `--setup-source`, research aid only) |
| `interp_error.py` | linear-vs-Hermite node interpolation error |
| `aipath_line_stats.py` | same statistics for packed district lines (`.s3aipath`; not runnable here, file absent) |

Disassembly output is under `research/private/follow_mission_animation/` (git-ignored; never commit or distribute).

## 5. Dependency/ownership map (who must change for what)

* Position/targets: `challenge_ai_lines.hpp` (line decode) + `living_world.hpp::sample_path`.
* Locomotion state: today `living_world_system.hpp`; target owner would be a second `anim::SkaterAnimation` (see roadmap R2).
* Physical feedback for graph conditions: today `GraphSkater::tick(DeckLab&)`; NPCs need an observation producer (`AnimationPhysical`,
  `animation/host/include/skate3/anim/skater_animation.hpp:135`).
* Mission integration: `viewer/examples/mission_host.hpp`, `main.cpp` leader block, exported local data (`FTLEndVolume`, distances).
