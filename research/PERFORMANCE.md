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

### 4.2 Solver passes: the reference VMX lane operations inline (src/joint_solver.cpp, src/contact_solver.cpp)

- The reference backend reached every VMX lane through a function pointer, then the CRT's fmaf (which already uses the FMA3
  instruction: 0.56 ns a call against 0.43 inline; identical bits over 125M cases incl. NaN / inf / denormal operands).
- `SimdOp` (joint and drive passes) runs each vector op's four lanes with SSE + FMA3 doing the reference's own steps (denormal
  flush of operands and result, `-fma(a, b, -c)` for nmsub, `minps` / `maxps` = `(a < b) ? a : b` on flushed words); `FastOps`
  (contact pass) calls the same lane ops inline. A NaN operand takes the backend's functions (NaN payload rules depend on the
  instruction form). Used only when the backend is `reference_*_candidate()` and the CPU has FMA3 + OS YMM state
  (`vmx_reference_fast.cpp`); `SKATE3_SOLVER_FAST=0` / `set_reference_fast_path(false)` for A / B.
- Checks: `skate3_joint_tests` fast_path_identical (18000 random joint / drive / contact passes, 7.2M words); golden run identical.
- Result: physics tick ~3.9 -> ~3.4 ms; fps ~425 -> ~450. The passes stay ~26 % of the main thread (50 Gauss-Seidel iterations
  over every row: inherently sequential).

### 4.3 Culling, player skinning, vertex memory (renderer / viewer)

- `cull_clusters`: 8 fixed contiguous chunks of model groups on the pool, joined in chunk order with keep()'s range rule
  (`SKATE3_VERIFY_CULL=1` compares with one pass, `SKATE3_CULL_THREADS=1` for A / B). cull 0.35 -> 0.15 ms, record 0.59 -> 0.38.
- The player's board and character skin in fixed vertex chunks (`skin_*_vertices_range`); `lround_exact` replaces the CRT
  `lroundf` in the tangent quantisation (x - trunc(x) is exact below 2^22). Skinning 0.52 -> 0.22 ms a frame.
- The dynamic stream sits in DEVICE_LOCAL | HOST_VISIBLE memory when the device has it (`SKATE3_DEVICE_MAPPED=0` = host memory):
  GPU 1.54 -> ~1.46 ms.
- `SKATE3_GPU_PASSES=1`: GPU milliseconds between draw()'s checkpoints. DownTown 2560x1440, 4x MSAA: world opaque 0.91-0.99 ms of
  ~1.45 (pixel-bound: 0.26 ms at 1280x720), shadow cascades + world shadow ~0.2, characters 0.12, post + UI 0.07, present 0.02.
- Result: fps ~450 -> ~495; the frame now waits ~0.5 ms on the GPU fence (OBS capture + Wallpaper Engine share the GPU here).

### 4.4 Load: collision tree, off-board worlds, db.big, TU3 image (DownTown launch -> first frame)

| step | before | after |
|---|---|---|
| collision tree (1545252 triangles) | 1.27 s, one thread | 0.19 s |
| BoardWorld + TrajectoryWorld margin pass | ~1.3 s on the main thread before the first frame | on workers during setup |
| db.big parsed by every loader | ~0.25 s each, many times | once per process, shared |
| TU3 image AES-128 CBC + byte-wise file reads | ~0.4 s before the loading screen | AES-NI, 64 KB reads |
| **launch -> first frame (warm)** | **9.0-9.1 s** (14.4 s cold in the very first baseline) | **6.7 s** |

- Collision tree: each subtree's node count follows from its triangle count, so subtrees build in parallel into their pre-order
  slots, each node running build()'s steps on its own range (nth_element over (centroid, index) with the same total order).
  `SKATE3_COLLISION_BUILD=serial`, `SKATE3_VERIFY_COLLISION_TREE=1` / `static_tree_matches_serial_build()`: DownTown identical
  node for node; collision_contracts checks a 300k-triangle world with tied centroids.
- Off-board worlds: started right after `viewer.collision()` exists; `DebugViewer::hold_collision_changes` makes collision
  changes wait for them, and their sites take them only while `CollisionWorld::generation()` is unchanged (else built in place).
- `assets::shared_attrib_database(path)`: keyed by path, size and write time, parsed by the first caller; AttribDatabase's const
  members keep no caches. The read-only loaders use it (memory unchanged: the audio engines used to keep their own copies).
- `Aes128Decrypt::cbc` uses AES-NI when available (`cbc_portable` = the table code, the fallback and the test reference);
  `skate3::io::read_rest` replaces character-by-character whole-file copies.
- Checks: golden run identical after each; ctest 212 / 212 at 490c8ba (one earlier -j 8 run had `cas_animation_playback`
  fail once: it rewrites one temp file four times; passes alone, in 10 parallel repeats and on main: a pre-existing flake).

## 5. Where the time is now (DownTown idle, 2560x1440, ~495 fps)

- GPU ~1.45 ms (world opaque pass ~0.95): the limit. Making the world pass cheaper without changing a pixel is hard: it is one
  uber-shader holding all 73k lines of translated TU3 world programs (docs/rendering/WORLD_MATERIALS.md "Map shader variants");
  a depth pre-pass or front-to-back order would change which of two exactly equal depths wins (coplanar overlaps), and per-program
  pipelines can change the driver's FMA contraction (last-bit colour changes). Not done.
- Main thread ~2.0 ms: physics tick ~3.4 ms every 16.7 ms (~0.4 ms a frame at this rate, a 3.4 ms longer frame once a tick),
  renderer draw ~0.4 (recording 0.38 incl. cull), skinning 0.22, living world / AI graphs ~0.2, HUD movies ~0.07.
