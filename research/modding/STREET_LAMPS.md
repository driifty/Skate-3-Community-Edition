# Street Lamps (HOST mod, Graphics Overhaul)

Local drop-in build only, not retail behaviour. Retail Skate 3 is always day: no lamp is ever lit, and nothing in the retail data
marks a lamp as a light. The retail district stream gives `SkateMap::lights` nothing (only the converted `.skate` package format
fills it, `assets/src/skate_map.cpp`). So the lamps were found by shape at map load.

**2026-11-30: the detector is no longer run** (user: "completely remove the auto lighter", "get rid of all the lights on the skate 1
map", "and get rid of the skate 2 map lights"). `viewer/src/debug_viewer.cpp` publishes the district's HostLamps with no heads, so
a map lights only its lamp list, its custom-map lights and Glow Painter bulbs; Skate 1 / Skate 2 maps (no list) have none. The
detector below is kept for reference and `tools/deck_viewer/surfaces_tests.cpp`.

## Detector (`include/skate3/host_lamps.hpp`, `find_host_lamps`)

1. Drawn triangles whose authored vertex normal points down (mean `normal.y < -0.7`), area at most 0.6 m², from materials that are
   not foliage (`*tree*`), decals, water, ocean, sky, proxy world, godray, transparent or glass.
2. Ground 3.5 .. 14 m below (collision ray, two-sided; 2.5 m let in the Chan Center's low entrance canopy at (472.7, 72.8, -326.2),
   user test), and no ceiling just above (no front face within 3 m, one-sided ray). The
   first version asked for open sky (60 m) and missed University's lamps under the glass building's roof canopy (user test).
3. Free-standing: at most two of eight horizontal 1.5 m rays meet a front face (one-sided; 0.7 m until 2026-11-19 lit the PCU
   building's banner rods, user test). The arm or pole a head hangs from may
   block one side; a wall blocks three or more (window sills, cornices and wall lamps are left out).
   The rays are one-sided because many lamp heads are in the collision themselves: a ray leaving a head from inside meets only
   back faces. The first two-sided version rejected every University lamp head (all eight side rays hit the head at 0.01 .. 0.33 m).
3b. Not inside a slab: with anything solid within 1.5 m above (two-sided ray), eight two-sided rays half way up must meet
   something within 2.5 m on all but two sides. Inside a lamp head's own collision box they do; under a roof or canopy slab (whose
   top the one-sided sky ray passes through from below) most stay open. Added after a glass canopy's edge lit up (user test).
4. Grouped within 0.6 m (spatial hash). A group is a head when its area is 0.003 .. 0.8 m² and it spans 0.2 .. 2.2 m (lone big
   triangles were rock and roof overhangs; single flat strips, span 0.11 .. 0.17 m, 0.23 m², were the PCU building's banner light
   bars at x 313; user test). Until 2026-11-19 the limits were 0.6 m² / 1.6 m, which missed University's four-armed cobra lamps
   (as at (320.8, -282.5) and (339.2, -266.5)): each arm's underside with its head is one 0.61 m², 2.0 m group, 6.5 m up (user
   test). A group longer than 1 m puts its light under its highest part (the triangles within 0.25 m of its top): the head at the
   arm's tip, 2.35 m from the pole.
   Known miss: University's tall three-armed lamps (model at (282, -448), material 0x7D05C890200776E1_17): their heads are the
   slanted tips of curved arms (face normal y about -0.15 .. -0.3) inside the lamp's coarse collision boxes (ground ray hits at
   0.3 .. 1 m), so nothing in them faces down or stands free.
   Known miss: simpler lamp models whose heads are one triangle each, as the two-headed lamp under the glass building's canopy at
   (239.5, -441.4) (heads 0.41 / 0.46 m², 79.7 m; pole 0xDCEFF8F63009B573_8, 3 triangles). Four ways to keep them were tried and
   dropped (University counts in brackets, from 785): a same-size twin within 3 m (+1165: terrain facets, pergola slats), a twin
   1 .. 2 m away at 0.3 .. 0.5 m² (+84, still slat rows), a twin with upright pole geometry under the midpoint (+174, and this lamp's
   3-triangle pole was not found), and the material of an accepted head (+1060: materials are per cell, `<cell asset>_<n>`, shared
   by everything in the cell, not per model).
