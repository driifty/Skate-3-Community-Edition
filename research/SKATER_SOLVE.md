# Shared physical skater solve candidate

Step6,2026-10-26. Actual board7 +skater26 dynamic bodies share one Horus
reaction array and one iteration loop. Existing native contacts,joint builder,
drive builder and body update are reused; no separate skater integrator.
Native C++ TU3/Easy target; no Xbox hardware capture verification.

## Ownership and ordering

DeckLab::attach_skater requires full board+hook. Index layout:board0..6,
static board hook7,skater8..33,four static targets34..37,world38. Contact body
IDs and reaction IDs are explicit; actual body words, not reconstructed poses,
feed builders. Board world contacts,skater world contacts,assembly/self pairs,
board joints then22skater joints,board/hook drives then48skater drives.
Each iteration contact->joint->drive, then integrate33dynamic bodies once.
No static endpoint integration. Normal active-body admission preserved.

Skater world GP poses follow actual bodies:26 sphere/capsule/box outputs;
normal collision enables1..23 from physics_skeleton/default+208. Root0 and
extras24/25 disabled; normal friction+196 and restitution+172, both friction
coefficients use the same field. World bend=-1 from82BE5094. Existing query
profile thresholds and world material remain explicit.

## Recovered collision boundaries

82AD43A8 general pair query differs from world8277B720: correct triangle A
first and B second,is_objectfalse; rejected correction leaves output untouched.
Sphere leaf82ACE9C0 uses two rsqrt refinements, zero length select, no invented
coincident-normal repair. Box SAT82ACF448:6faceaxes,9crosses,repeated final
cross,raw rsqrt estimate without refinement or parallel-axis repair. Preserve
strict comparisons/ties, vmul final sign and projection sum order. Existing
capsule/triangle/box feature and prism paths reused; type5 remains unsupported.
Tests exercise triangle A/B rejection publication as well as sphere/box cases.

Normal whole-assembly groups board4/skater5 exclude own-board contacts. This
is native evidence, not a missing forced foot constraint.21x21 initializer
82765FF8..827679B0 was decoded by ReXGlue and integer-emulated12741instructions;
zero-initializing allocation verified82A81E38. All441allow bits match reference.
Self-culling remains an explicit caller-supplied 26x26 matrix. Update
2026-11-11 (research/BAILS.md 8.2, RECOVERED): owner+8227 is 0 in single player
(Actor::Actor 82590DC0 passes the online-game flags), so TU3 builds two tables:
CreateNormalCullingTable 82BE82C0 (6 colliding pairs: each forearm against
SPINE, its own upper leg and HIPS), installed by body init / SetUpNormal 82BE7280,
and CreateRagdollCullingTable 82BE8728 (68 pairs), installed by SetUpRagdoll
82BE6D60. A set bit culls (8277A62C..A674). The viewer now builds the skater
with `skater_normal_culling()` and the wipeout owner swaps in the ragdoll table.
Directed self-pair publication is TU3's (RunIntersectionTests 8277A508 tests
every ordered pair, i == j skipped). The shared smoke test keeps its explicit
all-culled input. Biped/wipeout/feedback owners: see BAILS.md and the 500s notes.

## Extra capsules and target inputs

82BE18B8..1AE4 recovered independently from TU3 and crosschecked against
unchanged Rust target_update: publishes targets2/3, then current part24/25
positions to target delta *60.0 (821FF080=42700000), cap40.0
(821EB794=42200000) via82BD3D90..3E78. This replaces XYZ velocity,preserving W.
82BD3D90 keeps dot3,rsqrt estimate/two refinements,zero select,strict short
length<2^-16 (82098D0C=37800000),scalar fsel,reciprocal estimate/two refinements,
then (input*bounded)*inverse. Centered mass frame is checked; unsupported frame
fails instead of silently using body center. No guessed follower constants.

The live diagnostic takes a static rig,HOST predicted carrier translation
p+v*dt,bind-pose volume-weighted COM and explicit0lift. It updates real target
bodies and native followers but does not recover animation/root/IK/COM ownership.
Physical body/world contact and constraints are real candidates; the input
producer is HOST. Actual PHYSICAL COM->processed+592 remains step7. No character
skin is added: cyan outlines are actual physics volumes; H shows extra capsules.

## Verification

MSVC19.44 /W4 /WX /fp:strict. Shared300tick analytic floor smoke,10374checks:
actual actor world contacts,deterministic26-body replay,28joints/51drives/
39reactions,static endpoints,finite state and stable board height. Board state
matches the board-only run word-exactly for all300ticks, finalforward speed
1.86783; native exclusions intentionally prevent extra coupling. COM capsules
stay near0.996083m instead of free falling. These are HOST smoke criteria, not
new tuning or Xbox captures. Analytic pair tests10; short clamp/W and3-4-5 cap
oracles included. Full Release core39/39 and viewer42/42 pass; Debug10374shared,
10pair and4711corrected Rust-policy stock drive checks pass.

Pair v2 differential2048records x132words=270336words:

| Policy | Exact | Signed zero | Numeric | Count changes | Accept flips |
| --- | ---: | ---: | ---: | ---: | ---: |
| Rust diagnostic |270336|0|0|0|0|
| Native default |268790|521|1025|0|0|

Input SHA2568a536b7c1872248512ed7fedce4c2b4bc0a4c9faae8cc23916be0ea8a6947397.
Rust/policy output61d992406a086f771e78668942b95b0414b31508accd1a9ace20be91925f4364;
default94aacae5900d3821a3631d1c6f37b5b85c04a4522335a0b1a725fe953ee05f04.
Raw estimate/FTZ/operation policy remains native; do not force reference match.
738reference source fingerprints unchanged. Initial MSVC argument-order corpus
retained separately:270336exact Rust policy;default268684exact/536zero-sign/
1116numeric/0count/accept flips. It had explicit LCG, not std::rand().

University viewer180advance ticks/3frames: clean shutdown,0Vulkan validation
messages; private/skater-step6.png. Additional600push/steer ticks also completed
with0validation messages, screenshot private/skater-step6-rolling.png inspected.
Reproduce VIEW_SKATER.cmd or
scripts/Run-Viewer.ps1 -Mode Deck -PhysicalSkater. Existing VIEW_DECK unchanged.

## Limits and corrected evidence

Earlier step5 preparation diagnostic incorrectly substituted native rsqrt into
Rust preparation. Rust reciprocal_sqrt::estimate also forwards exact1/sqrt.
Removed override, kept runtime policy; earlier3888pre-preparation word match
remains valid. It was not compiled-row differential proof.

Raw rig scale/5.74mm initial anchors,unrecovered pose producer,hat/mass-frame/
root aliases,actual collision/IK/target derivatives,original island scheduler
and drive projection arithmetic gap remain. Static poses do not demonstrate
retail riding/animation behavior. Base media1488D4E4 vs TU5C087C2C/signature
warning remains. Nothing here establishes hardware-verified Xbox parity.
