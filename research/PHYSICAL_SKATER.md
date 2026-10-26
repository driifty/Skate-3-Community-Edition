# Physical skater body: plan (TU3)

Status: **steps 1–6 have candidate ports**: data,26 bodies,spawn,22 joints,
48 drive channels and the shared board/skater solve with world contacts.
See SKATER_JOINTS.md,SKATER_DRIVES.md and SKATER_SOLVE.md. Step7 remains:
physical COM/history publication into processed+592 and the jump owner.
The map below comes from the Skate 3
Rust reference (read by a Sonnet agent, 2026-10-26). TU3 addresses and routine
sizes come from `.pdata`. The result sections describe subsequent TU3 listing
reviews; remaining planned steps must be verified before being called RECOVERED.

## Why

The ollie pop height in `82D93618` uses `(+592 − +480) · +544`. Processed
+592 is the **physical** skater's centre of mass from the previous tick. It is
not the animation COM, which goes to +752. Without a physical skater the C++ lab
feeds a HOST value, so the free board pops too high (OLLIE_PATH.md).

## Body map

### Bodies

There are **26 bodies**, built by init `82BE4900` (543 instructions):

| Parts | What |
| --- | --- |
| 0..23 | physics skeleton `PHYS_TPOSE` (24 bones) from `assets/private/stock/physics-skeletons.json` in the recomp build |
| 0 | board-root capsule (`SkateRootCapsuleRadius` / `Length`, fixed mass word `0x3A83126F`) |
| 23 | hips |
| 1..22 | limbs, spine, head |
| 24, 25 | COM and lifted-COM capsules (`82BE5180`, 50 instructions) |

- **Shape:** `physics_skeleton_bones/PART_<name>` word 3. Type 0 is a box
  scaled by `volume_scalar`, type 1 a sphere, type 2 a capsule
  (`CapsuleRadiusScalar` / `CapsuleLengthScalar`).
- **Mass:** `MassOfSkeleton × box volume × (mass_factor | ragdoll_mass_factor)`.
  Inertia goes through `animation/InertiaMultiplyType` and `InertiaMultFactor`.
  The inverse mass is cached at `82BE7280` (145 instructions).
- **COM weights:** `SkeletonAnimationMasses::from_bone_data`. Each weight is the
  bone-box volume, normalized at `82BEBAA8`. Part 0 has weight 0, and shapes ≥ 3
  have weight 0.
