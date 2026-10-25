# Map decal channel

Run `VIEW_MAP.cmd`. Decals are enabled by default; **J** toggles them without
moving the camera. Direct CLI: `skate3_viewer.exe University.skate --no-decals`
disables the channel for comparison. This remains a diagnostic map viewer.

The asset reader now exposes the retail block's shader family, flags, texture
roles, UV indices, independent U/V addressing, parameters and source label,
while retaining the original raw block. Nothing is guessed from texture names.
Families 3/4 consume the existing `decal` binding with the stored UV channel
(0 base, 1 lightmap, 2 decal) and repeat/clamp settings. Negative/out-of-range
decal UVs pass through. Four separate samplers avoid duplicating all texture
descriptors. No new game assets or textures were generated or modified.

The existing reference's family-3/4 blend uses squared decal/base texels mixed
by decal alpha before lighting. This viewer converts that mixture back to its
existing stored-gamma lighting path. The reference's texture-label-based stain
opacity tuning is deliberately absent; stored alpha is used directly.

This enables embedded decal channels, including the University bank graphics;
it is not a recovery of the full original material renderer. Separate decal
draw ordering/depth bias, other shader families, original filtering/mips, HDR,
exposure, shadows and normal/specular lighting remain unresolved. Package
classification/address fields come from the converted intermediate and are
not independently verified Xbox GPU state. Presentation depth_layer values
are still not used to invent a native decal pass or depth offset.

Validation on RTX 4070 Ti SUPER, Vulkan SDK 1.4.363.0: University exposes 1,650
enabled decal materials / 125,481 triangles. Matching spawn-view on/off captures
differ in 89,497 pixels at 1280x720; inspection confirms bank artwork appears
on the same geometry. Both 12-frame captures have zero validation messages.
Private captures: private/decals-spawn-on.png and decals-spawn-off.png.
Reader tests cover typed metadata, raw preservation and invalid UV rejection;
visual-material tests cover supported/unsupported families, UV preservation,
independent addressing and definition-free materials. Full integrated tests
pass in Release and Debug.
