# Custom maps from Blender (Community Edition)

Status (2026-11-28, branch `blender-challenges`): the add-on makes only the Party Play / online types (S.K.A.T.E., Spot Battle,
Session Spot, 1-Up, Hall of Meat; the user: "change the challenges that blender plugin has too to be party play and online
challenges we dont care for the story at all"), each with a turn time, and they play in Party Play and online between
Community Edition players ("Party Play and online" below, "Session Spots and turn times"). The game no longer builds walk-up career challenges from a custom map's boxes (developer switch
`SKATE3_CUSTOM_CAREER=1`); the career types' sections below are the history of that path (`custom_challenges.hpp` and its
ctests stay).
Status (2026-11-23, branch `custom-maps`): maps load, draw, collide and grind; every challenge type of the add-on runs
on the retail game's own script; maps are listed in the Challenge Map's Locations tab; grind lines are found on the
geometry (the auto-spliner); drawn / solid follow Blender's restriction toggles. This file is the contract between the three parts: the Blender add-on
(`tools/blender/skate3_map_tools/`), the exporter the game runs (`export_map.py` in that folder) and the game's loader.
Working notes of the session are in `research/COMMUNITY_EDITION_SESSION.md`.

## How a map reaches the game

1. A map is a `.blend`. The game is started on it (`skate3_deck_viewer retail maps\ExamplePlaza\ExamplePlaza.blend`),
   or picked in the game: the Challenge Map's Locations tab and skate.Park's New Park both list every `.blend` under
   `maps\`.
2. The game looks for the map's cache, `local\cache\maps\<name>-<key>.s3cm`, keyed on the .blend's path, size and time.
   If there is none it runs Blender in the background: `blender -b <map.blend> --python export_map.py -- <cache>`.
   Blender applies modifiers and geometry nodes, so the game gets what the viewport shows. The exporter is built into
   the exe (the game writes it to `local\cache\maps\export_map.py` when it changes).
3. The game reads the cache (`assets/custom_map.hpp`): drawn meshes, materials and textures, collision triangles with a
   surface per material, grind rails, markers (spawns, challenge boxes).
4. While the map is loaded the game watches the .blend; when it is saved again the map reloads.
5. Or the map is a map pack (`.s3map`, made by the game: `--pack-map`, the add-on's Pack for Sharing): sealed, read
   as it is, with no Blender and no cache ("Map packs" below).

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
| The maps in the Challenge Map's Locations tab | `custom_challenges::map_district` (one district per map, one row per spawn), `MissionHost::set_custom_maps`, `main.cpp` (`custom_districts`), `custom_map_last_markers` (a map that is not loaded: only INFO and OBJS of its cache are read) |
| Drawn / solid from the toggles, every curve a rail, the auto-spliner | `export_map.py`: `restrictions`, `geometry_role`, `role_of`, `curve_rails`, `mesh_rails`, `auto_grind_lines`, `drop_along`; `preview_rails` is the same for the add-on's overlay |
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

**Grinds.** Rails are polylines in the exported file: every curve, chains of marked mesh edges, and the lines the
exporter's auto-spliner finds on the solid geometry (below). They go to the grind system as authored rails, like a
converted map's. Rail, ledge and coping are not different data in TU3: the game tells them apart by the collision
around the rail. The game does nothing new for the found lines: they are rails in the file like the others (type
`auto`).

**Locations.** Every `.blend` under `maps\` is a district of the Challenge Map's Locations tab, after the retail and DLC
worlds: its title is the map's, its rows are the spawn points ("Start" for the default one). A row's id is
`fe:cm_<map>_<spawn>`; picking one travels to the map and puts the skater on that spawn, and inside the map it
teleports. The rows of a map that is not loaded come from its export in the cache (exported again first when the .blend
was saved after it: "The lists read the map as saved" below); a map that has never been
exported has the one row "Start".

**Challenge boxes.** A box runs a retail challenge of its type as its template: the retail state graph and records are
used unchanged; the catalogue entry is the template's with the box's own shapes on the template's trigger volume ids
and the box's start on the template's locators; the box's name, title and targets are put over the records while it
runs. Results are kept in `local/custom-maps/<map>.results`, never in the career or the profile.

## Measured (Example Plaza, hidden muted runs, Easy)

The checks are scripts in `maps/ExamplePlaza/checks`; each file says how to run it. `tools/custom_maps/pos_report.py`
reads the run's log. Results of 2026-11-23:

| Check | Result |
| --- | --- |
| Export | Blender 5.2 runs in the background in 2.5 s; the second start reads the cache; 476 drawn / 488 solid triangles, 8 materials, 14 rails (5 drawn by hand, 9 found) |
| Collision build | 1400 edges matched (88 of them by the resting-edge stage), 64 open (the floor's outer border and free edges) |
| `seams_flat` | 51 m straight across ten floor seams at up to 8.4 m/s: the deck's height never changes (largest step per tick 0.00000 m), vertical speed 0.000 m/s at every seam, state stays 100 (riding) |
| `bank_foot` | the bank stands on the floor with no shared vertices and no bottom face: the board rolls from the floor onto it with no bump or stall (vertical speed rises over six ticks as the trucks enter), rides to the top and off the back, lands riding |
| `grind_ledge` | ollie onto the ledge, whose edges nobody marked (the auto-spliner found them): grind state 401 (50-50) for 85 ticks along 5.5 m of the ledge, 403 at its end, a riding landing. Tick for tick the same as when the edges were marked by hand |
| `grind_rail` | ollie onto the curve rail: grind state 401 for 45 ticks, off the end, a riding landing |
| A bar with no curve | test map: the example without its Rail curve, so the 5 cm mesh bar has only the line the auto-spliner finds along its top. The same script: grind state 401 for 45 ticks, as on the curve |
| Drawn only (arrow toggle off) | test map: a 6 x 2 m wall across the seam check's path with its arrow off. It is drawn (still), and the skater rolls through it at tick 180 with no change in height or speed |
| Drawn and solid | the same wall 10 m further on, untouched: the skater stops at it (0.45 m before its face, speed 0) |
| Solid only (camera toggle off) | test map: a 4 x 4 x 0.5 m box with its camera off. Nothing is drawn there (still); the skater dropped over it rides at deck height 0.5875 m = the box's top plus the board |
| Locations list | from University: Challenge Map > Locations lists the maps after the DLC worlds; a row travels to the map (4.8 s with a fresh export) and puts the skater on that spawn; a second row teleports inside the map |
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

Not measured by a script: the auto-spliner on a large hand-made map (it ran on the example, the test shapes of the
add-on's tests and the test map above), how riding feels by hand, wheel and grind sounds by ear (the surface words are logged:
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
| `s3_auto_grind` | off: the auto-spliner finds nothing on this map | on |
| `s3_auto_grind_angle` | how sharply the surface must turn at an edge for it to be a grind line, in degrees | 30 |
| `s3_auto_grind_min_length` | found lines shorter than this are left out, in metres | 0.75 |

### Object: `s3_role`

| Role | For | Meaning |
| --- | --- | --- |
| (empty) / `both` | meshes | drawn and solid, unless a restriction toggle says otherwise (below). On a curve: scenery, not a rail |
| `visual` | meshes | drawn, not solid (whatever the toggles say) |
| `collision` | meshes | solid, not drawn (a simpler collision shape for a detailed mesh) |
| `out_of_bounds` | meshes | not drawn; touching it puts the skater back on the map |
| `grind` | curves, meshes | every spline / edge is a grind rail (every curve is one without being told) |
| `spawn` | empties | a spawn point; `s3_default` marks the one the map starts at |
| `challenge` | any | a challenge box (below) |
| `challenge_part` | any | a child of a challenge box; `s3_part` says what it is |
| `ignore` | any | not exported |

Other object properties: `s3_grind_type` (`rail`, `ledge`, `coping`: for the checks and the editor's colours; the game
tells them apart by the shape around the rail), `s3_auto_grind` (`on` / `off`: the auto-spliner for this mesh; unset =
on unless the mesh has marked edges), and any `s3_*` property is passed to the game as text.

### Object: Blender's restriction toggles

Drawn and solid are also read from two of Blender's own toggles (the Outliner's restriction columns; `hide_render` and
`hide_select` in Python), on the object or on every collection that holds it. No property of ours and no change to
Blender: an add-on cannot add a column to the Outliner, so the two existing ones that fit are used.

| Toggle | Off means |
| --- | --- |
| camera (`hide_render`) | not drawn in the game; still solid |
| arrow (`hide_select`) | not solid in the game; still drawn |
| both | left out of the map |
| monitor (`hide_viewport`), or a collection unticked in the view layer | left out of the map |

The eye (hidden in the viewport, H) changes nothing. An object in several collections is switched off by its
collections only when all of them are. `s3_role` = `visual` or `collision` says it outright and wins over the toggles;
the add-on's Role "Drawn and Solid" also switches the object's own two toggles back on. The add-on's Check My Map
lists the objects the toggles make not solid, not drawn or left out (one line per kind), because both toggles have
another everyday use in Blender (keeping something unclickable, keeping a helper out of renders).

### Curves

Every curve is a grind rail: each spline is one rail, sampled as Blender draws it. A curve with a bevel or an extrusion
is drawn and solid as its tube too (by the same toggles; both off = a rail only) and its rail is lifted onto the top of
the tube. Not rails: a curve whose `s3_role` is `both` (scenery), a challenge's route or part, and a curve that is only
the bevel or taper shape of another curve.

### The auto-spliner

`export_map.py auto_grind_lines`, on every solid mesh (`both` / `collision`; not on a curve's tube, whose curve is its
rail). HOST: TU3 has no such thing, its rails are authored data. It finds, in world space:

- **Bars.** A connected part of the mesh no thicker than 0.15 m around its long axis, at least the shortest length
  long, not flat (a decal) and not standing up (a post): one line along its top, whatever its cross-section.
- **Edges.** An edge with exactly two faces whose normals differ by the edge angle (30 degrees) or more, convex, with
  its open side up (the bisector of the two normals at least 0.35 up) and not running up a wall (at most 0.75 of its
  direction vertical). Such edges are chained, cut where the chain bends more than 35 degrees, and dropped when shorter
  than the shortest length. Two lines that run side by side less than 0.2 m apart (a thin wall's two top edges) become
  one down the middle.
- Nothing on a material whose surface is `stairs`, `grass`, `dirt`, `sand`, `gravel` or `water`, and nothing on the
  border of an open mesh (an edge with one face).
- A found line that runs within 0.25 m of a rail the author made (a curve over a bar, marked edges), all along, is
  left out. A mesh with marked edges gets only those unless its `s3_auto_grind` is `on`.

Known limits: a round rail that bends is found only where it is straight enough to be a bar (make it a bevelled
curve); stairs made without the `stairs` surface get a line on every step; a ledge modelled with a bevelled (rounded)
edge finer than the edge angle has no single sharp edge to find (lower the angle, or mark it).

### Mesh

- An edge attribute `s3_grind` (boolean): the marked edges are grind rails (ledge edges, coping). Chains of marked edges
  become one rail each. A mesh with marked edges is left alone by the auto-spliner.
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

## Party Play and online (2026-11-27)

The add-on's types (`tools/blender/skate3_map_tools/challenges.py` TYPES): `skate` (S.K.A.T.E., eChallengeTypes 4), `own_the_spot`
(labelled Spot Battle, 53), `one_up` (32), `hall_of_meat` (33): the four types the port's Party Play (`party_play_host.hpp`
locations: 53, 4, 33, 32) and online games (`online_play.hpp` challenge_net_type) run, and since 2026-11-28 `session_spot`
(Session Spot, 53 with CumulativeScoring). Settings: title, description, and (since 2026-11-28 every type's, before only 1-Up's)
`s3_time_limit`. Removed: Photo, Film, Follow the Leader, Street / Tranny Contest (career), Own the Lot (no Party Play / online
game) and Death Race (online Death Race unfinished, ONLINE.md), the own / kill / pro scores, the trick picker
(`tricks.py`), the camera and end parts. An older map's boxes of those types are an error in Check My Map and left out of the
export (`export_map.REMOVED_CHALLENGE_TYPES`, `story_challenge`). Add-on tests: 13 / 13 in Blender 4.2 and 5.2 on the
regenerated `maps/ExamplePlaza/ExamplePlaza.blend` (Spot Battle "Ledge Lord", Hall of Meat, 1-Up, S.K.A.T.E.).

### Session Spots and turn times (2026-11-28, branch `blender-challenges`)

User: "theres 2 kinds of spots in skate 3 a session spot and a spot battle, we need both"; "anything that requires times too,
eg spot battles games of skate hall of meat 1up, they need the ability to set the time cause some challenges need to be like
1.05 like megapark just allow the person to enter a number of minutes".

RECOVERED (Skate 3 TU3 db.big, `skate3_challenge_lab <db.big> <name> --fields ...` and `--strings state:message`):
- The two kinds of spot are one type (eChallengeTypes 53, graph `spot_battle`, net type 0). A **Session Spot**'s record has
  `CumulativeScoring` (Bool) true; the spot_battle script reads it into `vars.UseCumulativePoints` (the DPO bar's turn score /
  best total, the leaderboard's ID_VARIANT_SESSIONSPOT line; PARTY_PLAY.md, ONLINE.md). Session Spots: ots_dwtn_05, 10-14,
  ots_indu_06-11, ots_univ_10-14; the rest of the 31 `ots_*_ol` are Spot Battles (the field unset = false). All 278 names the
  graph's handlers use were read on Megapark (`ots_univ_10_ol`, Session) and Wrong Hole (`ots_dwtn_02_ol`, Battle): only
  CumulativeScoring, TimeLimit, the volumes / locators and the fly-through scene differ.
- Every Party Play / online type's turn time is the record's `TimeLimit` (Float, seconds; read by spot_battle, hall_of_meat,
  skate and 1up): Spot Battles 15-40 s, Session Spots 20-65 s (Megapark 65 s: the timer's "1:05", so the user's "1.05" is
  minutes.seconds), S.K.A.T.E. 15 s, Hall of Meat 15 s (hom_dwtn_02 20), 1-Ups 20 s (1up_sksc_01 22). NumRounds 3 (spot, HoM).

The add-on: type `session_spot` (Session Spot, the Spot Battle's parts); `time_limit` on every type, stored as seconds in
`s3_time_limit`, shown and typed as minutes.seconds (`challenges.seconds_from_clock` / `clock_from_seconds`; .60 and up carry,
1 s to 99:59), defaults 15 s (S.K.A.T.E., Spot Battle, Hall of Meat), 30 s (Session Spot, the retail median), 25 s (1-Up, as
before). Check My Map warns on a time that is not a number. The game: `custom_party_type("session_spot")` = 53;
`custom_games` puts `TimeLimit` (every type, `custom_turn_time`) and a Session Spot's `CumulativeScoring = true` over the
template's record (`Host::Custom::fields`, ChallengeValue: a Lua number 0 would be true, so the flag is a Bool). The template
stays the first type-53 game (Wrong Hole). Party Play lists Session Spots with the Spot Battles (as retail); the online Custom
Maps tab gives them a heading of their own ("Session Spots", `ChallengeInfo::session_spot`, `custom_online`). Online key: a
box with values of its own hashes them into its key (`Host::custom_rules_key`: `"skate3-native/" + id + "/TimeLimit=65/
CumulativeScoring=true"`), so a copy of the map with another time, or a build that does not set it, is never put in the same
game (it would run the round out of step); a box with none keeps the key it had. Side effect: a timed box's games are not
shared with builds from before 2026-11-28 (a 1-Up box with its 25 s included, though those builds set it too). The example map
has a Session Spot on the bank ("Bank Session", 65 s).

