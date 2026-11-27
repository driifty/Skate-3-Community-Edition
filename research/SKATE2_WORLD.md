# Skate 2's San Vanelona in the Skate 3 port (branch skate2-world, cut from online)

User (2026-11-17): "can we also rearrange the challenges to be retail and then a tab for skate 2 challenges we already have the
files so why not let me load the skate 2 map files too so i can play it all". This branch: San Vanelona read at run time from the
user's own Skate 2 data, and a "Skate 2" tab on the Online Challenge Map with Skate 2's own online games. (The retail
rearrangement of the Skate 3 lists is the online branch's.) Research notes: side-session notes `s2world*.md`.

Labels: RECOVERED = read in code / data or run; INFERRED; PROVISIONAL = a stand-in to replace.

## 1. Where the world is (RECOVERED)

- The Skate 2 data folder (`skate 2 data\data`, found by `assets::find_skate2_data`: env `SKATE2_DATA` (the deck viewer sets it
  from config.ini `skate2_data`), else a `skate 2 data\data` folder up the tree) holds the whole city as ONE world stream, `BAM`,
  in `content\worldbam.big` (BIG4, 2.45 GB, 920 entries). `content\world\` is empty, on the disc too (the ISO's
  data/content/world is an empty folder; the disc image is a plain XDVDFS at partition 0).
- Stream files, the same set and formats as a Skate 3 `worldDIST_<D>.big` district: `data\content\world\stream\BAM\`
  `BAM_{Pres,Sim,Tex}.{xmm,xst,xss,xsm}` (ATOC v3 tables, CSPA cell boxes, CMAP names), `cPres_Global.xsf`, 284
  `cPres_<x>_<z>_high.xsf` and 284 `cSim_*` (200 m cells centred 100 + 200k, x -3500..2300, z -2500..1900), 338 `cTex_*`
  (150 m), and `BAM_Sim.loc` (an XML `<LocationTable>`, 787 named 4x4 transforms). Stored: Pres 473 MB, Sim 100 MB, Tex 1.87 GB.
- Arenas: RW4 "454.000", big-endian, 32-bit, the same dictionary type ids as Skate 3 (tROptiMeshData 0x00EB0023, material table
  0x00EB0005, ClusteredMesh 0x00080006, tSplineData 0x00EB0004 ...). The Rust port reads Skate 3 districts with the same stream
  stack (crates/skate2-core/src/skate3/skate3.rs): the differences are the container, the tile size and the side data.
- Side data: sky `data\content\world\models\DIST_skybox(_Textures).rx2` and water `DIST_Water(_Textures).rx2` in
  `big\miscboot.big` (loaded at boot, not named by a `world` row); proxy world `content\worldproxy.big` stream `PROXY`
  (147 `cPres_<x>_<z>_high_proxy` cells, proxyworld.default); global locators `big\globallocators.big`
  (`data\content\global_locators\DIST_*.rx2`); training-facility worlds in `content\worldmisc.big` (not loaded here).

## 2. How the port reads it (RECOVERED, run)

- `assets::BigArchive` takes BIGF / BIG4 as well as EB v3 (`read_named_table`: +8 BE count, +12 BE header size, entries
  {BE offset, BE size, name}; RefPack sniffed from each entry's first six bytes, mount.rs `is_refpack`).
- `assets/skate2_world.{hpp,cpp}`: the map stem `SanVanelona` (`kSkate2WorldStem`), the stream location, BAM_Sim.loc parsing,
  the start (`F_WF_Waterfront`, the Rust port's selected spawn; else `J_Gamestart`, else `A_RobsPark`), sky / water
  (`build_world_sky` / `build_world_water`, split out of the Skate 3 loaders) and the proxy stream.
- `viewer::find_district_stream`: `SanVanelona.skate` (the file need not exist) -> `DistrictStream{data_dir = Skate 3's game data
  (db.big), pack = worldbam.big, directory BAM, skate2 = the Skate 2 data}`; `load_native_district` takes the start, sky, water and
  proxy from Skate 2 instead of Skate 3's `world` rows. Everything else is the Skate 3 district path unchanged: geometry, retail
  materials, collision (RWCM from the Sim ClusteredMeshes), grind rails (tSplineData), cull islands, Pres residency + proxy swap,
  Tex streaming (338 cells).
- `WorldDirectory` gets a row `skate2_sanvanelona` (stream / stem SanVanelona, title "San Vanelona") when the world is present, so
  `worlds.map("SanVanelona")` travels there.
- Measured (`skate3_district_check x x x --stream <S2>\content\worldbam.big BAM`): 285 Pres + 284 Sim cells, 1,862 models, 42,719
  meshes, 12.0 M vertices, 8.2 M triangles, 13,861 textures (46.5 MB resident copies), 792 collision meshes (RWCM 101 MB),
  36,058 rails, 78 notes (textures a material names that no cell holds), 2.4 s. In the viewer: load 2.5 s, 31,641 materials on
  native programs before the lightmap change below, 73,710 islands, peak working set about 5 GB.

## 3. Lighting (RECOVERED rule, PROVISIONAL drawing)

Skate 2's environment materials carry a `lightmap` texture of FOUR grey lightmaps (R, G, B, A) and a `chromaticity` texture; the
material's last channel whose name starts with "li" selects one by its record's image channel & 3 (R, G, B, or the grey 0.33 /
0.34 / 0.33): `AddPegasusMaterialToScope` 0x82e17bb0 `LightMapDot` (Rust render_inspection.rs LIGHTMAP_DOT). Light = selected^2
x chroma x 4.5 (Skate 2's (4.5, 4.5, 4.5, 1.5) constant; Rust simple_materials.wgsl / building_material.wgsl). Skate 3's programs
read the lightmap's rgb as the colour (average of four taps, squared), so the city came out red / green / purple.
- The district reader records the selector as parameter `__skate2_lightmap_channel` (only for records whose image channel is not
  Skate 3's 0xFFFF); `build_visual_map` flags such a material `skate2_lightmap` (reserved[0] = chroma id | channel << 30) and
  takes it off the native programs; `map.frag` decodes selected x sqrt(chroma x 4.5) as its gamma-space lightmap.
- PROVISIONAL: those materials (most of the city) draw on map.frag's own path: diffuse (decal) x Skate 2 light x exposure, the
  CSM shadow min, the game's tone. Skate 2's normal-map, specular, detail, macro-overlay and reflection terms are not ported.
  Sun / fog / grade / exposure are Skate 3 University's `render_locations` (the world row's "university"); Skate 2's WorldPainter
  fog / sky / colour cubes and its `sun_bam` sun table are not read.

## 3b. After the user's first playtest (2026-11-18; notes s2world-hulls-teleports.md, s2world-sky-decals.md)

The user: "world streaming is really laggy i get frame drops", "no skate 2 teleports", "online version number is currently 3.5",
"decals rendering weirdly", "your missing this section if the map, its a issue it gets loaded by a challenge look how the rust port
does it", "no skate 2 skybox".
- **Dynamic hulls (the missing section)** (RECOVERED rule): Skate 2 completes parts of the city with mission streams of
  content/missions.big, loaded by cChallengeDynamicHullManager (Rust crates/skate2-core/src/challenge/dynamic_hull.rs) per activity of
  challenge_global_data (mapping 0x0F2FE38E547C5960 state -> hull, Location box, radius 0x2C5FB57A89E8CDE2, load mask
  0xB9E5F5414F748C65: bit 2 free skate). The hole by the Waterfront start is gvr_unlock: NoGvR -> OPEN (a bare 49-triangle plaza),
  AddedGvR -> GVR (15,629 triangles, 105 rails), both x 293..683, z 1012..1173. `DistrictLoadOptions::extra_streams` reads hull streams
  into the district (same assembly: geometry, RWCM collision, rails); `skate2_free_roam_hulls` = the unlocked states, resident: GVR and
  TrainingFacilityExteriorNew_10 (dyrdek_skatepark, dannys_megapark_extension, sanvan_tunnel, slappys_endgame_unlock have no hull once
  unlocked). PROVISIONAL: the list typed in from the vault decode, no locked states, no distance loading.
- **Sky** (RECOVERED formula, Rust environment_shading.rs SKY_PS): `(mix(grey, gradient, P1.w) * P1.xyz + detail - 0.5)^2` + the sun
  table's first row at sin(angle to the sun) / P0.x (squared rgb / clamp(a + 0.01)), `sqrt(tonemap(x * P0.y * exposure))`; the dome
  centred on the eye (SkyPresEntity::Update). Skate 3's sky_defaultPS has no detail (clouds) texture and no tint, and the sky came out a
  flat gradient. Now: build_world_sky keeps `detail`; retail_world marks the sky `__skate2_sky`; visual_material_flags::skate2_sky
  (albedo = sky_gradient, decal slot = sky_detail, specular = sun_gradient); map.vert anchors the dome at the eye; map.frag draws the
  formula. P0 (0.75, 1.6) / P1 (1, 1, 1, 1) = Skate 2's material_sky/default m_params (read with the Rust port's vault_dump from
  skater.vlt): PROVISIONAL typed in; WorldPainter's per-area material_sky blend (layer eSky) is not ported.
  FIX (2026-11-23, Community Edition, after the online merge): Skate 3's sky materials name a `detail` texture too (University's
  DIST_skybox does; Skate 3's program never reads it), so every Skate 3 world and custom map was drawn with this Skate 2 formula: a
  near-white sky (mean sky colour 105,168,227 -> 208,255,255 in the same view). `build_world_sky(..., skate2)` keeps `detail` only
  for Skate 2's own sky (load_skate2_sky); the RETAIL_SKY log line says when the Skate 2 formula is used. Checked: Example Plaza
  back to the pre-merge picture (3,328 of 1,440,000 pixels differ, the skater), San Vanelona still on its Skate 2 sky.
- **Exposure**: Skate 2 lights at g_envattributes[2].x = 1 with no auto exposure; San Vanelona was drawn at University's 2.5. Now 1
  (DebugViewer skate2_world). PROVISIONAL: Skate 2's WorldPainter exposure layer is not read.
- **Decals**: Skate 2's decal.default runs decalzbias (SRCALPHA / INVSRCALPHA over the drawn ground, alpha = diffuse.a, ALPHATEST >= 16,
  DEPTHBIAS -0.0001, slope 1); it was drawn opaque (whole quads). Now alpha_mode 2, discard < 16/255, and map.vert pulls it toward the
  camera by 2e-4 of its depth (visual_material_flags::skate2_decal; HOST stand-in for the rasterizer bias). environment.decal
  (decalenvironment) is opaque with the decal lerped in, as map.frag already does.
- **Teleports**: Skate 2's pause Map groups (fe_location_group Landmarks 0x0229D7022A15E01E, Plazas 0x10B16DC9C4FE004F, Skate Parks
  0x17577AB7DEC354E2, Spawn Points 0xB632AFAE7D120E40 -> fe_locations layout words 0 name / 1 start locator / 2 title) =
  `missions::skate2_teleport_groups`; main.cpp adds them to the Challenge Map's Locations tab as four "San Vanelona: ..." groups (37
  places, ids fe:skate2_<name>, MissionHost::add_map_district): a row teleports in San Vanelona (off the board, as Skate 2) and
  travels there from a Skate 3 district. HOST: the four group labels.
- **Streaming**: hidden runs are paced at 30 fps (SKATE3_HIDDEN_UNCAPPED=1 lifts it). Uncapped: a 30 m/s fly-through median 2.5 ms
  (RENDER_STATS: ~0.6 ms recording, 140-270k triangles drawn); a 150 m Tex cell's 3-8 MB of textures were uploaded in one frame (up to
  ~10 ms): the renderer's streamed-upload budget is now 2 MB a frame (was 8; at least one texture a frame). Skating: median 3.6 ms,
  worst 28.6 ms. The user's frame drops were not reproduced beyond that.
- **Online release**: the test build is configured for release 0.3.5 (signs in to a 0.3.5 server).

## 4. Online (RECOVERED rules; see notes s2world-challenges.md)

- Skate 2's online list = its challenge bank (Skate 2 db.big ChallengeCore): every LEAF `challenges` collection whose GlobalData
  has Online true, an online ChallengeType (9 OTS -> net 0, 4 S.K.A.T.E. -> 5, 19 Death Race -> 6, 31 Hall of Meat -> 7, 22 free
  skate -> 8, also 8 / 15 / 32 / 12) and a Location (Rust catalog.rs online_challenges). Wire key = the collection key =
  StringHash64(name). No protocol field names a world: the key says where the game is. The server never checks a key; a client's
  `Content` list filters what it is offered.
- `missions::skate2_own_online_games` lists them; `tools/deck_viewer/skate2_online_places.hpp` keeps those whose Location is in
  BAM_Sim.loc, with the transform.
- `online_play::districts` has a fourth district `sanvanelona` with Skate 2's 17 free skates (freeskate_training left out: its
  locator is only in the training world); `district_available` keeps it out of Content / listings / travel without the world.
- Skate 2's own S.K.A.T.E., Own the Spot and Hall of Meat (Death Race only with `--online-skate2 ...race`) join the online list
  as `ChallengeInfo{map "sanvanelona", skate2_own}` with the retail key: the Rust port's players meet them.
- The Online Challenge Map has a "Skate 2" tab (last): Freeskate, then a category a type, rows by area (the location's
  Category), titles from Skate 2's own English strings (miscboot.big LANGUAGE_English_Global_skate2ng.BIN, the localizer's last
  fallback). Picks use the other tabs' rows (`online:free:<name>`, `online:<name>`), so Join Public Game / Create Private Game /
  Move to Challenge / the session list work as for Skate 3's places; travel goes to SanVanelona.skate; an arrival is placed at
  the place's BAM_Sim.loc transform (+1.2 m per slot, as Skate 3's).
- Rounds: `missions::build_skate2_own_challenge` (the challenge's own records and States, no graft; the check_players fixes only:
  the Rust port's SKATE3 wrappers apply to Skate 3 spots alone, runtime.rs skate3_handler) and `online_challenge::Host::
  load_skate2_own` (trigger volumes and locators of Skate 2's missions.big hulls via load_mission_spatial_index over the Skate 2
  content folder, then globallocators.big, then BAM_Sim.loc). Skate 2's Own the Spot (type 9) takes the Spot Battle rules here
  (no multiplier, 4 s bail limit).
- **Scenes at San Vanelona's own spots (FIX 2026-11-23, Community Edition; user: "online on this skate 2 maps challenges just dont
  work, work fine on skate 3 challenges").** The Rust port plays the script's scene at its own spots whatever it is (natives.rs
  nis_enter_using_definition: `is_skate2_scene_at_skate3_spot` is false away from a Skate 3 spot, so every non-empty scene goes
  to RunNisDefinition) and its round waits for the presentation leader's end of it. This port counted only the Skate 3 camera
  scenes Skate 2 lacks (the rule for Skate 3 spots), so it ended a San Vanelona intro (ownspot_..._intro) at once: with this port
  leading, the Rust game never left `nis_flythrough`; with the Rust game leading, this port ran ahead of the round. Now a
  `skate2_own` round counts any scene of Skate 2's own directory (`online_scenes::Playable::own_length`, its length from Skate 2's
  scene_000.bin) and waits for the leader like a Skate 3 spot's scene. Port <-> port rounds never showed it: both skipped alike.

## 5. Runs (2026-11-17, hidden, local Rust server 127.0.0.1:32190, PNGs looked at)

- San Vanelona offline: loads, the skater lands on the Waterfront start and skates (kickflips, landings, surfaces vote smooth /
  rough / stairs); before / after the lightmap change (red-green-purple city -> Skate 2's colours).
- Two port clients: online free skate at freeskate_waterfront (both see each other, the lobby board); Skate 2's own S.K.A.T.E.
  ol_skate_01_ot_plazastairs (Skate 2's own script, 557 hull groups / 2,438 trigger volumes from Skate 2's missions.big, turns, "Set
  the trick" / "Did not Trick over Stairs" x18 each with scripted flat-ground kickflips); Skate 2's own Own the Spot
  f_1a_02_ots_wf01_artstructure_ol with the second client starting in University and joining from the session list (travel to San
  Vanelona, arrival at the spot, "Round 1" .. "Round 3", "Spot Owned!", the score bar, the Session Spot board).
- The Online Challenge Map's Skate 2 tab (menu inputs pause > right > select > tab x3): Freeskate (17), Spot Battle (33), Hall Of Meat
  Battle (20), S.K.A.T.E. (10).

## 6. Not done / not verified

- Against the real Skate 2 Rust GAME (2026-11-23, after the scene fix; local server built as the release, the user's dev build of the
  Rust game as a hidden peer): Skate 2's own Own the Spot f_1a_02_ots_wf01_artstructure_ol with this port hosting ran to the end on
  both: the intro ended at round tick 443 here / 444 there, challenge_finished at 13684 / 13685 (the Rust graph numbers its ticks
  from 1), turns switched on both. Not compared state by state beyond that (cmp_states.py of the online session is the way).
  Before the fix the Rust game stayed in nis_flythrough for the whole round.
- Look: Skate 2 materials draw on map.frag's stand-in (no normal maps, specular, detail, reflections); Skate 2's WorldPainter fog /
  per-area sky / colour cubes / exposure and its sun table (sun_bam) are not read (University's sun and colour grade are used, sky
  and exposure are Skate 2's defaults); the Challenge Map's background map image is a Skate 3 district's, and its rows have no map
  icons / offsets for San Vanelona; no living world (pedestrians, cars, DMOs of BAM: no dmo_banks list for this world); Skate 2's
  ambience / music for the world are not played.
- Dynamic hulls: only the unlocked free-roam set, always resident (no locked states, no career hulls such as pool water or skate
  stoppers, no distance loading). Teleports do not fade or wait for the destination's streaming beyond the texture stream's own
  blocking load.
- Rounds not run: Hall of Meat and Death Race at Skate 2 spots, a scored S.K.A.T.E. letter (the scripted tricks never went over the
  stairs), three or more players, a round's end screens. Best Trick, Jam and Skate 2's own 1-Up graph are not offered (the port's
  runner does not cover contest_* or 1up_online).
- Skate 2 career-flagged challenges (t_*, c_*, m_* with Online set) are listed as the Rust port lists them; whether retail Skate 2
  hid them is unknown. freeskate_training (training facility world) and the worldmisc.big training worlds are not loaded.
- The disc image is not read in place: the world comes from the extracted `skate 2 data` folder (its content\worldbam.big). An
  XDVDFS reader (Rust disc.rs layout: sector 32 volume descriptor, partitions 0 / 0x18300000 / 0x0FD90000 / 0x02080000) would let
  `skate 2 pc\Skate_2\Skate_2.iso` serve the same files.
- Spawn per player slot: DONE 2026-11-27: the arrival takes the global locator's spawn point for the slot (else the place's transform +
  1.2 m a slot), the round's teleports and sync points the locator's spawn points (ONLINE.md "Spawn points and Skate 2 intros").
- San Vanelona intros are shown since 2026-11-27 (Skate 2's scene.big; ONLINE.md).
- Memory: ~5 GB working set in San Vanelona (12 M vertices resident); no cell residency for geometry (the whole city stays loaded).
