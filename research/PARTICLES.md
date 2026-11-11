# Retail particle effects (TU3) — 2026-11-11

Game: Skate 3 Xbox 360 TU3 (`sk83_tu3.xex`; the base-XEX/TU3 identity/signature warning still applies). Evidence from a scratch copy
of the partial-symbol IDA database (`s3 partial debug symbols\sk83_tu3.i64`, never the original), the mapped image
`private/menu/tu3-mapped.bin` (base 0x82000000), and the user's own `db.big` / `miscboot.big` / `miscload.big` / `shaders_final.big` /
`worldDIST_*.big` / `missions.big`. VMX128 instructions were decoded by hand from the image (Xenia VX128 field layout) wherever Hex-Rays
dropped vector registers; IDA's operands for those were wrong, as `PROJECT_MEMORY.md` warns. Names marked "S2 match" in the database come
from another build; addresses and code are what count. Labels: **R** RECOVERED (read in TU3 code or retail data), **I** INFERRED,
**P** PROVISIONAL (port stand-in, the missing evidence named).

Code: `assets/include/skate3/assets/particles.hpp` + `assets/src/particles.cpp` (retail data loader), `tools/deck_viewer/particle_system.hpp`
(runtime), `renderer/shaders/particle.frag` + `RibbonProgram::particle` in `renderer/src/vk_renderer.cpp` (draw), `tools/deck_viewer/main.cpp`
`particles_rt` (hooks), `viewer/src/debug_viewer.cpp` `set_particles`. Tools: `skate3_particle_probe` (catalogue / textures / record scans),
`skate3_particle_system_tests` (headless runtime checks).

## 1. The complete catalogue (R)

TU3 has exactly one particle system, `Sk8::ParticleSystem` driven by `Sk8::ParticlePresentation`. Its descriptors are every leaf
collection of the Attribulator class `particleeffects` (cParticleEffectDescManager::Init 82D99F70, `AttribSysUtils::GetLeafCollections`);
no other code creates particle effects (an image-wide scan for calls to CreateEffect 82D9C248 / UseEffect 82D9B640 finds only the three
controllers below). Effects are created **by type**: Init stores each collection at `mEffectDescriptors[<collection>.type]`, so the data's
`type` field, not the enum names, decides what draws. The user's db.big holds 16 leaf collections:

| type | enum name (TU3 symbols) | collection drawn | texture | used by |
|---|---|---|---|---|
| 0 | Smoke | `smoke` | `smoke.Texture` (absent, see 6) | waypoint locator `waypoint_particle_smoke`; any unresolved RefSpec (zero layout -> type 0, I) |
| 1 | Steam | `steam` | steam | waypoint locators (2 steam locator collections) |
| 2 | Leaf | `leaf` | leaf | waypoint locator `waypoint_particle_leaves` |
| 3 | DustLand | `dustland` | dust | skater land, dust surfaces |
| 4 | DustSlide | `dustslide` | dust | skater slide, dust surfaces (EmissionRate 0: one particle per effect) |
| 5 | Pebble | `pebble` | pebble | skater throw (rear wheels), dust surfaces |
| 6 | GrassLand | `grassland` | grass | skater land, grass |
| 7 | GrassSlide | `grassslide` | grass | skater slide, grass |
| 8 | Water | `water` | water | waypoint locator `waypoint_particle_water`; DMO set `water` land |
| 9 | DMODustLand | **`splash`** | water | the skater's water splash |
| 10 | DMODustSlide | `dmodustland` (and `small_dmo`, I: vault order) | dust | DMO land (default / dust / small_dust sets) |
| 11 | Fluff | **`dmodustslide`** | dust | DMO slide (default / dust sets) |
| 12 | Custom0 | **`fluff`** | fluff | the ambient effect around the skater |
| 13 | Custom1 | **`camera_flash`** | cameraflash | waypoint locator `waypoint_particle_camera` |
| 15 | — | `invalid` | missingTexture | the "none" rows; UseEffect returns null for 15 |

`skate3_particle_probe <data> catalog` prints every field of every descriptor (life, scale, rates, fades, velocities, ...).

