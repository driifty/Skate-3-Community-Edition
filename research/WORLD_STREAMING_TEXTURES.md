# World streaming and texture GPU memory (running log)

Skate 3 Xbox 360 TU3. Branch `world-streaming` (worktree `..\skate3-world-streaming`, build `.TESTING BUILDS\builds\world-streaming`,
launcher `.TESTING BUILDS\world-streaming.bat`). Labels: RECOVERED (read in TU3 code or data), INFERRED, PROVISIONAL, HOST (port
policy). Base-XEX/TU3 identity warning unchanged (PROJECT_MEMORY.md). IDA work on the copy
`research/private/tu3/symbols/sk83_tu3-stream.i64` (scripts `stream_dump.py`, dumps in `stream/s1..s3`). The detailed decompile
report from 2026-11-10 is in the side-session notes folder (`world-streaming-tu3.md`); the essentials are copied below.

The sibling session `cull-lod` does frustum culling and LOD selection on the draw side; this log covers texture memory and streaming
(loading / upload). Section 6 lists what the draw side needs from here (the proxy world).

## 1. Status (2026-11-10)

Done:
- World textures come from the game's own world streams (`content/worldDIST_<map>.big`), not from the converted `.skate`: the stored
  format (DXT1/3/5, DXN, 565, 8888, 8) with every stored mip, as Vulkan BC1/2/3/5, R5G6B5, B8G8R8A8, R8 images. The `.skate`'s RGBA
  for those textures is no longer inflated at load.
- TU3's texture stream: every district texture's Pres copy is resident; the Tex stream's high-resolution copies stream in for the 4
  nearest 100 m Tex cells around the focus (the skater), decoded on a background thread, uploaded inside the next frames' command
  buffers (8 MB per frame budget) and swapped per frame-in-flight descriptor set.
- Teleports (the focus jumps over 100 m in a frame) and the first frame do TU3's blocking focus load.

Not done / next: section 7.

## 2. TU3 data (RECOVERED from the University / DownTown archives)

### 2.1 Streams and cells
`data/content/world/stream/DIST_<D>/` in `worldDIST_<D>.big` holds three streams, each `<D>_<S>.xmm/.xsm/.xss/.xst` plus
`c<S>_<x>_<z>_high.xsf` cells (+ `c<S>_Global.xsf` for Pres and Sim):

| stream | type id | role | University cells | grid |
|---|---|---|---|---|
| Pres | 0 | render: models + their textures | 231 + Global (6.6 MB) | 100 m squares, centres 50 + 100k |
| Sim | 1 | collision / simulation | 230 + Global (0.1 MB) | as Pres |
| Tex | 2 | high-resolution textures | 172 | 100 m squares, centres 100k |

Each cell file (SFIL) carries its own copy of every asset it needs (University Pres: 7,736 slots, 2,665 unique assets; Tex: 6,427
slots, 689 unique; 0 conflicting copies), so a cell load is one contiguous read.

### 2.2 Stream map files (RECOVERED layouts, big-endian; `parse_stream_collections`, rx2_world.cpp)
- `.xmm` 24 B: `MMAP`, 3, 0, stream hash, 0, 0.
- `.xsm` (`CMAP` v3): 32-byte header (count at +16), 104-byte entries `{id u64, parent u64, 128, memory size u32, asset count u32,
  name[64]}` (Global first).
- `.xss` (`CSPA` v3): 24-byte header (count at +16), 80-byte entries `{id u64, flag u8 (+7), cell AABB min vec4, max vec4, content
  AABB min vec4, max vec4}`. The cell AABB is the 100 m square; y is degenerate (217.87 in University).

### 2.3 Textures: Pres twins and Tex copies
- Every one of University's 689 Tex textures has a Pres texture of the same name (`0x<16 hex>.Texture`) at 1/4 or 1/8 the width,
  often 565 where the Tex copy is DXT1 (e.g. 32x32 565 vs 256x256 DXT1), with its own mip chain. Width ratio / mip counts
  (Pres levels, Tex levels): (8, 6, 9) 240, (4, 6, 8) 211, (8, 5, 8) 153, (8, 4, 7) 56, (8, 7, 10) 22, (2, 7, 8) 6, (4, 8, 10) 1.
