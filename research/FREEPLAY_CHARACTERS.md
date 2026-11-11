# Free Play characters: the pros' face rig

2026-11-11, branch `freeplay-characters` (Claude side session). Base-XEX/TU3 identity warning unchanged. Labels: R = RECOVERED (read
in TU3 code or data), I = INFERRED, P = PROVISIONAL.

## Symptom

Playtest 654014, Free Play picker (The Legend, Cuz, Seb, Shingo): with Cuz highlighted his head was a long skin-coloured spike going up
out of the frame; body, tee, shorts, shoes and board were right. Playing as Cuz, the face was dragged forward off the skull into a
beak shape. Same on main d2b340c (hidden runs, `research/private/freeplay_characters/`).

## Cause (R, from the bundles)

The pros come from the converted `private/npcs/pros_f/<recipe>.s3skater` bundles (S3SKTR06, `tools/cas/convert_fingers.py` over the old
recomp `character_glb`). A bundle lists the RX2 model's bones (the skin palette) and stores a joint's parent only when that parent is in
the palette too. 27 of the 35 Free Play skaters' palettes have no `Face` and no `Offset_Jaw` bone, so their 27 face joints (Jaw,
the lips, eyes, eyelids, brows, cheeks, creases, nose, mouth corners, upper lip) and, in the 18 with 101 joints, the four
`ShoulderHlp` / `UpLegHlp` helpers are stored as roots (parent -1; the 97-joint palettes have no helpers):

| Palette | Skaters |
| --- | --- |
| Face + Offset_Jaw present (103 / 99 joints) | Atiba Jefferson, Danny Way, Eric Koston, Jerry Hsu, Lucas Puig, Pat Duffy, PJ Ladd, Terry Kennedy |
| no Face / Offset_Jaw (101 / 97 joints) | the other 27, incl. Cuz, Seb, Shingo |
| other rig (81 joints, `Offset_*` face roots) | z_legend (Isaac, cheat-codes branch) |

The viewer poses a skin joint either from an animation bone of the same name or rigidly on its nearest skin ancestor that has one (the
face on Head). A root has no ancestor, so these joints fell back to the PHYSICAL skater's part 0 (`character_part`): in the picker the
physics skater is not where the CAS pose draws the body, so every vertex shared between Head and a face joint stretched between the
two (the spike); in gameplay the face sat on the physics part instead of Head's render pose (the beak).

## What TU3 does (R)

- `Sk8::SkaterPresEntity::InitSkinning` 82782178: for each LOD part's model, `Sk8::RemapBones` 827A53A0 (model, &max bones, the
  presentation `Andale::HierarchyData`, default `"Hips"`), then `Sk8::FillInvBPBuffer` (same hierarchy, `"Hips"`).
- `Sk8::RemapBones` 827A53A0 allocates `boneRemap` (4 x `tRModelData::m_iNumBones`) and maps every entry of the model's
  `m_pBoneNameTable` to `Andale::HierarchyData::GetBone(hierarchy, name)`; a name the hierarchy lacks gets the `"Hips"` bone. The
  model's bone table carries no parents: ancestry is the hierarchy's.
- `Sk8::SkaterPresentation::InitAnimation` 82787EA8 loads that hierarchy, `data/anim/SkaterPresentationDB.abin` (database
  "SkaterPresentationDB", 131 bones; the face bones are 82-130), and the face bind databases `data/anim/facebinds/rig_Tpose.abin`,
  `facebinds/CAC_male.abin`, `facebinds/CAC_female.abin` (database "SkaterFacePresDB"; sub_82C2ADB0 also builds `data\anim/facebinds/`
  paths).
- Every frame 8278CBA0 runs the helper joints (82474A80), `SetData` SQT and MATRIX, `AnimCmdSys::AnimCommandSystem::PoseWithMatMult`
  828CF000 and `ExtractData` MATRIX: matrices for the whole presentation skeleton, which the skin reads through `boneRemap`.

So in TU3 a face bone's matrix is its presentation-skeleton chain (Head -> Face -> Offset_Jaw -> Jaw -> lips ...), whether or not the
model's bone table holds Face. IDA dumps (copy `research/private/tu3/symbols/sk83_tu3-fpchars.i64`, script `fpchars_dump.py`):
`research/private/tu3/symbols/fpchars/`.

