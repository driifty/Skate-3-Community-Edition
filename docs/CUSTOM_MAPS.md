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
- Or pick it in the game: pause > Challenge Map > **Locations**. Every `.blend` in the `maps` folder next to the game
  has its own entry there, after the game's worlds and the DLC ones, with one row per spawn point. Picking a row
  travels to the map (a map shows its picture once it has been loaded one time).
- It is also under pause > skate.Park > New Park > lot **Custom Maps**.
- Keep Blender open beside the game. When you save the `.blend`, the map reloads and you stay where you were.

If Blender is not installed, or the map has an error, the game says why in a popup and loads University instead.

## Skater XL maps

Maps you downloaded for Skater XL work too, with no converting: the game reads them where they are.

- Link the folder your maps are in (Skater XL keeps them in `Documents\SkaterXL\Maps`, mod.io downloads in
  `Documents\SkaterXL\mod.io\mods`): in the launcher, Settings > Game > **Skater XL maps folder**, Folder...; or set
  `skaterxl_maps = <folder>` under `[maps]` in `gamedata\config.ini` (several folders: `;` between them; `--skaterxl-maps`
  on the command line does the same). The game reads only the linked folders, themselves and one folder deep.
- Every map in them is listed in Challenge Map > Locations under **Skater XL Maps** (and in skate.Park > New Park > Custom
  Maps), with the picture that came with it. A map reached through two linked folders is listed once.
- In the Challenge Map, the Music Player and Edit Skater's item lists, press **Tab** to search (type, then Enter) and
  **Backspace** to clear the search (the keys show at the top right wherever search works). In Edit Skater the search finds an item by its name or its brand (adidas finds the Trefoil
  Tee); tattoos and graphics have no names in the game, so they are found by their file names (tribal).
- Very heavy maps (a city full of plants) are drawn with fewer details far from the skating, so they load and run.
- Maps that come with baked lighting (most do) use it: corners, undersides and shaded walls get the depth the map maker baked.
- A map's own colour settings (its post-processing: contrast, saturation, warmth) are used for its picture, and its ambient
  occlusion (the soft darkening in corners, under ledges and round objects) is drawn as the map maker set it: the Graphics
  Overhaul's **Ambient Occlusion** switch (Renderer Settings) turns it off and on.
- Big maps load in seconds (BerlinXL about 5 s from Teleport).
- Or start the game on one: `skate3_deck_viewer retail "<the map file>" --physical-skater` (the map file is the one with no
  extension next to its picture).
- You get the map's look (its textures, Crunched ones included), its colliders as the ground, its terrain (hills, painted
  ground and the trees on it), its grind splines as rails, its spawn point, and its lights as night lamps with the Graphics
  Overhaul. With the Graphics Overhaul's **Surface Detail** on, its normal maps, mask maps and height maps (parallax
  occlusion) are drawn too.
- Grinds are the splines Skater XL grinds (the ones on a grind collider; decorative splines such as fairy lights are not). A
  grind line a little inside or above its ledge or rail is put onto its top, and a line with nothing solid under it (Skater XL
  grinds those in the air) gets a thin invisible bar under it, so it can be ground here too.
- Not carried over: a map's own code (the `.dll` some maps have), animated or scripted props, particles, HDRP's post effects.
  The sky is University's.

How it works and what is still open: `research/SKATERXL_MAPS.md`.

## Install the add-on

The add-on is the folder `tools/blender/skate3_map_tools`. The test folder refresh (`MAKE_TEST_FOLDER.cmd`) writes it as
`.TESTING BUILDS\skate3_map_tools.zip` and installs and enables it in the newest Blender (4.2 or later) it finds (restart
Blender if it was open). By hand: in Blender, Edit > Preferences > Add-ons > Install from Disk, and pick the zip. Its panels
are in the 3D view's sidebar (N), tab **Skate 3**.

The add-on only helps you edit. Everything it sets is an ordinary custom property (`s3_role`, `s3_surface`, ...), so a
map made without it loads just the same.