- The converter (`prepare_hawaiian_dream.py`) keeps the larger copy of each name, so the `.skate` holds the Tex copy for those 689.
- Pres: 2,046 textures (1,321 DXT1, 573 565, 140 8888, 12 DXT5), 1,272 with no mips (lightmaps and the like: TU3 samples level 0
  only; the old path generated box mips for all of them). Tex: 689 (540 DXT1, 127 DXT5, 14 565, 8 8888), 7-10 levels each.
  All tiled, all power-of-two, mip_min 0. 11 cube maps (6 Pres, 5 Tex).

### 2.4 Xenos texture layout (`xenos_texture.cpp`; RECOVERED by data where stated)
- Base level at the BaseResource start, slices aligned to 4 KiB, pitch = the fetch pitch aligned to 32 blocks, rows aligned to 32.
- Mips at fetch w5 >> 12 pages from the BaseResource start (RECOVERED: equals the base slices' size for every stored texture), each
  level padded to `next_pow2(base) >> level` and 32 x 32 blocks, slices aligned to 4 KiB, faces consecutive per level.
- Packed tail (`packed_mips`, fetch w5 bit 11): from the first level whose shorter side is <= 16 texels, all levels share one region
  padded to that level's pow2 size and at least 32 x 32 blocks (RECOVERED: a fixed 32 x 32 tile undercounts the non-square 8888
  textures, e.g. 16x64 = 8 KiB); positions as Xenia's GetPackedMipOffset.
- Fetch swizzles (fetch w3 bits 1-12, RECOVERED, all 2,735 University textures): 565 `0xA0A` (R <- bits 11-15, B <- bits 0-4,
  A = 1) = Vulkan R5G6B5_UNORM_PACK16; 8888 `0x60A` (R <- byte 2, B <- byte 0) = B8G8R8A8_UNORM; DXT1 / DXT5 `0x688` (identity) =
  BC1_RGBA / BC3. So the chosen formats sample exactly what Xenos returns; no view swizzle is needed (k_8 is replicated as the
  converter did; none in the world streams).
- Checks (`skate3_xenos_textures`, University): all 2,735 layouts equal their BaseResource sizes; level 0, rows flipped like
  map_writer, decoded with the reference decoder is byte-identical to `University.skate` for 2,045 / 2,046 textures (the other,
  `0x2c70170a00060009` 16x16 Pres, differs in 138 bytes: not investigated); all 2,072 uncompressed tail levels of 16+ texels match
  the 2x2 reduction of the level above best at the computed position; 263 of 363 levels whose mean error exceeds 12 correlate >= 0.9
  with that reduction (an authoring filter other than a box), the rest are 1x1 / 2x2 levels.

## 3. TU3 code: how the world streams (RECOVERED unless marked)

- `cGameAssetManager` (Update 82477A68) owns a `cAssetStreamSystem` with one `tStreamFocus` per stream type (sub_824783E8 adds Pres,
  Sim, Tex at the same point). Stream type names: off_82FDF400 -> "Pres", "Sim", "Tex".
- Focus: every frame the local player's controllers call `cGameAssetManager::MoveStreamFocus` 824787E8 with mask 255 (all three):
  `Pres_LocalPlayerStreamerController::UpdateStreamer` 8272AA88 (the local player's presentation entity),
  `Sim_LocalPlayerStreamerController::UpdateStreamer` 8272AB80 (the skater actor). Scene-controlled streaming (ICE / replay,
  `User_ICESceneManager::StreamerControlConnect` 82674560, sub_8272AC10) uses the camera instead.
- `cAssetStreamSystem::MoveStreamFocus` 8247C100 marks the focus dirty on any change (no distance threshold).
- Cell of a point (sub_8247D9B0): S = the cell width from the .xss, O = S/2 - |first min x| % S (cStreamFile::Update 8247CE58);
  `idx = floor((p - (O - S/2)) / S)`, name coordinate `idx * S + O`, name `c%s_%d_%d_high`.
- Neighbour lists, built once per stream (sub_8247CB80): every cell whose AABB (the octree box = the record's first box, the cell
  AABB, sub_8247C888) overlaps the cell centre (record +80) +- (R - 5) m in x / z (+-8000 in y), R = {200, 100, 100} for
  {Pres, Sim, Tex} (image 0x8225185C, read from tu3-mapped.bin). University: Pres 5x5, Sim 3x3, Tex 3x3 for interior cells.
- `cAssetStreamSystem::FindCollections` 8247B3A0: the focus cell's list sorted by distance (sub_82476240 on the float at +12;
  INFERRED: squared XZ focus-to-centre), cut to the nearest 4 for Tex. So the Tex set is the 2 x 2 block of Tex cells around the
  focus (200 x 200 m), changing when the focus crosses a Tex cell's centre line.
