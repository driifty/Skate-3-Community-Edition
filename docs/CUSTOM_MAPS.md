# Making a custom map in Blender

A custom map is a `.blend` file. The game reads it by running Blender in the background, so there is no export step:
save in Blender and the game picks the map up. You need Blender 4.2 or newer installed (the game finds it under
`C:\Program Files\Blender Foundation`, or set `blender = <path to blender.exe>` under `[maps]` in `config.ini`).

The full reference (every property, how each challenge type runs, the file the game caches) is
`research/CUSTOM_MAPS.md`.

## Try the example first

`maps/ExamplePlaza/ExamplePlaza.blend` is a small plaza with a ledge, a rail, a manual pad, a bank, a quarter pipe, a
stair set and one challenge of every type.

- Start the game on it: `skate3_deck_viewer retail maps\ExamplePlaza\ExamplePlaza.blend --physical-skater`.
- Or pick it in the game: pause > skate.Park > New Park > lot **Custom Maps**. Every `.blend` in the `maps` folder next to
  the game is listed there (a map shows its picture once it has been loaded one time).
- Keep Blender open beside the game. When you save the `.blend`, the map reloads and you stay where you were.

If Blender is not installed, or the map has an error, the game says why in a popup and loads University instead.

## Install the add-on

The add-on is the folder `tools/blender/skate3_map_tools`. Zip that folder, then in Blender: Edit > Preferences >
Add-ons > Install from Disk, and pick the zip. Its panels are in the 3D view's sidebar (N), tab **Skate 3**.

The add-on only helps you edit. Everything it sets is an ordinary custom property (`s3_role`, `s3_surface`, ...), so a
map made without it loads just the same.

In the add-on's preferences, set the game's path once. That lets **Play in Game** start the game on the open file and
lets the trick picker read the trick groups from your own game.

## Building the map

- **Scale:** 1 Blender unit is 1 metre. Z is up.
- **Geometry:** every mesh is drawn and solid by default. Faces are one-sided, like the game's own ground: normals must
  point out of the solid. Pieces do not have to share vertices: a ramp or a wall may simply stand on the floor.
- **Role** (Object panel): *Visual* for detail that should not be solid, *Collision* for a simpler solid shape of a
  detailed mesh, *Out of Bounds* for a surface that puts the skater back on the map (put a big one under the map).
- **Surface** (Material panel): what the ground is (concrete, wood, metal, grass ...). It sets how the wheels sound and
  grip, from the game's own tables. The colour comes from the material's Base Color (an image or a plain colour).
- **Grinds** (Grinds panel): in Edit Mode select the edges of a ledge or a coping and press **Mark Grind Edge**. A rail
  can also be a plain curve (Add > Grind Rail).
- **Spawns** (Add panel): a spawn point's arrow shows the way the skater faces. Mark one as the default.
- **Sky:** the scene's `s3_sky` names the retail world whose sky, sun and exposure the map borrows (`University`,
  `DownTown`, `Industrial`).
- **Lighting:** the map is lit by the sun and sky with real-time shadows. **Bake Lighting** (Map panel) adds baked ambient
  occlusion on top, which grounds objects better.
- **Check My Map** (Map panel) lists problems before you load: no spawn, flipped normals, a grind edge with no ground
  near it, a challenge with a missing part.

## Challenges

Add > Add Challenge puts a challenge at the 3D cursor with its parts (start arrow, boundary, camera ...) and its
settings in the Object panel. Each one runs the real game's own script for that type on your box.

| Type | You place | Settings |
| --- | --- | --- |
| Own the Spot | a box around the spot; a boundary box; a start | own score, kill score |
| Hall of Meat | a box the bail has to pass through; a start | own score, kill score (the bail's Hall of Meat points) |
| Own the Lot | a box around the lot; a start | points to score, time limit |
| 1-Up | a box (marks the place); a start | seconds per turn, how strong the pro is |
| Street / Tranny Contest | a box around the contest area; a start | round time, the best-sequence score to beat (0: taking part wins) |
| Photo | a box where the trick is done; a camera; a start | trick group (empty: any trick) |
| Film | a box where the tricks are done; a start | two trick groups, one clip each |
| Follow the Leader | a curve: the leader's route; a start; an end box | how far behind you may fall, the leader's speed |
| Death Race | a curve: the race line; gate boxes (the last is the finish); a start | time limit, kill time, racers (0 to 3), their speed |
| S.K.A.T.E. | a box around the area; a start; a waiting spot | none. It is a Party Play game: pick it in Party Play's S.K.A.T.E. list |

Walk onto a challenge's start (it has the game's glowing sign-up marker) and press D-pad up for its poster. Results
are kept per map in `local/custom-maps/<map>.results`; your career save is never touched.

## Limits

- A map is loaded whole: keep it to a size a skate park has, not a city.
- No pedestrians or traffic.
- Textures are uploaded uncompressed (with mipmaps): prefer 1024 or 2048 pixel textures.
- A contest has one round; a film has two clips; a race has at most 12 gates and 3 AI racers; AI skaters ride their
  line on the ground without tricks.
