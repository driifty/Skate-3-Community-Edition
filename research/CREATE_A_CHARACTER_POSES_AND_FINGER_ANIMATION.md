# Create-a-Character poses, finger animation and Free Play presentation

Updated 2026-10-29. Shared implementation notes for Codex and Claude. Target: owned Xbox 360 Skate 3 TU3 data. All changes described here are local; no commit or upload is authorized by this work.

## The important correction

**Use `data/anim/cac_edit_male.abin` / `cac_edit_female.abin`, not the similarly named `cac_viewer_*` banks, for this standing character-creator / Free Play pose.**

The earlier hand deep dive correctly found two finger systems and a packed-quaternion defect, but did not audit the edit banks. Its conclusion that the board needed an untraced hand attachment was based on the wrong viewer bank. This document supersedes that conclusion and the historical handoff notes about choosing a gameplay grip for CAS.

Native `Character::CASAnimationManager::LoadBaseAnims` at **82532E58** requests strings `cac_edit_male` at **8223A8C4** and `cac_edit_female` at **8223A8E0**. `cac_body.standing` selects **CAS_Stand**. The supplied loose `G:/Skate 3 recomp/data/anim/cac_edit_male.abin` exactly matches the stock copy; SHA-256 is `9a0e7d015ec28ef1b0b29991906806064c066f369ea9b94debe7ce42b4854b78`.

| Bank | Hierarchy | Relevant behavior |
|---|---:|---|
| cac_edit_male / female | 131 joints | CAS_STAND plus eight single poses and buff/slouch/stiff variants; authored right grip and held board |
| cac_viewer_male / female | 148 joints | Different wrist/finger pose; board track is parked below/in front of the body |
| marquee_viewer | 148 joints | The previously baked standing sample resembles the viewer path; not a justified replacement for edit CAS |
| sk83_marquee_viewer | 131 joints | Legacy clip-part routing mismatch; do not treat existing single-pose bakes as authoritative |

Matching a clip name or a skeleton's total joint count is insufficient. The edit bank's body/board/finger partitions through joint65 match the hierarchy. Later face partitions do not all match positional routing; this cache intentionally exports only joints0..65. Full face evaluation remains separate work.

## 1. What actually animates the fingers

**CAS:** the correct CAS_STAND clip directly animates the finger joints. Preserve those tracks; do not replace them with an arbitrary frame from the gameplay hand library.

**Gameplay:** OnBoard / OffBoard body clips contain separate LEFTHAND / RIGHTHAND / FACE selector streams. Keys contain a signed 16-bit time and unsigned 16-bit whole-hand pose ID. The runtime builds 32-bit blend-expression tokens and samples a 62-frame hand-pose library. It is not a byte per finger angle. See [the deeper binary-format and native-runtime report](FINGERS_AND_HAND_POSES.md) for the selector layout, expression grammar, dispatch addresses and unresolved numeric details.

The CAC joint mapping is:

| Chain | Left | Right |
|---|---|---|
| Wrist (outside the 17-joint hand library) |16|12|
| Thumb1..3 |32..34|49..51|
| Index1..3 |35..37|52..54|
| Middle1..3 |38..40|55..57|
| InHandRing + Ring1..3 |41..44|58..61|
| InHandPinky + Pinky1..3 |45..48|62..65|

There are **34 finger joints**, not33. OnBoard indexes32..35 instead contain reparenting helpers; exported extended characters move those helpers to66..69. Match joint names, not a universal numeric index.

### Packed RAW quaternion correction

The read-only reference `_raw_quat_decompress` misinterprets packed hand rotations. `tools/cas/abin_decode.py` supplies a process-local correction to owned tools without editing the reference project:

- high11 bits: yaw, spanning -pi..pi;
- middle10 bits: pitch, spanning -pi/2..pi/2;
- low11 bits: quaternion XYZ radius, spanning0..1;
- XYZ = radius * (cos(yaw)cos(pitch), sin(yaw)cos(pitch), sin(pitch)); W = sqrt(1-radius²).