**Not particle effects in TU3 (R, by the absence above):** grind / slide sparks, rain or weather, vehicle exhaust or tyre dust, pedestrian
or object impacts other than DMO dust, Hall of Meat bail effects, session-marker or mission/challenge effects, front-end or HUD particles.
None has a descriptor, and nothing else calls the particle factory. The `.lef` files in `miscload.big data/particles/` are
"LION_EFFECT" text descriptors (Skate 1/2's particle tool); TU3 references neither `.lef` nor that path (image string scan), so they are
unused leftovers.

## 2. The simulation (R)

### 2.1 Descriptor layout
`Attrib::Gen::particleeffects::_LayoutStruct` (192 bytes; member names hashed with lookup8 to match db.big's field keys, all 25 match):
Vector3 VelocityVariance +0, Velocity +16, TranslationVariance +32, Translation +48, RotationVelocityVariance +64, RotationVelocity +80,
Vector4 RGBVariance +96, Vector3 EmissionRadius +112, Text Texture +128, f visible_distance +132, i type +136, f ScaleVariance +140,
ScaleGrowthRate +144, Scale +148, RotationalCohesion +152, LifeVariance +156, Life +160, Gravity +164, EmissionRateVariance +168,
EmissionRate +172, EmissionDuration +176, Drag +180, i16 MaxParticleCount +184, AlphaFadeOutCommence +186, AlphaFadeInComplete +188.
EmissionRadius, RotationalCohesion and MaxParticleCount have no reader in the emitter / effect / factory code (I: unused in TU3).

### 2.2 Random numbers (82D99DC0 / 827AD060)
One LCG, `seed = 69069 * seed + 41`, float = `(seed & 0x7FFFFF | 0x3F800000) as f32 - 1`. Shared by every emitter (and by
SplineIndicator / DynamicIndicator::Update, which the port does not feed: sequences are not console-identical, I). Seed =
`mBaseSeed` (0x12345678 at 82FCA3AC) + 42 (cParticleManager ctor 82D9C144). `Build(Vector3)` draws z, y, x; `Build(Vector4)` w, z, y, x;
value = base + r * variance.

### 2.3 Emitter::Update 82D9A510
`time += dT`; update every particle (dead ones erased, order kept); then, if emitting and not (`EmissionDuration != 0 && EmissionDuration
<= time`) and `time > nextEmission`: **one** new particle per frame at most: colour = Build4((1,1,1,0), RGBVariance) (alpha replaced by the
fade), position = emitter pos + axes * Build(Translation, TranslationVariance), life = r * LifeVariance + Life, scale = r * ScaleVariance +
Scale, rotation velocity = Build(RotationVelocity, ...), velocity = axes * Build(Velocity, VelocityVariance), rotation 0; then
`nextEmission = time + 1 / (r * EmissionRateVariance + EmissionRate)` (rate 0 -> +inf: one particle ever). Draw order of the random
numbers exactly as listed.

### 2.4 UpdateParticle 82D9A2D8 (VMX128 hand-decoded)
`lifePct += dT / life`; `vel -= vel * Drag * 0.01 * dT`; `pos += vel * dT`; alpha = `lifePct / (FadeIn * 0.01)` until FadeIn, 1 until
`1 - FadeOut * 0.01`, then the linear fall to 0 at lifePct 1; `rot += rotVel * dT`; `scale += ScaleGrowthRate * dT`; **then**
`vel.y -= Gravity * dT`. Alive while `lifePct < 1 && alpha > 0`. Constants 0.01 (820D71E8), 1.0 (8231A844), 0.0 (82165A10).

### 2.5 Effect, factory, manager (82D9A838 / 82D9AA00 / 82D9B508 / 82D9B640 / 82D9C2A8)
Effect flags: 0x800 active, 0x400 paused; emission = system active && active && !paused. After the emitter update, an effect whose
emitter is behind the camera (`dot(camZ, emitterPos - camPos) < 0`) draws nothing and reports count 0. Factory: per type at most 64
effects; each frame, types 0..14 in order, effects in creation order; an effect with active cleared and a zero count (last frame's) is
destroyed, else updated. Manager::Update passes the frame's camera matrix (axes of the camera's affine matrix, position from the second
GetMatrix) and dT. Vertex buffers: 2000 vertices per type (I: 500 particles per type per frame is the cap).

### 2.6 Quads (82D9AB48..82D9AE00)
Per particle: h = scale * 0.5 (8209975C); with the particle's rotation (x, y, z) the vectors a = (cy cz, cy sz, -sy) and
b = (sy sx cz - cx sz, sy sx sz + cx cz, cy sx) (the first two columns of the ZYX rotation) are expressed in the camera basis:
A = (camX a.x + camY a.y + camZ a.z) h, B likewise; corners pos-A-B (uv 0,0), pos-A+B (0,1), pos+A+B (1,1), pos+A-B (1,0); colour =
D3DCOLOR of (c * 255) (CreateColorRGBA8 82D9A1B8). Drawn as Xenos quad lists (`DrawVertices` primitive 13), 4 vertices per particle,
per type with that type's descriptor texture (82D9BEA0). I: the camera x / y handedness (screen right / up) — textures are radially
symmetric or randomly rotated, so a mirror is not visible.

### 2.7 Render state (82CDDBC8 / 82CDE0F8 / 82CF5A10)
The `lionREC` effect (hash 0xE80DD9CF, instance ctor 82CDDBC8), technique `default` only: depth-stencil 8307DDE4 (LESSEQUAL, no z write,
no stencil), blend 8307DECC (BLENDCONTROL colour SRC_ALPHA / INV_SRC_ALPHA, alpha at the defaults ONE / ZERO, write RGBA, alpha test
GREATEREQUAL ref 1, factory 82CF74F0..82CF7574), rasterizer 830782DC (no culling). Shaders (`shaders_final.big`, microcode disassembled
with `skate3_xenos_translate --disasm`): `lionREC_RenderVS` oPos = g_matVP . p, o0 = colour, o1 = uv; `lionREC_RenderPS` oC0 =
tfetch2D(uv) * colour. Port: `RibbonProgram::particle` = `ribbon.vert` + `particle.frag` (the product plus the 1/255 discard) with the exact
blend and reverse-Z GREATER_OR_EQUAL.

### 2.8 Frame placement
`Sk8::ParticlePresentation::Update` 827991A0 runs once per game frame: dT = game frames * 1/60 (0 while the game clock stands, 0 after a
jump of 15+ frames); world controller, the seven skater controllers, the living-world controller, then the manager. RenderMan 0x827FF7D0
draws the particles (0x82799418, only after an Update) into the scene target after SceneRenderView (the whole world), CreateASpot and the
827B5E60 loop, **before** the VI ribbons (827AFC80), the park gizmo, the resolve and the post effects (bloom etc.). Port: the particle
batches are put in front of the ribbon list (`DebugViewer::set_particles`), so they draw in the ribbon pass after the world and before
the ribbons, then the post effects. Cadence (I, 2026-11-11): Update runs once per presented frame and the console presents at 30 fps
(research/REPLAY_EDITOR.md; the presentation recorder samples at 30 fps), so dT is 2/60 and each emitter emits at most 30 particles a
second; the port steps the presentation on every second 60 Hz tick with dT 2/60, whatever the PC frame rate (the first port stepped every
tick with 1/60, doubling the emission cap of the high-rate effects such as the splash). CORRECTION to `research/park_editor/remaining.md` 6.2.3: 0x82799418 is the whole particle draw (all
15 types), not "smoke particles": 82D9BEA0 only binds the smoke descriptor's texture as the initial sampler state.

## 3. Triggers (R unless marked)

### 3.1 The per-skater record
The skater controller reads `AudioPresentation::SkaterData` (544 bytes per player in TU3; the symbol type says 512, its offsets match
up to +0xB8 and drift after), filled by FillSkaterData 827A1B78 from the PhysOut blocks:

| SkaterData | source | used for | port |
|---|---|---|---|
| +0x00 | SystemReckoning mDampedCentreOfMass | splash position, ambient | skater COM (I: not damped) |
| +0x10 | Skeleton +0x50 (symbol: mSkeletonHipsMatY) | wheel effects' emitter z | **P**: deck forward; the field's meaning is not established |
| +0x20 | SystemReckoning mCentreOfMassVelocity | splash axis, ambient lead | skater COM velocity |
| +0x68 | SkateboardMotion mSkateboardSurfaceSpeed | throw / slide gate (> 1.0) | deck velocity minus its wheel-normal part (I) |
| +0x74 | PhysOut_Audio mWheelSlide | slide gate (!= 0) | UpdateWheelSlide port (R formula) |
| +0x94 bits 22..19 | PhysOut_Audio mWheelLanding.mLanded[0..3] | wheel "landed" | UpdateWheelLanding port (R) |
| +0x98 bit 31 / 30 | isLocal / PHYSICS_CATEGORY_OFFBOARD | local / nonlocal set, skip | true / state category 500 |
| +0xAC bit 29 | 827A2C44..2D20 (below) | splash | **P** (below) |
| +0xD0 [4] | SkateboardReckoning mWheelPos | effect positions | last solved wheel contact point (I) |
| +0x1B4 [4] | Collision wheel audio surface - 1 (0 / > 0x8F -> 143) | particle set | the wheel audio tags (R mapping) |

- mWheelSlide (UpdateWheelSlide 82772E18): `clamp((|deckVelocity . deckX| - offset) / range, 0, 1)`, 0 with no wheel in contact;
  offset -0.75 / range 45 = `aud_general.wheelslide` 0xE6C3FFE8AA70F944 / 0x56D931D202881C2D. With offset -0.75 it is never 0 while a
  wheel touches, so the slide effects run on every landed wheel above 1 m/s.
- mLanded (UpdateWheelLanding 82772FD8): set on a touch-down after more than 5 frames off the ground, cleared after more than 5 frames
  off; short hops keep it; it starts 0 (no wheel effects until the first real landing).
- Particle set (GetParticleEffectSet 82494FF8): `aud_general` AudioSurfaceMap row (material 0..93, else row 94) word 11. User data:
  dust (0) for materials 0-4, 7, 52, 53, 64, 65; grass (1) for 9; 2 for 92 (no row -> fallback); everything else 3 (fallback row, all
  `invalid`: no effect).

### 3.2 cSkaterParticleController::Update 8279A2D0
Slots (this+): +8 splash, +0x0C throw[4], +0x1C land[4], +0x2C slide[4], +0x3C inAir[4] bytes, +0x40 player. Per frame:
1. Splash: bit 29 -> type 9 at +0x00 (create once), axis z = normalised +0x20 with y negated; bit clear -> stop.
2. Per wheel: row = `particleeffects_skater.<local|nonlocal>.effects[]` for the wheel's set, else the set-3 row. Rear wheels (2, 3)
   pause their throw effect, every wheel its slide effect. If the wheel is landed and the skater not off board: a landing (inAir was set)
   kills the old land effect and creates `landeffect`'s type at the wheel; if speed > 1.0: rear wheels refresh `throweffect` (unless type
   15), every wheel refreshes `slideeffect` while mWheelSlide != 0 (recreate on a type change, unpause, move, axes from +0x10).
   `inAir[w] = !landed`.
The emitter axes are z = the given direction, x = z × up, y = x × z (R, 2026-11-11: decoded from the VMX128 words 8279A454..8279A498,
vpermwi 0x63 = .yzx and vnmsubfp = b - a·c; the first port had both products reversed, mirroring the sideways spread).

### 3.3 cWorldParticleController::Update 82799B00
- Waypoint emitters: FindNear on a KD tree of `tEmitterWayPoint`s around the camera (x, z); a waypoint's group (+0x38 guid, +0x48 attrib
  key = a `particleeffects_locators` collection whose `particleeffect` RefSpec picks the descriptor) gets an effect when the camera is
  within `visible_distance`; stopped beyond `visible_distance^2 * 1.5`. **No placements exist** (section 4).
