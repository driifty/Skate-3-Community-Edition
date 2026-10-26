# Character inputs and camera cycle — 2026-10-26

User supplied RPCS3 and C++ images of the same area. Visible issues included
nearly black hair, lighter jeans and weak character lighting contrast. Those
images are useful observations, not proof of a particular constant value; pose,
view and animation also differ. No RPCS3 files/processes/settings were accessed.

## Camera controls

`L` now cycles Low → standard follow → free → Low. Low remains default and
retains the existing smooth board-heading behavior. Standard reuses the existing
orbit/distance camera and follows the deck. Free detaches without moving the eye;
RMB looks, WASD/QE moves. `F` explicitly exits Low before toggling ordinary
follow/free; previously Low could remain active after follow was cleared.
`follow(nullopt)` also genuinely detaches Low. No physics/camera tuning changed.

Fresh MSVC Release deck viewer build succeeds. Live UI observations confirmed
Low, standard follow (`follow 7`) and free. User input intervened during testing;
the app was left under user control rather than forcing further camera changes.
The final free→Low branch was reviewed but not independently UI-exercised.

## Definite color-order error

The old C++ converter baked glTF `baseColorFactor` into an RGBA8 diffuse texture.
The original character PS then squares that sample, and the adapter supplied
white for `i_modulateColor1/2`. This squares and quantizes the dye and loses the
separate highlight color. Hair is especially affected by dark base RGB values.

The owned SavedRecipeFallbackMale.bin contains 13 customization color records.
RECOVERED: S3's presence byte + version6 prefix, 44-byte records holding key,
base RGB, highlight RGB, original model asset ID and material ID. The exact file
hash is checked against the existing appearance manifest. Three records match
the selected Arm, Hair and Rostral original asset/material pairs. Float bits are
retained without gamma conversion. Other selected material pairs have no color
record. The existing Rust reference's manifest contains only the base tint and
its legacy recipe reader skips these records.

REFERENCE / INFERRED BINDING: Skate 2's existing material admission matches the
same original model/material pair, supplies base/highlight unchanged and uses
white for an unbound pair. Its CAS path binds those colors separately from the
diffuse texture. Skate 3's compiled PS operands confirm why tinting before the
texture square is wrong and retain `i_modulateColor1/2` names. The corresponding
S3 CPU upload writer is not yet recovered; do not describe that part as native
CPU verification. No S2 arithmetic/constants were copied into the S3 shader.

`export_character_inputs.py` now exports the recipe records and matched colors.
`generate_character_shader.py` binds those float rows and appends original decoded
diffuse RGBA as S3MATX kind5, overriding the baked appearance only on the native
path. Original alpha also replaces the GLB-composited diffuse alpha. Generated
native equation bodies still reverse exactly for all six programs. CAC overlays
remain explicitly disabled; their producers are not inferred from recipe RGB.

Private active artifacts regenerated: character-native-inputs.json,
character-native.s3matx (53 entries), character-native.json and the generated
include. Prior profile retained as character-native-before-recipe-colors.s3matx.
See NATIVE_CHARACTER.md for the export commands; output files must be new paths.

Validation: two synthetic recipe/bank tests pass, including exact unsquared
float bits and version rejection; the two existing native adapter and three UV
tests pass. CTest43/43 passes in build-vulkan-debug Release. A paused University
tick180 standard-camera five-frame capture (`character-recipe-colors.png`) has
zero Vulkan validation messages. Compared with hair-after.png, 7,930 pixels
change in (583,152)–(712,385), confined to the character. Physics is untouched.

## Still unresolved

This does not fix all differences in the supplied comparison. In particular,
the jeans remain lighter. We still lack character world-probe sampling,
native tangent/binormal fetches, shadow maps and frame exposure publication.
Skate 2's `frame_character_attributes` explicitly replaces the authored default
character exposure during tone mapping; using S3's authored default is therefore
not evidence of the correct live exposure. Recover the S3 producer before
changing it; do not eyeball a smaller constant. Default SH is likewise an explicit
diagnostic input, not a reconstructed per-position probe owner. These gaps can
affect lighting contrast and brightness; their separate contributions have not
been measured. Base-XEX/TU3 identity/signature and hardware parity remain open.