In the add-on's preferences, set the game's path once. That lets **Play in Game** start the game on the open file and
lets the trick picker read the trick groups from your own game.

## Building the map

- **Scale:** 1 Blender unit is 1 metre. Z is up.
- **Geometry:** every mesh is drawn and solid by default. Faces are one-sided, like the game's own ground: normals must
  point out of the solid. Pieces do not have to share vertices: a ramp or a wall may simply stand on the floor.
- **Drawn only, or solid only:** use Blender's own toggles in the Outliner. Open the Outliner's Filter popover and
  switch on the camera and the arrow under Restriction Toggles (or press **Show Toggles in Outliner** in the Object
  panel). Then, per object or per collection:
  - **camera off = not drawn in the game**, still solid (an invisible wall, a simple shape under a detailed mesh);
  - **arrow off = not solid**, still drawn (detail the skater passes through);
  - both off, the monitor off, or a collection unticked: left out of the map.

  The Object panel has the same two switches as **Drawn in Game** and **Solid in Game**. The arrow is Blender's
  "selectable" toggle, so an object with it off cannot be clicked in the 3D view; if that gets in the way, leave the
  arrow on and set the object's **Role** to *Drawn Only* instead. **Check My Map** lists everything the toggles
  switch off, so a floor you made unselectable to keep it out of the way does not end up without collision unnoticed.
- **Role** (Object panel): *Out of Bounds* for a surface that puts the skater back on the map (put a big one under the
  map); *Drawn Only* and *Solid Only* say the same as the toggles, outright.
- **Surface** (Material panel): what the ground is (concrete, wood, metal, grass ...). It sets how the wheels sound and
  grip, from the game's own tables. The colour comes from the material's Base Color (an image or a plain colour).
- **Grinds:** you do not have to mark anything. The game finds the grind lines of the solid geometry itself: the
  edges of ledges, kerbs, benches and wall tops, the lips of ramps, and anything bar-shaped (a rail). With the add-on
  they show in the 3D view as purple lines while you model. Map panel: **Find Grind Lines** (on / off for the map),
  **Edge Angle** and **Shortest Line**; Object panel: Automatic / Always / Never for one mesh.
  - **By hand, a curve:** every curve is a grind rail. Draw one along anything (Add > Grind Rail gives a straight one).
    A curve with a bevel is drawn and solid as its tube as well, with the rail along the top.
  - **By hand, edges** (Grinds panel): in Edit Mode select edges and press **Mark Grind Edge**. A mesh with marked edges
    gets only those (set it to *Always* to get the found ones too).
  - Not found: stairs (give the steps the *Stairs* surface) and soft ground, lines shorter than 0.75 m, edges that
    face down, the border of an open mesh (a plane's rim), and round rails that bend (make those a bevelled curve).
- **Spawns** (Add panel): a spawn point's arrow shows the way the skater faces. Mark one as the default.
- **Sky:** the scene's `s3_sky` names the retail world whose sky, sun and exposure the map borrows (`University`,
  `DownTown`, `Industrial`).
- **Lighting:** the map is lit by the sun and sky with real-time shadows. **Bake Lighting** (Map panel) adds baked ambient
  occlusion on top, which grounds objects better.
- **Glass and see-through surfaces:** set the Principled BSDF's **Alpha** below 1 (0.15 is a clear window, 0.5 tinted
  glass); it works with a plain colour and with an image on Base Color. An image's own alpha plugged into Alpha makes a
  cut-out (a fence, leaves); with the material's Settings > Render Method on *Blended* it fades smoothly instead (a
  skyline, smoke). Alpha 0 is never drawn, which suits a collision-only helper. Transmission Weight above 0 (Blender's
  other way to make glass) is see-through too. The custom property `s3_alpha` (`opaque`, `clip`, `blend`) on the
  material forces one.
- **Glowing surfaces and lamps:** give a material's Principled BSDF an Emission Strength above 0 and an emission colour (or
  an image on Emission Color). It glows in the game: it keeps its own light at night (the night sky does not darken it),
  with a soft halo in its colour around it (faint by day, strong at night); the colour keeps its hue at full brightness,
  a strength below 1 dims it. Each object with such a material is also a light
  for the Graphics Overhaul's night lamps (Street Lamps: Auto with a dark custom sky, or On), at the middle of its glowing
  faces; Emission Strength 1 is a Medium lamp, 4 or more a Large one.
