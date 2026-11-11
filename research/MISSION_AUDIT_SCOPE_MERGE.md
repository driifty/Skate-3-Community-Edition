# Merged mission audit and implementation objective

This file merges the active mission-system audit goal with the user-supplied **“SKATE 3 COMMUNITY EDITION — MASTER MISSION SYSTEM AUDIT, RECONSTRUCTION & RETAIL PARITY”** prompt (attachment SHA-256 `830C3EBA5E88407716915F89978F75BE31FF60E78506E80A4005E472D6B07BF0`, 43,044 bytes). The attachment remains an input/specification; its text is not itself evidence about retail behavior.

## Unified objective

Reconstruct and then implement the retail Skate 3 **single-player** mission and career experience in the native C++ port, using evidence from the user's own ISO or `default.xex` plus TU3. Audit the complete retail mission architecture and every single-player mission family, compare it with current C++, identify root causes/dependencies, implement evidence-backed shared systems and exceptions, then build and verify observable behavior wherever the local inputs and runtime make that possible. Do not stop after producing an audit or roadmap. Do not claim parity without the evidence and verification below.

The earlier project goal's named systems remain in scope: mission families and lifecycle, progression/signup, spawns, objectives/events and trick validation, every mission HUD/result flow, Follow-the-Leader, Death Race gates, visual indicators/grind splines, mission DMO instances/environment changes, and ISO/default.xex + TU3 build provenance. The attached prompt expands this with actors/spectators, cinematics/cameras/audio, save/load/persistence, script/data runtime architecture, full parity matrices, phased implementation, FPS/timing/performance and regression checks.

**Multiplayer and Party Play are excluded from the implementation/parity target for now.** Investigate shared behavior only when a single-player feature depends on it or compatibility requires it. Existing online/Party audit notes remain reference material and are not evidence of single-player coverage.

## Non-negotiable project constraints

- Preserve the user's mixed worktree; never commit, push, publish, or alter unrelated work. Never touch RPCS3.
- Every build/runtime input must be directly retail-sourced or have a reproducible producer from the user's ISO/default.xex + TU3. Anything not meeting that is explicitly **PROVISIONAL** and recorded in `tools/installer_manifest.json`. Keep proprietary retail assets/disassembly local and out of distributables.
- Keep C++ as the runtime. Reuse the existing mission, physics, renderer, animation, UI, audio and save systems when evidence supports it. Do not change skating physics, scoring or trick timing to mask mission faults.
- Every important claim is labelled **RECOVERED**, **INFERRED**, **PROVISIONAL**, or **UNKNOWN**, with source IDs/paths/addresses and verification limits. A parsed definition, an implemented function, a successful build or a HUD message is not proof of a playable or parity-complete mission.
- Use copied/scratch career saves for persistence tests. Verify lifecycle cleanup and regressions; never risk the user's career save.

## Required lifecycle and per-mission coverage

Trace retail behavior from discovery/unlock and selection through data resolution, asset/world setup, actor spawn, intro/camera, HUD/objective construction, start/countdown, active event/scoring, checkpoint/timer updates, win/loss selection, results/rewards, progression/save, cleanup and return to free roam. Include restart, retry, bail, abandon, leaving bounds, loading/transitions, interrupted/reloaded states and repeat completion wherever retail supports them.

For each actual single-player mission, record exact ID/title/type, playable classification, location/coordinates, prerequisites, objectives/parameters, script/stategraph/events, world assets/actors, HUD/timing/scoring, rewards, win/failure rules, persistence/replay, evidence, current C++ behavior, gap/root cause/dependencies, priority and verification status. The 493-record catalog is not itself a playable mission inventory: distinguish templates, debug, online, support, teleport and other non-playable records.

Mission families to discover from retail data (examples, not a closed list): Street/Tranny contests, Death Race, Own the Spot/Lot, HoM, photo/film/pro/team challenges, career milestones, tutorials and special events. Audit trick validation with the existing scoring/trick systems without changing shared rules absent retail proof.

Cross-cutting systems include: ordered/simultaneous/multistage objective logic and event delivery; score/combos/bails; gates, route arrows, spline/ribbon/particle indicators, markers and boundaries; contest environment transforms and cleanup; spectator/NPC actors and reactions; family HUD layouts/widgets/data/animations/visibility; timer clocks and pause/FPS behavior; career dependencies, rewards, notifications and save transactions; camera/NIS/audio/music/crowds; mission script formats/dispatch/conditions; and asset/installer provenance.

## Evidence and acceptance standard

Maintain two linked parity levels:

1. **Subsystem matrix:** retail behavior, current C++ behavior, gap/root cause, priority, dependencies, evidence/confidence and verification method.
2. **Mission matrix:** each single-player mission through entry, initialization, world setup, HUD, active play, objective progress, timing, fail, retry, success, results/rewards, persistence, exit and cleanup.

Status vocabulary: verified parity; implemented but unverified; partial; incorrect; missing; blocked by a named dependency; insufficient evidence. “Implemented” never means “correct.” A subsystem is parity-complete only after retail behavior/dependencies are identified, C++ integrates correctly, visual/timing behavior is compared where relevant, success/failure/retry/cleanup/persistence are verified, applicable tests pass and no known relevant regression remains. Keep unknowns visible.

Verification sequence: discover the authoritative source/build and safe launch setup; build using the actual repo configuration; use deterministic harnesses/tests for reusable rules; use controlled game runs and retail captures for observable paths; compare visuals/timing; test success/fail/retry/abandon/reload and multiple render rates; report any unavailable test and why. A build alone is insufficient. Never change physics to solve frame pacing or timer issues.

