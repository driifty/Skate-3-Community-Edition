# Skater XL maps, read in place (Community Edition)

HOST feature, not TU3. A player's Skater XL maps (Unity 2019.3 scene bundles from mod.io or the Skater XL map folders) are
loaded as custom maps: the game reads the bundle at every load and builds the same `assets::custom_map::File` a `.blend` map
becomes, so drawing, collision, grinds, spawns, the map list and the custom-map menus all work unchanged. Nothing of a map is
converted, cached or copied into the repository; the files stay where Skater XL keeps them.

User decisions (2026-11-25): go ahead with a playable prototype; map C# DLLs do not matter (maps that ship one lose what it
adds); HDRP-like looks and parallax occlusion mapping only on the better-graphics path (the Graphics Overhaul mod).

## Where the code is

| Part | File |
|---|---|
| UnityFS bundle, SerializedFile, type-tree values, LZ4, LZMA | `assets/include/skate3/assets/unity_bundle.hpp`, `assets/src/unity_bundle.cpp` |
| Scene to custom map (render, collision, rails, spawns, lights) | `assets/include/skate3/assets/skaterxl_map.hpp`, `assets/src/skaterxl_map.cpp` |
| Loading, listing, map pictures | `viewer/src/custom_map_world.cpp` (`is_skaterxl_map`, `custom_map_name`, `skaterxl_map_folders`) |
| BC4 / BC6H / BC7 textures | `GpuTextureFormat` (`assets/.../xenos_texture.hpp`), `vk_format_of` (`renderer/src/vk_renderer.cpp`) |
| Crunched textures | `assets/src/unity_crunch.cpp` (`unity::crunch_unpack`) with Unity's transcoder, `third_party/crunch` (zlib) |
| Surface Detail (Graphics Overhaul) | `custom_map::Material` normal / mask / height, `SkateMaterial::host_detail_*`, `visual_material_flags::host_detail`, `map.frag` `host_detail` |
| Baked lighting (lightmaps as occlusion) | `skaterxl_map.cpp` ("baked lighting"), `assets/src/bc6h.cpp` (`decode_bc6h_block`, CPU BC6H_UF16) |
| Colour grade (HDRP Volume profiles) | `skaterxl_map.cpp` ("colour grade", `custom_map::ColourGrade`), `viewer/src/custom_map_world.cpp` (`custom_map_grade_lut`), `debug_viewer.cpp` (`COLOUR_GRADE`) |
| Checks | ctest `unity_bundle_tests` (codecs); `skate3_skaterxl_inspect <map> ...` (real maps, prints counts, winding checks and a checksum of the loaded map; `--lightmaps` the baked-lighting setup, `--dump-lightmaps DIR` the occlusion images, `--shaders` each shader's property names, `--volumes` the post-processing stack, `--bake` the collision bake); `SKATERXL_TIMING=1` / `SKATE3_BAKE_TIMING=1` time each part of the load / bake |

Start the game on one like a custom map: `skate3_deck_viewer retail "<Documents>\SkaterXL\mod.io\mods\<id>\<map file>"`.
The game lists every map in the linked folders (config.ini `[maps] skaterxl_maps`, one folder deep) with the custom maps
(`find_custom_maps`). Since 2026-11-29 it no longer reads `Documents\SkaterXL\Maps` / `mod.io\mods` by itself (user: linking
that folder listed every map twice).

## What a map file is (INFERRED from the files; four maps surveyed: Palm Lane, Skatepark Tampa 2023, Primitive Skatepark, 116 Highschool)

- A UnityFS bundle (format 6, Unity 2019.3.5f1 / 2019.3.15f1) with three nodes: `BuildPlayer-<scene>.sharedAssets` (meshes,
  textures, materials, shaders), `BuildPlayer-<scene>` (the scene) and `.resource` (audio). Newer maps pack 128 KB LZ4HC blocks;
  older ones (2019.3.5) one LZMA block for the whole bundle (Palm Lane: 147 MB, read in ~5.6 s by our decoder).
- SerializedFile format 21, platform 5 or 19, type trees kept in every file seen: objects are read field by field through their
  own tree (`unity::Value`). Unity's built-in type-name table (107 strings) is embedded; it was read from Skater XL's
  UnityPlayer.dll (the offsets with bit 31 set index it).
- Meshes are inline (no streaming), uncompressed, 16-bit indices (a few 32-bit). Vertex channels 0 position, 1 normal, 2 tangent,
  3 colour, 4 uv0, 5 uv1 (lightmap), 6 uv2; streams laid out one after another, each aligned to 16 bytes. Scenes use Unity's
  static batching: a renderer's `m_StaticBatchInfo` names its submeshes of a combined mesh whose vertices are in world space.
- Textures: DXT1 / DXT5, BC4, BC5, BC7, BC6H (lightmaps, skies) and **Crunched** DXT1 / DXT5 (Unity's crunch). Palm Lane is
  all Crunched, Tampa mostly; Primitive and 116 Highschool hardly any.
- Materials: HDRP/Lit (`_BaseColorMap`, `_BaseColor`, `_NormalMap`, `_MaskMap`, `_HeightMap`) or the Skater XL map tools'
  Shader Graph (`T_MainColor` x `C_MultiplyTMainColor`, tiling `V_TilingOffsetMainColor`, `T_MainNormal`, `T_MainRgMtAo`,
  vertex-colour blend layers `T_BBL*` / `T_GBL*`; keyword `E_TYPESHADER_SIMPLE` = the flat colour `C_SimpleColor`).
- Skater XL's layers (its `globalgamemanagers` TagManager): 12 Grindable, 13 GrindTriggers, 16 Coping, 21 NoCollision,
  22 Props, 23 CopingDetection, 25 MapEditor. Tags from 20000: Concrete, Wood, Metal, SpawnPoint, AutoRevert,
  AutoPumpAndRevert, Grind_Concrete, Grind_Metal, Surface_Concrete, Surface_Wood, Surface_Brick, Surface_Tarmac,
  AutoRevert_Concrete, AutoPumpAndRevert_Concrete, Surface_Grass, Decal, Movable, GrindableSpline. (Maps are built from the
  mod tools' project, which has the same lists; a map made elsewhere could number them differently.)
- Grinds: Dreamteck Splines `SplineComputer` components (points in world space when `_space` is 0; type 3 linear in every map
  seen), objects named `GrindSpline...` under a `Grinds` object whose children are the points (older maps), or Skater XL's own
  `SkaterXL.Map.GrindSpline` (its point list; Hawaiian Vacation, Locks Docks, ZAVA, Aperture, bws). Which of them grind, and
  where the line is: "Grind lines" below.

## How it becomes a custom map

- Unity is left handed (+Y up, +Z forward), the game right handed: z is negated. Unity's front faces wind clockwise; after the
  mirror the triangles are turned round (not for an object whose matrix mirrors already). Checked: Tampa's drawn triangles agree
  with their vertex normals on 99.7 % of their area (`skate3_skaterxl_inspect`).
- Drawn: active, enabled MeshRenderers that are not shadows-only, LOD 0 of each LODGroup, materials' colour texture with its
  tiling baked into the UVs, the colour (gamma, squared to linear for `custom_map::Material`), alpha test / blend, two-sided
  materials as an extra reversed triangle. Textures go to the GPU in their stored format and mips (`custom_map::Texture::original`),
  levels above 4096 texels left out (`LoadOptions::max_texture_size`); Crunched ones are transcoded to DXT at load with Unity's
  own crunch decoder. Materials whose shader is Skater XL's fog cards (`Shader Graphs/MasterFog_v1`: the white light cones),
  its unlit light cards (`XL_UnlitLight`), additive, particle or hidden shaders are left out (the shader's name is its
  `m_ParsedForm.m_Name`); vegetation, leaf and `XL_MasterAlpha` shaders are cut out.
- Solid: active, enabled, non-trigger colliders off the trigger / editor layers: mesh colliders' triangles, boxes, capsules and
  spheres tessellated. Surface from the tag (Wood / Metal / Brick / Tarmac / Grass / Concrete), else the physic material's or the
  object's name, else concrete; `custom_map_collision` turns it into the surface word. A respawn floor 20 m under the lowest
  solid triangle.
- Rails: the grind splines' points (Bezier / Catmull-Rom sampled every 0.25 m), deduplicated, then fitted onto the collision
  ("Grind lines" below). They are authored rails: the skater works out rail / ledge from the collision around them.
- Spawns: objects tagged SpawnPoint (Unity forward = the marker's heading). Lights: point and spot lights for the Graphics
  Overhaul's night lamps. Sky: University's (as a custom map without `s3_sky`).
- No SpawnPoint (38 of the user's 99 maps): the loader finds a start where the skating is: the flat solid faces (2 m^2 of cross
  product or more) nearest in x / z to the middle of the rails' points, within 3 m above / 4 m below the rails' median height, 2.5 m
  from every rail, 2.5 m clear above it and 1 m around it, the same floor 1.5 m around it; facing the middle. Checked in hidden
  runs (Applewood Park: the plaza; BigCity_Remake: a sidewalk). The custom-map path's own rule is the retail converter's
  (`converter_spawn`), which stood Applewood's skater on a structure 18 m up.
- Only the scene's own file counts for renderers, colliders, behaviours, lights and terrains: `.sharedAssets` holds the assets the
  scene uses, prefabs among them (a terrain's tree prototypes), which were drawn at their own origin before this rule.
- In the game's menus every Skater XL map is listed in Challenge Map > Locations under one category, **Skater XL Maps**
  (`MapDistrict::group`, `MissionHost::populate_map`); a map whose only row is its Start is that row itself.

## Terrains (user: "your missing terrain rendering")

Unity Terrain components (class 218) and their TerrainData (156), read through the type trees (`skaterxl_map.cpp`, "terrains"):

- Height map: `m_Heightmap.m_Heights` (SInt16, 0 .. 32766 = 0 .. `m_Scale.y` metres) over `m_Resolution`^2 samples, `m_Scale.x / z`
  metres apart; the samples run along x first. Checked on every terrain with trees: the trees' normalised heights match the
  height map read that way to ~1e-5 (and are off by 0.004 .. 0.07 read the other way). Holes: `m_Holes`, a byte a cell, 0 = hole.
  The terrain stands at its object's position (Unity neither turns nor scales terrains).
- Drawn and solid (TerrainCollider, class 154) as one grid: cells at least 0.5 m across and at most 512 a side, holes left open.
- Colour: the layers (`m_SplatDatabase.m_TerrainLayers`: diffuse, tile size / offset, diffuse remap; or the older `m_Splats`)
  blended by the control maps (`m_AlphaTextures`, four layers' weights each) into ONE texture over the terrain at load (~12 cm a
  texel, 4096 a side at most), in linear light, each layer read at the mip level of a baked texel's footprint (CPU BC1 / BC3
  decode; a BC7 layer has no CPU decoder and bakes grey). HOST: Unity blends per pixel with the layers' full detail; the custom-map
  path draws one texture a triangle, so near the camera a terrain is softer than in Skater XL.
- Trees: `m_DetailDatabase.m_TreeInstances` (0 .. 1 terrain space, width / height scale, rotation about y) place copies of their
  prototype's prefab (`m_TreePrototypes[].prefab`; the LOD group's first level), at most 3 M triangles of trees a map. Detail
  meshes and grass (`m_DetailPrototypes`) are not drawn; tree colliders are not solid.
- Seen in the user's maps (2026-11-25 survey): Bralunit Lane (1 km, 2 layers), Applewood Park (7 terrains, 5,255 trees), Cardiff
  Skatepark (6 layers, 1,202 trees of 6 kinds) ...

## Surface Detail (the Graphics Overhaul's better-graphics path; user: "hdrp is goated so if we can support POM")

HOST display choice, drawn only when the Graphics Overhaul mod is on and its **Surface Detail** toggle is on (default on;
storage `surface_detail`): `HostGraphics::surface_detail` -> `HostLighting::surface_detail` -> `ShadowUniform::host_atmos[3]`
(a component nothing used: the uniform block does not grow; the lighting branch's additions to it are untouched).

- Data: `skaterxl_map.cpp` reads the normal map (`_NormalMap`, `T_MainNormal`, `_BumpMap`), the mask (HDRP `_MaskMap`: R metallic,
  G occlusion, A smoothness; or the graph's `T_MainRgMtAo`: R roughness, G metallic, B occlusion) and HDRP's `_HeightMap` when
  its displacement mode is 1 (vertex: drawn as POM `_HeightAmplitude` deep) or 2 (pixel, HDRP's own POM: `_HeightPoMAmplitude`
  cm), at most 10 cm. They ride `VisualMaterial::normal`, `::specular` and `reserved[0]` (height id | depth in mm << 16), flag
  bit 31 `host_detail` (since the merges with main of 2026-11-26; the graph's mask layout: reserved[0]'s bit 31).
- Shader (`map.frag`, before the texture fetches): the UV gradients over the surface from screen derivatives (no tangents
  needed: custom maps have none, and the frame follows the UVs whatever the mirror did), then parallax occlusion: a linear
  search along the view ray in the height map (8 steps looking straight down .. 24 grazing) and a secant step. The colour (the
  native `environmentdiffuse` program's `inputs[0]` and the stand-in fetch) is read at the parallax UV. In the custom maps'
  live lighting (`host_dynamic`): the normal map (x = red x alpha: Unity's DXT5nm and BC5 / RGB both read right; y along +v)
  replaces the lighting normal, the mask's occlusion dims the sky's share, and a normalized Blinn-Phong sun highlight (gloss
  from smoothness, f0 0.04 .. 0.5 by metallic, the cascade shadow on it) is added through the game's tone curve.
- Which maps have what: Palm Lane 20 normal maps, 16 masks, 11 height maps (2 cm); Tampa / Primitive normal + RgMtAo on most
  materials, no height maps.

## Measured (Release, this PC)

| Map | load (all textures) | drawn | colliders -> solid after the bake | rails | textures (GPU) |
|---|---|---|---|---|---|
| Skatepark Tampa 2023 (LZ4HC) | 0.8-1.4 s | 551 renderers, 129 k tris | 283 (30 k tris) -> 13,183 | 110 | 117, 102 of them Crunched (293 MB) |
| Primitive Skatepark (LZ4HC) | 0.7 s | 232 renderers, 206 k tris | 178 (20 k tris) -> 8,678 | 43 | 75 (233 MB) |
| Palm Lane (LZMA) | 6 s | 209 renderers, 187 k tris | 39 (55 k tris) -> 26,166 | 31 | 71, all Crunched (220 MB) |

Hidden runs at each map's own spawn (`--hidden --mute-audio --no-controller --physics-mode easy`, the dev viewer, Graphics
Overhaul on and off): all three load and the skater stands on the floor; screenshots checked by eye. ctest 227 / 227 (with
`unity_bundle_tests` and `mods_builtin`'s new Surface Detail checks).

What the screenshots taught (fixed): Skater XL's fog cards (`MasterFog_v1`) drew as solid white cones; the tree leaves of
`WorldSpaceTrees/HDRP_TreeLeafSwitcher` keep their colour in `_Albedo_MaskA`; most of Palm Lane's ground uses HDRP triplanar
mapping (`_UVBase` 5, `_TexWorldScale`): the UVs are made from the world position along each face's main axis; Primitive's
floors use `MasterShaderStandard_v1_2`, a graph whose properties have generated names (`Texture2D_694A07B4` ...), so the
textures are told apart by their own names (the mod tools' `_CC` colour, `_NP` normal, `_RgMtAo` mask).

## Heavy maps (2026-11-26)

- Where the triangles were (`SKATERXL_DIAG=1` in the environment: the inspector / game log lists the meshes the drawn triangles
  come from): vegetation in LOD groups drawn at LOD 0 everywhere. The Courts NYC: 16,553 copies of one bush at 8,750 triangles
  (145 M of 163 M); Bralunit Park and Lane: 85 elderberries at 200,000 (17 M of 28.8 M).
- HOST LOD choice (`skaterxl_map.cpp` "LOD groups"): one level per group for good (Unity changes level with distance). The first,
  unless the map would pass 8 M triangles: the groups whose drawn level costs most step down one level at a time (never into a
  level with no mesh, a billboard); still over, the groups that would look smallest from the skating (the spawn, else the middle
  of the grindable / coping objects; distance / LODGroup m_Size, as Unity's screen-size cull) are left out. Costs come from the
  meshes' submesh index counts (no vertices decoded for a level that is not drawn). The Courts: 163 M -> 8 M (49,233 steps, 17,807
  groups left out); Bralunit Park and Lane 28.8 M -> 8 M; South Florida 10.6 -> 8 M; Tampa and the light maps untouched.
- Collision bake: the custom maps' bake (`bake_world_collision`, src/park_collision.cpp) spent its time in the vertex weld, where every
  triangle's own three vertices (a corner 6 to 16 times over) were compared with each other per cell: Bralunit Lane 114 s of 118 s.
  `distinct_weld` merges exact copies first, then park_fuse_weld on the distinct positions (the skate.Park bake keeps TU3's weld
  as it was). Bralunit Lane 118 -> 9.9 s, Applewood 11.7 -> 1.5 s, The Courts 11.4 s (its game load 182 -> 32 s). Not bit-identical:
  the old pass, with the copies, carried merges further along chains of near points (Applewood keeps 164,525 solid triangles
  instead of 159,872); both welds within 2 cm. `SKATE3_BAKE_TIMING=1` prints each stage's time; `skate3_skaterxl_inspect --bake`
  runs the bake on a map.
- Found starts take only faces whose solid side is up (collision is one-sided; The Courts' first found start was a ceiling's top).

## Baked lighting (2026-11-26; user: "the rendering of the custom maps is kinda flat, it looks wrongly lit")

- Survey (`skate3_skaterxl_inspect --lightmaps`, all 99 of the user's maps): 55 ship lightmaps (LightmapSettings `m_Lightmaps`,
  scene file; textures in `.sharedAssets`): BC6H (format 24) mostly, RGBAHalf (17) on some; from 1 x 64^2 (Palm Lane) to 1938 x 256^2
  (116 Highschool) and 51 mostly 4096^2 (Applewood). Directional lightmaps on most, shadowmasks on 13. The enabled directional light
  (the sun) is Mixed (`m_Lightmapping` 1) with `mixedLightingMode` 0 (Baked Indirect) or 2 (Shadowmask), or Realtime: no map
  bakes its sun's direct light (no Subtractive). So a lightmap holds the sky's and the bounced light only.
- Use: the game keeps its live sun and shadows; each lightmap becomes the occlusion a custom map's lightmap slot already means
  (map.frag `host_dynamic_light`: `occlusion` dims the sky's light, `crease` takes the sun out of deep creases). Luminance divided
  by the map's open-sky level (the 90th percentile of every lit texel's luminance, from every other block), clipped to 1, square
  root stored as BC4 (the renderer swizzles BC4 to grey). Texels with no light (atlas space, holes the lightmapper left: shown as
  open sky they were bright blotches on shaded walls) filled from lit neighbours (16 passes), then the lightmap's median.
  Above 128 M texels per map every lightmap is drawn at 1/2 (1/4 ...): Applewood 515 M -> 61 MB of BC4.
- A material drawn with a lightmap is copied per lightmap (`custom_map::Material::lightmap` is per material); the vertex's
  lightmap UV is uv1 (uv0 when the mesh has none, as Unity) x `m_LightmapTilingOffset.xy` + `.zw`. Static batches already
  carry atlas UVs (BigCity: 15,064 of 15,330 batched renderers inside their rectangle untransformed): tested per renderer.
  Terrains: the heightmap UV x their own tiling / offset. Tree instances (prefab parts) have none.
- CPU BC6H decoder written from the format's description (14 modes, 32 partitions); checked by eye on Applewood's atlas (smooth
  charts, no broken blocks). Load cost: Applewood 1.5-2.3 s (33 lightmaps), BigCity 0.9 s, Summerdale 1.2 s.
- Seen (hidden runs, `SKATERXL_NO_LIGHTMAPS=1` for the same build without): shaded walls, bench undersides, step faces and
  foliage darker (Applewood, BigCity: clearly less flat); open sunlit parks barely change (Summerdale, Cardiff's one 256^2 map).
  Summerdale's concrete was white either way: its graphs' colour textures were not found (fixed: "Shader Graphs by their own
  names" below), not the exposure.

## Foliage (2026-11-26; user: "some alpha cards for foliage ... looked off ... not doing alphas at all")

- `SKATERXL_DIAG=1` prints every material: shader, the alpha drawn (0 opaque, 1 cut out, 2 blended), cutoff, two-sided, the
  colour texture's format (or the texture slots when none was found), render queue, keywords, the alpha-related floats.
- Survey of the 99 maps: most foliage was right (HDRP `_ALPHATEST_ON`; NatureManufacture's foliage too). Wrong: Shader Graph
  foliage whose colour slot has a generated name and whose texture names the suffix rule missed ("Oak Branches [Albedo] [Alpha]",
  "Albedo_2K__...", "maple_leaves_2_color 1", "T_Poplar_leaves_BC", "Bush_01_BC_SNOW", "GreenBush_Albedo_Opacity"): no colour
  texture, so a flat colour with alpha 1 and nothing cut away (Bralunit Park and Lane's elderberries and grass: white card
  shapes). Now: the graphs' colour slots by name (Texture2D_694A07B4 master graphs, 85643C7C Tree_Leaves, C2A11FA4 bral_shader,
  29A378BB WN_Vegetation / LeavesSH, E5E3FA3E Vegetation 1.0, A56E14B shaderVegetation_1, Texture2D_Color decals; HDRP/Unlit's
  _UnlitColorMap), then texture names by word (albedo, basecolor, basemap, color, colour, diffuse, bc, cc, d; never a normal).
  See-through materials with no colour texture: 215 -> 192 (the rest: water graphs and plain-colour HDRP/Lit, no texture by design).
- A cut-out shader by name ("cutout", "alphacut", leaf / leaves / foliage / vegetation, masteralpha; not bark / trunk) is cut
  out even when its name also says transparent (Legacy Transparent/Cutout/Soft Edge Unlit: Salaj MMC's bushes were blended).
- Impostor shaders left out (an impostor card shows one frame of its atlas per view; drawn whole it is a grid).

## Load time (2026-11-26; user: "large maps like Berlin take at least a minute to load")

Measured with the menu's own path (Challenge Map > Locations > search > Teleport, hidden, warm file cache) and the inspector:
BerlinXL from Teleport to the first skating frame 16.5 s -> 4.8 s; the game's own start into University ~11 s -> 6.1 s. The
map reader alone (`SKATERXL_TIMING=1` logs each part): BerlinXL 2.2 -> 1.0 s, The Courts NYC ~14 -> 5.8 s, BigCity 5.7 -> 3.1 s,
Bralunit Lane 3.4 -> 1.1 s. Each step, with what was slow:

| Step | Was | Now | Change |
|---|---|---|---|
| Collision bake (`bake_world_collision`) | Berlin 6.1 s, Bralunit Lane 10.9, BigCity 8.8, Summerdale 8.2 | 1.3, 2.3, 3.0, 1.8 | `park_fuse_weld`: 27 hashed neighbour cells a vertex -> the 1 or 2 a side the tolerance reaches, cells sorted with a flat table, partners found on 16 threads; `distinct_weld` one pass over a flat hash; resting edges and vertex disable on threads; the incident lists one flat array. Same partners, same order: stats identical on 5 maps, `park_collision_tests` (reference weld on 24 clouds) and `world_collision_bake_tests` pass |
| Map pictures for the map lists (every load) | 3.3 s (106 PNG / JPG decodes) | 0.5 s (first: 0.9 s) | `custom_map_pictures`: decoded once a run (kept by image file and time), the first batch on 8 threads |
| Texture upload | 1.76 s | 0.22 s | the loading screen drawn at most every 33 ms (a frame after every 16 MB batch was most of it) |
| Street-lamp scan (Graphics Overhaul) | 0.77 s | 0.13 s | `find_host_lamps`' rays on threads, finds in triangle order (same 668 lamps) |
| Reader: textures and meshes | read one at a time, every mesh parsed twice | read ahead on 16 threads | renderers, submesh counts (every level's when past the 8 M budget), meshes and the materials' textures read ahead; `texture()` / `mesh()` take them with the same counts and messages |
| Reader: bundle blocks | decoded inside the bundle's lock | decoded outside it | a block is in the cache as its future from the start (no block decoded twice) |
| Baked lighting | 8 workers | 16 | the result does not depend on the count |

The reader's output is unchanged: `skate3_skaterxl_inspect` prints a checksum of the loaded map (mesh, materials, texture
pixels, collision); identical before and after on Bralunit Lane, Applewood, BigCity, Summerdale, BerlinXL and The Courts.
Not reproduced here: the user's "at least a minute" (this PC, hidden runs, warm cache: 16.5 s before the changes).
All 99 maps after (inspector `--bake`, while another build ran): every one loads and bakes, none has a texture not drawn. Still
slow: LZMA-packed maps (one block for the whole file, decoded at open by the own decoder at ~30 MB/s: The Town 39 s of 40, also
Architectural Dreams, Farm, Park Rosemont ~25-30 s) and suburbs_bykarkurr's 6.8 M collision triangles (bake 50 s: weld 34.5 s
over 19.7 M positions, edge matching 9.7 s).

## Shader Graphs by their own names (2026-11-26; user: "Def look why that concrete shows up pure white")

- Summerdale Park's floor, walls, grass and marble use Bralunit's "UV World" graphs (Tiles, Stones, Wood, Marble, DirtGrass,
  Glass, MetalTiles): slots Texture2D_DAAFAFBE, 28528A1A, 79F26FEB and a float Vector1_95A3B5CE; texture names with no colour
  word ("Stones_3", "Wood_1"). No colour texture was found: the material's plain white.
- A shader's properties carry the names its material inspector shows (`m_ParsedForm.m_PropInfo.m_Props`: m_Name, m_Description):
  `skate3_skaterxl_inspect --shaders MAP` prints them. UV World: "Top", "Sides", "Normal Map", "Scale" - a triplanar mapping by
  world position, repeating every 1 / Scale metres.
- The reader (`material()`, after the slot list and the texture-name words): still no colour, the slot whose description names a
  colour (albedo, base color, diffuse, color ...), else "Top" (then "Sides") of a world-mapped graph, else a plain "Texture" /
  "Main" / "Base"; never a normal, mask or other map; a described normal map is taken too. Top / Sides with a "Scale" (or "Tiling")
  float: drawn as HDRP's triplanar mapping (`uv_mode` 5, `world_scale` = Scale) with the Top picture.
- Summerdale's 33 normal maps are RGB565 (Unity format 7, saved uncompressed; "not drawn" before): read as BC5 (x, y; each mip
  level, BC4 blocks by the lightmaps' encoder) when the name says normal, else RGBA8; R8 (63) as grey.
- Before / after (spawn): pure white floor -> grey stone tiles, wood walls; 479 -> 700 MB of textures (the normal maps).

## Colour grade (2026-11-26; user: "Lighting still kinda looks flat ... somethings missing")

- Survey (`skate3_skaterxl_inspect --volumes MAP`: the HDRP Volumes, their profiles and components; all 99 maps): 98 have
  post-processing. Exposure 93, Fog 89, Bloom 62, AmbientOcclusion 62 (intensity mostly 0.5..1.5, radius ~2 m), ColorAdjustments
  41, Vignette 40, WhiteBalance 38, Tonemapping 35 (ACES on 35 components, Neutral 3, Custom 4, None 3), ShadowsMidtonesHighlights
  16, LiftGammaGain 13, SplitToning 12. The Volumes are mostly local boxes round the park (BigCity: two, isGlobal 0).
- Drawn now: the colour grading (ColorAdjustments contrast / saturation / hue shift / colour filter, WhiteBalance, LiftGammaGain,
  SplitToning; overridden values only, Volumes in priority order) as the post effect's 32^3 colour lookup (`custom_map_grade_lut`,
  bloom.frag stage 5, in place of the district's cube, which is missing anyway: `COLOUR_GRADE off ... cc_financial.rgb`). HDRP
  grades linear light before its tone mapping; here the game's image is taken back to linear (2.2), graded in HDRP's order
  (LMS white balance, LogC contrast about 0.4135884, ...) and returned, past 0.8 rolled off. INFERRED equivalence. BigCity
  (+10 saturation, gamma -0.11, gain +0.14, warm 3): a little more contrast and colour; BerlinXL (+11 contrast, +9 saturation,
  warm 21); Summerdale (-5 contrast).
- Not drawn: the tone mappers (ACES on most), ShadowsMidtonesHighlights, ColorCurves, ChannelMixer, the maps' exposure, fog and bloom.

## Ambient occlusion (2026-11-26; user: "Ambient occlusion", after the colour grade)

- What the maps ask for: HDRP's AmbientOcclusion (GTAO) in 62 of the 99 profiles; intensity mostly 0.5..2, radius 0.6..2 m (HDRP
  defaults 0 / 2 m). Read with the colour grade (`custom_map::ColourGrade::ao_intensity` / `ao_radius`) into
  `FrameParams::ambient_occlusion` (debug_viewer.cpp `AMBIENT_OCCLUSION`); drawn with the Graphics Overhaul's **Ambient Occlusion**
  (Renderer Settings, after Surface Detail; on by default; `HostLighting::ambient_occlusion`).
- HOST screen-space pass (`renderer/shaders/ambient_occlusion.frag`, vk_renderer.cpp `record_ambient_occlusion`), after the scene
  pass and before bloom: the scene depth (stored when single-sampled, else resolved into `park_depth_image` as for the park post
  effects) read back to positions round the camera (the view-projection with the camera folded in, inverted in the shader);
  12 samples in a cosine hemisphere about the normal taken from the depth (the nearer neighbour on each axis), turned per pixel
  by interleaved gradient noise; a sample is occluded where the scene is nearer than it, less the farther the occluder is from
  the pixel; at half size into R16G16 (occlusion, distance), a 9-tap depth-aware blur across and down, then the full image
  multiplied by `open ^ intensity` (a multiply-blend pipeline; the image holds display values: `^ (1 / 2.2)`), four half-size
  texels weighted by distance. The radius is clamped to 0.1..4 m and to 80 pixels of a 1080-line image; gone by 80 m.
- INFERRED calibration: x 2.5 on the intensity (this estimate occludes less than HDRP's horizon-based GTAO; matched by eye on
  BigCity's trees, curbs and poles). HDRP applies AO to indirect light (and half the direct); this multiplies all of the image.
- Not drawn with the park post effects (set 286), in the skater photo's targets, or outside the lit view. `SKATE3_AO_INTENSITY=x`
  (environment) overrides the strength (a comparison aid: 0.0001 = as off, 8 = exaggerated); the log says `AMBIENT_OCCLUSION drawn`.
- Seen (hidden runs): BigCity, BerlinXL, El Sereno, Embarcadero (tree canopies, curbs, pole and cone bases, the board's contact,
  under ledges); no validation messages with and without MSAA. One BigCity run of nine lost the device 3 frames in (VkResult -4:
  the early-load loss seen once before AO existed, on Applewood); the other eight, AO on and off, ran clean.

## Grind lines (2026-11-29; user: "alot [of splines] are placed too low and so sliding doesnt actually work", "some splines dont have collision underneath")

What Skater XL itself does (INFERRED from its own managed code, read without running it: a reflection-only IL listing of
`SkaterXL_Data\Managed\Assembly-CSharp.dll`, `SkaterXL.Map.dll`, `SkaterXL.Core.dll`):

- A grind starts when the board's trigger (`GrindTrigger.OnTriggerEnter / Stay`) meets a collider whose object's layer is
  Grindable (12) or Coping (16) (`LayerUtility.IsGrindable`, mask of the two). The grind's line is that collider's
  `SplineComputer`, else the nearest one up its parents (`GetComponentInParent`); the board then follows the spline
  (`TriggerManager.spline`, `SplineComputer.Project / Evaluate`). A spline with no such collider on it or below it is not a
  grind: fairy lights, cables, mesh-generator splines (Applewood's "Fairy Light Group" were read as rails before).
- `SkaterXL.Map.GrindSpline` (map tools): `splinePoints` = {point, normal} in the object's space. At load
  `InternalGrindableUtility.PrepareGrindSplines` gives it a linear SplineComputer through `TransformPoint(point)` and
  `SetLayersAndMaterial` puts it and its children on Grindable (Coping when `allowRollIn`) with a PhysicMaterial of `friction`.
  Its children are the box / capsule colliders the editor hung from the line (`GetBoxColliderFor`: LookRotation(next - point,
  normal), centre point + rot (offset.x size.x / 2, offset.y size.y / 2, length / 2)). The loader read those CHILDREN'S
  positions as the line (lower than the line, segment middles): Hawaiian Vacation's 86 "low" lines, Locks Docks 36 of 45, ZAVA
  19 of 25, Aperture 10 of 14, bws 9 of 13.
- `CustomMapGrindablesCreator` (older maps): under the scene's `Grinds` object, every object whose name holds `GrindSpline` with
  two or more children becomes a linear SplineComputer through the children's positions, with TRIGGER boxes (or capsules, name
  holding "Round") `grindableColliderSize` square hanging from the line (centre forward length / 2 + down size / 2): nothing solid.
  It also tags grind-layer colliders Grind_Metal / Grind_Concrete when a map has no "Grind_" tag, and, when a map has nothing on
  the Coping layer, moves SplineComputers that run along a transition (TransitionDetection) onto Coping.
- Skater XL's board follows the spline wherever it is: a line inside its box, a few cm over it, or with nothing solid under it
  (only triggers, or a collider left at the world origin: Hopes Plaza's capsule at scale 0.005) still grinds there.

What the game's grind needs (TU3, `tools/deck_viewer/grind_core.cpp` prepare_surface / resolve_surface): the line is where the
trucks ride, and the cross-section is read from the collision round it: probes 9 cm either side reaching 4 cm up and down
(both hit = blocked), the truck-distance probes either side, one at the line +-4 cm, and one 9 cm above the line across it (a
hit = blocked). So a line 4 cm inside its box, or 7 cm over a ledge, or over nothing, does not slide.

HOST (`skaterxl_map.cpp` "grinds" and `fit_rails_to_collision`):

- Lines: SplineComputers on an active object with an enabled collider on it or below it (a Grindable / Coping one in all but 31
  of the user's splines; those 31 have theirs on another layer and are grinds by their names: "bench", "bowl", "kinked.box";
  Skater XL would make them Coping only along a transition); GrindSplines from
  their own points (their SplineComputer, if the map has one, is skipped); `Grinds` / `GrindSpline` children as Skater XL takes
  them. Inactive objects are left out (1,026 inactive spline objects were read before).
- Onto the collision: every 0.25 m of a line, the offset to the up-facing solid face within 6 cm across (up to 30 cm when the
  point is under one, else down to 10 cm; within 1 cm = on it). The line moves as one by the median offset when at least half its
  points have a face in reach and the median is more than 1 cm off; a point takes its own offset when it is within 3 cm of the
  median (the line follows its face), else the median. Straight runs are simplified again (5 mm).
- Collision under bare lines: each 0.25 m piece whose ends and middle have no solid triangle within 5 cm gets a bar of collision
  hanging from it (top face through the line, 5 x 5 cm, one box every 0.5 m at most; surface from the object's tag or name,
  metal otherwise), as Skater XL's tools hang boxes from their lines. Not drawn. One 9 m box along a slanted line broke the grind
  (2 ticks, then a pop: the contacts on 5 cm x 9 m faces); 0.5 m boxes grind like ordinary geometry (the bake drops the faces two
  boxes share).
- Checks: `skate3_skaterxl_inspect --rails | --rails-verbose MAP` (each line against the solid: on the top face, under it,
  over it, nothing near); `--probe X,Y,Z MAP` (the solid triangles within 0.6 m of a game-space point; with `--bake`, of the baked
  collision); `SKATERXL_RAIL_DIAG=1` logs each spline object (layer, tag, components, colliders, whether it grinds) and each
  fitted line (RAILFIT).

Measured (2026-11-29, all 105 of the user's map files, 103 with grinds; a line's median height over the nearest top face within
6 cm across, every 0.25 m):

| | under the top face (< -2 cm) | on it | over it (> 5 cm) | no top face | nothing solid within 60 cm |
|---|---|---|---|---|---|
| before | 449 | 23,493 | 348 | 722 | 622 |
| after | 12 | 24,476 | 9 | 12 | 6 |

After: 379 lines raised, 204 lowered, 620 given bars (4,035 m; Glenora 1,670 m: its world-space splines lie apart from their own
boxes, a metre to the side and higher, and Skater XL grinds the spline). Hidden grind runs (the game, Easy, the deck launched at 7
m/s along a line from 8 cm over it, or dropped from 35 cm as from an ollie; `POS` states 400..405): Hawaiian Vacation's GrindSpline
ledge 101 of 102 ticks in a 50-50; BerlinXL bars: straight metal 90 ticks (the whole 10 m), slanted concrete 64, a curved 43-point
round rail 72, a round rail dropped onto 20 (50-50, then 5-0); Glenora's bar dropped onto 34 (to its end); a slanted ledge on the
map's own collision 65. A start on the rail itself (no air) sometimes left a slanted thin bar at once: the test's start, not the
bar (the same rail dropped onto grinds).

## Open

- Load time: LZMA maps (~30-40 s, the decoder's speed; a single LZMA stream cannot be split) and suburbs' collision (50 s).
- Lighting: the ACES tone curve; no specular sky reflection, and materials without a mask map have no
  smoothness (HDRP's `_Smoothness` / `_Metallic` floats unread); maps without lightmaps (44 of 99) have no baked occlusion; the
  lightmaps' colour (bounce tint) and directional / shadowmask textures unused.
- The graph's vertex-colour blend layers (`T_BBL*` / `T_GBL*`: a second / third surface painted in by vertex colour) and its
  `T_BBlendHeight` / `T_GBlendHeight`: not drawn (the base layer only).
- Texture memory for city-size maps (116 Highschool: 2.4 GB of textures).
- Not supported: map DLLs, scripts (`MeshDecal`, animated props), particles, VFX, HDRP volumes, terrain.