- Ambient: `particleeffects_ambient.default` LoSpeedEffect (= `fluff`, type 12) at the local skater's +0x00 + +0x20 (one second ahead),
  re-positioned every frame, created through UseEffect; stopped while that point is inside x (-360, 215), z (-2200, -1850)
  (822F9510..822F951C; the test does not look at the world). HiSpeedEffect is never read.

### 3.4 cLWParticleController::Update 8279AB10 (dynamic objects)
Records `tDMOParticleData` {position, attrib key, object id, sliding, inAir} come from 82799480 / 82799578 -> 8279C0E0 / 8279C1D0: the
key is the object's `livingworld_dynamicobject_characteristics` layout +160 RefSpec (field 0x67CC9B21DCD0A6B7) into
`particleeffects_dynamicobject` (sets default / dust / small_dust / water / invalid); inAir = no contacts; position = the contact with the
largest value at +16 (+56) when it exceeds 0.3 (`Hash_39BAAD2377B23CC8`); sliding = |velocity|^2 > 1.5 (`Hash_CDDF7276BBBB55FE`). The
controller: a touch-down (on the ground now, in the air the frame before) creates the set's `land` effect (stopped the next frame, so
one particle); sliding keeps a `slide` effect at the record; objects not refreshed in a frame lose both.
Port: every non-frozen body of the DMO pool; **P**: position = the body's position (the port's contact rows carry no per-contact value to
pick TU3's strongest contact, nor the 0.3 test).