## The port

- `helpers::presentation_skin_parents` (tools/deck_viewer/presentation_helpers.hpp): every skin root whose name the presentation
  skeleton has gets the nearest skeleton ancestor the skin has; stored parents, names the skeleton lacks and the skeleton's own roots
  (Hips) are kept; a repair that would close a cycle is dropped. R (the ancestry is the skeleton's, by name, as RemapBones binds it).
- main.cpp `presentation_skeleton()`: SkaterPresentationDB.abin's names and parents once per process (--anim-assets, else
  private/stock/data/anim, the file the helper joints already read). `character_skin_parents` feeds the physical-part fallback, the
  gameplay render pose's rigid ancestors and the picker's rigid ancestors. Log: `SKIN_ANCESTRY <n> skin roots under their
  presentation-skeleton ancestor: Jaw->Head LeftLowerLip->Jaw LeftEye->Head ... RightShoulderHlp->Spine3 ...`.
- Cuz: picker `SCENE_POSE joints on CAC bones: 58/101, 43 rigid on their nearest posed ancestor` (was 58 + 8, 35 on the physics
  skater); gameplay `RENDER_POSE ... 24/101 joints on hierarchy bones, 77 rigid` (was 24 + 42).
- I: with the FACE blend-pose stream and the facebinds poses not ported, a face bone keeps its bind local, so its skin matrix is its
  nearest posed ancestor's (Head, or Jaw for the lips). This is the same rule the render pose already used for the 8 skaters whose
  palette has Face. Expressions / lip movement are not ported (as before).
- Unit checks: presentation_helpers_units (synthetic Cuz-like palette, stored parents kept, unknown names, cycle guard).

## Checks

Hidden, muted runs on a scratch copy of the playtest save; before = build-main d2b340c, after = this branch. Every Free Play skater
(The Legend, the 35 pros_f skaters, z_legend) in the picker set (`--scene-picker --character <bundle>`, the arguments the picker's own
model swap uses, 150 frames) and in University (fixed front camera 295.5,75.5,-430.6, 90 frames): 148 shots, all SHUTDOWN clean.

| Joints | Skaters | Picker before (CAC + rigid) | Picker after | Gameplay after (hierarchy + rigid) | Repaired roots |
| --- | --- | --- | --- | --- | --- |
| 101 | 18 incl. Cuz, Seb, Shingo | 58 + 8 | 58 + 43 | 24 + 77 | 31 (27 face + 4 helpers) |
| 97 | 9 | 58 + 8 | 58 + 39 | 24 + 73 | 27 |
| 103 | 7 pros + The Legend | 58 + 41 | 58 + 45 | 24 + 79 | 4 helpers |
| 99 | PJ Ladd | 58 + 41 | 58 + 41 | 24 + 75 | 0 |
| 81 | z_legend (Isaac) | 58 + 8 | 58 + 23 | 24 + 57 | 15 (`Offset_*` face roots; the helmet hides the face) |

After the fix every joint of every skater is posed. Picker shots of the unaffected skins (The Legend, Atiba) are 0 px different
before / after; gameplay shots differ by run-to-run noise only (the same exe twice: 19.5k px, max 69). Contact sheets:
`research/private/freeplay_characters/freeplay_characters_{picker,picker_head,game,game_head}.png` (left before, right after),
plus `cuz_picker_{before_main,after}.png`. ctest 168/168 (-j 1).

## Not done / seen on the way

- Call Skater and other living-world skaters: `living_world.hpp` `Binding::make` gets the stored parents
  (`extra_actor_joint_parents`); a root face joint with no OnBoard bone is set to the actor `base` (line ~283) unless the actor is the
  mission leader (Reda's head bridge). Called pros with a 101 / 97-joint palette will show the same stretch. Passing
  `presentation_skin_parents` there is the same fix (call-skater session's area; not changed here).
- The bundles stay converted files (research/RETAIL_DIRECT.md "Character models"); this fix is at run time and leaves them alone.
- In gameplay the pros ride the default board (private/npcs/boards is not in the tree); in the picker they hold the retail CAS board.
  Pro materials fall back to `private/character-native.s3matx` (private/npcs/native-inputs is not in the tree). Not changed.