5. The head's shape (area within 3 %, span within 0.15 m) must occur at least four times in the map: street lamps repeat, overhangs
   do not. Exact rounding split University's heads (0.309 / 0.310 / 0.311 m², span 1.40 / 1.50) and lost two of eight.
6. Heads within 0.5 m merge. The light sits 0.1 m under the head's underside centroid.

Reference: University's four-headed lamps (as at (270, -443) and (261, -461)): heads 1.4 m long, 0.31 m² underside at y 79.58, the
ground at 74.0. Their bulb caps (0.005 .. 0.007 m², 3 .. 4 triangles) were the first signature tried; it only covers this one model.

Counts (`skate3_surfaces_tests --survey-lamps <game-data> <District>`, 2026-11-19, with the slab test and 3.5 m): University 398
heads / 285 lamps, DownTown 838 / 718, Industrial 314 / 303, 0.5 .. 1.0 s each in the survey tool (district decode not included). Only University's four-headed lamps were checked
against the geometry; the other districts' lamp models were not checked one by one, so some heads may be missed and some other
repeated fixtures (sign or traffic-light heads) may be lit.

## Runtime

- `viewer/src/debug_viewer.cpp`: after the collision world and visual map exist, `find_host_lamps` runs once per district
  (cached by the district identity across CAS visits); `group_host_lamps` makes one light per lamp (heads within 2.2 m across and
  1 m in height: the heads' centre, weighted by their count; University 785 heads -> 572 lamps, DownTown 2607 -> 1865, Industrial
  683 -> 605), and `render::set_host_lamps` publishes the lamps and the heads. Log: `STREET_LAMPS <n> lamp heads, <m> lamps found`.
- `renderer/src/vk_renderer.cpp`: each frame, the 64 lamps and 32 heads nearest the camera (within 150 m) go into the frame block
  (`host_lamp_params`, `host_lamps[64]`, `host_lamp_heads[32]` after `host_sky_sun`; the block's stride went from 8192 to 16384
  bytes, the Vulkan minimum for maxUniformBufferRange). Each fades by its distance against a cut-off: the distance of the first one
  left out (150 m when none is), smoothed per frame (25 % toward a nearer cut-off, 5 % toward a farther one), fade
  (cut - d) / (0.35 cut). A lamp entering or leaving the set sits at the cut-off, so it fades instead of switching.
  History (user tests): 32 heads within 70 m switched lamps on as the player came near (four-headed lamps use four); 96 heads with
  a fixed 100 .. 130 m fade still did (the 96 nearest heads were all within ~60 m in University) and cost frame time (96 lights
  and 96 glow tests per pixel). Now 64 lights and 32 cheap glow tests.
- `renderer/shaders/map.frag`:
  - `host_lamp_strength`: Off 0; On 1; Auto `1 - smoothstep(0.25, 0.5, host_sky_level())` with a custom sky, 0 with the retail sky.
  - `host_lamp_light` (per lamp, x its weight = heads x fade): warm white (1.0, 0.78, 0.52) x 15 x wrapped facing ((N.L + 0.4) / 1.4) x (1 - x²)² / (d² + 16),
    x = d² / 30², summed; x brightness. About 0.32 straight under a 5.5 m lamp (the retail sun is 0.45), about 0.04 on the ground
    12 m out (3.5 x the first version) and still lit at 20 m. No shadow. (The first version, 10 / (d² + 1) with plain N.L to 18 m, was too narrow: user test.)
  - Dynamic Lighting: added to the live light; the sun's share (what the cascade shadow takes) is scaled down by the same ratio.
  - Without Dynamic Lighting: `colour *= sqrt(t² + lamp / 0.6)`, t = the sky tint (or 1), 0.6 = the retail day's sun + sky.
  - Glow (per head): surfaces within 0.25 .. 0.9 m of a head blend toward (1.0, 0.9, 0.7), undersides fully, others 40 %.