**One box, both hosts** (`tools/deck_viewer/custom_party_play.hpp`, `party_play_host.hpp` statics):
- `custom_games(file, map)`: each box as `Host::Custom` (id `cm_<map>_<object>`, type, the box, the boundary part (a Spot
  Battle without one: the box + 10 m, as the career's Own the Spot), the start / wait markers, `fields` = the box's TimeLimit
  and a Session Spot's CumulativeScoring).
- `Host::custom_template(db, custom)`: the first retail game of the type placed in a world (key order), renamed to the id.
  Seen: Spot Battle on `ots_dwtn_02_ol`, Hall of Meat on `hom_univ_03`, 1-Up on `1up_sksc_01`, S.K.A.T.E. on `skate_indu_02`.
- `Host::place_custom(custom, self, start_locator, index)`: the record's volume fields take the box (SpotVolumes,
  TurnBasedStartVolume) or the boundary (ScoringBoundary, ChallengeBoundary; the box when there is no boundary); the location
  fields' locators become the start marker (the waiting fields: the wait marker), four side-by-side spots each. Spot Battle's
  record: SpotVolumes 1 (box) + ScoringBoundary 1 (boundary); S.K.A.T.E.: SpotVolumes, TurnBasedStartVolume, ChallengeBoundary
  (all the box); Hall of Meat and 1-Up name none of these (a Hall of Meat turn is one bail from the start, anywhere).
- `Host::custom_data(self, custom)`: the numbers over the record's fields. The retail place's scene is never played.

**Party Play:** every loaded-once map's boxes in their type's setup list (`custom_locations`, the map's export as saved); choosing
one travels to the `.blend` (`custom:` world) and `party->customs = custom_games(...)`. Run (hidden, `--party-play
<id>:player,mike_carroll`, ExamplePlaza): all four start; 1-Up teleports both players.

**Online:** `online_play::ChallengeInfo::custom` entries for every loaded-once map's boxes (main.cpp's online list, built at the
first scene load): key `StringHash64("skate3-native/" + id)` (this port's own, so only players whose Content lists the same id,
i.e. who have the same map file and box names, are offered the game), map = the lower-case `.blend` stem. The Online
Challenge Map's **Custom Maps** tab (mission_host.hpp `populate_online_map`: a category a type, rows by map) uses the other
tabs' rows (`online:<id>`). SINCE 2026-12-09 there is no Custom Maps tab: the boxes are in their type's Versus list under the
map's title, each map has a whole-map online free skate under Freeskate Locations > Custom Maps, and a Game row filters by game
(research/ONLINE.md "Custom maps on the Online Challenge Map; the Game filter"). The Party Play map lists the boxes the same way.
Travel: a map stem that is no district is looked up among `find_custom_maps(custom_maps_folder())`.
Round: `online_challenge::Host::load_custom` (template + place_custom + custom_data, TU3's graph, no scene). Arrival: the box's
start marker (+1.2 m a slot). Runs (hidden, local Rust 0.3.6 server): one client, a whole three-round custom Spot Battle and
its rematch; two clients on the map (B joining after 45 s): both 73 state changes, the same sync points, "Round 1..3",
"Challenge Complete!"; B starting in University with `--online-pick`: "travelling to custom map exampleplaza", joins in slot 1,
the same rounds. Not run: S.K.A.T.E. / Hall of Meat / 1-Up custom games online (same path), with real pads.

**The lists read the map as saved (2026-12-04).** User: a Session Spot titled "Snow Sesh" in the add-on "doesnt show up properly
ingame". Their cache held one export, made from the save before the rename (the newer .blend was 3 bytes shorter: "Session
Spot" -> "Snow Sesh"), and every list that names a map's boxes without loading it read that export: Party Play's rows (the
Challenge Map), the online Custom Maps rows and the online key's gameplay hash, the Locations rows. The map's reload watcher
only runs with no menu open, and a map that is not loaded is never exported for a list. Now `custom_map_last_markers(blend,
settings)` runs `refresh_custom_map_export` first: a .blend that has an older export of its own but not a current one is
exported again with Blender before it is read (the player's Blender: `custom_map_list_settings(blender_path)` in main.cpp).
A map never loaded is still not exported for a list, and nothing is done for packs or Skater XL maps. Once per save of the
.blend in a run: a failed export (in the lists or in `load_custom_map`) is logged, not run again until the next save, and its
last export is kept meanwhile (the export now removes the map's older exports only after it has written the new one).
- An export is a map's own when its INFO names that .blend, or a .blend that is gone (moved / renamed): `export_belongs`.
  Exports are named `<stem>-<key>.s3cm`, so `maps\a\MAP.blend` and `maps\b\MAP.blend` share a stem; before, each one's load
  deleted the other's export and each was listed with the other's boxes, and with the refresh they would export each other
  in turn at every list.
- The headers name the map by its title (the scene's `s3_title`, else the .blend's name), as the Locations list always did:
  Party Play's "<title> (custom map)" (`Location::world_title`), the Custom Maps tab's (`ChallengeInfo::map_title`). They
  showed the stem ("MAP", "map").
- Check (hidden, the bug-fix test folder, a copy of ExamplePlaza as `maps\titletest\MAP.blend`): exported once, then its
  Session Spot renamed in Blender (`SessionSpot_Bank` "Bank Session" -> "Snow Sesh Test", scene title "Title Test Map");
  the old build lists `cm_map_sessionspot_bank "#Bank Session"` (`SKATE3_PARTY_TRACE`); the fixed one logs "MAP was saved after
  its last export ... exporting it again for the lists", exports once (3.2 s, the old export removed), lists `"#Snow Sesh
  Test"`, and the next start exports nothing. Shots: Party Play's map "Title Test Map (custom map)" > "Snow Sesh Test"; online
  (local skate2-server) Custom Maps > Session Spots "Title Test Map" > "Snow Sesh Test". A never-loaded second
  `maps\titletest2\MAP.blend` exports nothing and is not listed with the first one's boxes.
- Still open: two maps of one stem share their challenge ids (`cm_<stem>_<object>`), results file and online map name. The
  export runs on the thread that builds the list, so the first list after a save waits for Blender (seconds for a big map).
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
| `LITE` | `u32 count`; each: position 3f, `f32 size` (0.5 Small .. 2 Large), `u32 spot`, direction 3f (a spot's; an area light's too since 2026-11-28, with `spot` 0) |
| `LITX` | (2026-11-28) beside `LITE`, in its order: `u32 flags` (1 a Blender light, 2 Night Only), `u32 kind` (0 point, 1 spot, 2 area), colour 3f (linear), `f32 watts, radius, spot size (radians, whole cone), spot blend`, half width 3f, half height 3f (an area light's, game axes, x scale; a disk or ellipse as the rectangle of its area), `f32 custom distance` (0 none). 64 bytes each; an emissive object's light is all zero |

### Blender lights (2026-11-28, branch `blender-challenges`)

User report: an area light lit like a point light, a 10000 W light barely lit a tunnel, and lights could not be told apart
for day and night. What it was: `LITE` carried only a size from the power (`sqrt(W / 1000)` clamped 0.5 .. 2, so 4000 W
and up were all Large), no colour and no shape; the viewer made every light a Street Lamps lamp, lit only at night (Street
Lamps Auto with a dark custom sky, or On), never by day under the retail sky.

Now (HOST, not retail data; `viewer/src/debug_viewer.cpp custom_map_lamp`, `renderer/shaders/map.frag host_lamp_reach`):
- A Blender light with `LITX` is a lamp with `HostLampStyle::physical`: its colour, an inverse square `w / (d^2 + r^2)`
  softened only by its own size (Radius), and a window to its reach. A spot's cone edge is its Spot Blend. An area light is
  a flat Lambertian emitter, lit by Lambert's polygon formula (the vector irradiance `F = 1/2 sum edge angle x edge-plane
  normal` over its rectangle's four edges; `w |F| / area`, which far off is `w / d^2`), to its front only. The first version
  lit from the rectangle's nearest point (softened by `sqrt(area / pi)`): 2.48 x too bright under the user's 25.5 x 0.3 m
  strip 6.45 m up (checked against the strip's exact line integral, |F| 0.0700 both).
- Calibration: Blender lights a surface `d` m from a point light of `P` W as a sun of strength `P / (4 pi^2 d^2)`; a sun of
  strength 1 is taken as the game's full day light on a white surface (0.6 in map.frag's lamp units); the lamps' exposure
  is 15 x Lamp Brightness. So `w = P / 1000` (P x 0.6 / (4 pi^2 x 15) = P / 987). An area light is 4 x that on its axis
  (Lambertian, `P / pi^2` against `P / (4 pi^2)`). Reach: Custom Distance, else where the light has fallen to 0.002
  (`sqrt(15 w / 0.002)`), 0.5 .. 127.5 m.
- Day and night: a light is lit day and night unless its `s3_night_only` is on (`HostLampStyle::day`, host_lamp_colours bit
  30). vk_renderer.cpp sends the day lights whatever the Street Lamps setting and the time of day, the other lamps only while
  the street lamps are lit; map.frag scales each lamp by `host_lamp_level` (1 for a day light, `host_lamp_strength()` for
  the rest) inside `host_lamp_reach`, so the lamp loops run while any lamp is sent (`host_lamps_lit`). The lamp-head glow,
  the light halo and the emissive halos still follow the street lamps (night). A Blender light has no lamp-head glow or halo
  (Blender does not show a light itself in a render; first try drew a round glow disc on the tunnel ceiling over the strip).
- Seen (hidden, scratch tunnel 8 x 3 x 40 m, retail University sky = day): before, a 10000 W area strip added nothing; now
  10000 W floods the floor and walls white (as Blender at that power), 500 W gives a long warm band the strip's length with
  the ceiling behind it unlit; a 500 W point light a round pool that lights the ceiling too; a 500 W spot (70 degrees) a
  disc on the floor; Night Only: off by day, on with Street Lamps On. University with Street Lamps On: main and this
  build differ only where things move (skater, leaves, dust).
- Limits: lamp light is not blocked by the world (only the skater casts lamp shadows, from the three strongest point /
  spot lamps; area lights cast none), so a light in a room also lights the ground outside it within its reach. At most 64
  lamps are lit at once, nearest the camera first.
- Emissive objects' lights are unchanged (night lamps sized by Emission Strength).
- Hidden lights (user report 2026-11-28, "over exposing it massivly", with a Cycles viewport render nearly black): the user's
  snow sesh.blend had a 10000 W area strip hidden with the eye and two 0.2 W strips showing; the export sent all three (it
  checked only the camera and monitor toggles). A light now goes to the game only when `visible_get()` (export_map.py
  `light_shown`: the eye, the collection's eye, exclusion, the monitor) and not off for rendering; a mesh keeps ignoring the
  eye (its toggles are the camera and arrow columns).

## Map packs (`.s3map`, 2026-11-28, branch `map-packs`)

User: "want a build system that packs everything for sharing to people ... a optimized file format for sharing", then
"dont let a user open a map pack this should be a 1 way packing that builds it into better data format for both size and
loading on speed ... this is for security more than anything so people after the fact change it to cheat".

A pack is the one file a map is shared as: the map ready to play (no Blender, no export), smaller and quicker to load, and
sealed. It holds no `.blend` and nothing reads a map back out of it. (A first version written by the add-on in Python,
with the `.blend` inside and an Open Map Pack button, was replaced the same evening on that word: an add-on is open Python,
so it cannot hold a key; only the game can seal.)

### Made by the game

`skate 3.exe --pack-map <map.blend> [<out.s3map>] [--blender <blender.exe>]` (main.cpp `pack_map_command`, first thing in
`main`, before the playtest layout: no window, no game files; lines `S3PACK ...`, exit 0 when packed). The add-on's **Pack
for Sharing** saves the file and runs it (operators.py `pack_command`, its own Blender passed as `--blender`; a modal timer
waits, Esc kills it); it needs the game's path in the add-on's preferences, as Play in Game does.
`custom_map_world.cpp build_map_pack`: `load_custom_map` exports the .blend with Blender into a temporary folder of its own
(not the game's cache; removed afterwards), then `map_pack.cpp write_map_pack` builds the pack from that export:

- `TEXS` -> `TEXB` (custom_map.hpp): BC1 for an opaque image, BC3 when any texel's alpha is below 255, every mip to 1 x 1
  (`assets/bc_encode.cpp`: each block's principal axis, inset 1/16, one least-squares refinement kept when it fits better,
  nearest of four colours; BC3 alpha spans the block's range in eight steps; mips are rounded 2 x 2 means). Kept RGBA8: an
  image `visual_map` changes per material (a blended material's albedo under an Alpha below 1: its faded copy; every
  emission image: its dimmed copy).
- `MESH` welded: identical 48-byte vertices made one (first-use order); the exporter writes three per triangle.
- `INFO` keeps the .blend's file name only (not its folders).
- Every other chunk byte for byte.

### The file (`viewer/map_pack.hpp`)

`"S3MP"`, `u32 version` (2), `u8 id[16]` (random), `u32 section count`, `u32 META size`, META (UTF-8 `key=value`: name, title,
packed, gameplay; readable without the key), then on 16-byte boundaries the table (per section: 4-char tag, `u32 packing`
(0 stored, 1 XPRESS Huffman, 2 LZMS: Windows' Compression API), `u64 size unpacked`, `u64 offset`, `u64 size stored`) and the
sections. Each is AES-256-GCM (Windows' bcrypt) of its S3CM file, then the 16-byte tag:

- key: HMAC-SHA256(the game's map pack key, `"s3map v2\0"` + id); nonce: SHA-256(id + tag)[0..12); associated data: the
  header, META, and the section's tag, packing and size. So any change to a section, to META or to the header fails every
  open; a section cannot be moved to another pack.
- `MARK` (XPRESS Huffman): `INFO`, `OBJS`, `PREV` and `GAME` (the gameplay hash, 32 bytes): what the map lists open (titles, markers,
  picture), small.
- `MAP ` (LZMS): `MATS`, `EMIS`, `LITE`, `LITX`, `GLOW`, `TEXB`, `MESH` (every level of detail), `LODS`, `COLL`, `RAIL`. Reading the whole map also checks the
  sealed `GAME` against the map's own chunks.
- Refused, with a sentence in the game's popup ("The map pack X can't be played: it has been changed since it was packed, or
  it was packed by another build of the game, so it cannot be played."): a failed open, a wrong hash, another version. A
  changed pack is not listed.

The key: `online/tools/release_gen.cpp` writes `SKATE3_MAP_PACK_SECRET` = SHA-256(`"skate3 community edition map pack\0"` +
the release key, trimmed and lowercase) beside the online build secret (`online::map_pack_secret()`); no version in it, so
packs survive the Rust port's version raises. The release key itself never reaches the exe; the secret is never printed. A
build without the release key seals with all zero: its packs open only in such builds (the packer says so). `main` hands the
key to `viewer::set_map_pack_key` first thing.

### Online: the gameplay hash

SHA-256 of a map's `MATS`, `COLL`, `RAIL` and `OBJS` chunks (each tag, size and payload, in that order) as the export wrote
them: its surfaces, solid triangles, rails and markers with every challenge setting; not its look (a texture repainted keeps
it, a wall moved changes it; `map_pack_tests`). A pack keeps those chunks byte for byte, so the .blend it was made from and
the pack give the same. `custom_map_gameplay_hash`: a pack's sealed one, a .blend's from its last export in the cache (only
those four chunks read; kept per file identity for the run). main.cpp's online list adds `/map=<first 16 hex digits>` to
every custom box's rules key, so the wire key differs for any other map. The hash is the game's own reading of what it will
load: an edited cache file or a rebuilt .blend gives its own hash and meets only copies with the same edits.

What this does not stop: someone who takes the key out of the game's exe can seal anything (as with the online secret); the
hash still keeps their map out of other players' games. Offline, a player's own copy is theirs to change.

### Measured (2026-11-28, hidden muted runs, Easy)

- Example Plaza: export 0.5 MB, pack 0.3 MB (1,428 vertices welded to 525), packed in 3.6 s (3.6 s of it Blender's export).
  Earlier v1 runs: the pack and the .blend draw the same picture (mean difference 0.0024), `validation_messages=0`.
- The user's snow sesh (scratch copy; the original only read): export 69.1 MB; pack 8.1 MB with LZMS (packed in 10.6 s), 11.6 MB
  with XPRESS Huffman (5.7 s); the game reads, checks and unpacks it in 267 ms (LZMS) / 99 ms (XPRESS) of a load ready in
  about 5 s, against 9.9 s from the .blend (Blender's export alone 5 s). LZMS kept: 30% smaller for 0.17 s.
- `map_pack_tests` (26 checks): BC within 12 of a gradient, welded mesh, RGBA8 kept for the faded glass, the .blend's folders
  gone, markers-only, refused with another key, a changed byte in MAP, a changed META, a newer version; the hash follows a
  moved wall and not a repainted texture.

### Not done

- (LODs: done 2026-11-29, "Drawing custom maps fast" below.)
- Baked collision in the pack (the game builds it at load, beside the visual chain: not on the critical path for snow sesh).

## Drawing custom maps fast (2026-11-29, branch `map-packs`)

User: "blender maps, like snow sesh on rpcs3 run better than retail map for performance with ours its the opposite im only getting
like 150 fps in a map thats tiny 1 are you doing lod generation while compiling the map if no do that 2, optimizes performance so
skate 3 renders it fast i think in a map like snow sesh 500fps is good target".

### Where the time went (hidden runs, 2560 x 1440, 4x MSAA, Graphics Overhaul on; RENDER_STATS / SKATE3_GPU_PASSES)

- snow sesh 6.3 ms of GPU a frame (~158 fps, the user's 150), University 3.0 ms; about the same triangles drawn (104k / 83k).
  Its cost doubled with the pixels (1600 x 900: 3.1 ms): shading, not geometry. The difference was all in the scene pass
  (GPU_PASSES 5-6: 3.6 ms against 2.4); shadows and post effects cost no more than University's.
- Overdraw: a new RENDER_STATS counter (SKATE3_MAP_FRAGMENTS=1: the opaque map draws' fragment shader invocations, in place of the
  frame's primitives, as two pipeline statistics queries cannot be active at once) gave 3.0 fragments shaded per pixel on snow
  sesh against University's 1.85. HOST blocks are drawn in export order: the tunnel's walls, the ground and what lies behind
  them all shaded.
- Its three Blender lights: about 1.75 ms with the overdraw, 0.4 ms after it.

### Nearest first (renderer: ClusterCullOptions::front_to_back)

A map of HOST blocks (no TU3 islands: a custom map) or of a pack's level-of-detail islands is culled into one range per visible
cluster, each with its box's squared distance from the eye, sorted nearest first within each cull mode (back-culled first): two
multi-draw-indirect batches as before. Retail islands keep TU3's order. SKATE3_FRONT_TO_BACK=0 turns it off (A / B).
- snow sesh 1440p: 3.0 -> 1.76 fragments per pixel; GPU 6.35 -> 3.16 ms (paced runs); 71 -> 143 fps uncapped (with another game
  on the GPU at the time). The picture is the same (opaque order only).
- A depth pre-pass (map_world.vert, an empty fragment stage, the opaque blocks' depth first) was tried after it: 1.62 fragments
  per pixel either way, no faster. What is left over 1.0 is MSAA's: pixels on triangle edges shaded once per triangle (35 px
  triangles at 1440p). Taken out again.

### Levels of detail (map packs: LODS)

The packer (map_pack.cpp build_lods) cuts the welded mesh into 32 m cells (by triangle centre) and each cell's piece of one opaque
material is simplified twice (assets/mesh_simplify.cpp: quadric edge collapse, half-edge only, so no new vertex; a collapse that
turns a triangle more than ~75 degrees from its own original normal or leaves a sliver is not taken; error caps about 3 cm and
15 cm), to about a quarter and a sixteenth (kept only when it saves at least a fifth). Locked: every position two vertex records
share (UV / material seams), every vertex two pieces share, both ends of every open edge, so any mix of levels meets without
cracks. Distances: level 0 below 48 m, level 1 to 128 m, level 2 beyond (the eye to the cell's box). Blended pieces keep their one
level. MESH holds every level's triangles in runs (cell, level, material); LODS lists the runs.
- The game: custom_map::File::lods (parse checks they cover the mesh in order), visual_lods (visual_map's order: an unseen
  material's runs dropped), debug_viewer attach_map_islands makes them RetailIslands with lod_near / lod_far (group = cell);
  attach_island_clusters gives the clusters lod_near2 / lod_far2 and marks the simplified levels' triangles (lod_hidden). The
  scene cull (lod_select) keeps a cluster while its group's distance is in its band; every other cull (reflections, blended
  ranges) draws level 0 only; the world shadow casters leave the simplified levels out.
- snow sesh: 267 cells; 387,101 triangles, 69,566 at level 1, 32,416 at level 2; the pack 8.1 -> 8.5 MB, 5 s longer to pack. At the
  spawn (inside the tunnel) 104k -> 97k triangles drawn and the same picture (difference 0.0002); 927 clusters (the runs) instead
  of 4,286 HOST blocks, overdraw unchanged (1.71 per pixel).

### The map's picture from a camera

The add-on's Map Picture Camera (role "picture": a camera, Add panel, placed at the 3D view's eye) is exported as a marker (OBJS,
with its vertical fov). After packing, build_map_pack starts the game itself again, hidden: `retail <pack> --physical-skater
--hidden --mute-audio --no-controller --no-hud --picture-camera --frames 150 --window-size 1024x1024`, a profile and career save of
its own in the temporary folder, `--screenshot`. --picture-camera puts the frame camera on the marker every frame (the path
--fixed-camera takes: position, its -Z as the view, its +Y as up (roll), its fov) and hides the player (DebugViewer::
set_player_hidden). The screenshot, scaled to 512, replaces the pack's PREV: map_pack.cpp replace_map_pack_picture opens the
pack, swaps the chunk and seals it again under a new id (the map section copied as stored, never a key and nonce twice). Without
the camera, or when the run fails, Blender's view from above stays (S3PACK says which).
- A first version put the debug camera (F2) on the marker: the hand-off to the renderer runs only with the camera rig started
  and the shot showed the spawn; the --fixed-camera path works.
