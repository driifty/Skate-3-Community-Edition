# Custom maps from Blender (Community Edition)

Status: in progress (branch `custom-maps`): maps load, draw, collide and grind; Own the Spot boxes are being wired. This file is the contract between the three parts: the Blender add-on
(`tools/blender/skate3_map_tools/`), the exporter the game runs (`export_map.py` in that folder) and the game's loader.
Working notes of the session are in `research/COMMUNITY_EDITION_SESSION.md`.

## How a map reaches the game

1. A map is a `.blend`. The game is started on it (`skate3_deck_viewer retail maps\ExamplePlaza\ExamplePlaza.blend`, or
   picked from the map list, which shows every `.blend` under `maps\`).
2. The game looks for the map's cache, `local\cache\maps\<name>-<key>.s3cm`, keyed on the .blend's path, size and time.
   If there is none it runs Blender in the background: `blender -b <map.blend> --python export_map.py -- <cache>`.
   Blender applies modifiers and geometry nodes, so the game gets what the viewport shows. The exporter is built into
   the exe (the game writes it to `local\cache\maps\export_map.py` when it changes).
3. The game reads the cache (`assets/custom_map.hpp`): drawn meshes, materials and textures, collision triangles with a
   surface per material, grind rails, markers (spawns, challenge boxes).
4. While the map is loaded the game watches the .blend; when it is saved again the map reloads.

Blender is found from, in order: `config.ini` `blender = <path to blender.exe>`, the environment variable
`SKATE3_BLENDER`, `C:\Program Files\Blender Foundation\Blender <newest>\blender.exe`, `blender` on PATH, the Steam
install. Not found, or the export fails: the game shows the reason in its own popup.

No retail file is converted: the sky, the sun, the sounds and the challenge scripts are read from the player's game
files at run time. The cache holds only the player's own .blend content.

## How the game uses it (the code)

| Part | Where |
| --- | --- |
| The exported file's reader, surface names, the drawn part as a world map | `assets/include/skate3/assets/custom_map.hpp`, `assets/src/custom_map.cpp` |
| Finding Blender, running the export, the cache, the map's collision | `viewer/include/skate3/viewer/custom_map_world.hpp`, `viewer/src/custom_map_world.cpp` |
| The exporter built into the exe | `cmake/embed_text.cmake` writes `export_map.py` as a source file of the viewer library |
| Loading it as the world | `viewer/src/debug_viewer.cpp` (the `options.custom_map` branches), `tools/deck_viewer/main.cpp` (`==== custom maps ====`) |
| Collision with TU3's edge bytes | `bake_world_collision` in `src/park_collision.cpp` (`include/skate3/park_collision.hpp`) |
| Lighting | `SkateMaterial::host_sun_lit`, `map.frag` `FLAG_HOST_SUN_LIT` |
| Challenge boxes | `viewer/examples/custom_challenges.hpp`, `assets::ChallengeDb` overrides, `challenge::ChallengeAlias` |
| The trick list for the add-on | `tools/deck_viewer/trick_dump.hpp` (`--dump-tricks`) |

**Drawing.** The drawn meshes become an ordinary world map (`assets::SkateMap`) and go through the world renderer like a
retail district. Opaque and cut-out materials use the retail worlds' own simple programs: the map's materials are given
the game's material names `environmentsimple.diffuse` / `environmentsimple.alphatest`, which the game finds in the
player's db.big, so they get the frame's exposure, the tone curve and back-face culling. A blended material keeps the
renderer's plain path. The sky dome, the sun, the exposure and the colour grade are those of the retail world the map
names (`s3_sky`), read from the game's files.

**Lighting.** A retail world is lit by its baked lightmaps; a custom map has none and would be flat. Its materials are
lit live instead (the Graphics Overhaul mod's Dynamic Lighting path, switched on per material whatever that setting
says): the world's sun by the surface normal, a sky / ground ambient, and the sun's shadow from the world-shadow map,
whose casters are the map's own triangles. A lightmap baked in Blender (the `Lightmap` image of a material, on the
`Lightmap` UV map) is used as occlusion on top: white = open.

**Collision.** The solid triangles go through TU3's own collision builder, the one the skate.Park editor runs on placed
pieces (`fuse_park_collision`, recovered from the title update): weld at 2 cm, drop degenerate triangles and the
touching faces of two objects, match every edge to its neighbour and encode the angle in the edge byte, mark flat
vertices. That is what makes a wheel roll over a seam: a seam is an interior edge, not a boundary. One stage is added
for maps made in a modelling program (HOST, not TU3): an open edge that lies in the face of another triangle (a ramp
standing on the floor without sharing its vertices, a wall on a floor tile, tiles that meet in a T) takes that face as
its neighbour. Triangles are one-sided, like the retail terrain: faces must point out of the solid.

**Surfaces.** Each material's surface name gives the TU3 physics type (bits 7..11 of the triangle's surface word) and
picks the audio tag (bits 0..6): the first row of the game's own `AudioSurfaceMap` (db.big) whose rolling sound is the
one the surface names. So wheel, landing and grind sounds and the friction profiles come from the same tables as in
the retail worlds. An `out_of_bounds` mesh is physics type 6, the retail respawn floor.

**Grinds.** Rails are the map's own polylines (curves with the grind role, chains of marked mesh edges). They go to the
grind system as authored rails, like a converted map's. Rail, ledge and coping are not different data in TU3: the game
tells them apart by the collision around the rail.

**Challenge boxes.** A box runs a retail challenge of its type as its template: the retail state graph and records are
used unchanged; the catalogue entry is the template's with the box's own shapes on the template's trigger volume ids
and the box's start on the template's locators; the box's name, title and targets are put over the records while it
runs. Results are kept in `local/custom-maps/<map>.results`, never in the career or the profile.

## Measured (Example Plaza, hidden muted runs, Easy)

The checks are scripts in `maps/ExamplePlaza/checks`; each file says how to run it. `tools/custom_maps/pos_report.py`
reads the run's log. Results of 2026-11-23:

| Check | Result |
| --- | --- |
| Export | Blender 5.2 runs in the background in 2.5 s; the second start reads the cache; 476 drawn / 488 solid triangles, 8 materials, 7 rails |
| Collision build | 1400 edges matched (88 of them by the resting-edge stage), 64 open (the floor's outer border and free edges) |
| `seams_flat` | 51 m straight across ten floor seams at up to 8.4 m/s: the deck's height never changes (largest step per tick 0.00000 m), vertical speed 0.000 m/s at every seam, state stays 100 (riding) |
| `bank_foot` | the bank stands on the floor with no shared vertices and no bottom face: the board rolls from the floor onto it with no bump or stall (vertical speed rises over six ticks as the trucks enter), rides to the top and off the back, lands riding |
| `grind_ledge` | ollie onto a marked ledge edge: grind state 401 (50-50) for 85 ticks along 5.5 m of the ledge, 403 at its end, a riding landing |
| `grind_rail` | ollie onto the curve rail: grind state 401 for 45 ticks, off the end, a riding landing |
| `quarter_pipe` | rolls into the transition with no bump at its foot, airs out of the lip (59 ticks in the air) and lands riding |
| Out of bounds | rolling off the floor's edge onto the out-of-bounds mesh respawns the skater at the map's spawn (state 702) |
| `world_collision_bake` (ctest) | 22 checks: flat seams, T junctions, a ramp resting on a floor, touching boxes |

Not measured by a script: how riding feels by hand, wheel and grind sounds by ear (the surface words are logged:
`CUSTOM_MAP surface ...`), lip tricks on the coping.

## Coordinates and units

Blender: Z up, right handed, metres. Game: Y up, right handed, metres. `(x, y, z)` in Blender is `(x, z, -y)` in the
game. A marker faces along its local +Y (in a top view: up the screen when unrotated).

## The data model: plain custom properties

The exporter runs in a plain background Blender with no add-on registered, so every setting is an ordinary custom
property (`obj["s3_role"]`). The add-on only makes them pleasant to edit.

### Scene

| Property | Meaning | Default |
| --- | --- | --- |
| `s3_title` | the map's name in the game's lists | the file name |
| `s3_sky` | the retail world whose sky, sun and exposure the map borrows: `University`, `DownTown`, `Industrial`, or any world name the game knows | `University` |

### Object: `s3_role`

| Role | For | Meaning |
| --- | --- | --- |
| (empty) / `both` | meshes | drawn and solid (the default for a mesh) |
| `visual` | meshes | drawn, not solid |
| `collision` | meshes | solid, not drawn (a simpler collision shape for a detailed mesh) |
| `out_of_bounds` | meshes | not drawn; touching it puts the skater back on the map |
| `grind` | curves, meshes | every spline / edge is a grind rail (a bare curve is one by default) |
| `spawn` | empties | a spawn point; `s3_default` marks the one the map starts at |
| `challenge` | any | a challenge box (below) |
| `challenge_part` | any | a child of a challenge box; `s3_part` says what it is |
| `ignore` | any | not exported |

Other object properties: `s3_grind_type` (`rail`, `ledge`, `coping`: for the checks and the editor's colours; the game
tells them apart by the shape around the rail), and any `s3_*` property is passed to the game as text.

### Mesh

- An edge attribute `s3_grind` (boolean): the marked edges are grind rails (ledge edges, coping). Chains of marked edges
  become one rail each.
- A UV map called `Lightmap`: the second UV set, for baked lighting (no overlaps, inside 0..1).

### Material

| Property | Meaning | Default |
| --- | --- | --- |
| `s3_surface` | what the ground is: `concrete`, `concrete_rough`, `asphalt`, `asphalt_rough`, `brick`, `tile`, `wood`, `wood_ramp`, `metal`, `metal_grate`, `glass`, `plastic`, `grass`, `dirt`, `sand`, `gravel`, `water`, `stairs`, `slippery` | `concrete` |
| `s3_alpha` | `opaque`, `clip` (cut-out) or `blend` | from the material's alpha |

The base colour comes from the Principled BSDF: its Base Color image, or its plain colour. An Image Texture node
labelled `Lightmap` (it need not be connected) holds the material's baked lighting.

The surface decides the physics type and the sounds. The game maps each name to the retail surface type and to a row
of the game's own audio surface table, so wheels, landings and grinds sound like that kind of ground in the retail
worlds.

## Challenge boxes

A challenge is an object with `s3_role = challenge` and `s3_challenge = <type>`. Its own shape is the type's main
shape; its children with `s3_role = challenge_part` and `s3_part = <part>` are the rest. Parts that are left out get a
sensible default. Boxes should be at least 1 m thick (the game tests the skater's capsule against them).

Common settings on the challenge object: `s3_title` (shown on the poster and in the HUD), `s3_description`.

| Type (`s3_challenge`) | The object itself | Parts (`s3_part`) | Settings |
| --- | --- | --- | --- |
| `own_the_spot` | box: the spot (tricks done in it score) | `boundary` box (stay inside; default: the spot grown by 10 m), `start` marker | `s3_own_score`, `s3_kill_score` |
| `hall_of_meat` | box: the area to stay in | `start` | `s3_own_score`, `s3_kill_score` |
| `one_up` | box: the area | `start` (one or more), `wait` | `s3_time_limit` (seconds) |
| `own_the_lot` | box: the lot | `start` | `s3_own_score`, `s3_kill_score` |
| `skate` | box: the area | `start`, `wait` | (Party Play: two or more players) |
| `street_contest` | box: the contest area | `spot` boxes (where tricks score; default: the area), `start`, `wait` | `s3_round_time`, `s3_own_score`, `s3_kill_score` |
| `tranny_contest` | box: the contest area | as street | as street |
| `photo` | box: the obstacle the trick must be done on | `camera` (a Camera: where the photographer stands and looks), `start`, `boundary` | `s3_trick` (a trick group from the picker; empty = any trick) |
| `film` | box: the area to film in | `start`, `boundary` | `s3_tricks` (trick groups, comma separated: one clip each), `s3_time` (seconds) |
| `follow_the_leader` | curve: the leader's route | `start`, `end` box (default: at the route's end) | `s3_max_distance` (metres) |
| `death_race` | curve: the race line (the AI racers ride it) | `gate` boxes (in name order; default: one every `s3_gate_spacing` metres along the line), `start` | `s3_time_limit`, `s3_kill_time`, `s3_racers` |

In the game each box gets the challenge marker and poster, retry and quit, and results saved per custom map. The game
runs the retail game's own script for the type, read from the player's game files, with the box's area, route and
targets put in place of a retail challenge's.

### The trick picker

Trick groups (what `s3_trick` / `s3_tricks` name) come from the player's game: `skate3_deck_viewer --dump-tricks <file>`
writes them as JSON (`{"groups": [{"name": "...", "members": [...]}], "tricks": [{"id": "...", "label": "..."}]}`),
read from db.big at run time. The add-on runs that once (the game's path is in the add-on's preferences) and keeps the
list in Blender's user config folder.

## The exported file (`.s3cm`)

Little endian. `"S3CM"`, `u32 version` (1), `u32 chunk count`, then chunks: 4-character tag, `u32 size`, payload.
A string is `u16 length` + UTF-8. Positions are in the game's axes.

| Chunk | Payload |
| --- | --- |
| `INFO` | strings: title, sky, .blend path, Blender version |
| `TEXS` | `u32 count`; each: name, `u32 width, height, kind (0 colour, 1 lightmap), packed size`, zlib(RGBA8, rows bottom-up) |
| `MATS` | `u32 count`; each: name, `i32 albedo, lightmap` (texture index, -1 none), `f32 rgba[4]`, `u32 alpha mode (0 opaque, 1 clip, 2 blend)`, `f32 cutoff`, `u32 flags (1 two sided)`, surface name |
| `MESH` | `u32 vertices, indices`; vertices 48 bytes: position 3f, normal 3f, uv 2f, lightmap uv 2f, `u32 material`, `u32 has lightmap uv`; then `u32` indices |
| `COLL` | `u32 triangles`; 9 floats per triangle; then per triangle `u32 material`; `u32 object`; `u32 flags (1 out of bounds)` |
| `RAIL` | `u32 count`; each: name, type, `u8 closed`, `u32 points`, 3 floats per point |
| `OBJS` | `u32 count`; each: name, role, parent, kind (Blender type), origin 3f, local x / y / z axes 3f each (with scale), local box centre 3f and half size 3f, `u32 points` + 3 floats each (a curve), `f32 fov` (a camera, degrees), `u32 props` + (key, value) strings |
