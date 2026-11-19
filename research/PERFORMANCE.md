# Performance (branch `optimize`, 2026-11-19)

User (2026-11-19): "optimize the fuck out the game ... multithreading / throw anything at it to make it run better without
effecting functionality"; "aim for idle of around 1000fps ... 1440p at 1k fps"; "do all your work in downtown as thats the hardest
area to run". All work here is HOST (port machinery); no TU3 rule changes.

## 1. Rules for every change

- The 60 Hz simulation stays bit-identical: physics / skater, animation graphs, DMOs, living world, scoring, online lockstep.
  `/fp:strict` on `skate3_core` (PUBLIC, so the viewer and renderer compile with it too) is untouched; no FMA contraction, no
  `/fp:fast`, no reordered reductions. SIMD only where each lane runs the scalar code's operations in the same order.
- Rendering identical: the uploaded data byte-identical (checked), or the fixed-camera pixel diff.
- Parallel work: fixed partitions, fixed merge order.

## 2. Machine and method

- i7-14700K (20 cores: 8 P + 12 E, 28 threads), RTX 4070 Ti SUPER (driver 32.0.16.1047), 64 GB. The user games / streams on the
  same PC and runs RTSS (its hooks show in the profiles): timings are noisy, so runs are interleaved A / B pairs.
- Scene: DownTown, `--living-world` (98 actor instances: pedestrians, cars, AI skaters), standing still at the spawn, 2560x1440,
  uncapped (`SKATE3_HIDDEN_UNCAPPED=1 --max-frame-rate 0`, IMMEDIATE present), hidden + muted, `SKATE3_FRAME_PROFILE=1
  SKATE3_GPU_TIMING=1 SKATE3_RENDER_STATS=1 SKATE3_SWAPCHAIN_IMAGES=8`, 4000 frames, FPS lines after a warm-up.
- Profiler: `tools/perf_sampler/perf_sampler.cpp` (target `skate3_perf_sampler`, not built by default). It suspends the game's
  threads ~1000 times a second, walks their stacks with DbgHelp and writes per-thread exclusive / inclusive function tables and
  collapsed stacks. Names need a PDB: configure the measuring build with `CMAKE_CXX_FLAGS_RELEASE="/O2 /Ob2 /DNDEBUG /Zi"` and
  `CMAKE_EXE_LINKER_FLAGS_RELEASE="/DEBUG /OPT:REF /OPT:ICF /INCREMENTAL:NO"` (same code, plus symbols). System DLLs have no
  PDB: `_NLG_Return2` in vcruntime140 is really memcpy / memset, `vkGetInstanceProcAddr` the NVIDIA driver.
- Equivalence check ("golden run"): DownTown, `--living-world --lw-ai-cast darren_navarette,terry_kennedy,colin_mckay,
  benny_fairfax,dennis_busenitz` (the AI cast is otherwise random per run), a `--script-input ... --script-live` ride (launch,
  ollie, kickflip, 360 flip, steer, heelflip, get off, walk three ways, get back on, ollie; 1300 ticks, one tick per frame) with
  `--pos-trace 1 --parts-trace --offboard-trace --anim-trace` and `SKATE3_SKIN_HASH=1` (new diagnostic: a hash of every skinned
  board / character / living-world actor vertex, logged when it changes). Every line kind must match the unmodified game's run
  in order; load timings, `DMO_FADE` camera distances (the camera follows real frame time) and memory lines are masked. Two runs
  of the unmodified game match each other this way. `--script-input` without `--script-live` runs the script headless during
  loading, so it does not test the frame loop.
- `SKATE3_VERIFY_BOARD_UPLOAD=1` (new diagnostic): compares the renderer's dynamic vertex buffer with the host's stream after every
  upload and the shadow fit's highest vertex with the old full scan; logs `BOARD_UPLOAD_MISMATCH` / `CHARACTER_TOP_MISMATCH`.

## 3. Baseline (main 0da3dce)

DownTown idle, 2560x1440: **~150-165 fps (6.0-6.4 ms a frame)**. GPU 1.5-1.7 ms; the CPU main thread is the limit.

| main-thread section (ms per frame) | baseline |
|---|---|
| frame | 6.0-6.4 |
| sim ticks (amortised; ~3.9 ms per tick, 60 a second) | 1.7-1.8 |
| render (`DebugViewer::frame`) | 3.8-4.0 |
| of it: renderer draw (cull 0.4, record 1.2-1.4) | 1.3-1.5 |
| of it: living-world actor skinning (when posed) | 1.4-1.5 |

Main-thread samples (10 s): physics tick (`DeckLab::tick`, the TU3 solver passes) 26 %; `apply_retail_shadows` 16 % (a max over
all 224k streamed vertices every frame); memcpy of the whole 12.5 MB board / character / actor vertex stream into the frame's
host-visible buffer 11 %; CPU skinning (player + actors) 18 %; `cull_clusters` 8 %; living-world update 5 %; HUD movies 3 %.

## 4. Changes

### 4.1 Vertex stream: skin in place, upload only what changed (renderer / viewer)

- `skin_rigid_vertices_into` / `skin_character_vertices_into` (visual_map.cpp) write into the stream (no per-frame vectors); the
  4x4 transform runs the four matrix rows in SSE lanes, each lane the scalar `transform`'s `((m0*x + m4*y) + m8*z) + m12*w`, and
  the weighted sums the same `p += w * t` per component: bit-identical. The hand search runs only with the HOST hand curl on.
- The viewer skins the board, the character and the changed actors straight into `posed_board` and lists the written ranges
  (`FrameParams::board_vertex_changes`). The renderer notes every draw call's changes into every frame slot and fills a slot with
  the ranges written since it was last filled (merged); a slot with unknown history (first use, resize, buffer re-created, a frame
  without the list) is filled whole. A held presentation keeps the list for the next draw.
- `apply_retail_shadows`' highest vertex: the player's range, then each actor slice's maximum kept from its last skinning (hidden
  slices -1e4), folded in stream order: the same value as the old pass over the whole stream (max with first-wins ties).
- Checks: golden run identical (sim lines + 1300 SKIN_HASH lines), `SKATE3_VERIFY_BOARD_UPLOAD=1`: 0 mismatches.
- Result (two interleaved pairs, ms per frame): frame 6.09 / 5.99 -> 2.36 / 2.43; render 3.83 / 3.77 -> 1.43 / 1.47; actor
  skinning 1.36 -> 0.53; **fps 164.5 / 166.9 -> 425.0 / 412.4**. GPU 1.4-1.5 ms (unchanged work).