- **Blender lights:** point, spot and area lights light the game as they are set in Blender: their colour, **Power**
  (watts: more power is brighter and reaches further, as in Blender), a point or spot light's **Radius**, a spot's
  **Spot Size** and **Blend**, and an area light's **Shape** and **Size** (it lights from its whole rectangle, to its
  front only, like a light panel or a strip). Eevee's **Custom Distance** sets how far a light reaches. A sun is not used
  (the sky has its own), and a light hidden in the viewport (its eye, or its collection's) or turned off for rendering is
  left out: the game lights the map as Blender's viewport shows it. By default a light is on day and night, whatever the Graphics Overhaul's Street Lamps setting.
  Tick **Night Only** (Object panel, with the light selected) for a light that should only come on at night with the
  street lamps (a street lamp, a porch light). Lights do not go through walls in Blender, but in the game they do: a
  light inside a room also lights the ground outside it within its reach, so keep Power or Custom Distance in check
  there. A light adds to the sun and sky's light, so how dark a covered room is around it comes from the map's own
  shading (Bake Lighting, or the Graphics Overhaul's Dynamic Lighting and its shadows).
- **Check My Map** (Map panel) lists problems before you load: no spawn, nothing solid, a challenge with a missing
  part, objects the Outliner toggles have made not solid or not drawn.

## Challenges

Add > Add Challenge puts a challenge at the 3D cursor with its parts (start arrow, boundary, waiting spot) and its settings
in the Object panel. Custom maps have the game's Party Play and online challenges: each runs the real game's own script for
that type on your box, for two or more players taking turns.

| Type | You place | Turn time (default) |
| --- | --- | --- |
| S.K.A.T.E. | a box around the area (tricks are set inside it); a start; a waiting spot | 0.15 |
| Spot Battle | a box around the spot; a boundary box (where a line must land; default: the spot + 10 m); a start | 0.15 |
| Session Spot | the same as a Spot Battle | 0.30 |
| 1-Up | a box (marks the place); a start; a waiting spot | 0.25 |
| Hall of Meat | a box (marks the place); a start (each turn is one bail from there) | 0.15 |

**The two kinds of spot.** In a **Spot Battle** a turn scores its best line landed in the spot. In a **Session Spot**
everything you land in the spot during the turn adds up until the time runs out (the game's own Session Spots are
Megapark, Rosalita Park and others). The board says "Session Spot" and the bar above it shows your turn's score against
the best.

**Turn time.** Every type has one. Type it the way the game's timer reads it: minutes, a point, then seconds. **1.05**
is 1:05 (Megapark's Session Spot), **0.20** is 20 seconds, **2** is 2:00. The line under the field shows what the timer
will start at. Seconds of .60 or more carry into the minutes (0.75 becomes 1.15). The file keeps the time in seconds
(`s3_time_limit`), so a box without one plays the retail game's own time.

**Party Play:** Party Play opens on the Challenge Map: pick the type's tab; your maps' challenges are listed under each map's
name, by their titles (a map shows up once it has been loaded in the game; Session Spots are in the Spot Battle tab, as the
game's own are). Choosing one opens the Party Play settings page; Start there takes the party to your map.

**Online:** pause > Online Challenge Map > the **Custom Maps** tab lists your maps' challenges by type and map (Session
Spots under their own heading, after the Spot Battles). Join Public
Game or Create Private Game as for the game's own spots; the host's Move to Challenge works too. It goes through the same
online servers as everything else, but only Community Edition players who have the **same map** see and join these games:
the same map name (the `.blend`'s or map pack's file name) and the same challenge object names, in their `maps` folder,
loaded in the game at least once, and the very same map as skated (below). Share it with the people you play with as a map pack.

Older maps: Photo, Film, Follow the Leader, Street / Tranny Contest, Own the Lot and Death Race boxes are not Party Play or
online games, so Check My Map reports them and they are left out of the export.

## Share a map

**Pack for Sharing** (the add-on's Map panel, under Share; or File > Export > Skate 3 Map Pack) saves the `.blend` and
has the game pack the map into one file, `<map name>.s3map`, a *map pack*. The add-on needs the game's path for this
(Edit > Preferences > Add-ons > Skate 3 Map Tools, as for Play in Game): the game does the packing. From a command line:
`skate 3.exe --pack-map "<map>.blend" "<out>.s3map"`.

- **Ready to play.** The game loads a pack as it is: no Blender needed and nothing to export, so a friend without
  Blender can play it, and it loads quicker.
- **Small.** Identical vertices are merged, textures are stored the way the graphics card takes them (compressed, with
  their mipmaps), and the whole map is compressed: the user's 69 MB test map packs to 8.5 MB.
- **Quick to draw.** The packer builds levels of detail: the map is cut into 32 m cells and each cell's pieces are
  simplified twice (to about a fifth and a tenth of their triangles), drawn from 48 m and from 128 m away. Every edge
  where pieces meet is kept as it is, so no gaps open between near and far cells. Up close you see the map as you made it.
- **One way and sealed.** A pack has no `.blend` in it and nothing opens one back up: keep your `.blend`, it is the only
  way to change the map. The pack is sealed by the game: a pack that was changed after it was packed (or written by
  anything but the game) is refused with a message, not played.

Put the pack in the game's `maps` folder (or a folder inside it), or send it to the people you play with: they put it in
theirs. It is listed in Challenge Map > Locations and skate.Park > New Park > Custom Maps like any map, and its
challenges are in Party Play and online.

**Online, only the very same map meets.** A custom map's online games are keyed on the map's name, its challenge boxes
and their settings, and a fingerprint of everything that can be skated: its walls and ground, rails, surfaces and
markers. Players with the pack and the map maker playing from the `.blend` it was packed from meet; a copy changed in
any of those, packed or not, only ever meets copies changed the same way.

**A `.blend` and its pack in one folder** are one map: the game plays the one saved last. Pack for Sharing writes the
pack beside the `.blend` by default, so the game then plays the pack; save the `.blend` again and it plays the `.blend`
(and reloads it as you save, as usual).

**The map's picture.** Add a **Map Picture Camera** (Add panel; it is placed where your 3D view looks from, so frame
the shot in the viewport first, then add it) and aim it like any camera. When the game packs the map it starts itself
once more, hidden, and draws the map from that camera in the game's own lighting: that picture is the map's thumbnail in
Challenge Map > Locations and New Park. Without one the pack keeps Blender's view from straight above. Only one is used.

What a pack changes: the textures are compressed the way retail games compress theirs, so a texture with very fine
detail can look a little softer than from the `.blend`. A pack is made from the file as saved: hidden objects and
everything Check My Map leaves out are left out of it too. Nothing of your computer is in it: the `.blend`'s folder
is left out (only its file name is kept).

## Limits

- A map is loaded whole: keep it to a size a skate park has, not a city.
- Frame rate: custom maps are drawn nearest first (so what a wall hides is not shaded), like the retail worlds at about
  the same cost per frame (the user's snow sesh at 1440p: 6.3 ms on the graphics card before, 3.2 ms now; University
  about 3 ms). Most of what is left is the shading itself at the default 4x MSAA: `--msaa 2` or `--no-aa` in the launch
  options (launcher Settings > Launch) gives the most back.
  Blender lights cost a little each (three: about 0.4 ms at 1440p).
- No pedestrians or traffic.
- Textures of a `.blend` are uploaded uncompressed (with mipmaps): prefer 1024 or 2048 pixel textures. A map pack's are
  compressed.
- A custom challenge runs on a retail game of its type: its rules (rounds, letters) are that game's, apart from the turn
  time (and a Session Spot's scoring).
- Online, the list of your maps' challenges is read when the game starts: a map you load for the very first time while
  already online shows up there after a restart.
