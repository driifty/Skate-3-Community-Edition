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
(all 17 maps: 0 tested islands; assets::parse_world_cull_asset computes it per island at load). **So TU3 never
area-culls the static world: its island cull is the plane test (plus anti-frustums)** (RECOVERED code + data). The port keeps the test
behind the per-island flag (RetailIsland::area_tested), which is false everywhere.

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

### 1.6 Pres cell residency and the proxy world (RECOVERED, IDA r5 / r6 on the cull-lod copy, 2026-11-10)

The world's distance LOD is the stream itself: full-detail Pres cells exist only near the focus, the district's proxy world stands in
for the rest.
- **Which cells are full detail** (world-streaming's recovery, research/WORLD_STREAMING_TEXTURES.md 3 on its branch): the focus is the
  local skater's presentation entity (`Pres_LocalPlayerStreamerController::UpdateStreamer` 8272AA88; the camera for ICE / replay scenes,
  82674560), its cell `sub_8247D9B0` (S = cell width, O = S/2 - |first min x| % S, idx = floor((p - (O - S/2)) / S), centre idx S + O),
  its list `sub_8247CB80` = every cell whose 100 m square overlaps the cell centre +- (R - 5) m in x / z, R = 200 for Pres (table
  0x8225185C): **the 5 x 5 block**. Cells leave by the list diff (UnloadCollection) and are no longer drawn.
- **The proxy world** (`cProxyWorldManager`, type size 0x70E0: mProxyCollectionID vector +0, mAssetStreamManager +0x10, state +0x28,
  mNumProxyCollections +0x2C, mCollectionsActivated +0x30, **mProxyInfoMap** fixed_hash_map<cAssetID, tProxyInfo{mCollectionID}, 512>
  +0x44 (= +848), mProxyCollectionMap fixed_hash_map<cAssetID, uint, 512> +0x3890 (= +15260), mPresThreadBroadcaster +0x70DC):
  - ctor `sub_8247E3D8` (stream name "proxy"); update `sub_8247E520` (from 828A12B8): state 0 waits for the stream, loads its .xss;
    state 1 builds tProxySort {collection, order = floor(z centre)/10 + 10000 floor(x centre)} per record, merge-sorts, and for each
    collection inserts it into mProxyCollectionMap and calls `cAssetStreamer::LoadCollection` (callback +832); state 2, once all have
    loaded, posts per collection message 0x4C5724D2 (`cMsgAssetPresRegCollection`) and 0x03058D83 (`cMsgAssetPresCallback`, act, with a
    `cProxyWorldActCallback`): **every proxy cell is registered and activated, resident for the whole district**. `sub_8247EBD8`
    (828A1310) deregisters them all (0x41592A18 + `cProxyWorldDActCallback`), `sub_8247ED48` (828A13B0) unloads them.
  - `sub_8247EF40` (from cStreamFile::Update 8247CE58, for each full Pres cell (x, z)): formats "cPres_%d_%d_high_%s" with "proxy",
    hashes it (RwHash64String) and, if mProxyCollectionMap holds it, inserts **full cell id -> proxy collection id** into mProxyInfoMap;
    `sub_8247F060` removes a cell; `sub_8247F158` looks a cell's proxy up (kInvalidCollectionID when none).
- **The switch** (`cAssetStreamSystem::LoadComplete` 8247BB50 / `UnloadComplete` 8247BD28, from UpdateAssetStreamManager 82479C30):
  - a full Pres cell finished loading: `proxy = sub_8247F158(cell)`; `sub_82C98468` (Sim registration), then
    **`NotifyCollectionPresReg` 82C985A8 (cell, proxy)**: message 0x4C5724D2 registers the cell, then **if the proxy is valid message
    0x41592A18 deregisters the proxy**, then 0x03058D83 activates the cell;
  - a full cell unloaded: `NotifyCollectionSimDReg` 82C98720, then **`NotifyCollectionPresDReg` 82C98850 (cell, proxy)**: 0x41592A18
    deregisters the cell, then **if the proxy is valid 0x4C5724D2 re-registers it**, then 0x03058D83.
  - So **a proxy cell is drawn exactly while its full cell is not loaded**; a proxy whose full cell does not exist is never deregistered.