- Lua: `game.renderer.set_lighting{street_lamps = "off" | "auto" | "on", lamp_brightness = 0..4}`; Graphics Overhaul 1.1.0 rows
  Street Lamps (Auto / On / Off, default Auto) and Lamp Brightness (0..10, 5 = 1.0).

All values (range, colour, strength, thresholds) are HOST display choices, not retail data.

## Still wrong (2026-11-19) and what was tried

- False lamps: the corners of University's tiled roof eaves (as at (163.5, 76.3, -124.2), (178.6, 70.6, -130.7)) and an arch over a
  door near (119.7, -156.4) (not found in the survey box around that position: the lit arch may be farther along the view).
- Missed: wall lamps (sconces beside doors; excluded by the free-standing rule on purpose), the two-headed lamp under the glass
  building's canopy, the tall three-armed lamp model.
- Texture brightness does not separate them: the real lamps' heads read 0.64 (one shared texture, mean luminance of the diffuse
  texture under the head's brightest triangle), the false eave corners 0.26 and 0.70.
- Shape rules have reached their limit; a curated lamp list (per district, editable in the game) would be exact.

## Curated lists and the Lamp Editor (2026-11-19)

Shape detection has reached its limit, so a list per district can replace it (user's choice):

- `render/host_sky.hpp`: `HostLamps` gains `district` (the map's stem, set by debug_viewer.cpp when it publishes the detected lamps).
  `set_host_lamps` (map load) stores the detected set and drops any override and cursor; `set_host_lamp_override` (a mod's list,
  or nullptr) and `host_lamps()` (override, else detected); `host_detected_lamps()`; `set_host_lamp_cursor` / `host_lamp_cursor`.
  `group_lamp_heads` (moved here from host_lamps.hpp) makes the lights from head points (2.2 m across, 1 m in height).
- vk_renderer.cpp: the cursor is one more light (weight 0.5) and glowing head, in the last slot when the lists are full.
- Lua (modding/src/mod_manager.cpp): `game.world.district`, `game.world.raycast` and `game.camera.view` (ModHost callbacks from
  main.cpp: `viewer.collision().debug_raycast`, two-sided; `viewer.camera()`; both nil until `DebugViewer::has_collision()`),
  `game.renderer.lamps / set_lamps / set_lamp_cursor`, `game.files.read` (mod or data folder) / `write` (data folder only), 4 MiB
  each. A mod's lamp list and cursor are dropped when it is switched off (`touched_lamps`).
- Graphics Overhaul 1.3.0: lists in `lamps/<District>.txt` (shipped) and `data:lamps/<District>.txt` (the player's, first); the
  Lamp Editor (Renderer Settings, not saved) forces the lamps on and puts the cursor 0.25 m in front of the collision surface the
  camera looks at; D-pad Up adds, D-pad Down removes the nearest within 3 m, LB + D-pad Left writes `auto`. The first edit in a
  district starts from the lamps lit at that moment.
- skate3_mods_check: a `zzz-api` test mod writes and reads a data file, reads a shipped one, is refused a mod-folder write, gets
  no district / raycast / camera without a map, sets a two-lamp list and a cursor; switching it off clears both.

## Spotlights (2026-11-19)

User request (the floodlight rack near (366.9, 20.4, 371.9)). `HostLamps::spots` (x, y, z, direction) from list entries with six
numbers. vk_renderer.cpp puts lamps (weight = heads, direction w = -2) and spots (weight 12, cone cosine 0.82, about 35 degrees)
in one list for the nearest-64 pick (`host_lamp_dirs[64]` beside `host_lamps`); spots also glow like heads. map.frag
`host_lamp_light`: a spot reaches 70 m (lamps 30 m), times smoothstep(cos, mix(cos, 1, 0.35), dot(-L, dir)): full in the cone's inner
third, soft to its edge. The Lamp Editor adds one with RB + D-pad Up at the cursor, shining back along the camera's view.
The user's University list (382 lights, made with the editor) ships with the mod: `modding/data/lamps/University.txt`, compiled into the exe (until 2026-11-23 a loose file,
`mods/graphics-overhaul/lamps/University.txt`).

## Lamp sizes (2026-11-19)

User request: Small / Medium / Large lights. Each list entry may end with a size (0.1 .. 4): lamps `x y z s`, spots `x y z dx dy dz s`.
`HostLamps::head_sizes` (beside heads), `light_sizes` (beside lights; `group_lamp_heads` groups only heads of one size), spots
carry it at [6]; the cursor is xyz + size. vk_renderer.cpp: strength x size^2 in `host_lamps[].w`; a lamp's direction w is
-(1 + size), a spot's direction is scaled by its size. map.frag: size = length(dir.xyz) (spot) or -w - 1 (lamp); reach x size,
softening 16 x size^2, so a sized light is the same pool scaled. Graphics Overhaul 1.5.0: the Lamp Size row (saved) and LB + D-pad
Up in the Lamp Editor; Small 0.5, Medium 1, Large 2.

## Editor controls v2, spotlight falloff (2026-11-19)

User test: the spotlight barely lit the pitch, and the controls were janky (in the debug camera LB / RB also move the camera, so
RB + D-pad Up moved it while placing; aiming a spot "back toward the camera" was awkward). Now:
- map.frag: a spot's falloff is 0.004 / (1 + d^2 / (25 m x size)^2) (about 0.7 lit right under the light, 0.2 at 40 m; times the
  cone, facing and the reach window) instead of the lamps' 1 / (d^2 + 16 size^2).
- `assets::set_debug_camera_active` (main.cpp every frame) / `game.camera.debug_active()`; the editor acts only while the debug
  camera flies, on its free buttons: D-pad Up lamp, Y spotlight in two steps (fixed at the first Y, a live preview aimed at the
  cursor via set_lamps each frame, set at the second Y), D-pad Down remove / cancel, D-pad Left size, Back + D-pad Down reset.
  The cursor ray reaches 150 m.

## Skater shadows under lamps (2026-11-19)

- A FreeSkate screenshot from DownTown near the Mall with Qwantani at −5 stops showed almost no skater shadow after update 26. The lamps lit the asphalt, while update 26 correctly let the sun shadow remove only the faint sun contribution. The nearest curated lamps were within roughly 13–21 m of the screenshot's camera.
- The local renderer now checks nearby world pixels for blocked rays to individual lamps and spotlights. Capsules follow the visible player's posed retail joints. Each hit removes that lamp's contribution in linear light, and the pre-shadow tint is preserved for live-lit surfaces. The sun still uses its own cascades. Sky and other lamps supply light inside each shadow.
- **PROVISIONAL presentation.** Capsule radii, feather widths and the 14–18 m receiver fade are host display settings. The player's poses, inverse binds and lamp positions are existing runtime inputs. This pass casts the player's shadow and follows the Dynamic Shadows setting.
- **Verification.** The same fixed camera and spawn near DownTown Mall in captures `downtown-26.png` and `downtown-27.png` show the new shadow on the asphalt beside the skater. Both use the copied Qwantani night preset and the curated DownTown lamps. The 1024 × 576 capture completed 150 frames with zero Vulkan validation messages.
- The same release fits the authored Graphics Overhaul panel to the viewport. The 1600 × 912 before/after captures show the title, all rows and the Back footer inside the screen. `skate3_mods_check` asserts that the menu geometry stays within the vertical safe area. The other two drop-in checks and Vulkan 1.3 validation of both rebuilt map fragments passed. Captures and logs are in the local `graphics-menu-qa` work directory.

## Mesh silhouettes under street lamps (2026-11-19)

- Update 27's skater capsules were visibly rounded at the joints and left gaps between the neck and body. The University screenshot showed this under several close lamp heads.
- Update 28 renders the posed player and board triangles into a dedicated lamp depth atlas. Up to three lamps are selected by their estimated contribution at the skater. Each 512-pixel tile uses a perspective view from its lamp toward the skater. Only that lamp's contribution is reduced when a world surface is behind the first caster in its tile.
- The caster shares the map's alpha caster pipeline. The lamp pass uses the material cutoff for masks and the native red-channel hair coverage. The regular cascade and prop-shadow callers retain their original alpha test. A filtered depth comparison softens the mesh outline. Projection padding, atlas size, alpha cutoff, filter width, depth bias and the existing local receiver fade are **PROVISIONAL** renderer settings.
- **Verification.** With the same saved skater, night preset, spawn at `290.65,74,-404.10` and a fixed camera at University, the 1440 × 810 update-28 image shows a connected head and torso, an arm, and the board's outline where update 27 showed separate rounded body parts. The hidden 150-frame capture used `--validation` and reported zero validation messages. The A/B captures are `university-27.png` and `university-28.png` in the local `mesh-shadow-qa` work directory. All three headless checks and Vulkan 1.3 validation of both map fragments and the alpha caster passed.

## Lamp list lost on reloads (2026-11-19, user report: "keeps re-adding lights I didn't want and removing ones I added")

`set_host_lamps` (every map load) dropped any mod list, but Graphics Overhaul only sends its list again when the district name
changes, so a reload of the same district (a new scene, Edit Skater, or the mod running a moment before the map finished) brought
the detected lamps back. Now the engine keeps a mod's list across a load of the same district (`HostLamps::district`), and the mod
checks about once a second that the active light count matches its list, sending it again if not.

## Buttons moved off the D-pad (2026-11-19, upstream merge)

The upstream merge replaced the port's own debug camera with TU3's Manual Cam (tools/deck_viewer/manual_cam.hpp): sticks, D-pad
up / down height, D-pad left / right zoom, RT speed, B drop. Graphics Overhaul 1.9.2 moves the editor to the free buttons: A lamp,
Y spotlight (unchanged), X remove / cancel, LB size, Back + X reset; its debug-camera toggle is both stick clicks (was D-pad Right
+ right stick click, which also zoomed).

2026-11-28 (Graphics Overhaul 1.11.1; user: "debug cam bind is left on the dpad and rs in"): the toggle is D-pad Left + right
stick click. Both stick clicks are also the bail chord (LT + RT + LS + RS), so they no longer toggle the camera. D-pad Left is the
Manual Cam's zoom, so the frame that toggles it off may zoom a step.

## District light discovery after the merge (2026-11-19)

The collision worker built the district while the visual map was prepared. The lamp scan still ran before the viewer took the
worker's result, so `world` was null and Graphics Overhaul received no district or lamps. The scan now runs after that existing
join. The worker still overlaps with visual preparation, and the detected lamps are cached for the district.

Update 32 at University captured the Qwantani night scene with no district lamps. The Release game-preset build on
`test-builds-lighting` loaded 462 curated University lights and cast the saved skater's mesh shadow in the same fixed-camera view.
DownTown loaded 673 curated lights. Both validation captures shut down with zero Vulkan messages. The first scan took roughly
1.1 seconds at University and 1.3 seconds at DownTown in these runs. Captures and logs are under `.TESTING_BUILDS/builds`.

## University lamps removed; painted lamp bulbs (2026-11-30)

User: "get rid off all of the lights in the uni district and keep them backed up somwhere else i want you to make a glow painter
type tool when i can draw the lightbulbs on the texture of the lamp posts and it then emits and has all the settings the current
lights have". Local build only (GPU Limit folder), not committed.

- University: `modding/data/lamps/University.txt` now holds only the 8 floodlights (the spotlight entries every saved list had; user:
  "keep the flood lights in uni but only them"), so no lamps and no detected lamps (`auto` would bring the detected ones back).
  DownTown and Industrial the same (user: "just do the same with indust and downtown"): their lists (674 and 193 lamps) had no
  spotlights, so both are empty now. Backups: `G:\Skate 3 recomp\Lamp Backups\DownTown 2026-11-30` (27 copies) and
  `...\Industrial 2026-11-30` (26 copies). The old Lamp Editor Rework 610601 DownTown save had 10 softbox panels and one big
  spotlight at (202.0, 98.8, -56.6), never in the GPU Limit build's list; not restored. Backup of every University list on G:\ (30 copies, 5 versions) and the detected heads (398 heads /
  285 lamps, the drop-in survey tool): `G:\Skate 3 recomp\Lamp Backups\University 2026-11-30` (README, MANIFEST).
