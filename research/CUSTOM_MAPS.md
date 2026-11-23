# Custom maps from Blender (Community Edition)

Status: in progress (branch `custom-maps`). This file is the contract between the three parts: the Blender add-on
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
