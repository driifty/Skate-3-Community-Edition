# Shared Codex / Claude handoff

Format version: 1
Updated: 2026-10-27
Updated by: Codex (Challenge Map mission entries and text layout correction, 2026-10-27)
Checkpoint: corrected wrapped signup text measurement; University entries and original mission detail panel connected to Challenge Map; original map details and selected-ID travel smoke pass

## 1. Active task and user instructions

Current task: user reported signup text placed weirdly and missions missing from Challenge Map. Fixed shared APT text measurement (maxscroll was hardcoded1 despite wrapped rendered lines). Original challenge_info positions subsequent sections using maxscroll, so no hardcoded text nudges were added. University source-backed entries now populate original Challenge Map, selection opens original CIC detail layout, Teleport queues selected ID and uses existing HOST locator reset. Mission bundle autoloads in mission-enabled deck viewer when present; --mission-inspect additionally selects initial spawn. Original proximity signup remains. New map test caught and fixed shared native Array() prototype lookup (push was undefined). Fresh ALL_BUILD and full CTest49/49 pass. Renderer map details190frames and travel310frames passed with validation0; selected next mission film_univ_06 teleported to its locator and displayed its signup prompt. Corrected signup poster65frame smoke also passed/validation0 and screenshot inspected: wrapped description and Own It/objective rows are separated. Read research/MISSION_ENTRIES.md latest section. Full native gating, marker projection, travel/admission and completion remain unported. Physics algorithms unchanged; no publishing authorized.

- MERGE 2026-10-28 (user-approved): origin/main 467622b (Drifty's graph-driven skater animation + game air/ground physics, 229 files) merged into playtest/pause-menu-plus-main as 66b1a67; the pre-merge tree is saved as commit c51a342 / branch `backup/pre-467622b-merge`. Nothing pushed. Bundle `skate3-build-inputs-467622b` imported with `--replace` (backup in `private/pre-467622b-backup/`); my `private/camera.s3cam` was kept (the bundle's copy is `private/camera-from-467622b-bundle.s3cam`). Conflicts: HANDOFF/PROJECT_MEMORY keep both checkpoints, `tools/deck_viewer/CMakeLists.txt` keeps both target sets, `tools/deck_viewer/main.cpp` keeps the mission host and drops the old `ollie` state and `forward_arrow` that upstream removed (teleport now resets graph trackers). Verified: Release deck viewer builds and runs 30 s with the graph skater, retail camera and shake; ctest 41/41 in build-research (was 52 before; upstream removed some old physics tests - not re-checked which). Untested by the user. Old camera/ollie notes above about the previous host ollie model may be stale.

---
Upstream checkpoint merged from origin/main 467622b (kept verbatim; the section above is the local pause-menu/camera checkpoint):

