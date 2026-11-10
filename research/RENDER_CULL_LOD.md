# Draw-side culling and LOD (frustum culling, island detail cull, LOD selection)

Skate 3 Xbox 360 TU3 (`sk83_tu3.xex`; the base-XEX/TU3 identity/signature warning still applies). Running log of the draw-side half of
"LODs, frustum culling, streaming and texture GPU memory" (2026-11-10; the streaming / texture half is the world-stream-textures session).
Labels: RECOVERED (read in TU3 code or retail data), INFERRED, HOST (port-only), PROVISIONAL.

Evidence: IDA copy `research/private/tu3/symbols/sk83_tu3-cull-lod.i64` (copied from `sk83_tu3-pe-wshadow11.i64`), batch dumps
`research/private/tu3/symbols/cull-lod/r1..r3` (`dump.py` = pe-wshadow11's `wshadow.py`, `run.ps1`), VMX128 listings with correct register
numbers from `research/private/tu3/feature_dis.py` (`cull-lod/dofrustum.lst`; IDA's own VMX128 register names are wrong in this function).
Retail data: `private/mission-data/collections.jsonl` + `schema.json` (db.big), the world streams `content/worldDIST_<X>.big`.
Island data report: side-session note `render-cull-islands.md` (shared notes folder of session local_381e03af).

## 1. TU3: what is culled, where, with what

### 1.1 Call graph (RECOVERED)

| Address | Role |
| --- | --- |
| `826D7E20` | render tick: scene view vt+8, world-shadow view vt+8, CSM view vt+8 (research/SHADOWS.md 8) |
| `827FA630` | SceneRenderView pre-cull: `827F9FE0` builds the view's renderable-entity list and their world AABBs (entity +192 / +208 = local box +224 / +240 plus the translation +400, i.e. translated, not rotated), camera position (+0x5CC0, w = 1), then **one VectorizedCullingJob over the entity AABBs** (job info +20208: AABB list, area list 0, FrustumParams = view+8 frustum +0x180, output u16 per entity, count rounded up to 4) |
| `827FA7F0` (SceneRenderView vt+8) | `GetLODDistancesFromAttrib` 827E1AD8; per entity with a visible count: vt+48 (Optimesh `827920D0`: queue the island cull of this entity with `m_CullParams`), vt+16 (Update), append to the visible list, vt+28 (sort keys); invisible skinned entities (type & 0x22) still get vt+16; island cull jobs flushed |
| `82817138` `Sk8::VectorizedCullingJob` | expands up to 32 anti-frustums (5 planes each, SoA) and calls `DoFrustumCulling` |
| `82816A40` `DoFrustumCulling` | 4 boxes per iteration: plane test, anti-frustum test, area test (1.2); writes 0xFFFF / 0 per box |
| `82792300` `WorldPresEntityOptimesh::FillMtlSrtKeyListWithCulledKeys` | per mesh, compacts the visible island indices (u16 list per mesh, count at mesh context +58); a mesh with none adds no sort key |
| `82809600` `Frustum::ComputeFrustum` | 6 planes from the combined matrix (row vectors): col3+col0, col3-col0, col3-col1, col3+col1, col3+col2 (near), col3-col2 (far), each `NormalizePlane` 82809538 |
| `82809E00` `Frustum::UpdateCullParams` (from RenderMan::UpdateCamera 827FFBD0) | FrustumParams (Frustum +0x180, 0x14A0 bytes): anti-frustums (AntiFrustumManager::Select_Antifrustums 827FD548 / GetAntiFrustumPlanes 827FD730), +0x1400 view position, +0x1410 **view direction = column 2 of the camera matrix** (82809F04..24: vmrglw / vmrghw of rows 0..3 = (r0.z, r1.z, r2.z, r3.z)), +0x1420 the 6 planes, +0x1480 mViewH (Frustum m_H = (width / tan(fov / 2)) / 2, `CalculateH` 827E19B8), +0x1484 mExtraRadius (layout +0x54), +0x1488 mMinPixelSize (+0x2C), +0x148C anti-frustum count, +0x1490 mMinArea (+0x34), +0x1494 mMinDist (+0x30), +0x1498 mOptimalDist (+0x20), +0x149C mOptimalArea (+0x24) |
| `8280A028` | the world-shadow frustum's params: planes, mMinPixelSize = layout +0x28, mExtraRadius +0x54, **mViewH = 1489.92 (constant)**, no anti-frustums (the "1489.92 distance term" SHADOWS.md 8.2 mentions; it is not used by the island test) |
| `827FC0E0` / `827FC220` | CSM near / far cascade culls: the cascade frustum's FrustumParams copied, then the same VectorizedCullingJob over the shadow view's **entity** AABBs (no area list) |
| `827FC8E8` | CSM caster loop: per culled entity its vt+36 shadow mesh list, technique `shadow`, one draw per mesh |
| `827FCD28` / `82792148` | world-shadow view: entity AABBs, then the Optimesh island cull with `m_ShadowCullParams` (no area list) |

The frustum's attribs (`m_renderAttribs`, Frustum +0x1620) and the scene view's (+0x5CE8) are **rendering/renderview** (key
0x51416546B54F421D, bound in the ViewCamera 827E1A50, SceneRenderView 827FA190 and WorldShadowView 827FCA10 ctors; constant scan).

### 1.2 DoFrustumCulling 82816A40 (RECOVERED from the listing)

Per box (min, max): c = (min + max) 0.5, e = max - c.
1. **Planes**: visible when min over the 6 planes of `n.c + d + |n|.e` >= 0 (82816D20..82816E30). No guard band, no epsilon.
2. **Anti-frustums** (occluders; only when FrustumParams +0x148C != 0): culled when all 8 corners are behind all 5 planes of one
   anti-frustum ((corner - point).normal <= 0) (82816EC4..82817014). Data: `pegasus::tAntiFrustumData` assets (AntiFrustumManager::
   AddAntiFustums 827FD2B8, a KD tree of AntiFrustumQuads); **not ported** (section 4).
3. **Area** (only when the job has an area list, IslandCullingParams +4: the Optimesh scene cull; entity, CSM and world-shadow culls
   pass none) (82817048..828170D4): corner k = (near.n_k >= 0 ? min_k : max_k); d = max(near . corner, 1.0);
   A = area.x |dir.x| + area.y |dir.y| + area.z |dir.z|; **kept when d < mMinDist or A mOptimalDist / d^2 >= mMinArea** (reciprocal
   by vrefp + one Newton step).
The counter at the 5th argument counts boxes the anti-frustum / area steps removed (stats only).

**The area test is gated per group of 4 boxes** (82817034..82817044): `vcmpequw. v62, v99, 0` over the four boxes' area.w, then
`mfocrf` / `rlwinm r4, r11, 25, 31, 31` (CR6 bit 24 = all lanes equal) and `bne` past the test: when all four area.w are 0 the group
is not area-tested. Retail island area.w is 0 in every island of all 17 maps, and the group padding (the job count is the model's island
count rounded up to 4, ctor 82791CF8; padding lanes read the bytes after the model's area array) is 0 in every model checked
(University, DownTown, Industrial, MegaPark: 0 tested islands; tools/prepare_world_islands.py computes it per island). **So TU3 never
area-culls the static world: its island cull is the plane test (plus anti-frustums)** (RECOVERED code + data). The port keeps the test
behind the per-island flag (sidecar v3 bit 0), which is 0 everywhere.

renderview values (db.big, rendering class layout; RECOVERED): +0x20 0x0DFF1563C7D13EEC **900** (optimal dist), +0x24 0x99770F8437E24AF4
1.0 (optimal area), +0x28 0x13F1A2B84DC00ADB 0.0, +0x2C 0x415B92F871FC876E 0.0 (min pixel size), +0x30 0xD8A8025BE6C733D3 **120**
(min dist), +0x34 0xB406EA48DB1CEDF2 **0.2** (min area), +0x54 0xBA460160D66FC29E 4.9 (extra radius). So beyond 120 m an island stays
while its view-facing area >= 0.2 d^2 / 900 (3.2 m^2 at 120 m, 20 m^2 at 300 m, 55.6 m^2 at 500 m).

### 1.3 The world data it runs on (RECOVERED, data; render-cull-islands.md)

- Each type-4 asset of `DIST_<X>_Pres.xst` / `cPres_*.xsf` is one RW4 model = one WorldPresEntityOptimesh: tRModelData (TOC 0x00EB0001:
  +0x00 box, +0x24 mesh table, +0x32 u16 meshes, +0x36 u16 islands, +0x38 island boxes (32 B, w = half diagonal), +0x3C island areas
  (float4, w = 0; INFERRED per-axis projected silhouette areas: 72 % equal sum |n_k| A over the island's triangles, the rest smaller
  where projections overlap)); one tROptiMeshData per mesh (0x00EB0023: +0x38 islands, +0x44 draw params {4, 0, startIndex,
  indexCount}; the islands tile each index buffer in order).
- World vertices are in world space (identity entity matrix, WorldPresEntity ctor 82791B00).
- University 479 models / 8546 meshes / 13230 islands / 1,645,617 triangles (1 / 81 / 3897 triangles per island min / median / max);
  DownTown 649 / 13734 / 18976 / 1,888,894.
- The converted `.skate` keeps one material per retail mesh (provenance asset_id / mesh_index) and each mesh's whole index buffer in
  order, so **every island is one run of the .skate's triangles: exact** for all 10 base maps (every triangle covered).

### 1.5 Anti-frustums ("viz curtains", TU3's occluders) (RECOVERED; side-session note render-cull-antifrustum.md)

- Data: TOC type **0x00EB0025** (`cProcessArenaAsset::ProcessAntiFrustumData` 82C9B690 -> registry type 0x23), in Pres-stream arenas
  (models and stand-alone type-1 assets): tAntiFrustumData = AABB (+0x00), u32 count (+0x20), rel offset (+0x24, 0x30), then
  quads of 4 world-space vec4 (w 0). Registered per cell arena (`Presentation::RegArena` 8279ECF8 case 0x23 ->
  `AntiFrustumManager::AddAntiFustums` 827FD2B8: one KD tree per asset keyed by the quad centre 0.5 (v0 + v2); `DRegArena` 8279F188 ->
  `RemAntiFustums` on unload). Retail: **University 103 quads (44 assets), DownTown 398 (99), Industrial 224 (52)**; none in parks,
  DLC, proxies, DMO streams. Planar convex building facades (645 vertical, 76 horizontal), median 1785 m^2.
- `Select_Antifrustums` 827FD548 (every frame from `Frustum::UpdateCullParams`): eye = camera position; radius = attribute
  **0x26E595493AC54662 of rendering/viz_curtains (0xC12C3235261A6F34) = 300 m** (the collection the RenderMan ctor 827FDAE8 binds;
  value from the repo's attrib export, collections.jsonl; the helper's raw vault scan put the entry on the neighbouring collection, the
  export resolves it to viz_curtains); per tree (hash-map bucket order) `KDTree::FindNear` = up to 32 quads with |centre - eye| <= radius,
  nearest first; each kept unless all 4 vertices are outside one view plane (`Frustum::TestQuad` 82809950); at most 32 overall. The copy
  into FrustumParams happens while RenderMan +0x347A6 == 0 (INFERRED debug disable flag).
- `GetAntiFrustumPlanes` 827FD730: n0 = normalize((v2 - v1) x (v1 - v0)), s = ((v3 - eye) . n0 >= 0) ? -1 : 1; near plane through v0
  with normal s n0 (toward the eye); side i through v_i with normal s normalize(e_i x (v_i - eye)), e_i = v_(i+1) - v_i: the shadow
  pyramid behind the quad from the eye; a box wholly inside it (all 8 corners, all 5 planes; 1.2 step 2) is culled. Used by the entity
  and island culls of the scene view (shared FrustumParams); the world-shadow frustum has none (8280A028 count 0).

### 1.4 LOD (RECOVERED)

- **Static world: one LOD.** WorldPresEntity's ctor adds LOD 0 with one part only (`AddLODModelInstances(0, &inst, 1)`); no world
  entity switches LOD, and the island area cull never fires on retail data (1.2). The only distance reduction is the district proxies
  (`proxy<X>_100_Proxy.big`: 9 % / 5.6 % of the triangles of University / Downtown; streaming territory, section 4).
- `SceneRenderView::UpdateLODs` 827FA9A8 (from Render 827FB158), per visible entity:
  - in a replay (`Presentation::IsInReplay` 8279E180) or with the NIS flag, an entity of a character type (type & 0x2F80: CAC, skater,
    pedestrian, vehicle, NIS character, crowd) takes its highest LOD that has parts (LOD 0);
  - otherwise `UpdateEntityLOD` 827E1D60, **skinned entities only** ((type & 0x22) == 0x22): x = |position - camera|^2 (vmsum4fp of
    the difference; camera = view +0x5CC0), thresholds t = renderview `0xF412FC7B191F16C8` **[15, 15, 25] m** squared
    (characters, view +0x5CD0) or `0x5D6975B42DACE3A7` **[65, 80, 85] m** (vehicles, type & 0x422, view +0x5CDC):
    LOD 0 if x < t0, LOD 1 if x < t1, else LOD 2 (t2 is read but unused). **No hysteresis.**
  - `PresentationEntity::UpdateLOD` 8277E8C8: from the requested LOD down to the first with parts (`m_uiLODNumParts[lod] != 0`), then
    vt SwitchLOD if it differs (SkaterPresEntity::SwitchLOD 82784078, cLivingWorldSkinnedPresEntity::SwitchLOD 827C28D0).
  - DMOs (type 0x42) and the world are not skinned: no distance LOD.
- Consequence for the port's data: pedestrians have LOD 0 and LOD 2 (livingworld recipes `<lod idx=0|2>`;
  `private/livingworld/peds/<recipe>.lod2.s3skater` exist, LIVING_WORLD.md): **LOD 0 under 15 m from the camera, LOD 2 beyond** (LOD 1
  absent, t0 = t1). Vehicles: LOD 0 under 65 m, LOD 1 (none: LOD 0) under 80 m, LOD 2 beyond (only the pipeline test car has one, so
  every real car stays LOD 0). The player skater switches at 15 m too, but only away from replays.

## 2. The port (2026-11-10, branch frustum-cull)

- `renderer/include/skate3/render/visibility.hpp` / `src/visibility.cpp`: `view_frustum` (planes of the exact Vulkan matrix the scene is
  drawn with; normalised; the infinite reverse-Z far plane becomes always-inside, HOST), `box_in_frustum` (1.2 step 1, plus a HOST
  1 cm guard against float differences with the GPU clipper), `island_area_visible` (1.2 step 3 with renderview's values; exact
  division, HOST), `DrawCluster`, `host_draw_clusters` (HOST blocks), `cull_clusters` (visible clusters merged into index-order ranges).
- `renderer/src/visual_map.cpp`: `build_visual_map` records each source triangle's list position; `load_island_sidecar` /
  `load_map_islands` (`private/maps/<map>.s3islands`, checked against the district's own triangle / vertex counts);
  `attach_island_clusters` (one cluster per island with its retail box and area; HOST blocks for what no island covers, e.g. skate.Park
  objects merged after the district); `make_host_clusters`.
- `tools/prepare_world_islands.py MAP.skate worldDIST_<X>.big` writes the sidecar (S3ISLE01) from the retail Pres stream
  (installer_manifest.json entry).
- Two levels, as TU3 (entity cull 827FA630, then the islands of visible entities 827FA7F0 vt+48): clusters of one retail model in a row
  form a `ClusterGroup` (sidecar v2 carries the model index); a group wholly outside drops its islands, one wholly inside skips their
  plane tests (same result: an island box lies in its model box), a straddling one tests each island. Area test per island as 1.2.
- Sidecar acceptance: the district leads the map (the retail sky, retail_world.cpp, and merged skate.Park objects are appended after
  it without islands), so the file is used when its district counts fit in the map, and every island box is checked against its own
  triangles (1e-3 relative slack; a stale sidecar throws and the host falls back to HOST blocks, log `MAP_ISLANDS ... not used`).
- Sidecars made (private/maps, 2026-11-10): all 10 base maps exact (every triangle in an island); DLC AGPark 4919 islands (11,730 of
  618,624 triangles in 2 multi-model assets left to HOST blocks), Zen 466 (all), BackLotParkDLC 723 (all), DownTownSkateParkNightDLC 413
  (7,118 HOST), DLC_DW_MegaCompund 2084 (7,639 HOST), MaloofMoneyCupDLC 1050 (all), SanitariumDLC 3523 (all). DLC: `--district`
  (Dist_Zen, DLC_DW_MegaCompund spellings) with the pack's `.big`.
- `renderer/src/vk_renderer.cpp`: clusters at map upload (islands from VisualMapData, else HOST blocks of <= 256 triangles / 32 m);
  each frame the visible opaque clusters become VkDrawIndexedIndirectCommands in a host-coherent buffer per frame slot, drawn with one
  `vkCmdDrawIndexedIndirect` per cull-mode run (multiDrawIndirect enabled when supported); only the blended triangles of visible
  clusters are sorted (stable sort: same order as before for the survivors). The sky (family 40) is never culled (map.vert moves it
  with the camera; TU3's SkyPresEntity is not an Optimesh). `FrameParams::frustum_cull` / `detail_cull`, deck viewer
  `--no-frustum-cull` / `--no-detail-cull`.
- Anti-frustums (1.5): the sidecar (v4) carries the district's quads with their tree (stream asset); `select_anti_frustums` runs
  each frame (trees in sidecar order: INFERRED stand-in for TU3's hash-bucket order, which only decides which quads fill the 32 slots
  when more qualify), `box_behind_anti_frustum` (centre / extent form of the 8-corner test) at the model-group and island levels for
  every cluster but the sky. Radius from rendering/viz_curtains in debug_viewer.cpp (`MAP_CURTAINS radius 300 m`); deck viewer
  `--no-anti-frustums`.
- Diagnostics: `MAP_ISLANDS` / `MAP_CULL` load lines; with `SKATE3_GPU_TIMING=1` (or `SKATE3_RENDER_STATS=1`) a `RENDER_STATS` line every
  120 frames: draw calls (API) and draws (indirect counted per draw), input-assembly primitives (pipeline-statistics query over the
  frame), map triangles / ranges / visible clusters, area-culled islands, blended triangles drawn, CPU cull time.
- Tests: `rendering_tests` `test_frustum_cull` (plane / guard / area tests, range merging, groups, island -> list mapping, sidecar
  round trip and rejection).
- **Pedestrian LOD** (1.4): `tools/deck_viewer/living_world_system.hpp` loads each recipe's `<recipe>.lod2.s3skater` as a second
  viewer instance with its own `Binding` (its own inverse binds; posed from the same bank pose), and each posed tick picks LOD 0 / 2
  by the squared camera distance to the pedestrian's placement against renderview's 0xF412FC7B191F16C8 (read from db.big in
  main.cpp; `LIVING_WORLD character LOD distances 15 15 25 m`), walking down to a LOD with parts (no LOD 1). The other instance is
  hidden (empty poses: collapsed vertices, the existing hide path) with opacity 0. A LOD 2 bundle whose joint table differs from
  LOD 0's is never used (1 of 50). Diagnostic `LIVING_WORLD_LOD pedestrians N at LOD 2 M switches K` every 300 ticks with
  SKATE3_GPU_TIMING / SKATE3_RENDER_STATS. HOST: distance to the trajectory placement (TU3: entity position); replays do not force
  LOD 0 yet. Vehicles: TU3 keeps every real car at LOD 0 (no LOD 1 / 2 parts but the pipeline test car), so nothing to switch.

## 3. Numbers

(pending: hidden runs, section 3 table)

## 4. Open / next

- LOD: pedestrians' LOD 2 bundles (15 m), the skater's LOD (no LOD 1 / 2 meshes in the port's CAS data), replay forcing LOD 0.
- The CSM cascades' per-entity cull (827FC0E0) for the board / skater stream and props; the world-shadow pass still uses HOST blocks
  instead of the islands (827FCD28 + m_ShadowCullParams).
- Entity-level pre-cull (model AABB before its islands): equivalent result (an island box lies inside its model box), only a CPU saving.
- District proxies (other districts' low-poly stand-ins) belong to streaming.
