# Custom maps from Blender (Community Edition)

Status (2026-11-23, branch `custom-maps`): maps load, draw, collide and grind; every challenge type of the add-on runs
on the retail game's own script. This file is the contract between the three parts: the Blender add-on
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
| The leader's route and the racers' lines | `tools/deck_viewer/custom_challenge_lines.hpp` (`challenge_lines_hook` in `challenge_ai_lines.hpp`) |
| S.K.A.T.E. boxes in Party Play | `tools/deck_viewer/custom_party_play.hpp`, `party_play::Host::Custom` |
| The map's picture in the map list | `export_map.py render_preview` (chunk `PREV`), `PauseMenuHost::add_custom_map_picture` |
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
`Lightmap` UV map) is used as occlusion on top: white = open. It dims the sky's light by its own value and takes the
sun out of deep creases (under 0.35), where the shadow map cannot reach. The add-on's Bake Lighting makes it (Cycles
ambient occlusion, one image per material and object).

**Textures.** RGBA8 with a full mip chain made on the GPU. They are not block compressed (the repo has no encoder for the
game's formats); a map's textures cost four bytes a texel.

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

| A map that cannot be read | no Blender found: popup "Blender was not found ..." and University loads; a damaged .blend: popup "Blender could not open the file ..." |
| Reload on save | the .blend's time changes while the map is up: the game exports again and reloads it with the skater at the same spot and heading |
| Baked lighting | the add-on's Bake Lighting on all 13 drawn meshes (7 s): the export carries 25 lightmaps; against the unbaked map from the same camera 32,596 of 1,440,000 pixels change (the pad's and the ledge's shaded sides darken) |
| Map picture | Blender's Workbench draws the map from above at export (512 x 512, about 1 s); New Park's picture box shows it undistorted for the lot "Custom Maps" |

Challenge boxes (the example map has one of every type). Headless: `skate3_challenge_bridge_check <game data> <id>
--custom-map <export> ExamplePlaza`; ctest runs the same on a test map made in code (`custom_challenge_*`, 12 entries,
no Blender needed). Each runs the retail script of its type to the end with no script error. ctest
`custom_challenges_rules` checks what is written here rather than taken from the retail records, on made-up telemetry in
the game's own objective runtime: a bail in the box under / over the score, outside the box, through the box, two bails
in a row; a trick of the right group, the wrong group, any group, outside the box, bailed; the AI line made from a curve
(on the curve, at its speed, slowing at its end, one chain per racer).

| Type | Headless (objectives forced, scores and places scripted) | In the game (hidden run) |
| --- | --- | --- |
| Own the Spot | Owned It, the HUD target is the box's own score | sign-up, poster, accept, Owned It, result saved in the map's results file |
| Hall of Meat | Owned It; with the Kill It objectives, Killed It | sign-up, accept; a scripted ride into the platform's wall at 14 m/s: a real bail in the box, the game's bail HUD shows its score (3850), the objective completes when the bail is over: Owned It, the retail end dialog |
| Own the Lot | the lot starts its activity; two 2000-point sequences: Owned It | the lot's sign-up starts the activity; HUD "Accumulation Target 0 / 3,000 pts" |
| 1-Up | three turns against the pro's score model: Owned It | the turns run, the pro's targets come from the box's `pro_score` |
| Street / Tranny contest | score over the box's own score: Owned It; under it: lost; no score to beat: Owned It | a 20 s round against one model contestant, then the results |
| Photo | Owned It, the photo scene is asked for at the camera part's place | Owned It, the photo scene plays at the camera part |
| Film | both clips: Owned It | Owned It |
| Follow the Leader | leader in the end volume, then the player: Owned It | the physical leader rides the drawn route (125 m in 17 s, within about 1 m of the line) into the end box |
| Death Race | finish under the kill time: Killed It; over it: Owned It; an AI first: lost | three racers leave the grid, ride their lines and finish after 29 s; the gate ribbons are drawn at the map's gates |
| S.K.A.T.E. | (Party Play: not a career script) | from University: Party Play's setup, its S.K.A.T.E. list, the map's entry, travel to the map; the game starts there on the box ("Round 1, Player 1 ready"), the waiting player stands on the wait marker |

Sign-up markers: every box has the glowing sign-up ribbon of its type over its start (10 drawn on the example map).

Not measured by a script: how riding feels by hand, wheel and grind sounds by ear (the surface words are logged:
`CUSTOM_MAP surface ...`), lip tricks on the coping, a challenge won by actually skating it (the objectives were
forced or the scores scripted, except the Hall of Meat bail), a full S.K.A.T.E. game.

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

Common settings on the challenge object: `s3_title` (shown on the poster and in the HUD), `s3_description`,
`s3_signup_radius` (how close the player has to be to sign up, default 3 m).

| Type (`s3_challenge`) | The object itself | Parts (`s3_part`) | Settings | Won by |
| --- | --- | --- | --- | --- |
| `own_the_spot` | box: the spot (tricks done in it score) | `boundary` box (stay inside; default: the spot grown by 10 m), `start` marker | `s3_own_score`, `s3_kill_score` | the points |
| `hall_of_meat` | box: the area the bail has to pass through | `start` | `s3_own_score`, `s3_kill_score` (Hall of Meat points of one bail) | a bail in the box worth the points |
| `own_the_lot` | box: the lot (tricks in it score) | `start`, `boundary` (default: the lot grown by 10 m) | `s3_own_score` (points), `s3_time_limit` (seconds) | the points before the time is up |
| `one_up` | box: marks the place (nothing tests it) | `start`, `wait` | `s3_time_limit` (seconds per turn, 10..90), `s3_pro_score` (how strong the pro is) | beating the pro's turns |
| `street_contest`, `tranny_contest` | box: the contest area (a sequence scores anywhere in it) | `start`, `wait` | `s3_round_time` (16..600 s), `s3_own_score` (the best sequence to beat; 0 = taking part wins) | a best sequence over the score |
| `photo` | box: where the trick has to be done | `camera` (a Camera: where the photographer stands), `start`, `boundary` | `s3_trick` (trick groups from the picker, comma separated: any of them; empty = any trick) | landing the trick |
| `film` | box: where the tricks have to be done | `start`, `boundary` | `s3_tricks` (two trick groups, comma separated: one clip each; empty = any trick) | landing both clips |
| `follow_the_leader` | curve: the leader's route | `start` (default: 4 m behind the leader), `end` box (default: around the route's end) | `s3_max_distance` (metres), `s3_speed` (the leader, m/s) | entering the end box after the leader, never further behind than the distance |
| `death_race` | curve: the race line (the AI racers ride it) | `gate` boxes in name order, the last one is the finish (default: one finish at the line's end), `start` | `s3_time_limit`, `s3_kill_time`, `s3_racers` (0..3), `s3_ai_speed` (m/s) | finishing first; under the kill time = killed |
| `skate` | box: the area | `start`, `wait` | (Party Play: two to four players) | Party Play's rules |

In the game each box gets the walk-up sign-up and poster, retry and quit, and results saved per custom map. The game runs
the retail game's own script for the type, read from the player's game files, with the box's area, route and targets
put in place of a retail challenge's.

### How each type is run (`viewer/examples/custom_challenges.hpp`)

Every box is a copy of one retail challenge of its type, its TEMPLATE. The script and the records are the template's;
what changes is listed here. All types: the name (it keys the results), the title, no retail intro scene, indicators,
speech lines or prop resets.

| Type | Template | The box's places | Values put over the records | Objective test |
| --- | --- | --- | --- | --- |
| Own the Spot | the first retail spot with one spot volume | spot volume = the box, the others = the boundary | `PointRequirement` of the Owned and Kill It groups | retail |
| Hall of Meat | `hom_dwtn_02_sp` | the volumes its objectives name = the box | none | written here: a bail that passes through the box and scores the points, complete when the bail is over (`ObjectiveHOM.GetScore`, the bail HUD's number). The bail HUD and the broken-bone slow motion are on while the box runs (the port keeps them off in the retail career's Hall of Meat challenges) |
| Own the Lot | lot `otl_dwtn_02` (catalogue entry only) + activity `otl_dwtn_02_accu_02` | scoring volume = the box, boundary | `FreeskateRequiredPoints`, `TimeLimit` | retail |
| 1-Up | `1up_sksc_01` | none | `TimeLimit`, the pro's four `AIPathScoreThreshold*` | retail |
| Contests | `vert_ind_01` (the game's one-round contest) | round boundary = the box | `RoundTime`; no `Competitors` when there is no score to beat | retail; the contestant to beat is the port's score model at the box's score (`ChallengeBridge::contest_rates`) |
| Photo | `photo_univ_08` | objective volume = the box, boundary | the objective's `HighlightDefinition`: the scene placed at the camera part | the retail shape with the box's trick groups |
| Film | `film_univ_06` | objective volumes = the box, boundary | none | the retail shape with the box's trick groups, one per clip |
| Follow the Leader | `ftl_univ_02` | end volume = the end box; the leader starts on the route's first point | `FTLMaxFollowDistance` | retail (enter the end volume) |
| Death Race | `race_univ_01` | its gate volumes in order = the gates, its finish = the last gate | the heat's `TimeLimit`, `KilledItTime`, its gate list cut to the box's gates, `Competitors` cut to `s3_racers`, no fly-through / outro scene | none (the script times the gates) |
| S.K.A.T.E. | the first retail S.K.A.T.E. game | its volumes = the box, its locations = the start / wait markers | none (Party Play reads the records as they are) | none |

Limits that come from running on a template: a contest is one round and cannot be killed; a Hall of Meat's score is one
bail's; a film has two clips; a race has at most the template's gates (11 and the finish) and three AI racers; the
leader and the racers ride their line on the ground at one speed (no tricks); a 1-Up's pro is the port's score model
(no skater rides his turns); an Own the Lot has one activity and its end message counts the retail lot's activities.

Follow the Leader and Death Race lines: the curve is smoothed (corner cutting), resampled to a node every tenth of a
second and handed to the game as its own AI path nodes (`custom_challenge_lines.hpp`); the leader is the physical AI
skater the retail Follow the Leader challenges use, the racers are the retail race riders.

S.K.A.T.E. is a Party Play game: the box appears in Party Play's S.K.A.T.E. list under its title once its map has been
loaded (the list reads the map's last export), and choosing it travels to the map.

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
| `PREV` | optional: `u32 width, height, packed size`, zlib(RGBA8, rows top-down): the map from straight above, drawn by Blender's Workbench at export; the map list's picture |
| `OBJS` | `u32 count`; each: name, role, parent, kind (Blender type), origin 3f, local x / y / z axes 3f each (with scale), local box centre 3f and half size 3f, `u32 points` + 3 floats each (a curve), `f32 fov` (a camera, degrees), `u32 props` + (key, value) strings |