Packed hand bind versus independent uncompressed CAC bind improves from errors up to about159 degrees to maxima0.125 degrees left /0.240 degrees right. This packing is strongly data-validated; Python trig is not a recovered Xbox VMX numerical backend. Old hand-library bakes need regeneration. Direct uncompressed CAS finger channels are not affected by that particular packed-codec defect.

## 2. Correct board motion: use the authored bone

With the wrong viewer bank, board joint25 evaluated around Y=-1.0 and X=0.65, so previous work substituted a tuned hand offset and quaternion. That substitution produced sliding, wrong lean and floor intersections.

With the edit bank at frame0, in animation space:

- right wrist approximately(-0.340,0.924,-0.038);
- board root approximately(-0.409,0.448,0.046).

This is the held-board pose. It includes its own rotation and motion throughout the idle.

The source board bundle contains its original RX2 root bind. The renderer reconstructs its board root as physical-deck transform * root bind. Therefore the presentation deck transform is:

`deck_world = character_root * animated_global[SKATEBOARD_ROOT] * inverse(source_board_root_bind)`

No guessed grip-frame ID, hand offset, fixed quaternion, floor clamp or contact IK is needed for this path. The seven board parts are transformed together from their assembled rest frames. They do not inherit the falling physics board's wheel/truck jitter. Presentation steering/wobble is neutral in the room. Gameplay simulation remains separate.

`SKATE3_SCENE_BOARD` belonged to the old approximation and is no longer used by this authored path. Do not restore it to hide animation-bank or bind-space errors.

### Dark board underside: original surface frame restoration

The legacy rigid board export kept a derived normal but dropped source tangent/binormal vectors. `attach_material_maps` reconstructed a signed-byte UV frame; this is not a valid substitute for original native VS `cross(T,B)`. It inverted/changed the lighting frame on board surfaces, making the blue underside unusually dark. **Shadow settings were not changed**, as requested.

New `tools/cas/restore_board_frames.py` checks hash-verified original SkateBoard/SkateTruck/SkateWheel RX2 models against every existing vertex in triangle order (position/normal/UV). All7860 vertices match. It copies original full-float T/B into the native wire lanes while preserving geometry, UV0, materials, textures, rigid ownership, seven bind matrices and pose settings. Output `private/retail-board/board-nativeframes.s3skater` uses **S3SKTR06**: V3 rigid layout with the V5 native-frame representation. Loader and rigid skinning now preserve and rotate both frame vectors; B.z must remain a float, never SNORM bytes. CAS selects this bundle automatically; normal gameplay keeps its existing board bundle. This restores the underside without a brightness multiplier or replacement texture.

Validation: source/output hashes in the adjacent private JSON, full vertex/order match, a regression rotating native T and B under an independent rigid part, and `board-authored-frames.png` / `freeplay-button-height-fixed.png`. Source frame decoding remains the owned reference parser's checked PACKED11_11_10N path; no VMX bit-equivalence claim.

## 3. Character skinning and the default skater

Character skin matrices use the named CAS hierarchy and the selected clip's own bind pose, with the established rig-to-model bind conversion applied once. Do not mix a text pose's bind with another bank's animated samples.

Pros already have retained finger joints in `private/npcs/pros_f/`. The old default `private/skater-skinned.s3skater` folded finger weights to ancestors. New `tools/cas/convert_default_fingers.py`:

1. extracts the fallback recipe's exact owned RX2 models;
2. rebuilds the extended joint/weight table from original skin influences;
3. checks vertex count, triangle order, positions, normals and UV0 against the current bundle;
4. transplants only the skin table/weights, preserving the original vertex/material/texture prefix byte-for-byte.

The current output is `private/skater-fingers.s3skater`:7130 vertices,69 joints. Maximum checked geometry difference was5.96e-8. Reparented helpers have zero vertex influences in both checked default and Koston exports. The room prefers this bundle for The Legend; choosing the default character for normal gameplay still uses the existing gameplay bundle.

## 4. Placement in the actual room