- Diff (sub_8247DCF0): ids new to the list -> `AddLoadRequest(distance, streamOrder)` 8247AA88, ids dropped -> `AddUnloadRequest`
  8247AC48; each cancels a pending opposite request. `streamOrder = z / 10 + 10000 x` (record +96, sub_8247C888).
- `UpdateAssetStreamManager` 82479C30: one request per call, only when nothing is in flight; in gameplay unloads first (Pres, Sim,
  Tex; front of the stream-ordered vector) then loads Sim, Pres, Tex, nearest first (`LoadBestCollection` 824798C8).
- Teleport / world load: `StateLoading::DoTeleport` 82706F50 -> the blocking pump sub_828A3708 (MoveStreamFocus, then
  UpdateAssetStreamManager + sub_8247A4B8 with SleepEx(1) until `IsStreamFocusLoaded` 82478970 -> sub_8247C230: every non-Tex
  wanted cell loaded, for Tex at least one).
- Resident: the `_Global` collections (not in any neighbour list). The proxy stream (`content/proxy<District>_100_Proxy.big`,
  `cProxyWorldManager` sub_8247E3D8, tick sub_8247E520): a Pres-only low-detail stream on the same 50-grid, loaded whole (INFERRED:
  resident for the district, the world seen beyond the 5 x 5 Pres cells).
- Collision streams at 3 x 3 (100..150 m reach) while visuals stream at 5 x 5 (200..250 m).
- Memory gate (sub_8247A4B8): when the "StreamerGFX" heap has under 0xA00000 bytes free it re-evaluates every Pres focus
  (meaning INFERRED).
- Open (PROVISIONAL): the buffer[180] scheduling mode's trigger; `sub_82864C40(largeLoadRadius)` (which teleports show a loading
  screen); where `_Global` and the proxy load.

## 4. The port (what is implemented)

Code:
- `assets/xenos_texture.{hpp,cpp}`: `extract_xenos_texture` (untile, byte swap, all stored levels and faces), `flip_texture_rows`
  (block-exact BC row flip), `decode_texture_level` (CPU fallback / tests), `xenos_texture_layout`.
- `assets/rx2_world.{hpp,cpp}`: `WorldArchive::index_slots` (slot headers only, range reads), `read_asset` (one copy, optionally the
  CPU section only), `read_cell`, `read_stream_file`, `parse_stream_collections`; `BigArchive::read_range`.
- `assets/world_texture_stream.{hpp,cpp}`: `WorldTextureStream` (index + names from the CPU sections; the resident Pres copies decode
  on 4 threads in the background; the Tex cells and TU3's selection; one background loader thread, one request per poll, unloads
  first, nearest load first; `load_focus_blocking`).
- `renderer/vk_renderer.cpp`: originals uploaded as their own format with their own levels (no blits); `stream_map_texture` /
  `flush_streamed_textures`; streamed images sub-allocated from 64 MB device-local blocks; one map descriptor set per frame in
  flight, written after that frame's fence; `textureCompressionBC` enabled when supported (else CPU decode to RGBA8, same mips).
- `viewer/debug_viewer.cpp`: opens the district's stream before the package (base districts: `content/worldDIST_<stem>.big` beside
  `--game-data`), skips those textures' RGBA, waits for the resident copies, blocking focus load after the upload, per-frame poll
  with the focus at the skater body (`set_stream_focus` overrides), teleport = a jump over 100 m in a frame.
- `tools/deck_viewer/main.cpp`: `--no-world-textures`, `--no-texture-streaming`, `--stream-path X,Z:X,Z:...` (+ `--stream-speed`,
  `--stream-height`; HOST test: the camera and the focus fly a polyline), the fixed / debug camera as the focus.