- **Hat:** `head_has_hat` makes head part 1 a sphere plus a `physics_hat`
  cylinder in the mass moments (`82BE5428`, 287 instructions). The COM weight is
  unchanged. A recipe (S3RecipeHandler, the user's own code) can supply this.
- **Recipe body values:** whether gender, skinniness or fatness affect the
  physics is unknown. Rust ignores them; TU3 is not checked.

### Constraints

- **Joints:** 22 skeleton joints, built at `82BE5B30` (1041 instructions), limits
  applied at `82BE58A8`.
  - Parameters come from `physics_skeleton_joints` (ball joint,
    swing/twist), per-bone limits, and the `physics_skeleton` displacement
    limits.
- **Drives:** 22 bones × 2 channels (LOCAL to the parent, LOCAL_ROOT to the hips)
  plus 4 static targets. The code is `82BEA670` / `82BEB488`, InitHooks
  `82BEAB70`, and BoneDrives `82BEC4A0` / `82BEC7B0` / `82BED180`.
  - Settings come from `physics_skeleton_drives` and `animation_drives/local|root`.
  - Targets are parts [23, 0, 24, 25]: the hips follow the animation hips,
    part 0 follows the deck, and the COM capsules are angular only.
- **Hands:** persistent drives from parts 3 and 7 to the deck (`82D74FD8`).
- **Feet:** no joint. They interact with the deck through contacts and
  IK-driven targets.

### Per-tick loop

GeneralUpdate `82BDCA38` runs, in order:

1. hook targets (`82BE1618`, `82BE18B8`);
2. a reset on discontinuity (`82BE2798`);
3. IK;
4. drive update (`82BEB488`);
5. gravity (`82BE7788`).

Then **one Horus solve** covers the board's 7 bodies and the skater's 26 bodies
together, with all contacts, joints, drives and hand drives. After that,
`publish_physical_record` (`82BEBD28`) and its history (`82BEBEA8`) compute the
COM, and SkeletonBoardFrames publishes it to +592 (`82BD9FB0..A060`).

## Port order (first pass: a skater standing on the board)

1. Load the `PHYS_TPOSE` bone table, the `physics_skeleton*` collections and
   the animation-bone mapping into a private profile.
2. Build the 26 bodies (shapes, masses, inertia) and the `from_bone_data`
   weights. Review against `82BE4900`, `82BE5180` and `82BE7280`.
3. Spawn at the deck frame (Reset `82BD9990`, Init `82BD8010`).
4. Add the 22 joints (`82BE5B30`, `82BE58A8`), using the existing joint builder.
5. Add the target drives and bone drives, driven by a static or T-pose
   animation first, using the existing drive builder.
6. Join the existing DeckLab Horus solve, and add skater-versus-world and
   skater-versus-deck contacts.
7. `publish_physical_record` then `publish_centre_of_mass`, feeding +592 into
   the ollie pop.

**Out of scope for the first pass:** IK, wipeouts and ragdoll, the
collision-feedback correction loop, the hat, hand possession, teleport and
reset heuristics, and body customization.

## Step 1 result (data)

- **Bone table:** `tools/physics_attrib_dump/phys_tpose_from_json.py` converts
  `physics-skeletons.json` (written by the Rust asset pipeline from
  `OnBoard.abin` kind-5 skeleton records) into `private/phys_tpose.txt`.
- **Profile:** `skate3_skater_profile DB.big private/phys_tpose.txt NEW` writes
  `private/skater.s3skel` (S3SKEL01). It holds the 24 bones (28 raw words each)
  plus the raw `physics_skeleton`, `physics_skeleton_bones`,
  `physics_skeleton_joints` and `physics_skeleton_drives` default layouts and
  the `animation_drives` local/root layouts.
- **Reader:** `include/skate3/skater_profile.hpp`.
- **Bone order:** SKATEBOARD_ROOT, NECK1, NECK, LEFTHAND, LEFTFOREARM, LEFTARM,
  LEFTSHOULDER, RIGHTHAND, RIGHTFOREARM, RIGHTARM, RIGHTSHOULDER, SPINE3,
  SPINE2, SPINE1, SPINE, LEFTTOEBASE, LEFTFOOT, LEFTLEG, LEFTUPLEG, RIGHTTOEBASE,
  RIGHTFOOT, RIGHTLEG, RIGHTUPLEG, HIPS.
- **Word meanings:** size 8..10, rotation 12..15 and translation 16..18 are
  per Rust; verify against `82BE4900` in step 2.
- **Default skater:** stock `cacrecipes/SavedRecipeFallbackMale.bin`, parsed
  with S3RecipeHandler (by S4M; original C# reversing by Wispp) after a 16-byte
  header. Male, skinniness 0, fatness 0, and no Hat asset folder, so
  `head_has_hat` is false.

## Step 2 result (bodies)

The code is `include/skate3/skater_body.hpp`, with tests in
`tests/skater_body_tests.cpp`. All of it is RECOVERED from TU3 listings:

- **Bone data.** `82BE7860` copies six words per part from the
  `physics_skeleton_bones` layout into owner+172 + part×24. It uses a fixed
  offset table (`82BE7C20..7EC0`, `skeleton_bone_data_offsets`): part 0 comes
  from +96, part 1 from +312, and so on. The profile writer checks that each
  offset is `PART_<bone>` for that part's bone.
  - The words are: mass factor (+172), ragdoll mass factor (+176), flags
    (+180), volume type (+184) and volume scalar (+188).
  - Defaults set by `82BE4290` are 1, 1, 0, 0, 0.
- **Part 0, the board root (`82BE4D2C`).**
  - Shape: a capsule with radius `physics_skeleton` +152 and half-length +156.
  - Base mass: 0.001 (`82063A48`). Its COM weight is 0.
  - The volume +92 bit 0 is cleared.
- **Parts 1–23.** The bone record +32 holds the box size. The volume x·y·z is
  computed with vector multiplies. The base mass is `MassOfSkeleton` (+180) ×
  that volume.
  - **Type 0, box:** half extents = size × (scalar × 0.5).
  - **Type 1, sphere:** radius = max(x/2, y/2) × scalar.
  - **Type 2, capsule:** let r0 = x × CapsuleRadiusScalar × 0.5. Then
    radius = scalar × r0, and half-length = max(z/2 − r0, 0) ×
    `CapsuleLengthScalar` (+220) × scalar.
  - **Type 3 or higher:** no shape. The port refuses these.
- **Mass and inertia.** For each part, in this order:
  1. The slot +128/+132 is set from owner+3044 (skel +196), and +136 from
     owner+3048 (skel +172).
  2. Ragdoll mass = factor(+176) × base. Owner+2148 =
     RagdollInvMassFactor / that mass. `SetMass` runs, and the inverse
     inertia is saved to owner+2640.
  3. Animated mass = factor(+172) × base. Owner+2052 = 1 / that mass.
     `SetMass` runs again.
  4. `InertiaMultiplyType` 1 uses `82E0B070` (inverse inertia × refined 1/factor).
     Type 2 uses `82E0B110` (spherical).
- **Box moments (`82AE6B78`, rounded box, radius 0).**
  - The extents are floored at max(extent) × 0.05.
  - Moments: x = (b²+c²)/3, y = (a²+c²)/3, z = (a²+b²)/3.
  - Volume: 8abc.
- **Parts 24 and 25 (`82BE5180`).**
  - Capsules (0.23, 0.1, mass 0.1) and (0.36, 0.26, mass 0.01).
  - The +48/+52 linear and angular drag is set to 29.999998. The Rust reference
    calls these maximum velocities. **`82BE7280` then sets this to 0** (see
    the end-of-construction bullet).
  - `82E0B070` runs with a fixed factor of 5.
  - TU3 writes no ragdoll inertia or inverse masses for them.
- **COM weights (`82BEBAA8`).** The weights are the `82BE4900` volume output at
  record +4560. They are summed in a fixed order into +5216, inverted once with
  `fdivs`, and multiplied into +4656.
- **Stock result.** Animated masses total 192.1 and ragdoll masses 33.3. The
  hips factor is 32; most other parts are 4.
- **Rust differential.** Use `tools/compare_skater_body_reference` with
  `stage_reference.py`, and diff its `SKATER_WORDS` and `SKATER_COM` lines
  against `skate3_skater_body_tests --profile`.
  - Parts 0–23 and the COM weights are bit-exact.
  - Parts 24/25 differ only in the ragdoll inertia, which TU3 never writes.
- **Not covered:**
  - the hat (`82BE5428`, part 1 when owner+148 ≠ 0);
  - the local mass frame (identity for centred primitives);
  - `82BE4AD4` root aliasing, so only part 0 is treated as the root.
- **End of construction (`82BE7280`, SetUpNormal).** Parts 1–23 reload the
  cached inverse mass (owner+2052) and inverse tensor (owner+2256), and
  recompute the spherical term. These are the same values SetMass produced.
  Then `82D9CE58` and `82D9CD60` run with f1 = 0 and r5 = −1. They set the
  angular (+36) and linear (+32) drag of **all 26 parts** to 0 × 59.999996.
  This erases the drag of 30 that `82BE5180` gives parts 24/25. Rust misses it.
  The rest of `82BE7280` belongs to later steps: joint limits (`82BE58A8`),
  the flags at [owner+160]+856, and `82BE6FF8` or `82BE70D8`.

## Step 3 result (spawn)

The code is `include/skate3/skater_spawn.hpp`, with tests in
`tests/skater_spawn_tests.cpp`.

- **Physics bone frame (`82BD6E24..6F40`, SkeletonData init `82BD6C40`).**
  The bone record +48 quaternion is scaled by √2 (`82139A00`). The rows are
  built from products, w-products and the diagonal using the masks
  `822FB8A0/B0/C0`. The translation is the raw record +64. SkeletonData stores
  it at +3072 + 64·part (Reset's object +3136).
- **Rig pose.** `82BD6F7C..6FC4` gathers the initial hierarchy pose of each
  mapped bone into SkeletonData +0 + 64·part (Reset's object +64). Here it
  comes from `private/skater-rig.s3rig` (S3RIG01). `tools/skater_rig_export`
  writes it from RIG_TPOSE: bind pose → `sqt_to_matrix` → hierarchy, using the
  unchanged Rust decoders. **That is reference-decoder data, not TU3.**
- **GetPartFrame (`82BD9878`).** The physics frame × the rig frame (native FMA
  order), then `82AE0A40`.
- **`82AE0A40`.** Hand-ported as `Machine::part_basis`, because the
  transcriber cannot model its runtime-chosen row pointers.
  - It normalizes each row with `vrsqrtefp` and two refinements.
  - Each magnitude is sq·rsqrt, with a gate that sets it to 0 when sq = 0.
  - The first non-positive magnitude, or failing that the least-parallel pair,
    picks (u, v, w). Then w = |u × v| and v = |w × u|.
- **Reset (`82BD9990`).**
  - **Pose:** +11920 = inverse(part frame 0) × spawn, and +11984 is its
    inverse. Each of parts 0–23 is set to frame_i × (+11920). Parts 24/25 are
    set to the spawn itself.
  - **Velocities, parts 24/25 only:** linear and angular velocity are cleared,
    words 36–38 come from simulation +144, and words 40–42 are cleared.
  - **Not ported:** the targets and hook publication after the parts
    (`82BD9CE0..9E94`), which belong to the drives step.
- **Part::SetTransform (`82BD4318`).**
  - Generated by the transcriber, config
    `part_set_transform_82BD4318.json`.
  - Explicit non-null assumptions cover the Part+68 local mass frame (identity,
    INFERRED, as Rust also does), the Part+76 body and the Body+92 inertia
    pointers.
  - It writes the quaternion, position and basis rows (keeping w lanes), the
    world inertia cache (words 28–34) and inverse mass (word 31). It then copies
    the requested matrix into the part.
- **Fresh bodies.** These follow the DeckLab convention: index, state 4 and
  simulation words 36–39. That is HOST; the TU3 body constructor is not traced.
- **Stock result.** At a test spawn (90° about Y, at (1, 0.5, −2)), part 0 lands
  on the spawn and the hips are 0.832 m above the board root.
- **Rust differential.** Use `tools/compare_skater_spawn_reference`
  (`SkeletonBody::new`) against `skate3_skater_spawn_tests --stock-rust`. With
  the Rust host arithmetic, all 26 parts are bit-exact: quaternion, position,
  basis rows and inertia cache. The default `--stock` run uses the reference
  VMX candidates.