- **Which world has a proxy stream** (IDA r9 / r10): the world-load stage `sub_828A1058` (next to the proxy stages 828A12B8 update /
  828A1310 deregister / 828A13B0 unload) finds the world's `world` collection (class 0xBC69C54E6E102D88) and copies field
  0xAA19BF394C96BD07 (stream base path) to loader +272 / +784 and field 0xD8EC8C8C6985EC4C (the proxy stream name) to +528; when the
  name is set it mounts `"%s/%s"` of fields 0x3FB332C626AD7C24 / 0xFAECC10508848373 (sub_82476270 / sub_828A0860; BigHandler, kept at
  +1044, RemoveArchive in 828A1000 / 828A1310) and loads `AssetPaths::BuildStreamPath(Pres, base, name)` through
  cAssetStreamManager::LoadStream into the proxy manager; an empty name sets +1040 (no proxy world). Data (base db.big + every DLC
  vault, `skate3_district_check <data> x - --proxy-row <streams>`): dist_university / dist_downtown / dist_industrial name
  `University_100_Proxy` / `Downtown_100_Proxy` / `Industrial_100_Proxy` in `data/content/proxy<D>_100_Proxy.big` (base
  `data/content/world/stream`); **every other row names none**: the base parks and all seven DLC worlds (dist_artgallerydlc,
  dist_zenplazapark, dist_backlotpark, dist_sanitariumdlc, dlc_dw_megacompound, dist_maloofmoneycupdlc, dist_downtownparknight). The
  San Van pack's `DIST_AGParkProxy` stream (Pres + Tex) is not named by any world row (what loads it, if anything, is not traced).
- **When the swap happens** (world-streaming's recovery of cAssetStreamSystem, their log 3): `UpdateAssetStreamManager` 82479C30 issues
  one request per update and only when none is in flight; unloads first (Pres, Sim, Tex; the stream-ordered vector's front,
  streamOrder z / 10 + 10000 x), then loads (Sim, Pres, Tex; `LoadBestCollection` 824798C8, nearest first). Crossing a cell boundary in
  a straight line therefore gives 5 Pres unloads (their proxies come back one per update), 3 Sim unloads, 3 Sim loads, then 5 Pres loads
  nearest first (their proxies leave one per update), plus any Tex requests, each waiting for its read.
- The proxy shader (`proxyworld.default`: effect proxyworld, pass `proxy` = bucket 6, m_params (0, 0.45, 0, 0)): `proxyworld_defaultVS`
  o0.xy = uv, o1 = fog (sqrt(|p - g_vViewPos|) through g_FogK1, log / exp, x g_FogColour; o1.w = 1 + g_FogColour.w x factor), no normal,
  no lightmap; `proxyworld_defaultPS` (54 dwords): diffuse^2 x m_params.y, plus fog (r0 = r2 r1.w + r1), the exposure / tone curve of
  the world programs (g_envattributes[2].x; literal 0.75 / 0.5 / 0.25 / 1), sqrt out. No kill, no distance fade: the swap is the
  registration above, not a shader effect.

## 2. The port (2026-11-10, branch frustum-cull)

- `renderer/include/skate3/render/visibility.hpp` / `src/visibility.cpp`: `view_frustum` (planes of the exact Vulkan matrix the scene is
  drawn with; normalised; the infinite reverse-Z far plane becomes always-inside, HOST), `box_in_frustum` (1.2 step 1, plus a HOST
  1 cm guard against float differences with the GPU clipper), `island_area_visible` (1.2 step 3 with renderview's values; exact
  division, HOST), `DrawCluster`, `host_draw_clusters` (HOST blocks), `cull_clusters` (visible clusters merged into index-order ranges).
- **Read from the retail game files at map load (no converted / prepared file; 2026-11-10 second half, user: "our game should be
  able to run of retail game files", "reading the data directly from skate 3s bigs").** `assets/world_cull.{hpp,cpp}`
  `read_world_cull_data(WorldArchive&)`: the world-streaming session's reader (branch world-streaming merged at 279598f: rx2_world
  `WorldArchive`, `index_slots`, `read_asset(..., cpu_only)`) opens `content/worldDIST_<map>.big` (or the DLC pack holding the stream,
  `find_dlc_bigs` + `WorldStreamLocation`, the same search as the texture stream) and reads only the **CPU sections** (header,
  dictionary, objects; no vertex / index data) of every Pres model (type 4) and simulation (type 1) asset, 4 threads, ATOC order:
  `parse_world_cull_asset` takes the tRModelData island boxes / areas / padded lane groups, each tROptiMeshData's island draw ranges
  and the converter's index count (IB object +0x20 capped by its base resource's bytes / 2), and every tAntiFrustumData quad. University
  81-83 ms (index 61-64 + read 10-11), DownTown 107-114 ms, SanitariumDLC 31 ms; once per map (cached for Create-A-Skater rebuilds).