The previous scene spawned at the packed map origin and froze a falling physics root after90 displayed frames. That was dependent on frame rate and placed the character too far from the rear wall.

RECOVERED data in `cac_body.standing`:

- position field **6D2BEA1EFEA33425**: (-1,0,-7.05);
- Y-angle field **4591287983616615**:260 degrees;
- animation field **249D0D4624998D68**: CAS_Stand.

`CASCharacterEntity::SetBodyState` at **82532800** loads the angle and converts degrees to radians; `UpdateTransform` at **825325D8** applies the entity transform.

`pack_createskater.py` moves the source set by origin(-3.5,200,-7), then turns it90 degrees about Y. The body-state Y is floor-relative. The corresponding converted standing placement is **(-0.05,0,-2.5), yaw350 degrees**. The wall is near converted Z=-3.6; standing at Z=0 was several meters too far forward. This explains the wrong wall scale and shadows falling across the floor instead of reaching the wall.

The fixed preview root starts from that authored placement, independent of live physics. A one-time geometric shoe-to-floor alignment uses the frame-zero skinned mesh and the converted set's collision plane. This grounding step is a **host presentation bridge**, not a recovered native foot-placement solver; authored vertical motion remains intact. Source actor placement and rotation come from game data.

### Recovered Free Play camera (supersedes calibrated shot)

RECOVERED `CasCamera::SetTargetState` **82531868** loads `cac_camera` layout positions at0/16 and its scalar at32; `ComputeTransform` **825316E8** constructs the look-at basis. For `freeskate`, owned database values are:

| Field | Source value | Packed-room value |
|---|---|---|
| **F323B5D55CA55A89**, eye |(-4,.48,-7.4)|(-.4,.48,.5)|
| **F0FC2B540F11109E**, target |(43,6.5,-11)|(-4,6.5,-46.5)|
| **EFB7F7EF35801C19**, projection scalar |33|see conversion below|

The target is a distant look-at point, not a three-angle tuple. Both points receive the same room-origin/yaw conversion as the set, with floor-relative Y. The native global location offset is an additional runtime producer; this host uses the converted CAS set origin.

The native scalar goes to CameraPresentation+0xFE0; **GetFOVY827A0DD8** returns it under CAS control. **RenderMan::UpdateCamera827FFDD0..D8** multiplies by degrees-to-radians and calls **ViewCamera::SetPerspectiveMatrixRadians82802B98**. That implementation uses `radians * (2/pi)` for its vertical half-extent, **not tan(radians/2)**. Its baseline horizontal multiplier is16/9. Thus the equivalent conventional host vertical FOV is `2 * atan(source_value/90)` radians, about40.27 degrees for33. Source35 interpreted directly as a conventional FOV cropped head/feet; an eye-calibrated FOV only masked the projection mismatch.

`load_cas_room_camera` now resolves this original Free Play eye/target and projection conversion. The previous relative(.34,.58,3.2)/38.2-degree shot is superseded. `SKATE3_SCENE_CAM` remains an explicit diagnostic override only. Camera basis normalization uses host float math rather than the guest VMX reciprocal-square-root backend. Full interactive zoom, target transitions, non-16:9 retail presentation and CAS camera state selection beyond Free Play remain unfinished; recovered steady-state framing is not a hardware pixel-equivalence claim.


## 5. Room lighting

The old native character bank baked **freeskate** SH and the **University** sun for every screen. The CAS location has different authored coefficients and sun direction. Reducing exposure by eye would conceal that mismatch.

`viewer/src/character_scene_lighting.cpp` resolves `render_locations.cas` from the owned db.big:

- ambient nine-term field **F45DFCAB6EC195CD**;
- `sun_position`, source(-2,1.23,-1), turned with the packed room;
- existing per-material equations, texture bindings and material parameters remain intact.

Both sun and directional ambient are transformed into the same coordinate space as the turned set. SH uses the nine-term quadratic basis1,x,y,z,xz,zy,yx,(3z²-1),(x²-y²). Native PS expressions and the read-only common shader provide the basis cross-check; this is host float presentation arithmetic, not word-exact Xbox execution.