### 3.5 Splash bit (FillSkaterData 827A2C44..827A2D20)
Gated by PhysOut_State +0x51; set when any of three skeleton points (Skeleton +0x20 / +0x70 / +0x80, symbols: head, right and left
foot bone) has y below State +0x20. **P**: the port sets it while its special-surface water flag (Collision 3481) is up and the deck is
below the published water height (Collision 28); the State fields are not identified.

### 3.6 Checking the ambient fluff (2026-11-11)
`mLocal` is `AudioPresentation +8`, typed `SkaterData *` in the symbols (`Presentation +0x2F070` = mAudioPresentation): the fluff sits one
second ahead of the local skater, as ported. Its quads are 1..3 cm (Scale 0.01 + 0.02 r) with the faint `fluff.Texture` (mean alpha 9/255,
specks over a haze), 30 a second, 3 s life, in a +-3 m box: specks only where one drifts near the camera. A hidden screenshot with the
HOST diagnostic `SKATE3_PARTICLE_DEBUG_SCALE=25` shows the puffs around the skater, so the emission, placement and draw path work.

## 4. World-placed emitters: none in the retail data (R)
Arena record type 0x00EB001C (`pegasus::tEmitterWayPointData`, `RWOBJECTTYPE_EMITTERWAYPOINTDATA`, handler
cProcessArenaAsset::ProcessEmitterWaypointData 82C9B440) occurs in no Sim / Pres / Tex stream of the 10 base worlds
(`skate3_particle_probe <data> waypoints|types <World>`) nor in any of the 395 stream directories of `missions.big`
(`bigwaypoints`), nor in any of 11,488 RX2 arenas (every loose `.rx2`, `content/global_locators` included, and every `.rx2` entry of
every BIG; `rx2scan`, 2026-11-11). The type id is TU3's own: 82C99550 registers `lis 0x00EB / ori 0x1C` with the handler 82C9B440. So
the `camera_flash` effect (type 13: flashes at random points in a 16 x 6 x 16 m box above a waypoint, visible to 200 m), steam, smoke,
water and leaves never appear in the base game. The DLC packs were not on this machine and are unchecked. The system's locator data
(`particleeffects_locators`: steam x2, smoke, water, leaves, camera flash) is present but nothing places it; the port keeps the controller
logic with an empty waypoint list. The record layout is therefore unverified and `parse_emitter_waypoints` refuses to guess.