- **From the district read itself** (later the same day, after world-streaming's 8da8f93 started reading whole districts from the
  stream: assets/world_district `load_district`, no .skate): `WorldCullCollector` is fed by `DistrictLoadOptions::on_asset` on the
  decode threads (each unique Pres model / simulation asset, CPU section up to the arena's buffer base, header +0x44) and orders the
  data by the Pres ATOC table, so the cull data costs no extra read (merged at 356b223; debug_viewer `load_native_district` keeps it
  with the cached district). District load with the hook vs world-streaming's own build, alternating hidden runs: DownTown 630 / 636
  vs 631 / 634 ms, University 497 / 517 vs 487 / 498 ms; mapping onto the map 9-12 ms. The slot-index read (`read_world_cull_data`,
  61-87 ms warm, about 3.5 s cold on DownTown per world-streaming) remains only for a map loaded from a converted package
  (`--skate-package` or no stream found). Verified on the district-read path (356b223, hidden runs): the fixed-camera cull counters
  (map triangles, clusters, curtain-culled islands, selected anti-frustums) at U2 / U3 / D2 / I1 equal the .skate / sidecar builds',
  culled vs `--no-frustum-cull` 0 px (D2: the 14 facade-crack pixels), validation 0 in 20 runs; A/B U1 CPU 0.56 -> 0.50 ms, GPU 2.37 ->
  1.52 ms; D1 CPU 3.20 -> 0.61 ms, GPU 2.72 -> 2.06 ms (the GPU baseline is lower than before with world-streaming's native textures).
- `renderer/src/visual_map.cpp` `map_cull_from_world`: a retail mesh -> the .skate material with provenance {asset_id, mesh_index}
  (mesh_index = TOC rank of its 0x00EB0023 record, the converter's numbering) -> that material's single run of triangles; island i =
  [run + start / 3, run + (start + count) / 3). A mesh whose material is missing / split / whose run length differs from the
  converter's count keeps no islands. `build_visual_map` records each source triangle's list position; `attach_island_clusters` (one
  cluster per island with its retail box and area; HOST blocks for what no island covers: the retail sky and skate.Park objects appended
  after the district, multi-model DLC assets) checks every island box against its own triangles (1e-3 relative slack; a mismatch throws
  and the host falls back to HOST blocks, log `MAP_ISLANDS ... not used`); `make_host_clusters`.
- Two levels, as TU3 (entity cull 827FA630, then the islands of visible entities 827FA7F0 vt+48): clusters of one retail model in a row
  form a `ClusterGroup`; a group wholly outside drops its islands, one wholly inside skips their plane tests (same result: an island box
  lies in its model box), a straddling one tests each island. Area test per island as 1.2. Box centre / extent and the planes' |n| are
  precomputed (group_clusters, cull_clusters) for the per-frame tests.
- Coverage (same as the earlier sidecars, now computed at load): all 10 base maps exact (University 479 models / 13230 islands / 8546
  meshes matched, 0 not; DownTown 649 / 18976 / 13734); DLC AGPark 4919 islands (2 multi-model assets to HOST blocks), Zen 466,
  BackLotParkDLC 723, DownTownSkateParkNightDLC 413 (1 asset HOST), DLC_DW_MegaCompund 2084 (1 asset HOST), MaloofMoneyCupDLC 1050,
  SanitariumDLC 3523.
- Removed: `tools/prepare_world_islands.py` and the S3ISLE01 sidecar reader (the 17 sidecar files were moved out of private/maps).
- `renderer/src/vk_renderer.cpp`: clusters at map upload (islands from VisualMapData, else HOST blocks of <= 256 triangles / 32 m);
  each frame the visible opaque clusters become VkDrawIndexedIndirectCommands in a host-coherent buffer per frame slot, drawn with one
  `vkCmdDrawIndexedIndirect` per cull-mode run (multiDrawIndirect enabled when supported); only the blended triangles of visible
  clusters are sorted (stable sort: same order as before for the survivors). The sky (family 40) is never culled (map.vert moves it
  with the camera; TU3's SkyPresEntity is not an Optimesh). `FrameParams::frustum_cull` / `detail_cull`, deck viewer
  `--no-frustum-cull` / `--no-detail-cull`.
- Anti-frustums (1.5): the quads come from the same load-time read with their tree (stream asset); `select_anti_frustums` runs
  each frame (trees in stream order: INFERRED stand-in for TU3's hash-bucket order, which only decides which quads fill the 32 slots
  when more qualify), `box_behind_anti_frustum` (centre / extent form of the 8-corner test) at the model-group and island levels for
  every cluster but the sky. Radius from rendering/viz_curtains in debug_viewer.cpp (`MAP_CURTAINS radius 300 m`); deck viewer
  `--no-anti-frustums`.
- Diagnostics: `MAP_ISLANDS` / `MAP_CULL` load lines; with `SKATE3_GPU_TIMING=1` (or `SKATE3_RENDER_STATS=1`) a `RENDER_STATS` line every
  120 frames: draw calls (API) and draws (indirect counted per draw), input-assembly primitives (pipeline-statistics query over the
  frame), map triangles / ranges / visible clusters, area-culled islands, blended triangles drawn, CPU cull time.
- Tests: `rendering_tests` `test_frustum_cull` (plane / guard / area tests, range merging, groups, island -> list mapping, a synthetic
  RW4 arena through parse_world_cull_asset (islands, padded lane groups, converter count, quads), map_cull_from_world by provenance and
  its unmatched case, box rejection, anti-frustum selection / test).
- **Living-world instances** (pedestrians, vehicles, AI skaters and their boards; TU3 entity culls 827FA630 / 827FC0E0): they share the
  board / actor stream, each instance a contiguous vertex slice whose triangles land as contiguous runs in the actor opaque, hat,
  board, blended and hair lists (build_visual_map order). `build_visual_map` records every skater-model triangle's upload position;
  `attach_actor_instances` (debug_viewer, from each instance's vertex slice) turns them into per-instance index runs. Each frame the
  host passes `FrameParams::actor_instances` (posed this frame, and the world box of its last skin). The renderer builds the runs left
  out of the scene pass (instances not posed: their slice is collapsed; posed ones outside the camera frustum with the 1 cm guard or
  behind a selected anti-frustum, as the scene view's entity cull) and of each near cascade tile (not posed, or outside the tile's
  x / y planes: TU3's cascade frustum spans +-1000 m along the light, so depth never culls), and every stream draw (scene, cascades,
  park character-mark pass) is issued around them (`for_each_unexcluded`). The player's own board and body are never left out.
  DownTown `--living-world` (93 instances: 37 pedestrians x LOD 0 / LOD 2, cars, AI skaters + boards) at the spawn, typically 4-6 drawn,
  75-80 hidden, 9-14 outside the view, 35-51 tile culls; in-process A/B: frame primitives 2.94M -> 300k, GPU 4.00 -> 1.66 ms, CPU
  recording 3.79 -> 1.22 ms (the rest of the recording is the stream's per-frame vertex upload, unchanged).
- **Same-frame probe** (`SKATE3_CULL_PROBE=1`, HOST diagnostic in debug_viewer): on the screenshot frame the same FrameParams are drawn as
  culled, unculled (no map / instance culling), culled again (the noise floor), culled without anti-frustums, and with every instance
  drawn; the log gives the differing pixels (and writes `<shot>.probe-culled.png` / `.probe-unculled.png` when they differ). Results
  (1600x900): culled again 0 px everywhere; **frustum + instance culling vs unculled 0 px** at the DownTown and Industrial living-world
  spawns, the DownTown elevated living-world view, the DownTown overview and the University spawn; **instances culled vs drawn 0 px** in
  all of them; with anti-frustums 0 / 0 / 21 / 0 / 5 px, all where TU3's occluder quads hide geometry seen through facade seams (University
  spawn: a 2-pixel seam line, x 1074..1292 y 550..551): TU3's behaviour. This replaces the cross-run diffs (noise from the follow camera,
  the board overlay and living-world spawns) as the identity test.
- **Pedestrian LOD** (1.4): `tools/deck_viewer/living_world_system.hpp` loads each recipe's `<recipe>.lod2.s3skater` as a second
  viewer instance with its own `Binding` (its own inverse binds; posed from the same bank pose), and each posed tick picks LOD 0 / 2
  by the squared camera distance to the pedestrian's placement against renderview's 0xF412FC7B191F16C8 (read from db.big in
  main.cpp; `LIVING_WORLD character LOD distances 15 15 25 m`), walking down to a LOD with parts (no LOD 1). The other instance is
  hidden (empty poses: collapsed vertices, the existing hide path) with opacity 0. A LOD 2 bundle whose joint table differs from
  LOD 0's is never used (1 of 50). Diagnostic `LIVING_WORLD_LOD pedestrians N at LOD 2 M switches K` every 300 ticks with
  SKATE3_GPU_TIMING / SKATE3_RENDER_STATS. HOST: distance to the trajectory placement (TU3: entity position); replays do not force
  LOD 0 yet. Vehicles: TU3 keeps every real car at LOD 0 (no LOD 1 / 2 parts but the pipeline test car), so nothing to switch.
- **Pres cell residency and the proxy world** (1.6; commit 33fce11, user: "Yes, build it"):
  - Data: `load_native_district` also reads the district's proxy world (`assets::load_proxy_district`, world-streaming 2ece600; shared
    textures from the district) and keeps it with the cached district. `District::asset_cells` (new) lists every Pres cell file holding
    each asset (a cell carries its own copy of what it needs, so an asset is resident while any of its cells is). The proxy models'
    tRModelData islands come from the same proxy read (`load_proxy_district` on_asset hook + its Pres ATOC -> a second WorldCullCollector)
    and are appended to the district's cull data (model ordinals after the district's), so proxies are culled by TU3's islands too.
  - `merge_proxy_world` (debug_viewer; later: each cell's box, the cell width and the grid origin from the Pres .xss / .xsm records,
    flagged records never resident): the full cells = every `cPres_<x>_<z>_high` named in the district's asset lists (sorted by name
    coordinates); per district material a ResidencySet::full of the cells holding its model (an asset in cPres_Global: always); the
    proxy merged after the district (merge_skate_object; its collision dropped and SkateMap::unmerged_geometry kept, so it is neither
    solid nor treated as skate.Park object geometry), each proxy material a ResidencySet::proxy of the full cell its name stands for.
    Each district asset's set goes to its anti-frustum quads (CurtainQuad::residency: an unloaded asset has no tree).
  - Per frame (`select_residency`, visibility.cpp): the focus cell from FrameParams::stream_focus (the viewer's stream focus: --fixed-camera
    / --stream-path start, else the skater, else the followed body, else the camera, shared with the texture stream), the resident cells
    (square overlaps the focus cell centre +- 195 m), and per set drawn / not: full = any cell resident, proxy = its cell not resident.
    `cull_clusters` leaves out clusters (and uniform model groups) of undrawn sets with or without the frustum test, so the map draws
    through the culled ranges whenever residency is active; the blended triangles, the anti-frustum selection and the world-shadow
    casters (blocks now cut at residency changes) follow the same sets. HOST: residency follows the focus within the frame (TU3 loads one
    collection per update, nearest first; the swap lands a few frames later there).
  - Shading: `proxyworld_defaultPS` added to tools/generate_world_shader.py (43 programs; the other 42 regenerate byte-identical from the
    verified bundle) and to retail_world's native programs (i_diffuse only, m_params row 0 of the material's rows, bank word 25 = 5:
    map.frag gives inputs[1] = (0, 0, 0, 1), fog off like the other world programs). The worktree's `src/generated` is a real copy now
    (it was a junction into the main checkout): the regenerated world_native.glsl does not reach other sessions' builds.
  - Which stream (later commit): the world row's proxy fields (`assets::resolve_proxy_world_row` + `load_proxy_district(row, ...)`,
    read with the district's attribute database in load_native_district, DLC vaults included), not a file-name pattern; the
    `PROXY_WORLD` line names the row. DLC worlds: their rows name no proxy stream, so none is loaded (TU3 the same).
  - Request timing (later commit): `render::pump_cells` (visibility.cpp) keeps the loaded Pres and Sim cells and per update applies at
    most one request in TU3's order (Pres unloads by streamOrder, Sim unloads, Sim loads nearest first, Pres loads nearest first); the
    viewer runs it once per frame from the stream focus and passes the loaded Pres cells (FrameParams::resident_cells); the first
    update and a focus jump of more than one cell (TU3's teleport pump sub_828A3708) take every wanted cell at once. HOST: a request
    completes in its own update (no read time), Sim cells are the Pres grid with Sim's reach (95 m), Tex requests are not counted.
    Log `PROXY_STREAM settled after N updates` when a crossing has finished.
  - Switches: `--no-proxy-world` (no proxy loaded or merged, no residency: the previous draw); `SKATE3_PROXY_AB=1` alternates proxy / all
    full detail per RENDER_STATS window (`mode proxy` / `mode full`); the probe adds "proxy world vs all full detail" and writes
    `<shot>.probe-full-detail.png` when it differs. RENDER_STATS: `resident_cells`, `full_sets`, `proxy_cells`, `residency_hidden`,
    `focus_cell`. Load: `PROXY_WORLD <D>: cells, sets, proxy meshes / cells / triangles / textures, read ms`, `MAP_RESIDENCY`.

## 3. Numbers (2026-11-10, build `.TESTING BUILDSuildsrustum-cull`, hidden 1600x900, RTX 4070 Ti SUPER shared with other sessions)

Runs: deck viewer, scratch profile, `--frames 600 --validation`, `SKATE3_GPU_TIMING=1`; fixed cameras (`--fixed-camera`) with
`--no-character` so the map is the only difference; averages of the RENDER_STATS windows after the map shows. Pixel diffs against
`--no-frustum-cull` of the same exe (the pre-change exe built from main 1363d6b gives 0 px against `--no-frustum-cull` at U2, and two
`--no-frustum-cull` runs give 0 px at U2). Spots: U2 University street (294.6,76,-432.6 -> 385.5,75,-474.2), U3 University overview
(294.6,180,-432.6 -> 0,60,-200), U4 looking at the ground, U1 / D1 the default gameplay camera at the spawn (skater shown), D2 DownTown
street (-254,42.5,32.4 -> -354,42,40.2), D3 DownTown overview (-254,140,32 -> 100,30,300), I1 Industrial (-600,0,-250 -> -720,0,-330),
P2 / P3 DownTownSkatePark street / overview.

| spot | map opaque tris: none / frustum / + anti-frustums | frame primitives none -> final | px diff frustum / + anti | blended tris none -> final |
| --- | --- | --- | --- | --- |
| U2 | 1,638,710 / 86,595 / 35,367 | 1.69M -> 82k | 0 / 0 | 7284 -> 7 |
| U3 | 1,638,710 / 796,616 / 793,816 | 1.67M -> 820k | 0 / 0 | 7284 -> 3802 |
| U4 | 1,638,710 / 1,444 / - | 1.69M -> 48k | board overlay only (animated) | 7284 -> 0 |
| U1 (skater) | 1,638,710 / 827,084 / - | 1.74M -> 926k | skater outline / shadow only | 7284 -> 4465 |
| D2 | 1,832,540 / 40,743 / 33,454 | 1.94M -> 89k | 0 / 14 (facade cracks) | 56,734 -> 8 |
| D3 | 1,832,540 / 1,133,195 / 631,044 | 1.94M -> 702k | 7 px <= 3 levels (noise: 42 px between two no-cull runs) / 64 (noise) | 56,734 -> 16,260 |
| D1 (skater) | 1,832,540 / 910,850 / - | 1.99M -> 1.04M | skater only | 56,734 -> 25,417 |
| I1 | 829,228 / 59,360 / 47,036 | 867k -> 81k | 0 / 0 | 4480 -> 853 |
| P2 | 49,762 / 16,393 / - | 63.7k -> 29k | 0 | 1812 -> 600 |
| P3 | 49,762 / 23,924 / 23,935 | 63.7k -> 37k | board overlay only | 1812 -> 880 |

- API draw calls stay ~30-111 per frame (the map is one indirect call per cull mode); the GPU sees 43-1126 indexed draws for the map.
- CPU: the per-frame blended-triangle sort used to run over all of them (DownTown 56,734: cull + sort 3.0-3.3 ms, frame recording
  3.9-4.3 ms); with the cull it runs over the visible ones (D2 0.11-0.17 ms, recording 1.05-1.12 ms). The island cull itself costs
  0.07-0.35 ms (13-19k islands in 479-649 model groups); the first anti-frustum version cost up to 2.4-3.9 ms at the overview spots and
  is pruned per model group since 7b850ba (A/B numbers below).
- Validation messages: 0 in every run. Living world (DownTown `--living-world`, 1500 frames): 37 pedestrians, 6-7 at LOD 2, 19 LOD
  switches, 0 validation messages.
- Spawn views with the gameplay camera and the skater (University / DownTown, 600 frames): differences > 8 levels only on the skater,
  its shadow and thin edge lines where the follow camera sits a little differently run to run (frustum only 8.6k / 27.4k px, with
  anti-frustums 31.7k / 11.6k px; no missing geometry in the diff images). Fixed cameras without the character are the clean test.
- Under-the-terrain cameras (U5 40,40,-150 and D4 -60,10,-150 looked at the city from below the ground, which back-face culling hides)
  show large anti-frustum differences: occluders assume the camera is in playable space (TU3 the same). Not valid test spots.
- GPU timings from separate runs are not comparable (other sessions' viewers share the GPU: the same no-cull spot read 2.2-6.1 ms);
  see the in-process A/B below.

**In-process A/B** (`SKATE3_CULL_AB=1`, 7b850ba: culling off / on alternately every 120-frame window in one run, 1920 frames; medians
of 7 windows per mode; gpu_ms = GPU timestamps start -> end of frame, cpu_record_ms = CPU from image acquire to queue submit, which
includes the cull and the blended-triangle sort; final mode = frustum + anti-frustums):

| spot | GPU ms none -> culled | CPU record ms none -> culled | cull + sort ms | primitives | map tris | islands behind curtains | curtains selected |
| --- | --- | --- | --- | --- | --- | --- | --- |
| U1 spawn (skater) | 3.67 -> 2.79 | 0.54 -> 0.95 | 0.38 -> 0.79 | 1.71M -> 258k | 1.64M -> 138k | 6250 | 32 |
| U3 overview | 5.01 -> 4.49 | 0.55 -> 0.85 | 0.40 -> 0.70 | 1.65M -> 835k | 1.64M -> 795k | 25 | 26 |
| D1 spawn (skater) | 4.03 -> 2.50 | 3.18 -> 1.28 | 3.02 -> 1.09 | 1.96M -> 254k | 1.83M -> 122k | 8189 | 32 |
| D3 overview | 4.35 -> 3.91 | 3.30 -> 1.94 | 3.15 -> 1.77 | 1.92M -> 724k | 1.83M -> 632k | 5247 | 30 |
| P3 park | 2.55 -> 3.00 (noise) | 0.22 -> 0.19 | 0.08 -> 0.06 | 63k -> 37k | 50k -> 24k | 0 | 0 |

**After the move to the retail world stream (296bb70) and precomputed box / plane terms (this commit)**, same method, world textures on
(the merged world-streaming default), medians of 7 windows per mode:

| spot | GPU ms none -> culled | CPU record ms none -> culled | cull + sort ms | primitives | map tris | islands behind curtains |
| --- | --- | --- | --- | --- | --- | --- |
| U1 spawn (skater) | 3.89 -> 2.42 | 0.55 -> 0.48 | 0.39 -> 0.32 | 1.71M -> 258k | 1.64M -> 138k | 6249 |
| U3 overview | 4.82 -> 4.54 | 0.56 -> 0.56 | 0.42 -> 0.41 | 1.65M -> 835k | 1.64M -> 795k | 25 |
| D1 spawn (skater) | 3.98 -> 2.67 | 3.15 -> 0.61 | 2.99 -> 0.42 | 1.96M -> 254k | 1.83M -> 122k | 8150 |
| D3 overview | 4.33 -> 3.81 | 3.50 -> 1.41 | 3.33 -> 1.23 | 1.92M -> 724k | 1.83M -> 632k | 5247 |

The culled frame now costs no more CPU than the unculled one at every spot. Repeated runs of the same exe put the culled GPU time at
the DownTown spawn at 2.32 / 2.56 / 2.67 ms (the work is identical: same primitives; the spread is other sessions sharing the GPU).
Fixed cameras: the load-time retail data gives exactly the cull counters of the earlier sidecar build (map triangles, clusters,
curtain-culled islands, selected anti-frustums, blended triangles at U2 / U3 / D2 / D3 / I1) and the same images (0 px at U2, U3, D2, I1
with world textures off; D3 33-65 px <= 5 levels in its noise corner); culled vs `--no-frustum-cull` on the new exe: U2 / U3 / I1 0 px,
D2 the 14 facade-crack pixels. SanitariumDLC (DLC pack): 3523 islands, 10 quads. Validation 0 in every run.

GPU time falls where the map dominates (DownTown spawn -38 %, University spawn -24 %); the rest of the frame (post effects, shadows,
UI) is fixed cost at 1600x900. CPU: DownTown's 56,734 blended triangles made the old per-frame sort the largest CPU item (3 ms); the
cull removes most of it. University has 7,284 blended triangles, so there the cull (13.5k islands + up to 32 anti-frustums, pruned per
model) adds 0.3-0.4 ms. All A/B runs: 0 validation messages.

### 3.1 Proxy world (commits 33fce11 + 58cb7a6; hidden 1600x900, scratch profile, validation on)

Load (`PROXY_WORLD`): University 231 Pres cells, 882 proxy meshes in 230 proxy cells, 147,879 triangles, 458 textures, read 39-41 ms;
DownTown 240 cells, 825 meshes / 236 cells, 105,367 triangles, 558 textures, 38-46 ms; Industrial 233 cells, 550 meshes / 226 cells,
59,837 triangles, 384 textures, 33-34 ms. Native world materials University 8,570 -> 9,452 (the proxy materials get proxyworld_defaultPS
and the existing tree / alpha-test programs). The proxy models' islands: University 1,629 (all 882 meshes matched), DownTown 20,202 total
islands / 14,559 meshes matched, Industrial 10,543 / 8,125, 0 unmatched. The seven parks (BlackBoxPark, DownTownSkatePark,
IndustrialSkatePark, MaloofMoneyCup, MegaPark, SkateSchool, StartPark): no proxy archive; BlackBoxPark has 4 grid cells, all resident at
its spawn, the others no `cPres_<x>_<z>` cells (residency off): 0 px change at every spawn.

Same-frame probe (`SKATE3_CULL_PROBE=1`; `--no-character --fixed-camera` spots as above, the focus = the camera; U1 / D1 / I0 = default
gameplay camera at the spawn, the focus = the skater):

| spot | culled vs unculled | proxy world vs all full detail | map opaque tris (all full -> proxy) |
| --- | --- | --- | --- |
| U2 street | 0 | 0 | 35k -> 30k |
| U3 overview | 0 | 352,924 px (everything beyond the 5 x 5 block) | 795k -> 226k |
| D2 street | 14 (the known anti-frustum facade cracks; 0 without curtains) | 0 | - -> 31k |
| D3 overview | 0 | 224,331 | 632k -> 105k |
| I1 Industrial | 0 | 9,048 | - -> 41k |
| U1 / D1 / I0 spawn | 5 (seam, 0 without curtains) / 0 / 0 | 8 / 1,924 / 3,276 | 137k -> 82k / 122k -> 55k / 100k -> 87k |

Hidden proxy = no trace: the `--no-proxy-world` screenshots vs the probe's all-full-detail frame of the proxy build are 0 px at U3 and
64 px <= 2 levels at D3 (its known noise corner). The proxy islands change no pixel (HOST-block version vs islands: U3 / I1 0 px, D3 65 px
<= 2 levels in the same corner). The images (`px-u3.png` / `.probe-full-detail.png`, `px-d3`): the far hills, trees and towers are the
coarser proxy meshes, same colours; near cells unchanged.

In-process A/B (`SKATE3_PROXY_AB=1`, 1560 frames, 6 windows per mode after loading; all full detail -> proxy world, with the proxy islands):

| spot | GPU ms | CPU recording ms | cull ms | primitives |
| --- | --- | --- | --- | --- |
| U1 spawn | 2.75 -> 2.56 | 0.55 -> 0.33 | 0.37 -> 0.18 | 228k -> 174k |
| D1 spawn | 2.57 -> 2.55 | 0.66 -> 0.37 | 0.48 -> 0.22 | 217k -> 153k |
| U3 overview | 4.97 -> 2.99 | 0.57 -> 0.30 | 0.43 -> 0.17 | 807k -> 254k |
| D3 overview | 4.01 -> 2.53 | 1.37 -> 0.36 | 1.22 -> 0.22 | 688k -> 163k |

Before the proxy islands (proxy culled as 15,108 HOST blocks of <= 32 m) the GPU gain was the same but the spawns' cull cost doubled
(University 0.40 -> 0.97 ms, DownTown 0.51 -> 1.19 ms): the proxy islands (one model group per proxy cell) fixed that.

### 3.2 Proxy stream from the world row, the .xss grid, DLC worlds, request timing (commit 0ef8598)

- The proxy from the world row (`dist_university -> data/content/proxyUniversity_100_Proxy.big:University_100_Proxy`) gives the same
  images as the file-name rule (U3 0 px). The .xss grid: every district's Pres records are 100 m cells, 0 flagged; first min x
  University -600, DownTown -400, Industrial -2100, BlackBoxPark -100, AGPark -500, MegaCompund -100, MaloofMoneyCupDLC -200,
  SanitariumDLC -300; images unchanged (U3 / I1 0 px, D3 52 px <= 2 in its noise corner).
- DLC worlds (`private/maps/<World>.skate` names the district; the stream from its pack), default camera at the spawn, same-frame probe:

| world | Pres cells | proxy (world row) | full detail lost at the spawn (residency vs all cells) |
| --- | --- | --- | --- |
| AGPark (Art Gallery) | 113 | none | 0 px |
| SanitariumDLC | 60 | none | 329 px |
| DLC_DW_MegaCompund | 31 | none | 9,066 px |
| MaloofMoneyCupDLC | 53 | none | 21,196 px (far trees and the globe beyond 250 m) |
| BackLotParkDLC, DownTownSkateParkNightDLC, Zen | 0 grid cells | none | 0 px (residency off) |

  TU3 streams these worlds with the same 5 x 5 rule and has no proxy for them, so the far cells are simply absent there too (the code
  path is the same; not checked against footage). Culled vs unculled 0 px everywhere (Sanitarium 1 seam pixel from its curtains),
  validation 0.
- Request pump (`--stream-path 250,-450:750,-450:750,50 --stream-speed 40`, University, 1500 frames): `PROXY_STREAM settled after 16
  updates` for each straight x crossing (5 Pres unloads + 3 Sim unloads + 3 Sim loads + 5 Pres loads), 11 / 13-14 at the district edge
  and on the z leg; validation 0. Fixed-camera spots are unaffected (the focus never moves: the first update takes the block at once).

## 4. Open / next


- LOD: pedestrians' LOD 2 bundles (15 m), the skater's LOD (no LOD 1 / 2 meshes in the port's CAS data), replay forcing LOD 0.
- The CSM cascades' per-entity cull (827FC0E0) for the board / skater stream and props; the world-shadow pass still uses HOST blocks
  instead of the islands (827FCD28 + m_ShadowCullParams).
- Entity-level pre-cull (model AABB before its islands): equivalent result (an island box lies inside its model box), only a CPU saving.
- **Proxy world: done** (1.6, section 2 "Pres cell residency", numbers 3.1 / 3.2). Left open: (a) the proxy stream's anti-frustum quads
  (if any) are not added (its islands are); (b) the request pump has no read time (TU3 waits for each read, so its swaps land later),
  runs Sim on the Pres grid and leaves out the Tex stream's requests (which share the one-request slot in TU3); (c) what loads the San
  Van pack's `DIST_AGParkProxy` stream (no world row names it) is not traced; (d) the texture stream keeps its own focus logic (same
  focus point) and its own request order.