Native bank header metadata now carries register+1 at word16 for sun, word17 for SH start, and word18 for SH count. Zero denotes absent. `generate_character_shader.py` writes these from binding metadata. `upgrade_scene_bindings.py` upgrades older private banks only by unique exact matches to their declared input JSON; it changes header metadata without altering input values/images. Runtime scene lighting patches the CPU copy before GPU upload. The original sidecar remains applicable outside CAS.

### Native exposure and material inputs

RECOVERED scalar writer **827F0D00**, especially **827F0E30..48**, puts the same frame exposure into world attribute row2.x and character attribute row2.z (except explicit override paths). **827F0EF0** resets both to1. Leaving character exposure at the historical static3.8 while the world used another value caused washed-out skin/shirt. Generated character PS now reads the same push-constant exposure as world PS. This binding is recovered; the host still does not reproduce native adaptive brightness readback.

`render_locations.cas` selects rendering ClassRef **C345507C4B9B6F62** -> `exp_festart` (maximum exposure1.5), and postfx ClassRef **FCA631C5B7DE4BE2** -> `bloom_femain`. Resolve these references before generic profiles. The present host uses the authored maximum as its fixed baseline, not a claim of exact adaptive exposure. Native **827E7280** copies the nine default-probe coefficients from the same ambient field used above.

`refresh_character_inputs.py` reconstructs inputs from original raw textures and hash-checked fallback recipe linear RGB values, preserving shader-side colour modulation instead of baking tint into RGBA8 before the diffuse-square operation. Six owned character PS programs were regenerated through the original ReXGlue/Xenia translator: six validated, zero errors. Active CAS material bank is `private/cas/character-native-scene.s3matx`; normal gameplay retains its existing bank. Translated game equations remain ignored in src/generated/.

Room sun rotation resets on exit; it must not leak into the next district. Owned data discovery now also accepts the actual sibling `../data/big` folder.

Remaining lighting gaps must remain explicit: adaptive exposure, missing legacy colour-cube selection, static world-shadow production and full per-pro material/profile selection are not proven by this change. Do not call the rendered room pixel-identical until those producers are checked. In particular, the historical common native character sidecar still needs auditing for pro-specific textures/materials.

### Original room decals

The room model was already present, but its separate decal UV stream had been dropped during conversion. For relevant materials, source primary texcoord is half4/float4: XY is ordinary UV and ZW is the decal UV. Zero-filled decal coordinates sampled the original decal at(0,0), hiding wall stains and moss.

`pack_createskater.py` now calls the existing owned `decode_decal_uvs` decoder and writes `decal_uvs_<mesh>` arrays into the intermediate NPZ for the map writer. Source UV values outside0..1 are preserved. Repacked `private/cas/CreateSkater.skate` contains the original seven meshes and17 textures; the original wear/stain decals are visibly restored. No replacement artwork was created. Adjacent `CreateSkater.source.json` records source material bindings and exported arrays. Retained backup: `private/finger-research/CreateSkater-before-decal.skate`.

## 6. Idle playback and cache contract

The standing loop has501 samples at30fps, including the closing endpoint. Its duration is500/30 =16.6667 seconds. Treating the period as501/30 inserted an extra held endpoint interval.

`tools/deck_viewer/cas_animation.hpp` reads CASC v2 with bounded counts, finite values, quaternion checks, topologically ordered parents, unique names and exact payload length. Layout, little endian:

- magic CASC; u32 version2, bones66, frame count; float FPS;
- per bone: i32 parent, u16 UTF-8 name length, name;
- bind SQT[66], then per-frame delta SQT[66]; each SQT is10 floats(t3,q4,s3).

Body, both hands and the board sample the same time. Interpolation uses existing anim::blend_sample; bind composition uses anim::add. Preview time is carried across skater swaps, excluding reload work. Finite screenshot runs advance the animation at1/60s per presented frame. `SKATE3_CAS_TIME` overrides the sampled time for reproducible comparisons; it is not a gameplay control.

