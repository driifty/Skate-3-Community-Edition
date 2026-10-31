# Free Play transition loading

2026-10-29. Host renderer performance work; no Xbox loading-time parity claim.

Free Play entry, exit and Resume Career use the same original black + spinning
wheel presentation. Preserve `MapTravelRequest` scene/leave/resume flags through
the next `run_viewer`: clearing them early loses both presentation and reuse.
Preview swaps retain the room frame, without a loading overlay.

## Work retained across transitions

- `PauseMenuHost::prepare_mode` closes current FE state and replaces the original
  crossbar model in place, preserving its address, facts and progression. Movies,
  decoded textures and existing GPU UI atlas remain valid. Reuse is allowed when
  the target's mission-entry resources are already present; otherwise rebuild.
  Career/FreePlay still use their original separate table entries and routes.
- Vulkan keeps compatible active pipelines plus at most eight inactive layout /
  four-pipeline sets. Keys are the image/cube descriptor capacities on the same
  renderer/device. Incompatible layouts compile normally; eviction and final
  destruction destroy pipelines and layouts. Small-scene capacity remains 128.
- The viewer keeps one decoded original district package and one immutable
  district collision world. Canonical path, file modification time and file size
  invalidate these CPU caches; collision also keys include-surfaceless. CAS does
  not evict the district. Decoded data is copied before lighting/upload mutations;
  physical body state is never cached/restored by these caches.
- Vulkan retains inactive original 2D texture images with their mip chains.
  Candidate lookup uses name/dimensions; reuse additionally requires exact full
  RGBA byte equality. Changed character inputs therefore cannot reuse another
  character's image merely because `Retail_Arm` or another slot name matches.
  UI, cube and custom-target textures are excluded. Cache hits skip allocation,
  staging and mip generation, retaining shader-read layout. Device idle precedes
  resource retirement/reuse; descriptors are rebuilt for current materials.
  Inactive GPU images are bounded to the smaller of 1.5 GiB and one quarter of the
  largest device-local memory heap. Eviction and renderer destruction free images.
  Source pixels are retained for comparison, so this trades additional CPU/GPU
  memory for lower transition time; the decoded-package cache also holds a district.

The picker-only graph cache retains stock animation/rig data, never an actively
ticking gameplay instance. This saved stock imports but was not the cause of the
reproduced 14-second pipeline compilation stall.

## Measurements and verification

`FREEPLAY_LOAD transition_to_present_ms` measures request through previous-viewer
teardown, new load and first displayed destination frame. `ready_ms` excludes
previous teardown. GPU phase and CPU-stage logs identify work inside the load.
Do not equate a warm run with cold startup or hardware parity.

Before texture reuse, a full automated route measured 6.43 s entering Free Play;
after frontend/collision reuse, 4.62 s entry and 5.57 s Resume Career. The decoded
package cache reduced that to 3.99/4.57 s. Exact-pixel GPU texture reuse measured
1.16 s Career-to-picker, 3.28 s picker-to-FreePlay, 3.11 s Resume Career. Both
district reloads reused 2,134/2,134 textures. These are individual local runs with
normal variability, not controlled statistical benchmarks. First layout/shader
compilation and first district load can still be longer.

Private logs: `freeplay-roundtrip-cache`, `freeplay-roundtrip-verified`,
`freeplay-decoded-cache`, `freeplay-texture-cache` under private/finger-research.
The final route exercised the actual original menu actions through Career ->
picker -> Go Skate -> FreePlay -> ResumeCareer, clean exits and zero validation.
`freeskate_options_authored_ui` tests reused Career resources switching to
FreePlay tables and native picker/settings routes. `rendering_scene` remains the
geometry/skin regression suite. See HANDOFF for final build/capture status.

Existing `SKATE3_SCENE_INPUT` automation now accepts mode-qualified commands such
as `career/30:pause`, `freeplay/65:down`, `picker/80:select`. Bare `80:select` stays
picker-only. Commands are consumed once per process, so round trips do not repeat
old inputs. Normal input routes are unaffected when this environment is unset.

## Remaining work

District GPU geometry/material buffers and some lighting/animation setup still
reload; collision geometry extraction and package working copies remain. No live
asynchronous room/world ownership swap is implemented. Further latency reduction
should target measured stages and preserve original material/pose correctness.
No generated proprietary artifacts or captures should be committed/uploaded.

Final warm Industrial measurements (hidden, same route): entry3.048s; Resume Career2.976s versus4.555s before cache-progress scheduling. Texture phase271.9ms versus1796.7ms, still reusing all1695 textures. Clean shutdown/zero validation and final focused3/3 PASS. Single-run comparison; hardware, warm caches and hidden presentation cadence affect results. Private final log/capture: freeplay-industrial-cache-progress. Further reductions require avoiding remaining world/geometry reconstruction, not simply shortening a spinner timer.


2026-10-30: descriptor capacity stability extended from CAS to districts: next
power of two, minimum128, only within device sampled-image limits; actual material
indices still validate against actual source slots and spare descriptors remain
white. Hidden Industrial player ->Cuz ->Career run freeplay-district-layout.log:
capacity2048 pipelines reused for both gameplay arrivals; entry2.640s, return2.608s,
clean shutdown/zero validation. First compilation of the new capacity at startup
still cost13.565s. Separate cold University/Seb run took22.64s including14.506s
pipeline compilation, so cold-load latency is explicitly NOT solved by these warm
reuse results. Existing disk pipeline cache and retained live handles remain;
no spinner timer was shortened before assets/poses are ready.


## Shader-specific disk persistence (2026-10-30)

The old shared private/vulkan-pipeline.cache was near its64MiB cap and silently stopped saving. Renderer now keys map caches by actual vertex/fragment SPIR-V FNV64 hashes plus vendor/device/driver, validates Vulkan UUID/header and envelope checksum, permits up to512MiB and writes atomically through a PID-specific temporary path. Old cache remains untouched. Two hidden finite Industrial fresh processes saved then loaded2,523,972 bytes; measured pipeline setup204.861ms then33.8407ms (pipeline-disk-cache-1/2.log). Driver cache was already warm: this is restart-persistence evidence, not proof of machine-cold retail loading parity.
