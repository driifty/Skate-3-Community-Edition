> 2026-10-29 follow-up: original freeskate camera eye/target and native linear projection conversion recovered; original board T/B restored (fixes dark underside without changing shadows); native APT ascent textHeight fixes shared footer label/icon alignment. See [CAS guide](CREATE_A_CHARACTER_POSES_AND_FINGER_ANIMATION.md) and [menu button layout](MENU_BUTTON_LAYOUT.md). Upstream riding-camera update merged locally as2392c21; no upload. Full Release build and104/104 registered tests pass.

> 2026-10-29 current implementation: see [Create-a-Character poses and finger animation](CREATE_A_CHARACTER_POSES_AND_FINGER_ANIMATION.md) and the top of HANDOFF.md. Correct cac_edit bank, authored board track/standing placement, original room decal UVs, CAS lighting/shared exposure and calibrated camera are now implemented; full Release build and104/104 tests pass. Older viewer-bank/fixed-pose/fingerless-default descriptions below are historical. Native camera/adaptive exposure and all pro materials remain gaps.

# Free Play systems: how each piece works (catalogue)

Standing user instruction (2026-10-28): everything we work on must be parsed and catalogued, with how it works, in the handoff
and research notes. Evidence labels: VERIFIED (read from game data or checked by a test/screenshot), INFERRED (a reasoned guess),
HOST (a placeholder the renderer supplies), NOT DONE.

## 1. Flow

Career pause menu (crossbar, Career > Main) -> `SoloFreeskate` row (VERIFIED name in the TU3 row table at 0x206be0) ->
skater picker (`cas/spawnskater.swf`, Free Play mode) -> X Settings -> options (`main/freeskate_options.swf`) -> B back to the
picker; A "Go Skate!" starts free skate as the picked skater. The Free Play mode crossbar's `SoloFreeskateOptions` row (0x206c44)
opens the options screen directly (INFERRED route; the native `sub_826004A8` case is not traced).
Host wiring: `PauseFrontEnd` (assets/src/challenge_map.cpp) states `spawn_skater` and `free_skate_options`;
`PauseMenuHost` (viewer/examples/pause_menu_host.hpp) owns the screens; test `freeskate_options_authored_ui`.

## 2. Skater picker (`cas/spawnskater.apt`)

* Class `spawnskater` (frame 0: `screen = new spawnskater(this)`); statics `kMaxVisibleMenuItems = 14`,
  `State_UpdateList = 1`, `State_UpdateButtonHelp = 2`, `State_ShowGamercard = 3`, `State_HideGamercard = 4`,
  `eScreenMode_SkateWith = 100`, `eScreenMode_Freeskate = 200`, `eScreenMode_DemoPublic = 300`.
* Native service `_global.SkaterSpawner`: `GetScreenMode()`, `GetSkatersData()` = `[count, names[], isHeader[], isSpawned[]]`,
  `GetLastMenuHighlightIndex()`. Controls: `menu_picker` (`AddItem`, `SetValue`, `GetValue`, `EnableWrap`, `UpdateInput`,
  `IsAtTopOfMenu`), `panel` (`SetHeader`, `AddButtonItem`), `scrollbar` (`SetNumberOfItems`, `SetSliderLength`).
* Freeskate mode: header `ID_FREEPLAY_HEADER`, buttons B `ID_COMMON_BACK`, A `ID_FREEPLAY_ACTION` ("Go Skate!"),
  X `ID_FREESKATEOPTION_SETTING_TITLE` ("Settings"). Skate With mode: header `ID_CROSSBAR_SKATE_WITH`, extra X
  `ID_SKATEWITH_DISMISS_SKATER`, gamercard line (`ID_ONLINE_HUB_VIEW_GAMERCARD`). Demo mode header `ID_DEMO_SELECT_SKATER_HEADER`.
* Retail capture (user screenshot): headers "You" and "Pro Skaters:", the player's skater "The Legend", then the pros
  alphabetically with Coach Frank in the list; the background is the character-creator set (section 5).
* Port: `assets/spawn_skater.hpp/.cpp` (`SpawnSkaterScreen`, `SpawnSkaterModel`). The host supplies rows from
  `private/menu/skater-roster.txt` (`tools/skater_roster.py`). Up/Down calls `screen.UpdateInput(AptUp/AptDown key, 0)`.
* menu_picker callbacks: it asks `_global.Game.OnMenuGetItemEnabled(menuID, index)` for every row (and calls `Game.OnMenuHilight` /
  `Game.OnMenuSelect`); without a `Game` object every row is drawn disabled (grey) and no row highlights. Button help images come from
  the host's FE image table (`image_texture`). VERIFIED by screenshot against the user's retail capture (colours, selected glow, X/A/B icons).