CASC v1 can be read by the diagnostic loader but lacks hierarchy metadata; the scene requires rebaking it before use. The old static .sqt pose file is not required for normal v2 playback.

## 7. Reproduction

Run from the C++ checkout; all generated assets remain ignored in private/. Read-only reference root on this machine is `G:/Skate 3 recomp/skate 3 recomp`.

```powershell
python -B tools/cas/bake_cas_clip.py --setup-source "G:/Skate 3 recomp/skate 3 recomp" --game-root "G:/Skate 3 recomp" --bank-path "G:/Skate 3 recomp/data/anim/cac_edit_male.abin" --clip-file cac_edit_male --clip CAS_STAND --bind-prefix CAC_ --out private/cas/cas_edit_male.clip
python -B tools/cas/convert_default_fingers.py --setup-source "G:/Skate 3 recomp/skate 3 recomp" --game-root "G:/Skate 3 recomp"
python -B tools/cas/upgrade_scene_bindings.py private/finger-research/character-native-before-scene.s3matx private/character-native-inputs.json private/character-native.s3matx
```

```powershell
python -B tools/cas/pack_createskater.py --setup-source "G:/Skate 3 recomp/skate 3 recomp" --game-root "G:/Skate 3 recomp" --out private/cas/CreateSkater.skate
python -B tools/cas/refresh_character_inputs.py --setup-source "G:/Skate 3 recomp/skate 3 recomp" --game-root "G:/Skate 3 recomp" --inputs private/character-native-inputs.json --out private/cas/character-native-inputs-refreshed.json
# After regenerating the six owned PS programs via tools/shader_math.py:
python -B tools/generate_character_shader.py "G:/Skate 3 recomp/private/cas-shader-math-20261029" private/cas/character-native-inputs-refreshed.json src/generated/character_native.glsl private/cas/character-native-scene.s3matx
```

The upgrade command uses the retained pre-upgrade backup; newly generated banks need no upgrade. Do not replace another user's assets with this machine's paths. Female edit bank baking uses cac_edit_female and the matching owned source file; select it through SKATE3_CAS_CLIP until gender metadata is wired into the host.

Scene test arguments:

```text
private/board-v4.s3deck private/cas/CreateSkater.skate --scene-picker --physical-skater --character private/skater-skinned.s3skater --scene-row 1 --mission-bundle private/none.s3mission --menu-open 0 --anim-assets .
```

Use the Release skate3_deck_viewer executable from the configured build. Add `--hidden --frames 100 --screenshot private/<name>.png` for finite capture. `SKATE3_CAS_TIME=0`,4.1666667,8.3333333,12.5 samples frames0,125,250,375. No game files or shader transcriptions should be committed.

## 8. Validation and evidence

Private evidence directory: `private/finger-research/`.

- `cas-edit-source.json`: loose game bank hash and exact stock match.
- `cas_edit_male.clip.json` adjacent to the baked clip: source/output hashes and duration.
- `default-fingers.log`, `private/skater-fingers.json`: successful topology/geometry checks and appearance preservation.
- `freeplay-native-edit-0.log`: correct bank, clean100-frame run, zero Vulkan validation messages; shoe minimum approximately0 and board minimum+0.00772m for that capture.
- `freeplay-cas-lighting.png/.log`: first CAS-lighting comparison, before the final authored room placement.
- `freeplay-build-*.log`: incremental builds and any intermediate failures; final build is freeplay-final-build.log (exit0).

The earlier wrong-bank test at frame250 measured board penetration of0.0174m. It is retained as diagnostic evidence, not a passing result. Wrong-bank snapshots and quaternion contact sheets are superseded by the authored edit-bank path.

Final local verification, 2026-10-29:

- Fresh full Release build: `cmake --build build-vulkan-debug --config Release`, exit0; `freeplay-final-build.log`.
- `ctest --test-dir build-vulkan-debug -C Release --output-on-failure`: **104/104 passed**, including owned CAS clip and scene-lighting data tests; `freeplay-final-ctest.log`. The configured suite ran in full, including generated-builder checks registered in this build.
- Python shader generation and recipe-colour regression suites: **4/4 passed**. `git diff --check` passed.
- Five separate100-frame Vulkan runs, fixed samples0/125/250/375/499, all clean exits and zero validation messages. `freeplay-final-<frame>.png/.log` uses final default camera without an override. Logged `time` is the presentation clock; fixed sample time comes from SKATE3_CAS_TIME.
- At those samples, board minima were +0.0077121,+0.00815335,+0.0078882,+0.00812244,+0.00771213m. Shoe minima were -0.00000477,+0.00084596,-0.00002666,+0.00088225,-0.00001202m. Thus no board penetration at checked phases; maximum sampled shoe intersection is0.027mm, not a centimetre-scale floor error. This is five sampled phases, not exhaustive continuous collision proof.
- Scripted `SKATE3_SCENE_INPUT=40:back` from the direct picker: clean100-frame exit, zero validation messages (`freeplay-final-back.log`).
- `cas-native-provenance.json`: placement, SH and exposure function ranges byte-identical between the active mapped image and partial-symbol image. This is local range provenance, not resolution of the broader base-XEX/TU3 identity/signature warning.

Tests cover cache parsing, malformed sizes/NaN/truncation rejection, hemisphere interpolation, closing endpoint, room placement, rotated SH irradiance invariance, native sun and missing-bank-metadata rejection. The final image is `freeplay-final-0.png`. Steady Free Play camera position/target/projection and board native frames were subsequently recovered; see follow-up below. Interactive CAS camera transitions, adaptive exposure, colour grading/static world shadows, gender selection and all pro-specific materials remain unfinished. No hardware parity claim, commit, push or upload.

## 9. Follow-up verification and menu alignment (2026-10-29)

- Requested camera repo update fetched and merged locally as **2392c21** (origin/main riding-camera subject update); merge commit contains only upstream main.cpp/README changes. No upload. CAS work remains uncommitted; pre-merge recovery stash retained.
- Fresh full Release build after source-camera/board/menu corrections: `menu-height-final-build.log`, exit0. Full CTest104/104 PASS (`menu-height-final-ctest.log`), including the native T/B rotation regression and updated native ascent textHeight regression.
- Final steady camera/board capture: `freeplay-button-height-fixed.png/.log`,100 frames, zero validation messages. `challenge-map-buttons-fixed.png/.log`,240 frames on University, zero validation. `cas-options-buttons-fixed.png/.log` and `cas-options-return.png/.log` exercise X Settings and B Back inside CAS with native pose retained.
- Nine additional camera/menu native ranges match mapped/symbol images (`camera-button-provenance.json`). Original build/media identity warning remains.
- Automated captures must use `--no-controller`; an earlier capture accepted live controller input and transitioned unexpectedly. Wrong-district mission-bundle capture failed explicitly and was rerun on University. These failures are retained, not passing results.
- Shared footer label/icon alignment is corrected through recovered APT `textHeight` ascent semantics, **not** manual per-screen offsets; see [MENU_BUTTON_LAYOUT.md](MENU_BUTTON_LAYOUT.md).

## 10. Picker mouse-click crash (2026-10-29)

LMB also invokes the viewer collision inspector behind frontend screens. The room's render-only triangle collision has no mesh-name table, while pick logging assumed mesh_names.at(hit.mesh) existed. Clicking a hit therefore threw invalid-vector-subscript and terminated the run. The diagnostic collision_mesh_label helper now handles missing names as "unnamed"; original valid names remain unchanged. No UI or pose offset workaround is involved.

Regression: empty, valid and unnamed mesh labels in rendering_scene. Fresh full Release build and focused rendering test pass. `--pick-test --no-controller --hidden --frames 140` on the CAS picker exercises a3x3 click grid through its normal inspector: nine hits, clean exit0, zero validation messages (private/finger-research/picker-click-grid.log/.png). The OS automation helper failed initialization, so this is handler integration coverage, not OS-generated mouse input. Manual mouse testing is available in the reopened fixed build.