## 5. Installer inputs
All read at runtime from the user's files (retail-direct): `big/db.big` (particleeffects*, aud_general AudioSurfaceMap and wheelslide,
livingworld_dynamicobject_characteristics) and `big/miscboot.big` `data/content/textures/particletextures.rx2` (8 textures, k_8_8_8_8).
Registered in `tools/installer_manifest.json` (group `particles`).

## 6. Gaps (explicit)
- **P** `smoke.Texture` and `missingTexture.Texture` are not in `particletextures.rx2` (nor by plain name in miscboot / miscload / worldmisc
  / fetexture / parkassets / worlddmo); TU3 draws a "missing texture" asset registered elsewhere (presentation init 82798DA0 reads its
  id from a global at runtime). The port does not draw types without a texture. Only the (empty) waypoint system and unresolved RefSpecs
  use smoke, so nothing visible is lost in the base game.
- **P** the wheel effects' emitter axis source (Skeleton +0x50), the splash gate (State +0x51 / +0x20), the DMO contact position and
  0.3 threshold (section 3).
- **I** Bit-identical random sequences (the LCG is shared with the VI splines in TU3); the 500-quad cap; vault order deciding the
  `small_dmo` / `dmodustland` clash for type 10; camera-axis handedness (taken as x = forward × up, the same convention as the
  recovered emitter frame); the 30 fps presentation cadence.
- Only the local skater has a controller input: the port's AI / living-world skaters have no TU3 SkaterData (no physics wheels), so their
  wheel dust is absent (TU3 drives up to 7 skater controllers).
- Not run: no game or viewer launch for this work (user rule); retail look is matched by construction, not by side-by-side capture.