Updated by: Claude
Checkpoint: main at origin 571bc6f (Drifty's retail camera, pulled into the dirty tree 2026-10-27); graph-driven trick animation, retail camera, game steering, state selection + KnownAir in the viewer (committed to main 2026-10-27 night with the board blend; root CTest 93/93). Later 2026-10-27: wheel-line distance 856 REF (82C07788 thin lines, TrajectoryWorld::thin_line_fraction; the spawn drop is now an air) and the KnownAir COM-following skeleton (82BDE7B8 root, 82BDE634 board target, 82C04270 velocity via new DeckLab::set_linear_velocity, 82BDE748): published time-to-land error 0.021 s (was 0.052). Fakie check: a 207 deg spin landing rolls fakie with the camera behind travel on 89/89 ticks until the graph switches to Switch. Board physics-to-animation blend (82C04368 capture / 82C041C0 apply) ported in tools/deck_viewer/board_animation.hpp and used for every animated-board hook target (CTest board_animation_vs_rust 520,000 words exact; private harness research/private/board-animation-ref-stage). Still HOST: grinds, wipeouts, off-board, plants (most of the remaining graph inputs). Friend/test setup: docs/TESTING_THE_SKATER.md; the private bundle now carries private/stock/data/{anim,state,joystick} and the camera files, and the viewer falls back to them (tested with --anim-assets pointing nowhere). animation/input/tests/data/synthetic.pat replaced with invented coordinates (it had copied stock skater.pat values).

### 1. (upstream, Drifty/Claude at origin 467622b) Active task and user instructions

DONE, committed (Claude, user /goal): "all trick animations with graph
smoothing and game parity". Plan/status/evidence: research/ANIMATION_GRAPH.md.
New tree `animation/` (data, graph, playback, input, host; independent of
skate3_core physics) is a C++ port of the Rust reference's TU3-anchored stack:
stock banks + VBR, stategraph runtime, playback trees/transitions (TU3
smoothstep 82B963D8), ActionGraph + MotionGraph hosts (every family), input,
stock settings from db.big, and the SkaterAnimation actor. Root option
SKATE3_BUILD_ANIMATION (on with the deck viewer) adds it to the root build;
VIEW_SKATER / VIEW_DECK now drive the skater with the stock graphs
(tools/deck_viewer/graph_skater.cpp; HOST clip sequencer + OllieRunner removed;
README observation table 99 REF / 81 HOST / 0 absent after porting the
reckoning, turn conditioner, pumping, bump, COM-filter and deck-angle producers
into tools/deck_viewer/riding_reference.hpp; A/X push now comes from the graph's
push_contact event via the 82D948B8 speed change and lab.add_velocity;
physics untouched).
Evidence: every layer matches the Rust reference; the actor replays 357 / 357
recorded reference scenarios bit for bit in Reference mode (217 production-
frame + 144 actor-level scripted; 86,399 / 86,401 ticks, the other 2 the
documented missing-clip TU3 deviation), covering 576 of 576 OnBoard.Trick
states (3 NoComply/PlantingFoot states via an injected MG intent that nothing
in TU3 publishes). TU3 runs the skater graphs as GENERATED controllers
(found with the user's partial debug symbols, `s3 debug symbols/`): compiled
graphs equal the data, controller semantics differ; `Tu3Generated` mode (the
actor's default) reproduces all 5,460 stock expression evaluation trees, and the
TU3 configuration runs all 86,399 recorded ticks without diagnostics. TU3's own
pose code (tools/listing_interpreter anim_pose_tu3, ctest
anim_pose_tu3_interpreter) matches the C++ VbrBlockBoundary path on all 86,399
ticks: local/global matrices exact, pose words exact except the unread SQT scale
lane 3 (TU3 copies lane 0). TU3 builds the skater's ACS in DEFERRED mode
(82858A30, inferred for the physics skater), which quantises clip times and
Blend/ChannelBlend weights before the arithmetic; ported as
CommandEncoding::Deferred (pose_evaluator, SkaterAnimation default, viewer uses
it) and compared with TU3's deferred pipeline in the harness's deferred task
(results and formulas: ANIMATION_GRAPH.md "TU3 interpreter check of the pose
path"). Reference-mode replays use Immediate. Drifty's 571bc6f (retail camera) was
pulled 2026-10-27 by checking out its files and a 3-way merge of CMakeLists.txt
and tools/deck_viewer/main.cpp (backup patches in the session scratchpad); the
viewer feeds the camera a player frame (effective deck transform on the ground,
held from takeoff to landing), pushes/steers in that frame, and the forward
arrow is gone. private/camera.s3cam + camera-names.txt + stock/data/camera/*.shk
generated locally. Root build-vulkan-debug Release (SKATE3_BUILD_PHYSICS_ATTRIB_TOOLS
now ON): CTest 86/86. Standalone: build-anim-all 39/39.
Recordings: research/private/anim-graph-parity (run.py, FORMAT.md); audit:
research/private/tu3/symbols/audit/REPORT.md. Pop height NOT a bug: the jump
is the transcribed 82D93618 and the stock physics_mode data makes Easy ignore
jump strength (JumpMinHeight = JumpMaxHeight = 1.71 m; Normal 1.33-1.71,
Hardcore 1.21-1.71; Hash_BE3F74F978D777E5 alt minimum 1.53 / 1.33 / 1.33);
the viewer runs Easy (scripts: strength 0.2 and 1.0 both pop 3.9 m/s). Flips
losing speed FIXED: the viewer passed the current deck velocity as Processed704;
now the REF prepared jump velocity (PrepareJump snapshot of the ground velocity,
slope gravity after) - kickflip keeps 4.70 m/s through the air (was 4.2).
Open: lean/pump/bump, push forces, grinds/manual/wipeout/
off-board observations in the viewer are HOST stand-ins or absent owners.
PHYSICS RULE CHANGED (user, 2026-10-27): "drifty hasnt done any physics work
ingore that well do our own shit its my repo" - physics edits are allowed now;
the old "Drifty owns physics: no physics edits" lines below are superseded.
Viewer skater placement (2026-10-27): SkeletonRootFrames 82BE0318 ported from
skeleton_root.rs into tools/deck_viewer/skeleton_root.hpp; the physical skater
is placed at animation_to_world x part (ground and air), the air hook target is
its animated board target (82BDDA5C), and the graph's riding skeleton X/Z, fakie
board axis and off-board analog Z read the previous tick's effective root
(viewer README: 103 REF / 77 HOST). Flips no longer turn the skater (360 flip
hips 55 -> 25 deg = the clip's own motion; `--skater-on-deck` restores the old
carrier); the camera's reckoning up / ground normal are held from takeoff.
Air reckoning (82D8DBD8, BodySpin 82D8BF58, BodyFlip update 82D8EC70) ported
into tools/deck_viewer/air_reckoning.hpp and run in the graph skater's air phase
(CTest air_reckoning_vs_rust: 364,604 words exact; held left-stick spin turns
the heading 96 deg; README 106 REF / 74 HOST). In progress (background agents,
2026-10-27): air trajectory selector / KnownAir time-to-land
(tools/deck_viewer/air_trajectory.hpp, hook: GraphSkater::tick
air_suggested_normal) and the PhysicalPlayer state selector 82D8ADE8
(tools/deck_viewer/state_selector.hpp, header-only, integration pending). Then
grinds, wipeouts, off-board. BeginBodyFlip/ResetBodyFlip belong to KnownAir.
Rust is read-only (private staged copy
under research/private/graph-ref-stage). cmake is in the VS BuildTools CMake
bin (not on PATH).

2026-10-27 (Claude, uncommitted): state selection + KnownAir INTEGRATED into the
deck viewer; the physics state now comes from the game's logic, not the HOST
Air owner. main.cpp `game_owner_tick` runs in frame.rs order: ForcePhysics
latch (Skeleton16420), ProcessInput flags / contacts / ground position
82C02840 + history, PostInput 82DB5588 + latches 82DB5CF8 (new
tools/deck_viewer/physical_player.hpp), CalcSuggestedState 82D8ADE8
(state_selector.hpp), SetPhysicsState Enter/Exit (hook via lab.enter_air /
enter_ground), the GroundAnimation pop + trajectory launch, the PhysicsAir
trajectory owner and the KnownAir clock (air_trajectory.cpp added to
skate3_deck_viewer); State16 / Air 184 / 437 / 144 / 32 reach the graphs
through GraphSkater::tick's new PhysicalPublication (graph_skater.*:
FilteredState 103/201, force_mode, attribute flags, collections()). Every
scripted trick runs 100 -> 103 -> 201 -> 100 (pop shuvits add 201 -> 200 ->
201 on a tail contact under the DangerZone latch); all seven viewer scripts
keep launches = landings with 0 diagnostics; `--host-air-owner` restores the
old owner (logs equal the previous binary tick for tick). Published KnownAir
time-to-land vs the actual landing: mean |error| 0.052 s (old ballistic
stand-in 0.034 s; the prediction lands 2-6 ticks late on flat ground). README
(tools/deck_viewer/README.md "State selection and KnownAir"): 117 REF / 63
HOST. Air spins (coordinator: "much weaker than retail"): KnownAir now runs its
own Reckoning call (new tools/deck_viewer/known_air.hpp: InitTrajectoryInfo,
CalculateBodySpinSpeed 82D360B0 / BodyFlipSpeed 82D35F40, alignment weight,
Enter/Exit, Reset/BeginBodyFlip in graph_skater.cpp), so held spins use
BodySpin's proportional path instead of PhysicsAir's 2 rad/s auto clamp:
air_body_spin peak 7.97 rad/s, heading turn 301 deg (old PhysicsAir path 4.6
rad/s, 96 deg). CTest known_air_vs_rust (new private Rust harness
research/private/known-air-ref-stage, skate-core air/known through a recording
runtime): 20,000 cases, 2,880,000 words, 0 mismatches. HOST left: wheel-line
distance 856 = 0 (no natural air, PROVISIONAL), grind / external path / slide
/ revert / wipeout / off-board inputs neutral, KnownAir's COM-following
skeleton, foot plants and RestoreVelocity not run, request_teleport ->
T-style reset, unsupported selections kept at the current state. Root
build-vulkan-debug Release, CTest 92/92.

Previous task (Codex) kept below: original startup/boot/press-to-play, now
committed with FE audio as 34e6a6d.
Renderer fixes were pushed to main as9fd563a. Current task: original Skate3
startup/boot/press-to-play. User asked for VIEW_STARTUP.cmd to inspect it. User
explicitly prohibits approximating it: recover original states/assets/transitions
from code before wiring them. References are leads; verify against Skate3 TU3.
(Superseded 2026-10-27: physics edits now allowed.) Preserve prior renderer changes.
Rust is read-only; no RPCS3 access; original game inputs stay private.

## 2. Repository and working tree

Active checkout: `G:\Skate 3 recomp\skate3-cpp-playtest`, branch `playtest/pause-menu-plus-main`, HEAD `571bc6f2c86f589ba817026a9ddf3fc8aeee4d84`. GitHub main was freshly queried through the connected GitHub account and has the same SHA; local origin/main matches. Shell `git fetch origin main` failed because the Git credential helper's MSYS process could not initialize (NtCreateDirectoryObject access denied). The connector provided the authenticated remote-state check; `git merge --ff-only origin/main` returned Already up to date. No new upstream commits were available. Branch name was retained because main belongs to another linked checkout.

Verified complete dirty-file backup: `private/physics-cleanup/20261027-193408/before-cleanup.zip` with SHA256 manifest and tracked.patch. All79 pre-cleanup modified/untracked files were backed up and verified before changes. `cleanup.json` lists11 restored tracked paths,45 archived untracked files and23 preserved files. Archived originals also live below its removed/ folder. Earlier backups/stashes were not applied/dropped.

Remaining local changes: menu registry model/extractor/logging, VS generator compatibility scripts, HANDOFF, docs/systems guides, HUD/mission/menu reports and HUD/mission exporters. Original private exports/assets/generated inputs remain. Published camera code remains in571bc6f. Archived physics modules/tests/tools/reports remain removed. Physics algorithms match the cleanup baseline; root/viewer CMake and deck viewer now have new opt-in mission runtime integration hooks.

A fresh Release/x64 build-vulkan-debug ALL_BUILD now succeeded with SKATE3_BUILD_MISSIONS=ON (MSBuild /m:1, VS18). New opt-in mission library uses local unmodified Lua5.1.5 at private/third-party/lua-5.1.5/src, downloadable/verifiable with tools/mission_data/setup_lua51.py. Root CTest49/49 passed at the entry milestone; final reward cleanup passed both focused entry tests. Original-source regressions passed. Renderer poster/lifecycle smoke exited cleanly, Vulkan validation0. Build/test/smoke logs: private/missions/. Latest correction relaunched the interactive deck viewer at film_univ_05 with --menu-open1 for user testing (exec session17333); the older session65018 was closed cleanly before rebuilding. Finite smoke runs exited cleanly. Earlier unrelated runtime statements below are historical, not instructions to restore physics. Retail data: G:\Skate 3 recomp\data. The supplied/earlier mapped code/data identity comparison is documented in research/PARTIAL_DEBUG_SYMBOLS.md; annotation provenance caveats remain.

## 3. Implemented state and evidence

LATEST CORRECTION: Challenge Map integration + text placement. Original APT
challenge_info5F4F..68 uses maxscroll*26+10 for description spacing. Interpreter
maxscroll was constant1; shared wrapped-line measurement now drives renderer,
textHeight and maxscroll. Original scripts position objectives without manual
coordinate changes. Native/host Array instances also lacked Array.prototype
methods: AddItem.push silently failed, so lists could not navigate. Per-player
Array prototype fallback fixes it. Tests cover wrapped-description overlap and
original map list navigation/details/objectives/Back/selected Teleport ID.
ChallengeMap open completes deferred OnLoaded after player construction.

MissionHost populates source-backed entries; PauseMenuHost shares original map
model/resources; map SetState20/mcChallengeInfo.SetMode3 displays original CIC.
Teleport ID is consumed once and uses existing HOST locator reset; no physics
algorithm changes. Mission-enabled deck viewer autoloads existing local bundle,
while --mission-inspect only additionally selects initial spawn. Standard Start/
Tab > Challenge Map works. Deterministic --mission-entry-input also accepts
pause/select/down/back for smoke navigation. Native marker projection, listing
hierarchy/order, save gating and full mission progression still pending.
Fresh root Release/x64 ALL_BUILD and CTest49/49 pass; map details190frames and
travel310frames clean, validation0. Details screenshot inspected. Private logs,
actions and screenshots: private/missions/map-research/. Earlier statements
below that map admission/listing is unchanged describe the previous milestone;
latest report is research/MISSION_ENTRIES.md. No upload/commit/push.


UNIVERSITY MISSION RUNTIME (2026-10-27): new missions/ C++ library and lab,
tools/mission_data/{setup_lua51,prepare_district,university_regression}.py,
viewer/examples/mission_host.hpp. Root option SKATE3_BUILD_MISSIONS defaultsOFF;
locallyON. Lua5.1.5 public source SHA256 verified and original license retained
under ignored private/third-party. Runtime uses stock host-double Lua source,
not original float-number bytecode; no numeric/Xbox ABI parity claim.

private/missions/University.s3mission selects exact world_stream DIST_University,
not ID substring:125 definitions incl templates/debug/online/freeskate records,
125start locators,348original predicate sources byte-matched to exported payloads,
684triggers.681unrounded composed boxes support HOST point queries;3 original
shape/AABB warnings remain disabled and listed in University.json. Bundle hash
bdb14228823720316a74d0060f7be414762ede2f191a390d08a6305ca1b44cdb.
No source predicate is rewritten per mission.64-bit trigger GUID + district/name
must match; native skater overlap/admission remains unverified. InitVars nil-only
scalar helper and initial-entry convention are explicitly HOST/provisional.

Runtime preserves successful scalar vars transactionally, missing APIs/telemetry
report errors and do not commit partial vars. Limits reject runaway scripts,
invalid coordinates, nonboolean results and unsupported nested vars. Frame API
has optional sequence/completion/offboard/wipeout/session-marker and trick-group
values; never derive success from input buttons. All348original sources compile;
empty-frame audit reports196unported-API/reference gaps, fully logged. It is not
a support percentage. Predicate true does not latch status or award progression.
Initial Owned membership retained; no native scheduler/Owned/Killed-It/failure
flow, race AI, scoring pipeline, mission admission/cinematics/rewards/save yet.

First mission film_univ_05:2original predicates,6matching volumes. Seven synthetic
semantic-event scenarios/12checks cover positive requirements and reset/entry/
missing-telemetry negatives; truncated bundle rejected. See private/missions/
regression/. These are HOST synthetic traces,not native gameplay captures.
47/47root CTest pass; final focused mission tests and original-source regression
pass. New mission library also builds/W4/WX/permissive-. One incorrect attempt
to build missions/ALL_BUILD.vcxproj failed (no such project); root ALL_BUILD
then completed correctly. No required generated/optional registered test omitted.

Deck viewer --mission-inspect ID now drives original entry presentation. Its
initial ID selects original locator translation + existing1m diagnostic drop;
roaming source-backed entries use original extents and HOST nearest point tests.
No native locator orientation/intro yet. Original actionoverlay2 HUD state1,
challenge_signup poster state20, animations, glyphs, real exported strings and
Owned objective rows execute through existing AptPlayer. Optional unsupported
reward displays (including per-objective 1234 sample) are hidden. Acceptance
begins existing position-only probe; missing semantic APIs remain explicit. No
mission completion or progression fabricated. Native world ribbons absent.

New files: missions/{include/skate3/missions/entry.hpp,src/entry.cpp,
tests/entry_tests.cpp}; assets/{include/skate3/assets/mission_entry.hpp,
src/mission_entry.cpp}; tests/rendering/mission_entry_tests.cpp. Catalog/packer
S3MIS002 adds authored signup extent; loader also accepts legacyv1 with extent0.
New generic lifecycle and optional owned-frontend UI tests cover nearest/bounds,
confirmation selection, accept/decline/reopen/outro and no sample reward content.
UI resources share existing PauseMenuHost texture slots; lifetime order keeps
resource providers alive through entry-player destruction.

RECOVERED scalar evidence: ReevaluateActivityPrereqs82D53F70 at82D54110..44
reads8022BA64CB8E431D; annotated GenerateLocationActivityBBox82BD2858 uses
supplied extent, fallback40 for nonpositive. Cube half-extent is INFERRED;
VMX128 vector bounds remain partly undecoded by generic Capstone. Native
signup tester/priority/prereq/11-state admission remain unported. Private
scalar listings and original APT export are in private/missions/entry-research
and entry-ui. Research/MISSION_ENTRIES.md has addresses and policy boundaries.

Validation: root Release/x64 ALL_BUILD succeeded (VS18 MSBuild/m:1);
49/49 root CTest passed after entry implementation, original-source7scenario/
12assertion regression and truncated-bundle rejection pass with v2. UI test
initially failed to compile due missing viewer include; linked the existing
viewer target. UI test caught sample rewards in nested Owned rows; suppressed
unprovided sections and retested. Final reward label/icon cleanup passed both focused entry tests. Renderer
poster65frames and lifecycle190frames (open/decline/reopen/accept) exited
cleanly with Vulkan validation_messages0; final poster screenshot inspected.
The accepted probe reports2missing gameplay API paths as expected. Logs and
screenshots live in private/missions/entry-research/. --no-menu now keeps pause
toggling disabled while entry presentation can still load. Missing original
frontend resources produce an explicit mission startup error. git diff --check
passed; the existing crossbar CRLF conversion warning remains informational.

Next: native priority/prerequisite/gating and world-ribbon presentation, connect
Challenge Map admission; then verified Frame producers and objective scheduling/
results, cinematics/rewards/save. Neither source compilation nor a signup poster
means full missions are playable. The earlier interactive process was closed
cleanly to rebuild; finite smoke runs exit automatically. No game left running. Nearby HUD65frame --no-menu smoke also clean/validation0, screenshot inspected; original prompt legibility/placement still needs a retail capture comparison.


PARTIAL DEBUG SYMBOLS (2026-10-27): supplied sk83_tu3.i64 has59309 named
addresses (22789 MSVC-mangled),38883 function/tail records,48795 type records
and35976 TIL symbol records. Versus base:24418 added named addresses,324 renames.
Both IDBs store exact supplied-XEX SHA256 c6a17c7f...a1c61e; independently checked
container bounds/CRC and all original file hashes unchanged. Newly unpacked
and prior mapped images are18546688bytes, differ only34bytes belowoffset1000;
every byte at/above1000 matches. Corrects old stale18022400byte handoff statement.
17,695,367 defined IDB byte values checked;1589 differences confined to imported
stub range82F9C7D4–82F9D9A9, same in both databases (loader reconstruction inferred).
IDA9.5 idalib still exits2 at init; offline pyidbutil/python-idb readers worked.
Read-only reference unpacker executable used; no original/reference saves.

1351 distinct VLT field hashes resolved from type-member spellings (1583 schema
matches,zero ambiguous spelling matches). HUD catalog v2 corrects flags to
substitute_trick_group, variant to fakie_variant, completion_delay to
min_trick_time. Original names SubstituteTrickGroup/FakieVariant/MinTrickTime
hash exactly; BaseScore/ScorableID/localization field names also checked.
Curve hints corrected to DuplicateTrickPenalty/PointRateScalarVsBaseScore.
Source values unchanged; full HUD verification passes208sources/478textures/
101native checks/300enum joins,SQLite integrity/counts. Mission export unchanged;
field crosswalk is a separate augmentation. Guides link full evidence report.

Native bridge leads: TrickDisplayCmdTranslator Initialize825C23B0 and callbacks
825C2700/825C27C0/825C2888; HUDComponents Initialize8265B870; ChallengeMap
translator Initialize8264A8A8; FreeSkate traffic getter825AD680.567 APT literal
call sites link to symbol candidates across21distinct names; receiver/registration
and argument contracts still unverified. Selected2879functions include HUD432,
frontend886,missions808,reference-only physics927 (overlapping topic counts).

Critical correction: old crossbar-dispatch lead826004A8 is withdrawn. It is
inside825FFE08–8260052C, annotated CaC::GetStringValue; original .pdata confirms
start825FFE08 and next82600530,not826004A8. Recover actual crossbar dispatcher.
At820862A8 singleton data label conflicts with proven332-entry trick table;
do not trust that annotation. EScorableID type covers269matching retail entries,
NUM269 omits63later entries.331selected enums/3056members;3051ordinary values
match separate TIL symbols. Five-member objective-status bitfield decoder gap:
export explicitly uses original unique TIL symbol values,not decoded deltas.
Types retain names/raw blobs; reader does not compute ABI offsets/sizeof.
Annotation compiler/PDB provenance and signature validity remain unestablished.
No runtime build required/performed; archived physics remains removed.


PHYSICS CLEANUP (2026-10-27): restored root CMake, skater_assembly header/source,
ANIMATION_DECODER/PHYSICS_RETURN tracked reports, deck viewer main/CMake,
listing interpreter/CMake and physics attribute dump/CMake to origin/main.
Untracked animation/root/orientation/pose modules and tests, alternate viewer,
physics comparison/export tools, differential sources, physics research and
root build logs are archived under the backup above. Camera remains published.
All23 unrelated dirty files matched their backup hashes before handoff update.
HUD export verification still passes. No source build/test run for this cleanup;
old build outputs must not be treated as current. Historical checkpoints below
are retained for context only and must not override this removal request.


SYSTEM KNOWLEDGE GUIDES (2026-10-27): docs/systems/README.md links three new
explanatory guides: HUD_SYSTEM.md, MENU_SYSTEM.md, MISSION_SYSTEM.md. These
explain relationships and runtime boundaries rather than only extraction counts.
Cross-system links cover Challenge Map listings, career/profile values and
trick event/scoring/display separation. Canonical133-entry registry versus prior
132-entry menu extraction checkpoint is explicitly distinguished; no runtime
fix claimed. Missing movies, callback/dispatch gaps,192 unresolved mission refs,
16 spatial warnings and XEX/TU3 identity warning remain visible. Local Markdown
links and whitespace checked. No runtime source/build changes or publication.


HUD/TRICK DATA CHECKPOINT (2026-10-27): user requested parsing all HUD and trick
 display data. Complete available-source export is private/hud-data/README.md,
tricks.csv/json, movies/geometry/fonts/actions, hud-states/scoring-tuning,
native tables, original raw payloads and hud-data.sqlite. See research/HUD_DATA.md
and tools/hud_data/README.md for evidence, reproduction and explicit gaps.
36 root movies,48 including dependencies,89 HUD states,633 scoring/HUD records.
332 native trick enum slots;314 VLT trick records =300 matched enums +14 templates;
299 localized labels.151 text fields,9846 placements,486 labels,719 action streams,
794 functions,1588 literal call sites,5 fonts,478/478 decoded mip0 PNGs.
208 source SHA256/size checks passed;101 independent C++ asset checks have zero
 differences; all478 texture pixel checks passed. SQLite integrity/counts OK.
Exporter returned zero errors. Standalone Release native helper built under
private/hud-data/native-build, linking the existing C++ assets reader library.
Missing supplied imports: controls/results_lb.apt and controls/game_icons.apt.
Mixed-format online_chyron native atlas rejection is resolved by checked fallback
for all10 textures and explicitly annotated. GetURL dynamic loads parsed; GEO
line records correctly use2 vertices (filled/textured3). Full raw data retained.
Native tables recovered directly at820862A8 (tricks) and8302F1A8 (screen registry).
Scoring field role hints remain reference-derived; callback contracts and live
runtime behavior are not proven. Original XEX/TU3 identity warning remains.
No HUD gameplay/renderer wiring done. No Rust/RPCS3 edits or commits/uploads.
Prior mission catalog and dirty menu/physics/camera work preserved. Next task is
user-directed; runtime HUD integration requires executing authored scripts and
recovering callback/score/trick-composition contracts, not drawing replacement UI.


MISSION DATA CHECKPOINT (2026-10-27): user requested parsing all mission data and
put menus aside. Complete export: private/mission-data/README.md, missions.csv,
missions.json, per-definition detail JSON, objectives/progression/stategraphs,
all collections/schema, references, original Lua source + decoded bytecode,
spatial records and searchable mission-data.sqlite. See research/MISSIONS.md.
All508 collection banks parsed (14319 records,329 classes) with zero errors.
493 challenge definitions include templates/debug/online records; not a count
of playable career missions.2533 objective/group/failure records,1369 progression
records,445 localized titles,420 start-locator matches.3133 logic references,
2723 unique payloads,965 unique parsed Lua5.1 bytecode chunks.2549 mission +11
world trigger volumes,1039 locators,5001 arenas.598 script/config files and50 EB
archive indexes retained; one non-EB music overlay explicitly inventoried only.
192 unresolved refs and16 shape/AABB consistency warnings remain flagged with
original values intact. No guessed replacements; no mission execution claim.

Independent existing C++ BIG/VLT reader matches11682 collections and107235 own
scalar/array fields across the three main banks exactly. SQLite integrity ok.
New offline tool: tools/mission_data/export.py and audit.cpp; reference source
is read-only. Initial seven-bank failures were valid empty eight-byte array
headers; handled by the exporter, not a shared physics/runtime reader change.
Preserve all prior local physics/menu work and the running user viewer. Nothing
was committed/pushed for this task;571bc6f is still the camera-only publication.
Next: use the exported mission data as requested by the user; menus remain set
aside. Native mission scheduling/objective evaluation/save execution has not
been wired into the C++ runtime. Do not infer that parsing makes missions playable.


HISTORICAL PAUSE MENU CHECKPOINT (2026-10-27): see [PAUSE_MENU_SUBMENUS.md](research/PAUSE_MENU_SUBMENUS.md). User has switched this task back to pause menus; their friend is handling physics. Existing pause crossbar and Challenge Map routes are in place. Career Main A currently routes only Challenge Map; all other rows log a `state not ported` event, and CoreMenu.InitializeSubOption remains a stub. Authored user-owned movie assets for profile/team management/Free Play are present under ignored `work/retail-ui/authored`; exact TU3 screen/FE dispatch mapping and required callbacks must be recovered before routing. Next: trace every Career row through TU3 `sub_826004A8`, use the extracted screen registry to wire verified original movies, then build reusable FE push/pop and menu_picker behavior. No GitHub upload, commit, or push. Physics findings remain historical in FOOT_IK.md; do not modify Rust or RPCS3. One source-level mismatch in the C++ viewer was fixed: during retail ollie, board-hook targeting and the physical skater root reconstructed different animation carriers. Both now consume the same RootFrames-derived world board frame. Fresh Release viewer build succeeded; scripted 60-tick ollie trace reached POSE_OLLIE, with logged root/deck basis-position error about 3e-4 units before pop. This shows carrier agreement in that trace only; it does not prove feet are planted, coupling is physically correct, or user-visible jitter is fixed. Retail db.big was queried directly for named foot-IK scalar values; Rust source only guided field names and TU3 leads. Current checkout has no native-parity foot-IK stage. A provisional HOST post-physics toe/foot target remains available only behind `--host-foot-ik`; it uses recovered target/bounds and is limited to ground/takeoff. It does not solve the two-bone leg or reproduce native blends. It is disabled by default after user reported float and landing shake. No commit or upload.

FOLLOW-UP (2026-10-27): user reports feet intersecting the deck, floaty motion, and missing low easy-mode ollies. A 12-tick crouch diagnostic reached TRICKHEIGHT 0.130549, but easy-mode jump finalization selected MIN_JUMP strength 0.2; the resulting 60-tick scripted trace rose 0.363556 m. This confirms a low-height input path exists while the current physical jump clamps it to the authored minimum; this is not a visual parity result. During an active ollie, the renderer evaluates the retail TRICKHEIGHT phase-blend tree but RootFrames previously used one cached low/high leaf pose for the board. The viewer now derives board part 0 from the same tree blend and normalized phase before RootFrames. MSVC ClCompile and direct generated-project Release link succeeded after CMake reconfiguration. Fresh low (12 crouch ticks) and mid (24 ticks) traces against the rebuilt executable reached POSE_OLLIE and shut down cleanly. Low: trick height 0.130549, MIN_JUMP strength 0.2, pop 3.84543 m/s, rise 0.363319 m. Mid: trick height 0.846165, strength 0.846165, pop 3.81888 m/s, rise 0.81044 m. Retail easy physics_mode data has +68 JumpMin = +72 JumpMax = 1.71 m, so pop height is not expected to track trick height in this mode; visual ollie height is a separate animation blend. The blend-driven board-root edit runs, but low trace rise differs from the prior cached-leaf run by only 0.000237 m, so no meaningful correction is demonstrated yet. `tools/physics_attrib_dump/dump.cpp` now prints raw field bytes as well as the first scalar, and was rebuilt locally; no game data was modified. Retail `physics_skeletonik/default` vector words are now fully captured in `research/FOOT_IK.md` from raw db.big field bytes: PostIKPadding=(0.02,0.1,0.03); IKOnPadding=(0.0075,0.1,0.03); IKOffPadding=(0.045,0.1,0.045); IKBoneOnDeckBBox=(0.2,0.07,0.45); FootOnDeckPadding=(0.05,0.06,0.05). The live interactive run has now shown XInput ollies at tick 133 (gesture/trick height 0.716981), tick 368 (0), tick 496 (1), tick 627 (0.339623 gesture but trick height 0), and tick 725 (0.150943 gesture but trick height 0). Their observed pop velocities stayed about 3.82-3.86 m/s, consistent with easy JumpMin=JumpMax. The interactive viewer remains open for the user. Next: continue the foot/deck work below; confirm the host target visually during ground/takeoff and replace its direct body translations with the native two-bone physical solve and blend/state gates. Updated viewer is currently running interactively for user testing; XInput slot 0 connected at launch. No upload/commit.



HISTORICAL TEAM SETUP: user requested sharing generated shaders/all inputs and
accepted a build workflow instead. docs/TEAM_SETUP.md covers both routes.
SETUP_NATIVE_SHADERS.cmd regenerates GPU includes and paired character bank;
explicit owned-data/Rust/export roots, cached-bundle route tested byte-identical.
private_build_bundle.py exports/imports1259 inputs with SHA256 verification and
conflict refusal. Five synthetic tests pass. Ready local ignored bundle:
private/sharing/skate3-build-inputs.zip (about317MB; renderer inputs284ec31).
Portable runtime paths: private/game-data/big, private/menu/tu3-mapped.bin,
private/joystick and private/University.skate. No generated game data/code is
published. Independent source-only test under sibling Rust .local/team-check,
build log TEMP/s3-team-clean-build.log. Source-only build passed. Fresh tests
passed41/41, then the two installation-path stock tests passed after importing
deck.s3deck and pointing CMake at private/joystick (43 total). Build-Viewer now
sets that local joystick path automatically. Fresh physical-skater/menu runtime
used only imported inputs, private joystick and local BIGs; validation0.
Historical renderer note; it does not override the current instruction: no GitHub upload/push or commit unless explicitly requested. Physics work is now active; latest status is above.


LATEST: docs/rendering/SKY_POSTFX.md. User requested sky, exposure/saturation
and subtle bloom from matched RPCS3 comparison. Original sky dome230vertices/
380tris, panorama and sun gradient are now packed by tools/prepare_retail_sky.py
into ignored private/retail-sky/University.s3skater (byte-reproducible hash in doc).
Original sky_defaultPS runs; camera-relative anchor from owned data, HOST far
placement. Original tree_defaultPS/treeanimate_defaultPS now run with actual
S3 rendering/default view/light fields; CPU producer follows S2 reference,
camera convention INFERRED. Frozen noise UV at explicit animation time0;
wind/displacement not implemented. World generator now12 programs; material
count7289/8547 inclsky. Input flags128sky/256trees, bank word39noise.

Recovered missing final output multiplier from Xbox postfx_fast_uberPS:
c254.x bits3FB47AE1 =1.41. Final scene*1.41+bloom occurs before FE blur/UI.
Bloom extraction/combine follows original S3 math; Gaussian/graph reuses S2
reference, quarter/sixteenth two visible levels, owned post_fx/bloom values
.4 threshold/0 saturation/.1 medium/.5 fine. Full native pass-state/sampling
phase not verified. Four small images + six descriptors; resize and MSAA tested.
World exposure separate from character baseline: fixed authored maximum2.5,
matching Rust startup; NOT native live auto-exposure. --legacy-exposure selects
prior default1, --no-bloom retains final1.41, --no-grade skips LUT.

Colour selection unresolved: database requests absent cc_financial.rgb. Default
logs COLOUR_GRADE off; do not silently replace it. --shipped-colour-cube opts
into unique shipped miscboot/data/colourcubes/cc_petes.rgb candidate. Its
selection is INFERRED and it warms the scene. Decoder verifies complete32^3
address permutation; flattened1024x32 implements trilinear3D lookup. Exact
native selection/channel/tiling upload still needs verification.

Final default capture private/sky-post-default.png: clean5frames validation0.
15-frame4xMSAA/retail-menu capture private/sky-post-menu-msaa.png: validation0.
Resize/minimise/restore:76frames,5recreations, validation0. Full MSVC Release
build-vulkan-debug passed, CTest43/43, rendering991 checks. Twelve original PS
roundtrips exact; world-only sky vertex/fragment compile + spirv-val passed.
Public sky packer regenerates byte-identically. No unresolved build/test error.
Last small rebuild added CLI help and excluded collision-only debug from postFX.
No physics edits. User authorized this main publication; main launchers use rebuilt binaries.

World foundation: docs/rendering/WORLD_MATERIALS.md. Original translated Xbox world
PS programs now execute with exact reverse resource substitutions. Original
material effect selects PS; owned db.big m_params/envattributes and original
texture roles supply inputs. University7289/8547 materials bind, including
normal/detail/specular, macrooverlay, decals and real reflection cubes. Other
1258 retain diagnostic shading. Runtime source viewer/src/retail_world.cpp;
generator tools/generate_world_shader.py; generated source/proof are ignored
src/generated/world_native.glsl/json. Regenerate before building elsewhere.

HOST input bank: one256-wide RGBA8 texture,48 words per map material. See doc
for layout. World flag64/reserved[1] bank stays separate from actor banks.
Converted map frame stores B, not T; VS reconstructs proper T/N/B. Original UVs
are restored for native ALU and stored2D fetch wrappers undo texture-row flips;
runtime CSM atlas/cube fetches have separate wrappers. DecalVS o5=decalUV,
o6=fog (earlier colored-terrain fault fixed). Fog disabled explicitly until
native frame writer. Authored default exposure1; real live exposure unresolved.

Foliage: converted package inferred cutoff0.5 caused sparse pines. Existing
Skate2 simple_materials.wgsl foliage cutoff30/255 restores canopy in matched
captures. This is PROVISIONAL REFERENCE state, NOT recovered Skate3 raster
state. --legacy-foliage restores package cutoff. Native tree pixel lighting is now wired as described above; wind/original mips,
S3 ViewDotLight writer verification and native alpha/blend/MSAA state remain open.
Original S3 tree VS is passthrough, PS returns diffuse alpha without kill.
Skate1 has different alpha refs80/48; do not treat either reference as S3 truth.

Prior fixes: docs/rendering/CHARACTER_FRAMES.md. Original full-float RX2 T/B for
7130 character vertices replaces reconstructed/quantized frame. Active private
skater-skinned.s3skater is V5, original geometry/UV/texture/skin bytes unchanged;
V4 backup skater-skinned-before-authored-frame.s3skater retained. Bright arm/
shirt streaks clear without specular/exposure tuning. Incomplete native skin/
morph frame pipeline remains. World banks are excluded from character VS fog
strip reads. Six original character PS, native dye/UV2/two-pass hair preserved.
See NATIVE_CHARACTER.md, CHARACTER_INPUTS.md, HAIR_UVS.md, HAIR_COVERAGE.md.

Shadows: research/SHADOWS.md. Claude native fitter/caster/alias/blur/deckAO
preserved. Gameplay Low camera evaluated independently of inspection camera;
freecam no longer degrades cascades. Blurred world receiver now bilinear rather
than nearest, smoothing texel steps (sampler INFERRED). Raw depth/blur taps point.
J deckAO, K dynamic shadows. Static world-shadow pass remains absent.
L cycles Low/follow/free; smooth camera and pose interpolation preserved.
Menu Start/Tab and4xMSAA from Drifty integrated; UI/blur1x, --no-aa opts out.

Physics checkpoint: research/PHYSICS_RETURN.md. Physical COM, skinned rendering,
stock ride/crouch/ollie/landing and VBR verification exist. Native interpolation
82D1DE08, SkeletonRootFrames82BE0318, graph/crossfades/IK were next. This checkpoint is historical; the user has returned the active task to pause-menu submenus, and their friend is handling physics. Preserve all physics changes and do not continue that task here. HOST carrier/
sequencer and5.74mm native bind anchor issue remain documented.

### Historical foot-IK follow-up (paused by user on 2026-10-27)

The original cause is now directly connected to the runtime gap: `DeckLab::tick`
filters group4/5 board-skater pairs before narrowphase (comment says posture/IK
owns the relation), but no native IK stage runs in the viewer. Added a HOST
post-tick target candidate in `deck_viewer_main.cpp`, using Skate 3 authored
`FeetRelativeHeightOnDeck=.06`, `physicsdeck` half-width=.12 / flat half-length=.295 /
total half-length=.425 / 13-degree end slope, and `PostIKPadding=(.02,.1,.03)`.
The selection also mirrors the Rust Skate 3 lead's foot/midpoint XZ bounds, .3 m
vertical window and toe-up dot gate. It shifts only the physical toe and adjacent
foot body positions along deck-up; it does not run the two-bone solve, update
limb blend state, or reproduce native target XZ selection. The Skate 2 Bevy
reference independently confirms a post-wipeout foot path with the same 15/16
and 19/20 toe/foot pairs and a two-bone solve, but is a different title/build.

Added `--foot-trace` and `--no-host-foot-ik` for review/A-B. Grounded idle trace
showed uncorrected toe Y=.02-.045 m and corrected Y=.06 m. The low-ollie trace
showed baseline part15 at -0.0143 m and part19 at -0.00175 m during the crouch /
takeoff window; the host stage brought them to about .06-.071 m. During flight,
the ungated experiment attempted up to .213 m lift, so the current code now
gates the provisional stage to `Air::ground` and `Air::takeoff`, not `Air::air`.
The low ollie still reports rise=.363319 m, state=air, and easy min strength=.2;
this foot stage is not a jump-height fix. Ground/capture and low-ollie runs both
shut down cleanly with zero Vulkan validation messages. Still image A/B shows
only a small difference and does not validate motion or leg deformation.

Latest direct Release build command: `MSBuild build-vulkan-debug\tools\deck_viewer\skate3_deck_viewer.vcxproj /t:Build /p:Configuration=Release /p:Platform=x64 /p:BuildProjectReferences=false /m:1 /v:minimal`; success. Logs/captures are ignored in `private\feet-*`. No tests were added or run. Source changes are uncommitted and remain local. Current `build-vulkan-debug\tools\deck_viewer\Release\skate3_deck_viewer.exe` was launched interactively after the final ground/takeoff gate; it loaded University, stock skater/ollie clips, and XInput/UI without an immediate crash. User can inspect this build now. A/B switch for the next scripted launch is `--no-host-foot-ik`. This is historical, paused physics work. Do not continue it unless the user redirects back to physics. See [FOOT_IK.md](research/FOOT_IK.md).

## 4. Validation and reproduction

Fresh full MSVC Release build-vulkan-debug passes. CTest43/43 pass;
rendering991 checks including world/actor bank isolation and reflection-cube
namespace/deduplication. Twelve actual original world equation roundtrips exact.
World-only and character-only fallback map.frag compile with glslc Vulkan1.3
-O -Werror, then pass spirv-val. Generated game source/proof/captures verified
ignored. git diff --check passes. No unresolved build/test failure.

Matched pine cutoff and native/legacy ground captures: clean3-frame shutdown,
zero Vulkan validation messages. Final combined physical-skater capture after
UV/resource correction: clean5frames, zero validation messages,
private/world-native-final-deck.png. See WORLD_MATERIALS.md for other captures.
No exact RPCS3 camera match or moving/controller playtest performed this session.

Launch VIEW_MAP.cmd or VIEW_SKATER.cmd (both rebuilt). Owned BIG directory
is auto-detected at sibling skate3data game/data/big; --game-data overrides.
--render-location KEY selects authored location (default university).
--legacy-world and --legacy-foliage provide comparisons (map/deck CLI).
Private shader bundle: C:/Users/manni/AppData/Local/Temp/skate3-cpp/shader-math-20261026-verified.
Python is sibling Rust target/package-venv/Scripts/python.exe, always -B.
Regenerate: python -B tools/generate_world_shader.py BUNDLE src/generated/world_native.glsl.

Pine camera: --camera 294.641,75.2,-432.601,-2.95,0.4 --frames 3.
Ground camera: --camera 294.641,75.0,-432.601,2.055,-0.65 --frames 3.
Map: ../recomp build/data/installations/eca3010fa39e4723a617c970ef0e0190/maps/University.skate.
Deck capture: private/board-v4.s3deck MAP --physical-skater --advance-ticks 180
--start-paused --standard-camera --frames 5 --validation --screenshot private/NAME.png.

## 5. Open problems and failed checks

Native world shader equations are recovered, full input/render pipeline is not. Sky and native foliage pixel math are now present; older open-item wording below is superseded by SKY_POSTFX.md for that slice.
Raw RX2 precision/vertex fetches, live exposure/probes/fog, original mips,
sampler sign/swizzle/exponent state and cube orientation need verification.
Unsupported effects, water, static world shadows, sky sampler state and foliage wind/state
still remain. Authored defaults look darker than old approximation; do not
invent exposure/highlight constants to hide missing frame inputs.
Character tangent morph deltas, exact skin math, SH/recipe CPU upload mapping,
target gamma and original hair render state remain open. See linked docs.

Resolved this session: initial unknown VS scalar input aborted whole world
attachment; now material admission retains unsupported records on old path.
Wrong decal/fog interpolator slots caused colored terrain; corrected. GLSL
sampler helper functions rejected constructors; builtin-call macros fixed it.
Private bad/intermediate captures retained as history; use final-deck image.

Base media1488D4E4 versus update5C087C2C and post-loader signature warning
remain. Nothing is hardware-verified Xbox parity. Historical renderer permission note. The active physics checkpoint's local write and direct MSBuild build succeeded.

## 6. Next actions, in order`r`n`r`n1. Continue menu work in [PAUSE_MENU_SUBMENUS.md](research/PAUSE_MENU_SUBMENUS.md). Recover exact TU3 Career row→FE state/screen routes and authored asset/dependency pairs before implementing each route.`r`n2. Build reusable FE push/pop and menu_picker option providers from original APT controls and recovered XEX/data; preserve existing Challenge Map flow.`r`n3. Route and verify every Career Main action with original movie art and controller behavior; clearly handle rows whose data/service is unavailable in this renderer.`r`n4. Keep updating HANDOFF.md and focused research notes. Preserve teammate physics edits; do not alter Rust references/RPCS3. No GitHub upload, commit, or push without explicit user request.`r`n`r`n## 7. Handoff update protocol

Keep seven v1 headings. Read AGENTS.md,PROJECT_MEMORY.md,HANDOFF.md and actual
Git/files first. Replace stale state; detailed evidence belongs in research/docs.
Never publish generated game code/data. No commit/push without user request.

FOLLOW-UP (2026-10-27, foot target investigation): The previous HOST toe/adjacent-body-center correction is now disabled by default (`--host-foot-ik` explicitly enables the diagnostic; `--no-host-foot-ik` remains accepted). This prevents the unblended +0.06 m center correction from being applied during ordinary riding, which likely explains the user-reported hover and landing shake. Retail post-physics uses the animation-derived reparented target when it is within `IKBoneOnDeckBBox`; the .06 m `FeetRelativeHeightOnDeck` is only a fallback when the target lies outside that box and there is no external target. It then calls the authored physical two-bone solve and sets both toe and adjacent foot frames. This distinction is supported by the read-only Rust stage and exact recovered db.big fields, but native XEX disassembly remains unavailable.

The C++ SQT export now records the complete stock animation bone-name table (`BONENAMES`), and `SqtLibrary` parses it. `poses_to_globals` exposes the full hierarchy before mapping down to 24 physics parts. The stock OnBoard ABIN confirms the actual target names are `LEFTTOEBASE_REPARENTED` (bone 33) and `RIGHTTOEBASE_REPARENTED` (bone 32); those are distinct from `LEFTTOEBASE`/`RIGHTTOEBASE`. The corresponding target frame must include the physical toe part’s `PHYSFRAME`, as Rust AnimatedSkeleton does. A temporary one-bank export was used only to verify the names; it was not used as the runtime clip library. The full existing stock clip library plus the verified bone-name line was used in the runtime smoke capture.

The C++ core and viewer Release targets both rebuilt successfully. `private/feet-no-clamp.png` ran for 3 frames with zero Vulkan validation messages. This verifies load/build stability only, not that the feet or landing motion now match retail. Next: wire reparented target frames into the per-tick IK state, compute toe/adjacent contact points from inverse physics frames rather than body centers, and port the two-bone solver plus record updates/blends before enabling it by default. Keep `--host-foot-ik` as A/B only until those stages exist. No upload, commit, or push.
Updated interactive viewer was started again for user playtest (PID 26104), using private/clips-footik.s3sqt and the default-off host clamp.

FOLLOW-UP (2026-10-27, pivot and landing trace): Added `SkaterAssembly::physical_toe_positions()` using the game integration's formula (live toe-part record pose times inverse adjacent-foot PHYSFRAME translation), and `--foot-trace` now prints those pivots, animation reparented target positions in animation-board coordinates, the four nearby body centers, and host air/landing state. `ClipBlender::globals()` and `pose_bone_to_part()` expose current blended full skeleton globals and compose the target bone with the corresponding toe PHYSFRAME. The Release core and alternate viewer output `private/feet-build/skate3_deck_viewer.exe` build successfully.

A fresh 120-tick low-ollie run (`--crouch-test-ticks 12 --ollie-test-ticks 120`) now reproduces the reported landing shake without the old correction: tick72 is `air=2 land=0`; tick73 changes to `air=0 land=1`. Between those ticks the measured physical toe pivot heights drop from 0.0585/0.0637 m to 0.0191/0.0163 m (roughly 4.4/4.7 cm), then rebound by tick75 to 0.0505/0.0561 m. The reparented animation targets remain within the recovered contact box through this transition (around 0.05/0.045 m target height and within board X/Z bounds). This is a direct trace correlation, not proof of native caller order. It shows the remaining landing discontinuity occurs with host toe correction OFF; simply reinstating the 0.06 m clamp is not a valid fix. Run log/capture: ignored `private/feet-landing-phase.log/png`; preceding full measurements: `private/feet-landing-trace.log` and `private/feet-ollie-target-trace.log`.

Next implementation: mirror the landing-on-deck IK lifecycle and gradual board blend, with target selection gated by the actual reparented bone/contact-box data. Port the physical two-bone solve using inverse authored PHYSFRAME offsets and write both body transforms and the physical record consistently. Keep the crude clamp off by default. The latest diagnostic-capable viewer is running for user playtest (PID 26104), with the default-off clamp.
A/B TEST (2026-10-27): Ran the same 12-crouch/120-ollie trace on the latest alternate viewer with `--host-foot-ik` OFF and ON. OFF reproduces the Air->landing transition drop/rebound listed above. ON applies lifts 0.0685/0.0603 m on landing tick73 and 0.0617/0.0622 m on tick74; measured toe pivots rise to about .0795/.0848 m at tick73 and remain about .0797/.0843 m at tick74 while target frames are near .051/.045 m. Tick75 still applies .0262/.0279 m because the per-tick contact gate shifts. So the host correction is both a sizeable overshoot and a gate discontinuity; it is decisively not a production fix. Both runs shut down cleanly with zero Vulkan validation messages. Logs/capture are ignored `private/feet-host-clamp-ab.log/png`. The correct follow-up remains target-state/board blend plus physical two-bone solve and record synchronization.
User-test viewer currently alive (PID 26104); process log private/feet-interactive.stdout.log confirms it loaded the candidate clip library, the low-camera profile and controller input, with the clamp explicitly disabled. User has the window for live riding/ollie feedback.

USER PLAYTEST (2026-10-27): Reopened the diagnostic viewer from `private/feet-build/skate3_deck_viewer.exe` with board-v4, University, `clips-footik.s3sqt`, `--physical-skater --no-host-foot-ik --no-vsync`. Current process PID 20304 is alive and the window title identifies the seven-body board candidate. Its startup log confirms the clip library, retail air/landing pose trees and ollie trees loaded. The first launch attempt used unquoted PowerShell Start-Process arguments; paths containing spaces were split and the app reported `Bad deck profile header`. Relaunching with correctly quoted arguments succeeded. `private/feet-user-test.stdout.log` and `.stderr.log` are ignored runtime logs. This opens the existing candidate for hands-on feedback; it does not complete the native foot IK solve or verify parity. User can test XInput movement/ollies now. No GitHub upload, commit or push.

## 2026-10-27 user feedback: feet improved, but still clip and jitter

The user reports smoother foot motion on the board, with intermittent clipping and
jitter on landing. This is historical physics context; the user has returned the active task to menus and their friend is handling physics. Preserve those changes and do not continue physics here. The user has explicitly prohibited GitHub uploads, and has not
authorized commits or pushes.

Removed the rejected C++ `apply_foot_ik_targets` physical two-bone experiment
from `include/skate3/skater_assembly.hpp` and `src/skater_assembly.cpp`, plus its
viewer wiring and `--host-foot-ik` option. A/B trace showed that this approximate
solver could destabilize the shared body solver with large corrections. The
crude host center clamp remains absent; do not restore either experiment as a
fix. Retained `--foot-trace` and the animation carrier diagnostic.

Tested a temporary change that kept the last ollie world-board carrier through
the landing pose. It did not resolve the failure: on the matched University /
board-v4 / low-ollie run, tick 249 was `air=2 land=0`, with toe pivots at about
.026/.028 m; tick 250 entered landing and pivots fell to -.019/-.012 m. Carrier
Y relative to deck was about -.009 m at tick 249 and -.051 m at tick 250. This
was worse than the prior baseline measurement of .019/.016 m at landing tick73,
and the retention change was reverted. Do not infer carrier continuity alone
is the complete cause. The exact rerun log is ignored at
`private/feet-carrier-fixed.stdout.log`; it shut down with zero Vulkan validation
messages. The final source after reverting the experiment rebuilt successfully
with MSBuild Release for `skate3_deck_viewer.vcxproj` (core Release had built
successfully immediately before it).

Current evidence: the reparented toe target transforms still stay near .05 m
above the board through landing, while physical toe pivots can fall below the
deck plane. Thus animation targets are being extracted, but no actual IK stage
is driving the physical leg/toe pivots toward them. The quick body-position
correction and rough physical IK attempt are both rejected. Next work should
trace the Skate 3 Rust `post_physics` and `post_contact` algorithms alongside
profile `PHYSFRAME`/inverse frames, especially blend-state initialization and
update ordering; then build a solver that preserves joint/record consistency.
Do not claim parity from Rust alone. Retest the corrected implementation with
the same scripted trace and user playtest. Keep Rust read-only.

The source still has other pre-existing local modifications. Do not clean or
reset them. No GitHub upload, commit, or push.


MENU PROGRESS (2026-10-27): Retail TU3 screen registry extraction is implemented
in assets/src/crossbar_menu.cpp and the runtime reports 132 templates. Career
submenu inventory and APT callback audit are in research/PAUSE_MENU_SUBMENUS.md.
The native screen templates for FreeSkateOption, OfflineProfile, TeamManagement
and PartyPlay are recovered, and the first three movies are present in the owned
APT package. Their screen-specific callbacks/data are extensive (traffic/ped/AI
settings, profile statistics/progression, and live team/skater/logo data). The
Career row-to-template dispatch is still unverified; PartyPlay's APT is missing
from the inspected archives, and SkateFeed has no verified target. No submenu
route beyond Challenge Map has been implemented yet. Next work: recover TU3 row
action branches and FE state IDs, then build/test a shared native screen host and
route only screens with real providers. Do not fabricate empty callback success.
All changes stay local; no commit or GitHub upload/push.


## Camera-only publication and main build (2026-10-27)

User explicitly requested: push camera changes only, then pull main and build.
Published main commit `571bc6f2c86f589ba817026a9ddf3fc8aeee4d84` contains exactly
21 camera-related files (rig, sweep, renderer/API support, viewer integration,
profile tools, comparisons and CAMERA.md). No menu or physics implementation,
HANDOFF, generated game code, private profiles/assets or logs were uploaded.
The previous remote main `34e6a6d` includes renderer/water fixes and original
startup presentation; see docs/rendering/STARTUP.md and WORLD_FIXES_WATER.md.
Upstream handoff retained at private/camera-publish/upstream-HANDOFF.md.

Native Git credential helper could not access credentials in the sandbox. Used
the authorized GitHub connector; imported SHA-verified Git trees/blobs/commits
for the pull. Remote tree exactly matched local staged tree
ba67c79c8567091e0db0ac88ec069ab264d810d8. Remote main updated without force and
with expected-head check; this checkout fast-forwarded to the same commit.
Branch remains playtest/pause-menu-plus-main (local main is checked out in
another worktree); HEAD and origin/main are571bc6f at this checkpoint.

Camera's PointGraph evaluator is camera-owned so its commit has no dependency
on the unpublished physics ground-orientation module. The published viewer uses
physical deck-up as its explicit HOST fallback; the local alternate viewer
continues consuming the local reckoning publisher. Do not treat comparison
agreement or successful compilation as native game parity.

Fresh full build of published main: build-vulkan-debug Release, MSBuild
ALL_BUILD.vcxproj /t:Build /p:Configuration=Release /p:Platform=x64 /m:1 /v:minimal.
Succeeded, including skate3_deck_viewer and skate3_startup_viewer. CTest46/46
passed, including three camera checks. Regenerated all15 world shaders from
owned shaders_final.big with tools/shader_math.py and generate_world_shader.py;
translation/validation errors0. Generated sources stayed ignored. Logs are in
private/camera-publish/build-published-main.log and ctest-main-camera.log.
Parallel /m:4 MSBuild stalled in this sandbox and was interrupted; /m:1 worked.

All prior menu/physics work was restored after the clean main build. Thus the
Release executable is published main plus camera; restored local source changes
have NOT been rebuilt on top. Preserve them. Full original byte backup and
manifest: private/camera-publish/local-before.zip and local-before.json.
Original stash retained:408780a828ab555dd4190692d6ccc5cc1f83273f. Four restore
conflicts were resolved without publishing the restored files. No further
commits/pushes authorized. Resume the pause-menu/submenu task, preserving the
friend's physics work.