## Existing artifact crosswalk and remaining deliverables

The existing files are the current evidence base; add to them or create focused linked documents where needed. Do not replace an artifact just to match the attachment's suggested filename.

| Required report or evidence | Current source of truth | Current state |
|---|---|---|
| Retail architecture/lifecycle/script model | `research/MISSION_SYSTEM_AUDIT.md`, `docs/systems/MISSION_SYSTEM.md`, `missions/README.md` | Partial; native admission, scheduler, dispatch, cleanup and executable-to-data joins remain incomplete. |
| Full mission inventory | `research/MISSIONS.md`, `research/CHALLENGE_TYPES_AND_PROGRESSION.md`, regenerated private catalog | Authored catalog recovered; playable single-player classification and per-entry evidence/mappings incomplete. |
| Subsystem + mission parity matrices | `research/MISSION_SYSTEM_AUDIT.md` | Family support and host gaps are recorded; exhaustive per-mission matrix remains to be built. |
| World systems (splines, gates, DMOs, transforms, actors, cleanup) | Audit report, `research/FTL_LEADER.md`, `research/OBJECT_DROPPER.md`, `research/LIVING_WORLD.md`, private retail inventories | Partial static data/handler coverage; runtime activation, visual comparison, spectators and map restoration incomplete. |
| HUD, results, timing, camera/audio | Audit report, `research/HUD_DATA.md`, `research/FTL_MISSIONS_GUIDE.md` | Several shared/representative contracts revalidated; all mission selectors/layouts/data/timing and audiovisual paths remain incomplete. |
| Progression/rewards/persistence | Audit report, `research/CHALLENGE_TYPES_AND_PROGRESSION.md`, `research/SAVE_CAREER.md` | Reward blocks and several chains recovered; full dependency graph and transaction/save/replay behavior incomplete. |
| Dependency-ordered implementation roadmap | This merge file + audit report next steps | Initial phases below; module-level acceptance criteria and completion tracking remain to be expanded. |
| Test/build/parity results | `HANDOFF.md`, relevant research reports and build logs | Prior checks exist in referenced subsystem documents; no complete mission-wide result register yet. |
| Continuation handoff | Root `HANDOFF.md` | This is the one shared Codex/Claude handoff. Do not create a competing continuation handoff. |

Equivalent linked documents are acceptable; the nine suggested standalone filenames are not mandatory when current artifacts provide the same organized content. Gaps in this crosswalk stay open until evidence closes them.

## Dependency-ordered implementation roadmap

| Phase | Focus and dependency | Acceptance evidence | Status |
|---|---|---|---|
| 0. Baseline/inventory | Source/build discovery, retail input hashes, playable mission classification, code map and baseline builds/runs. | Reproducible ISO/XEX+TU3 pipeline audit; complete classified inventory; baseline result log. | Partial. |
| 1. Shared lifecycle/data | Registration, source-backed data, mission state machine, event dispatch, admission/start, restart/retry/abandon/cleanup. | Representative transitions traced from retail and deterministic lifecycle tests; no unrelated regressions. | Major gaps. |
| 2. Objectives/scoring | Objective registration/activation, trick/event producers, objective interaction, score banking, failure and reset. | Per-objective contracts and tests plus representative observable missions; no fake completion. | Partial predicate evaluator only. |
| 3. World/race | Retail marker/ribbon/gate creation, ordering/hit/reset, spline rendering, race opponents and finish/scoring. | Retail-data joins, trigger/order tests, captures and cleanup checks. | Data inventories partial; runtime open. |
| 4. Environment/actors | Contest scene variants, transforms, props, spectators, NPC/camera/audio emitters and restoration. | Per-event world diff across entry/start/retry/fail/success/exit/reload. | Open. |
| 5. HUD/presentation/time | Family-specific widgets/results, objective updates, timers/timebase, camera/NIS/audio. | Per-family state/data matrix, retail comparison, pause/retry/FPS checks. | Shared APT pieces exist; broad gaps. |
| 6. Progression/rewards/save | Unlock dependency graph, result-tier reward application, save/restore/replay/repeat behavior. | Scratch-save round trips and exactly-once reward tests against retail evidence. | Partial/PROVISIONAL. |
| 7. Mission-by-mission sweep | Resolve exceptions after shared architecture; exercise every feasible single-player mission. | Mission matrix rows closed with explicit evidence or remaining blocker. | Not started as a full sweep. |
| 8. Regression/acceptance | Fresh/existing scratch careers, success/fail/retry/abandon/reload, FPS, visuals/audio/performance. | Build/run/test log and explicit remaining unknowns; no parity overclaim. | Not started comprehensively. |

## Audit preservation rule — append-only and verified

**Never truncate, replace, regenerate over, or delete existing audit content.** Treat `research/MISSION_SYSTEM_AUDIT.md`, root `HANDOFF.md` and `PROJECT_MEMORY.md` as append-only records. Correct an old finding by appending a dated correction that points back to it; preserve the historical text. Prefer `AppendAllText` or a narrow additive patch; never use `Set-Content`/`WriteAllText` to rewrite these files.

Before editing, run `tools/mission_data/snapshot_audit.ps1`. It now snapshots the report, shared handoff and project memory with bytes/SHA-256. After edits, run `tools/mission_data/verify_audit_preservation.ps1 -SnapshotDirectory <verified-snapshot>`; it fails unless every prior document's full text remains present. Then run the applicable diff/whitespace check and take a post-edit verified snapshot. Never overwrite/prune a snapshot. Keep backups ignored/local; this protects against accidental edits but not deletion of the entire machine/backup directory.

This guard is part of the goal, not a substitute for preserving the audit's evidence and unknowns.