* Pose source (VERIFIED from the game data): `data/anim/cac_viewer_male.abin` clip `CAS_STAND` (501 frames @ 30 fps; deltas over the CAC_MALE bind pose, added with ACS AddSQT), loaded by `Character::CASAnimationManager` (symbols: CASPresManager 8253AD38/8253B3A8, CASCharacterAnimator); pros: `marquee_viewer.abin` MARQUEE_STAND and `sk83_marquee_viewer.abin` CAS_SINGLE_POSE_1..8. Baked by `tools/cas/bake_cas_pose.py` and applied in the scene (see HANDOFF "RETAIL CAS_STAND POSE"). Board from the RIGHTHAND bone (INFERRED; the clip's SKATEBOARD_ROOT translation convention is unresolved).
* Required pose (user capture): every listed skater stands upright facing the camera, left hand holding the board upright beside him, own CAS look; the displayed skater follows the highlighted row. Pose source lead: `data/anim/SkaterPresentationDB.abin` (miscload.big, 7,312 bytes, hashed names). NOT DONE (see HANDOFF "REQUIRED POSE").
* Scene: while open, the viewer shows the character-creator set with a fixed camera (see section 5); physics keeps running on a neutral pad.
* NOT DONE: skater holding the board beside him (retail pose), CAS lighting, purple selected glow, header dimness, localized names,
  SkateWith/DemoPublic modes, real unlock list.

## 3. Options screen (`main/freeskate_options.apt`)

* Class `freeskate_options`; rows `mTraffic`, `mPedestrians` (both `highlight_slider`, `SetNumBars(10)`, `GenerateSlider`) and
  `mAISkaters` (`highlight_selector`, On/Off). `kState_Traffic = 0`, `kState_Pedestrian = 1`, `kState_AISkaters = 2`;
  `SetState(999)` = `UpdateSelection`.
* Native service `_global.FreeSkateOption`: `GetTrafficSetting()`, `GetPedestrianSetting()`, `GetAISkatersSetting()`,
  `GetSelection()` (TU3 family at 0x825AD680). The screen compares the slider value with the setting to pick the audio cue and
  sets the subtitle (traffic: none/light/medium/high text; pedestrians: none/some/...; AI: `ID_COMMON_ON/OFF`).
* Port: `assets/freeskate_options.hpp/.cpp` (`FreeSkateOptionsScreen`, `FreeSkateOptionsModel`: traffic 0..10, pedestrians 0..10,
  ai_skaters). HOST defaults 5/5/on. The values drive nothing yet.

## 4. Pro swap

`tools/convert_pros.py` -> `private/npcs/pros/<recipe>.s3skater` for the 32 roster pros (old recomp pipeline native_roster.prepare for
recipe -> `character.glb`, then `tools/glb_to_skater.py --skinned-character --native-frames`). Pros share the player's 35-joint
skeleton, so the physical skater poses them unchanged. Go Skate! sets `SpawnSkaterModel::chosen`; deck_viewer reloads the same map
with `--character <model>` (`MapTravelRequest::character`). Marquee recipes: `data/content/recipe/marquee/<name>.xml` (+ models
`marquee/model/<name>/<slot>/<arena>.rx2`, textures `marquee/texture`). `ai_skater_01..09` recipes are the A.I. skater actors.

## 5. Character-creator backdrop

`data/content/world/models/DIST_CreateSakter.rx2` (+ `_Textures.rx2`) in `big/miscload.big`: 7 meshes (wall/ledge/floor), placed at
y = 200. Packed by `tools/cas/pack_createskater.py` into `private/cas/CreateSkater.skate` and shown as a stand-alone map while the picker is open (see HANDOFF "PICKER BACKDROP NOW RENDERS"): render-only skate with stand-in collision, scene switch through the district-reload mechanism (`MapTravelRequest::scene`, `--scene-picker`). Retail skater pose (holding the board), camera framing and CAS lighting NOT DONE.

## 6. Living world (population)

* Content: `content/livingworld.big` (196 pedestrian model files, 217 textures, recipes `recipe/livingworld/*.recipe|xml`, vehicle
  recipes `recipe/vehicle/*`, 112 vehicle rx2). Behaviour: `big/miscload.big` `data/state/livingworldentities/{pedestrian,vehicle,marquee}`
  (AI graphs, motion graphs, plugins), `data/livingworld/PluginDescriptor/*.xml`, anim banks `Pedestrian*.abin`, `VehiclesDB.abin`.
* Placement: district `cSim_*.xsf` region layers `livingworld_npc_census`, `livingworld_vehicle_census`,
  `livingworld_security_guard_areas`, `livingworld_dmo_safety` (RW4 arenas, ATOC processor 0xAB329A6A; record types 0x00EB000F
  layer / 0x00EB0010 quadtree / 0x00EB0011 key table). Extractor: `tools/livingworld/extract_regions.py`. Layer leaf keys are vault
  keys: a census key resolves (db.big skatercollections) to `tLWCensusEntry` {group, key, count word}, a `tLWGroupEntry` and a
  `RefSpec` array of `livingworld_entity` keys (class 60D703C77CAB1631). Entity key names are `<kind>_<gender>NN`
  (`skater_male01`, `tourist_female01`, `jock01`, `bum03`, `male_ambassador_big`, `female_granny_1`) hashed with the vault hash64.
* NOT DONE: entity records (not in the shipped db.big), pedestrian conversion, the pedestrian motion-graph runtime, spawner,
  vehicles.

## Hand research correction (2026-10-29)

Read [FINGERS_AND_HAND_POSES.md](FINGERS_AND_HAND_POSES.md) before using the historical hand notes below. Gameplay selectors have now been found inside ABIN clips; modern CAS uses direct finger tracks. The reference packed RAW quaternion decoder is wrong for hand POSES and old hand-library bakes must be regenerated. Modern uncompressed CAS finger tracks are unaffected by that specific defect. Legacy sk83_marquee_viewer part routing is unresolved, so its existing single-pose bakes are not authoritative. There are 34 finger joints, with names/order checked against the existing game-name dictionary. Board attachment remains a separate unresolved transform. The report provides native addresses, formats, measured bind errors, an implementation plan and local evidence paths.

## 7. Hands and fingers (how they work)

* Mesh: Arm slot skinned to finger joints (per hand 17: Hand, Index1-3, Middle1-3, InHandPinky, Pinky1-3, InHandRing, Ring1-3, Thumb1-3).
* Rig: 148-bone hierarchy; body 0..31 (+ board bones 25..31), left fingers 32..48 (parent LEFTHAND 16), right fingers 49..65 (parent RIGHTHAND 12).
* Retail grip: finger tracks inside `CAS_STAND` (cac_viewer_*.abin) over the CAC bind pose (ACS AddSQT deltas).
* Gameplay: `SkaterRightHand.abin` / `SkaterLeftHand.abin` (17-bone hand rigs, clip `POSES` = 62 hand poses at 60 fps), `*HandPres.abin` bind rigs, driven by `Sk8::Actor::DispatchHandsFaceAnim` (82593318). Faces: `SkaterFacePres.abin` (49 bones, 102 poses).
* Viewer bundles currently carry only the 36 body joints, so fingers are rigid (open hand). See HANDOFF 'HOW THE GAME'S HANDS WORK' for the fix plan.

### 7b. Fingers: implemented for the pros (VERIFIED by screenshot)

* Bone index space = `ABIN.BONE_NAMES` of the old pipeline (131 names): 0..31 body/board, 32..65 fingers (per hand Thumb1-3, Index1-3, Middle1-3, InHandRing+Ring1-3, InHandPinky+Pinky1-3; left 32..48, right 49..65), 66..69 `*_REPARENTED` helpers.
* `tools/cas/convert_fingers.py` -> `private/npcs/pros_f/<recipe>.s3skater` (69 joints; re-execs character_glb.py with the helpers moved to 66..69 and an extended AnimSource).
* `tools/cas/bake_cas_pose.py` -> `private/cas/cas_stand.sqt` (66 bones: parents, names, delta + bind SQT); `--right-hand-frame/--left-hand-frame` swap in a frame of the 62-pose hand library (`tools/cas/bake_hand_poses.py`).
* Viewer (scene): joints matched by name to CAC bones, a2w * G[k] * inverse(T * bindG[k]).
* Open: The Legend (default skater) has no fingers; the board-grip frame of the hand library is unknown; gameplay does not drive fingers.

## 8. Tool and data index for this work

| Tool / file | Purpose |
|---|---|
| tools/skater_roster.py | pro roster text for the picker (private/menu/skater-roster.txt) |
| tools/convert_pros.py / tools/cas/convert_fingers.py | pro bundles without / with finger joints |
| tools/cas/pack_createskater.py | character-creator set -> private/cas/CreateSkater.skate |
| tools/cas/bake_cas_pose.py, bake_hand_poses.py | CAS_STAND pose / hand pose library |
| tools/livingworld/extract_regions.py | district population layers |
| SKATE3_SCENE_CAM / SKATE3_SCENE_BOARD / SKATE3_CAS_POSE / SKATE3_SCENE_INPUT | picker-scene tuning and test hooks (main.cpp) |

### 7c. Waiting loops (VERIFIED playing)

* `cac_viewer_male/female.abin` CAS_STAND and `marquee_viewer.abin` MARQUEE_STAND: 501 frames @ 30 fps, 148-bone hierarchy, tracks for body, board and finger bones 0..65, stored as deltas over CAC_MALE / CAC_FEMALE / RIG_TPOSE bind.
* Baked by `tools/cas/bake_cas_clip.py` (format 'CASC'); played by the scene viewer with blend_sample + ACS AddSQT per frame; the presentation root is frozen after the skater settles.
