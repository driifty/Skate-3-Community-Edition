# Skate 2 Rust reference review

Reviewed: 2026-10-25, source/document inspection only. No runtime, online session,
full workspace test suite or Xbox comparison was run. The reference was not
modified. This is a navigation and transfer plan, not a parity certification.

## Identity and limits

Local root: `M:\Skate 3 Modding and saves\Native build\skate 2 rust rewrite`.
The inspected `Cargo.toml` reports workspace version **0.2.8**, Rust edition
2024. `LICENSE` is MIT, copyright skate6743 and contributors. Its README names
the **17 January 2009 Xbox 360 Skate 2 debug build, sk82_na_m.xex** as the main
reconstruction reference. Source addresses in this note belong to that build.

The README describes playable free skate, Party Play and online, with incomplete
career progression and rough edges. `docs/online/implementation.md` explicitly
identifies the replay-frame netcode and Lobby Browser as additions to the port.
The original input-lockstep design is separately documented in
`docs/online/README.md` and `lockstep.md`. Working online therefore does not
prove original network behavior, nor establish Skate 3 physics accuracy.

The source contains substantial explicit reconstruction evidence and tests,
but some inspected modules have `dead_code` explanations saying they await
admission/scheduling, and some describe draft paths. Trace actual runtime owners
and callers before assuming a candidate function drives gameplay.

Read the reference's `AGENTS.md`, `docs/ARCHITECTURE.md` and
`crates/skate2-core/src/README.md` when investigating it. Its module identities
are maintained through `#[path]` mappings in `lib.rs`; a physical directory is
not necessarily the Rust module name. Reference-specific contributor rules do
not silently replace the C++ project's instructions or evidence policies.

## Most useful sources for the current C++ work

All source paths below are relative to the Skate 2 reference root.

| Source | Observed contents | Skate 3 follow-up |
| --- | --- | --- |
| `crates/skate2-core/src/physics/board/body/skateboard_joints.rs` and `_tests.rs` | `CreateJoints` at S2 `82B2D0E8`, `CalcTruckTransforms` at `82B2C390`; six explicit joint bindings `(6,4), (6,5), (4,0), (4,1), (5,2), (5,3)` | Compare S3 `82C0C268`, verify frame signs, body ordering, limits and authored attribute reads before porting |
| `crates/skate2-core/src/physics/board/body/skateboard_body_construction.rs` and `_tests.rs` | Retained seven-Part constructor at S2 `82B374E8`, deck/wheels/trucks, transforms and joint production; header explicitly separates this from full Island admission | Map construction and actual admission/ownership to the S3 board setup; do not treat a constructor alone as a connected board step |
| `crates/skate2-core/src/physics/board/control/skateboard_controller_drive_frames.rs` | Typed controller drive-frame producer with source references | Compare S3 truck-frame setup `82C0B9C0` and preparation `82763B08`; also inspect S2 joint/truck-transform owner rather than assuming this controller file owns the entire truck path |
| `crates/skate2-core/src/physics/board/body/skateboard_body_mass.rs` | `GetMass`, S2 `82B243E8..82B244B4`, reads cached inverse masses of actual attached Part bodies in source order | Check total board mass consumers; keep separate from the 6 kg free-deck profile and avoid replacing whole-board mass with a deck constant |
| `crates/skate2-core/src/physics/solver/simulation_horus_pipeline.rs` | Shared reaction/phase ownership; serial path loops contact, then joint, then drive each pass, followed by integration | Cross-check S3 iteration/order and attach existing C++ row builders/passes without solving families independently |
| `docs/evidence/drive-normalization-source.md` and `crates/skate2-core/src/physics/solver/drives/simulation_drive_normalization.rs` | S2 `DriveNormalizer` `827B2738..827B27D0`; caller `Island::Step_Solver2` `827B35B8..827B36C0`, normalization call `827B3610`, before Build/table creation; explicit non-Xenon numeric boundary | Trace whether/where S3 has the corresponding stage. A missing upstream normalizer is **not**, by itself, a diagnosis of our same-input builder arithmetic differential |
| `crates/skate2-core/src/physics/solver/simulation_sim_rate.rs` | S2 `OnRequestSetSimRate` `8289E350`: fixed per-tick update interval, timer-paced slow motion; distinguishes local/online settings | Check S3 scheduler and iteration-setting writers; do not import S2 timing/online constants as Easy tuning |
| `crates/skate2-core/src/physics/board/forces/skateboard_push_acceleration.rs` and `_tests.rs` | S2 toolkit `82B272F8`, animation speed/forward speed/mass/dt/attribute reads, retained output queued later; marked unregistered draft | A lead for replacing provisional per-button impulses with verified S3 input -> animation -> queued force behavior |
| `crates/skate2-core/src/animation/graphs/motion/callbacks/actor_motion_compute_first_push.rs`, `actor_motion_push_cycle.rs`, `actor_motion_set_push_coefs.rs` | Source-addressed first-push, push-cycle and animation coefficient logic with neighboring tests | Compare S3 riding/push states and actual curves rather than inventing acceleration/rate caps |
| `crates/skate2-core/src/physics/collision/simulation_assembly_ground_job.rs`, `simulation_assembly_ground_run.rs`, `simulation_ground_contact.rs` | Assembly/world collision owners separate from board construction and solver | Follow end-to-end filtering, contact ownership and scheduling; validate relevant S3 dispatch evidence first |