- `SKATE3_FRAME_TIMES=<csv>`: per presented frame: frame interval, bytes uploaded by the stream, streamed MB, loaded Tex cells.

HOST decisions (labelled):
- Collision (Sim) stays fully resident: the physics world is built once from the package's RWCM; TU3 streams Sim at 3 x 3 cells.
  Streaming it would save little (Sim totals 27 MB for University) and risks the "correct everywhere the skater can reach" rule.
- Geometry stays resident: dropping far Pres cells without TU3's proxy world would empty the horizon; the proxy is LOD work (6).
- Resident textures = every district texture's Pres copy (TU3 keeps a cell's Pres textures with its 5 x 5 Pres cells; the port
  keeps all 62 MB because the geometry is all resident).
- Upload budget 8 MB per frame; teleport threshold one cell (100 m) per frame.

## 5. Measurements

Machine: RTX 4070 Ti SUPER, hidden runs at 1600x900, 4x MSAA, other sessions' viewers often running at the same time (hidden runs
presented at ~15-30 fps). "before" = the branch's first build (main 1363d6b), "after" = this branch. Scratch logs:
the session scratchpad `runs/`.

### 5.1 Texture GPU memory and load time

| | University before | University after | DownTown before | DownTown after |
|---|---|---|---|---|
| `texture_gpu_mb` (VISUAL_MAP, all map + character textures) | 1160 | 242 | 1400 | 257 |
| of which district textures (resident Pres copies + mips) | ~980 (RGBA + box mips) | 62 (+ 8 streamed) | | 82 (+ 14 streamed) |
| GPU texture upload phase | 1997 ms | 451 ms | 2362 ms | 530 ms |
| map pipelines | 478 ms | 206-544 ms | | |
| `load_ms` (viewer load, warm file cache, no validation) | 6049 | 3835 | 7481 | 4502 (cached index; 8469 on the first cold open, 5.4) |
| first focus (4 Tex cells) blocking load | - | 98-111 ms (79 textures, 8 MB) | - | 179 ms (240 textures, 14 MB) |

The remaining ~178 MB in University's 242 are the board / character / living-world bundle textures (452 textures, RGBA + box mips;
not converted yet, section 7). With `--validation` the map pipelines take ~1.8 s (the layer re-validates the large map shaders) in
both builds: time only without it.

### 5.2 Pixel diffs at fixed cameras (University, `--fixed-camera`, 240 frames; the focus is the camera)

Noise floor: the same build twice at spot A: identical (0 differing pixels). Columns: mean absolute difference (0..255, RGB), pixels
differing by more than 8 / 32 in any channel, PSNR.

| spot | before vs after (streaming) | before vs after with Pres copies only (`--no-texture-streaming`) |
|---|---|---|
| A ground level at the spawn, (285,77,-425) -> (260,73,-405) | 2.23, 7.85% / 0.86%, 32.7 dB | 2.79, 10.95% / 1.45%, 31.1 dB |
| B elevated distance view, (294,160,-432) -> (150,80,-650) | 3.99, 13.45% / 2.30%, 27.6 dB | |
| C hillside 700 m from the spawn, (-380,234,-868) -> (-430,224,-912) | 1.54, 2.97% / 0.62%, 31.3 dB | 2.72, 9.24% / 1.04%, 28.1 dB |

Where they differ: alpha-tested foliage (now the game's own alpha mips instead of box-filtered ones), glass reflections (the
environment cube maps now sample their original mips), and fine grain on surfaces seen at an angle (original mips are sharper than
box mips). Level 0 itself is the same data (byte-identical before GPU decode, 2.4); BC decoding on the GPU differs from the converter's
truncating CPU decode by a level or two. Streaming brings the near textures back to the full-resolution copies: spot A without the
stream (Pres copies only) is visibly blurrier and further from the before image.

### 5.3 Riding (HOST test `--stream-path`, the camera and the focus fly a polyline at 30 m/s, 1/60 s per presented frame)

University `294,-432:400,-200:400,300:100,300:0,-150` (1.55 km, 3,150 frames), DownTown `-254,32:300,32:300,600:-300,600`
(1.7 km, 3,450 frames, 60 m above the spawn). `SKATE3_FRAME_TIMES` CSVs; frame interval statistics after the first 5 frames; a spike =
over twice the median and the median + 20 ms. The hidden runs presented at ~30 fps (34 ms) with other viewers on the GPU.