- How a lamp post is identified: by its texture, as Glow Painter already paints. Materials are per cell (`<cell asset>_<n>`, see
  above), so a material does not identify a model; the albedo texture's name does, and every placed copy of a lamp post shares it.
  A texture shared with other objects lights those too where the paint lands on them.
- Glow Painter Light per texture (Off / Small 0.5 / Medium 1 / Large 2), saved in `.s3glow` version 3 (one byte after each mask).
  - Lights: `render::GlowPaintPicker::painted_lamps` (host_glow_paint.cpp) walks the district's drawn faces (the picker's copy of
    the visual map, published by debug_viewer.cpp at each map upload: `publish_glow_paint_picker`), samples the mask on a 5 x 5
    triangle grid per face, joins painted faces within 0.6 m (union-find over a 0.6 m hash), one light per group at the paint's
    centroid, 8 cm out along its mean facing (none when painted all round). Colour: the ink's, when saturated over 25 %, else
    Lamp Temperature. At most 4096. GraphicsOverhaul::refresh_painted_lamps rebuilds them when the paint, a Light or the map
    changes, and show_lamps adds them to the list (or to a copy of the detected lamps) as styled lights (not heads, so the
    Lamp Editor's "start from what is lit" never copies them into a list).
  - Glow: the glow buffer's lookup word gets bit 31 for a lamp texture; word 0 is written every frame with the street lamps'
    level (vk_renderer.cpp, the same rule as map.frag host_lamp_strength). map.frag apply_painted_glow and paint_emission.frag
    scale a lamp texture's glow by it and map.frag tints it with Lamp Temperature (host_lamp_display_colour).
  - Both editors now force the street lamps on while open (Glow Painter used to leave them as set).
  - Controller: crosshair at the screen's centre, A pick / hold to paint, LB / RB brush, X erase, Y repick, Back undo, LS Light,
    RS twice Clear, B close. Mouse: Light and Clear buttons beside the description.
- User test 2026-11-30 ("my fps is a little low ... the lights on the lamp posts have a weird pop in thing like the bloom and
  loweing the glow barely does anything i want to be able to make subttle glows"): every painted bulb was its own light, so the 64
  nearest-light budget filled close to the camera (the lights fade at the 65th light's distance: they popped in as the camera
  moved) and every pixel lit from 64 lights. Now a lamp's bulbs are one light (2.2 m across, 1 m in height, as group_lamp_heads),
  weight = sum over its bulbs of (mean paint Glow)^2; paint_glow moves a texel toward the brush's Glow (it kept the higher one, so
  painting lower did nothing); the Glow slider is 2 .. 100 %, squared. The fps cost was not measured.
- Checks: skate3_mods_check (synthetic two-post map: one light per post at the bulb, size, colour; the Light button, Clear, Undo,
  LB / RB, the saved Light reloading). Not checked in game: the look of the bulbs and their light at night, how many lights a
  painted University ends up with (the 64 nearest are lit), performance of the rebuild on a big district.