For later rendering, `apps/skate2-pc/src/render_material_census.rs`,
`render_irradiance.rs`, `render_shadows.rs`, `render_postfx.rs` and the
core rendering folder are useful navigation points. They were located, not
audited in this review. Renderer work is not the immediate physics milestone.

For later online work, use `crates/skate2-net`, `apps/skate2-server` and
`docs/online/implementation.md` as examples of a PC design. Keep replacement
netcode separate from claims about retail Xbox behavior.

## Transfer method

1. Select the existing S3 task and corresponding S2 source owner/evidence note.
2. Record S2 semantics, data origins, numeric dependencies and known omissions.
3. Find and bound the S3 equivalent using its image/symbol clues, `.pdata` and
   independent ReXGlue/IDA decoding. Never map VAs across games by a fixed offset.
4. Compare actual layouts, branch/order/tie behavior, attributes and callers.
   Preserve any S3 differences; retain the base-image uncertainty warning.
5. Port only the justified C++ slice. Add analytic checks and a read-only staged
   differential if helpful, naming the reference and arithmetic policy explicitly.
6. Validate the connected S3 path and record first mismatch, word-level results,
   exceptional values and unknowns. A passing S2 test is not a S3 Xbox trace.

No implementation was copied or changed as part of this review. If source is
reused later, retain applicable MIT attribution/notices and keep external game
data private. Current project state and next actions remain in root `HANDOFF.md`.

## Inspected snapshot fingerprints

SHA-256 of exact source bytes on 2026-10-25; these identify the local snapshot,
not console output or proof of behavior.

| File | SHA-256 |
| --- | --- |
| `Cargo.toml` | `ad69e07b16f8f44b1c957b270605d4d896404e06c5ef1c32261492c531a12ea1` |
| `README.md` | `f78e5a8bebf1cc05c4e66b2ab1b66df0af2d4c4829b8821e7deb2001114504be` |
| `docs/evidence/drive-normalization-source.md` | `fd56384869a130280f943ea4f921b512fb1e839f489ca5a721b4927fcaf1e781` |
| `crates/skate2-core/src/physics/board/body/skateboard_joints.rs` | `58ef6ee398da22f12f5f61a69b9e09e2df321941e358f235e1bec3c0ccf61454` |
| `crates/skate2-core/src/physics/board/body/skateboard_body_construction.rs` | `1a977c863f209b5c7755c565d3ee79291aa296998dff6bfab3a009f732cea018` |
| `crates/skate2-core/src/physics/solver/simulation_horus_pipeline.rs` | `ca5229c2e02cd1659f1db186655ea1f5f07c6a4207ff8990968c999546254538` |
| `crates/skate2-core/src/physics/solver/drives/simulation_drive_normalization.rs` | `ee014f8b53f02d8ef0ef4235db04b7a3fda38ae53f9096dec0a197358c0eef9f` |