| run | median / p95 / p99 / max frame (ms) | spikes | stream main-thread ms (mean / max) | upload frames, max per frame, total | texture GPU MB over the run |
|---|---|---|---|---|---|
| University, streaming | 33.8 / 34.9 / 37.4 / 60.7 | 0 | 0.009 / 0.67 | 37, 7.8 MB, 67 MB | 245 .. 263 |
| University, Pres copies only | 33.7 / 34.4 / 34.9 / 61.6 | 0 | 0 / 0.02 | 0 | 241 |
| University, old RGBA path | 33.7 / 34.3 / 34.8 / 52.8 | 0 | - | 0 | 1147 |
| DownTown, streaming | 33.6 / 34.5 / 35.1 / 50.8 | 0 | 0.007 / 0.24 | 48, 6.8 MB, 113 MB | 262 .. 278 |
| DownTown, old RGBA path | 33.7 / 34.7 / 35.4 / 53.2 | 0 | - | 0 | 1394 |

University: frames that record an upload average 34.3 ms against 33.9 ms for the rest (worst 36.8 ms, under the run's own p99);
71 cell changes, background cell loads median 37 ms, max 98 ms (off the main thread). DownTown: 97 cell changes.

Validation (`--validation`, 900 frames riding the same paths with streaming): 0 validation messages on University (19 stream
changes) and DownTown (18). ctest 163 / 163 (162 + `xenos_textures`).

### 5.4 Load with the stream index cache (DownTown)

Cold first open: index 3,550 ms (13,700 slot headers scattered over the 843 MB archive). Warm file cache: 150 ms. From
`private/world-streaming/DIST_DownTown.s3wsi`: 61 ms (names 0.9 ms). `load_ms` 4,502 (before: 7,481).

### 5.5 Teleport

Go To Marker 800 m south (`--marker-preset 400.2,6.6,363.0,0 --marker-test 999999,300`): Actor::Teleport, the focus jumps, the
blocking focus load loads the 4 new Tex cells (+200 textures, -79) in 155 ms (TU3 shows its loading state here), then play continues.

Challenge Map travel University -> Downtown > Aletown (hidden, `--mission-entry-input 100:pause,130:select,170:tab_next,190:tab_next,
220:select,260:select,300:select --frames 700`): MISSION_MAP loading DIST_DownTown, the district reload opens DownTown's stream
(cached index 60 ms, 2,792 / 2,792 textures replaced, resident 82 MB), first focus at the map spawn (4 cells, 131 ms), then the
Aletown placement is a focus jump: blocking load of the Aletown cells (+278 / -240 textures) in 246 ms; exit 0; the same run with
`--validation`: 0 messages in all three viewers (University, the loading viewer, DownTown). Arrival screenshot in the scratchpad
`travel/d.png`. HOST inefficiency: the spawn-cell load is wasted when a location teleport follows (the host could pass the
destination as `stream_focus`).

Retire clock check (after the switch to counting submissions): a 900-frame `--validation` ride at 40 m/s with 26 stream changes:
0 messages.

## 6. For the draw side (cull-lod)

- TU3 shows full-detail geometry for the 5 x 5 Pres cells around the skater (200..250 m) and the district's proxy stream
  (`proxy<District>_100_Proxy.big`, 230 cells for University, 12 MB) as the low-detail world beyond (section 3).

## 7. Next

- DLC worlds: wired (the pack's world stream) but not run yet; parks / skate.Park pieces (park_models) still RGBA.
- Character / board / living-world textures (University: 452 textures, ~178 MB of the 242) still upload RGBA + blits: their
  originals are the CAS / board RX2s (createacharacter.big etc., decode_cas_texture) and the living-world bundles.
- Pres geometry streaming together with the proxy world (with cull-lod).
- Pass a location / teleport destination as the first stream focus (5.5).
- The one texture whose level 0 differs from the package (`0x2c70170a00060009`, 16x16 8888 Pres).
- Measure at an uncapped, unshared frame rate (the hidden runs here sat at ~30 fps with other viewers on the GPU).
