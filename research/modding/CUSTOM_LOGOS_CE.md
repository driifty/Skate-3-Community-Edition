# Custom Logos on Community Edition

**Since 2026-11-23 these features are mods built into the game** (Custom Logos, HUD Colours, Graphics Overhaul: C++ in
`modding/src/builtin_mods.cpp`; from 2026-11-19 until then they were Lua scripts in `mods/`). They sit on the mod
system (`modding/`, guide `docs/MODDING.md`, design `research/modding/MOD_SYSTEM.md`). The engine notes below still describe what
the mods drive; the menus, settings files and drop handling described below now live in the mods.

Local CE base `4c5d6ef3bda00f1b31061312eedd85eb4adab4f6`. This is a host feature using the existing TU3 Create-A-Skater graphic pipeline.

- Import uses Win32 file drops and WIC, with an on-screen receipt after the copy succeeds. Imported PNGs live in the preview's `custom-graphics/` folder. Duplicate filenames get separate files. Confirmed deletion moves the imported copy to `private/deleted-custom-graphics/`.
- The Custom Logos picker displays its delete shortcut and scaling toggle next to the other controls. **X** deletes the highlighted import with confirmation. **Y** toggles Unlimited Scaling and writes the workspace setting. Graphic Adjust still uses **Y** to reset placement.
- Convert to `GUID_WICPixelFormat32bppRGBA` after resizing. The pre-fix probe saw the orange input `(255,119,0,255)` returned as `(0,119,255,255)` by the scaler. The final probe recovered the exact input bytes and alpha.
- The custom stamp's V gain is one in live drawing, placement bounds, and the material bank. Built-in decals use the recovered TU3 gain of two. Material bank word 13 identifies local PNGs. The native pixel path uses the PNG's RGB proportions at the shader's rendered brightness to avoid losing the original hue in bright lighting.
- `png3:` in the file revision invalidates prior cached skaters, while the native save retains the same filename and placement format. Existing files and saves can reopen in the isolated preview.

## Verification

Targeted MSVC 19.51 Release rebuild under `.TESTING BUILDS/builds/custom-logos/relink/` using the recorded `cl` and `link` flags. Vulkan SDK 1.4.363.0 `glslc --target-env=vulkan1.3 -O -Werror -mfmt=c` rebuilt `map_character.frag` with the native character translation. The target reused unchanged objects and libraries from the existing Release build. This was not a clean full-project build.

Native checks passed for RGB byte order, alpha, and single and queued batch receipts. Earlier checks covered Win32 drop delivery, duplicates, deletion and the save codec. The lower resolution 800 × 450, MSAA 1 native run used `--hidden --no-controller --mute-audio --saved-skater` with a copied profile. `ce-orange.log` records `CAS showing revision 0 in place` and zero validation messages. The orange shirt circle loaded from the copied save measured 55 × 57 pixels on screen. Decks and hats were not visually checked.

## HUD colour picker (HOST, local build only)

Game Settings > HUD Settings (a host screen, see below) holds HUD Text Colour / HUD Glow Colour (selector, 21 swatches,
swatch 0 Retail = unchanged) and HUD Glow Strength (slider 0..10), host rows 100..102. Saved to private/hud-colours.txt.

Retail theme (from `skate3_hud_colour_dump`): menu items 385570 / selected 70BBFF / values 0F4670, 37A5FF / notches
22435C / title C0B69E (Futura Overprint) / outer glow 00CBFF (FuturaOuterGlow) / inner glow E0F0FF (Futura Glow) / glow
bitmaps white vertex, coloured texture; HUD trick names FFFEEC, score FFFFFF, LINE 91C7DB with 081D47 glow, multiplier ring
and mBlueGlow bitmaps (white vertex, blue texture).

The current renderer applies the text palette only to glyphs and the glow palette and strength only to glow fonts,
the menu highlight symbol, and the trick display multiplier's two glow layers. The core_menu category and row
icons and the multiplier face and timer use the same glow swatch at their authored opacity. Screen images,
controller prompts, and slider artwork retain their authored colours. Title, ESRB, language, and loading
movies use their authored palette throughout.
The text shader preserves its existing blue-family and bright-neutral selection. See the focused
skate3_hud_colour_check, which compares Press Start with custom and retail swatches.

## Dynamic lighting, shadows and custom HDRI skies (HOST, local build only)

Menus: `OptionsScreen` inserts two retail `option` rows, HUD Settings (110) and Renderer Settings (111), after
Video Settings in any list holding it. They open host screens 1000 / 1001 (titles "HUD Settings" / "Renderer Settings"),
and B returns to the list they came from (`host_parent_`). Video Settings keeps only its TU3 rows. HUD Settings holds rows
100..102 (above). Renderer Settings holds rows 103..108 (retail `selector` widgets, Sky Brightness a `slider`): Dynamic Lighting (Off default), Dynamic Shadows (On default), Sky (Retail /
each file in `private/custom-skies`), Sky Lighting (On), Sky Rotation (0..345 in 15 degree steps), Sky Brightness (0..10,
5 = automatic). State lives in `assets/host_graphics.{hpp,cpp}`, saved to `private/host-graphics.txt`, and is published to
the renderer through `render/host_sky.hpp` globals (as `render::ui_palette` for the HUD colours), so no host plumbs it
through `FrameParams`. `main.cpp` calls `assets::host_graphics_tick()` once a frame.

- **Dynamic Shadows Off**: `VulkanRenderer::draw` runs the frame with `shadows.enabled`, `world_shadow.pass/draw`,
  `park_shadow.draw` and `deck_occlusion.enabled` off. The atlases stay cleared, so every receiver (the native programs
  included) reads lit, and the world shows only its baked lightmaps. It also saves the shadow passes' GPU time.
- **Dynamic Lighting On**: the baked lightmap is switched off. `map.frag` defines `s3_world_word`, which every translated
  world program uses to find its textures, and with `s3_host_no_lightmap` set it returns 0 (the white slot) for word 33,
  the lightmap role (`viewer/src/retail_world.cpp` roles). The diagnostic path sets `lightmap = 1`. The live light
  L = sun x N.L x shadow + 0.16 x ambient (sun 0.45 x (1, .95, .86)) replaces lightmap^2 for the receiver (a lightmapped,
  non-character, non-sky material in the lit view). Its luminance scales the exposure the world program reads
  (`pc.extra.z` x `pc.extra.y`, ahead of its tone chain): `map.frag` wraps the `world_native.glsl` include in
  `#define pc s3_host_pc`, a per-pixel copy of the push block, and main() scales its extra.z. The diagnostic path uses
  lightmap = sqrt(luminance). L's colour (clamped 0.5..1.6 x its luminance) is multiplied on afterwards, in display space.
  Static-world sun shadow and occlusion from the baked lightmap, read from the diagnostic slot (m.y) before the switch-off
  (b = its squared luminance; it has the same sun direction). Shadow = clamp((b - 0.12) / (0.33 N.L), 0, 1); occlusion =
  clamp(b / 0.12, 0.15, 1). Earlier versions used the static world-shadow map, forced on, with 4 point taps and then 3 x 3
  bilinear PCF. That map covers only an area around the camera, so shadows popped in at its edge (user test). The forced
  pass is removed. Corners, undersides
  and tunnels keep the retail darkening, and sunlit texels (above open shade) are not darkened. SH: below the horizon
  each texel is replaced by 0.3 x the upper hemisphere's mean (sun clamped), so city lights or a lit floor in the HDRI do
  not light the scene from below.
  Cascade shadows (characters, props) take only the sun's share of L: `host_dynamic_light` returns the share
  (direct / (direct + indirect) luminance). The light kept is L x ((1 - share) + share x s). The world programs apply
  min(1, s + 0.05..0.13) to the white lightmap themselves, so the exposure carries the ratio, and the diagnostic path
  skips its own min (user test: a near-black, sun-strength skater shadow under a night sky).
  The first version multiplied sqrt(L) after a white lightmap. The world programs then over-exposed every surface into
  the tone curve's shoulder, giving the flat, washed-out look (user test, 2026-11-18). The sun direction is
  `FrameParams::world_shadow.sun`. The shadow is the static world-shadow map (`WorldShadow_MatRow`, 4 point taps,
  normal offset 0.08, bias 0.0015), and `draw` forces its pass on in this mode. The ambient is the custom sky's normalised
  irradiance while Sky Lighting is on, otherwise a fixed sky/ground hemisphere. The character shadows the programs take
  from the cascades are unchanged (lightmap white: min(1, s + ambient)). These constants are display choices, not
  retail data; brightness was tuned without a game run.
- **Custom sky**: drop a `.hdr` (Radiance RGBE: flat, old and new RLE, -Y or +Y) or `.exr` (single-part scanline; NONE /
  RLE / ZIPS / ZIP via `zlib_decompress`; HALF / FLOAT / UINT; R G B or Y; no PIZ / PXR24 / B44 / DWA, tiled or deep; PIZ since
  2026-11-24 and DWAA / DWAB since 2026-12-04: research/modding/SKY_FILES.md)
  on the window at any time. `CustomLogoDrop` keeps PNG / JPEG / GIF / MP4 for Edit Skater only (GIF since 2026-12-10: research/ONLINE.md "Custom pictures between players"). The file is decoded on a
  worker, copied to `private/custom-skies/` (a byte-identical re-drop reuses it) and selected. The equirect is reduced
  to at most 4096 wide and uploaded as `VK_FORMAT_E5B9G9R9_UFLOAT_PACK32` to map binding 14. The renderer re-uploads
  when `HostSkyImage::id` changes, with a 1 x 1 black stand-in otherwise. `map.frag` replaces the family-40 dome
  (material flag 128) with `tone_out(radiance x scale)`, looked up with u = 0.5 + atan(x, -z) / 2pi and v = acos(y) / pi
  after the rotation about +y. The view direction is the vertex offset plus (0, skyAnchor - camera y, 0) (`map.vert`).
  The scale is the automatic level x 2^(brightness - 5) x the user exposure. The automatic level is min(1, 0.35 /
  the upper hemisphere's median): it only darkens, so a night sky keeps its own level.
- **Sun**: the texels above the horizon (y > 0.02) over 30 x the sky median, kept only if compact (|sum of weighted
  directions| >= 0.95 x sum of weights). Their irradiance (rgb) and direction are taken out of the SH (clamped to the
  threshold there). City lights at the horizon and star fields fail the test. Satara night: no sun; Belfast sunset:
  none above threshold.
- **Sun direction from the HDRI** (`PreparedSky::light_dir`): the compact sun's direction, else, for a day sky (median >= 0.175),
  the brightest 3 x 3 region of a 64-wide copy above the horizon if it is >= 3 x the median. While Dynamic Lighting and Sky
  Lighting are on, `HostLighting::sun_from_sky` / `sky_sun_dir` carry it in world space (the inverse of the sky rotation, with
  the elevation raised to >= 8 degrees). `viewer/src/debug_viewer.cpp` `host_shadow_sun` feeds it to the cascade, world-shadow
  and park fits, and `host_sun` lights with it. The baked shadow mask no longer matches, so `draw` forces the world-shadow map
  on and map.frag uses it (host_light.y = 1: 3 x 3 bilinear PCF, faded out over 0.75..0.99 of its extent; 2 = no map: no
  static shadow). Satara night: no direction (city glow and stars excluded by the day-sky test).
- **Light direction thresholds** (`kSunRatio` 0.5, `kRegionRatio` 30, `kRegionMinY` 0.26; minimum elevation 15 degrees).
  A compact sun's irradiance / (pi x median), or a 3 x 3 region's mean / median at >= 15 degrees. Measured: kloofendal sun
  4.1 / region 233 at 48 degrees; belfast region 11, qwantani night (median 0.48, as bright as a day file) sun 0.1 / region
  19, satara region 125: all three regions at 8 degrees (horizon glow). Only kloofendal passes.
- **Cascade shadow colour**: the world programs' min is per channel (0.05, 0.09, 0.13). The exposure correction is one
  number (green's), so the tint is multiplied by sqrt((s + 0.09) / min(1, s + (0.05, 0.09, 0.13))), otherwise the shadow
  turns blue (user test).
- **Sky skirt (REMOVED 2026-11-19 at the user's request; map.vert, binding 10 and the offset assert are back to the base)**: map.vert reads `host_sky` from the frame block (binding 10, now also VERTEX; a `layout(offset = 6912)`
  member, static_assert'd against `offsetof(ShadowUniform, host_sky)`). With a custom sky, every dome vertex below 10
  degrees of elevation *seen from the camera* (y + skyAnchor - camera y < 0.18 x its horizontal distance) moves to about
  -84 degrees, and world_position follows. The first version measured the elevation from the dome's centre (skyAnchor) at
  3 degrees and missed the dome's lowest ring from a camera ~100 m up (user test: background colour below the horizon). map.frag clamps the lookup direction to >= 1 degree of elevation (y >= 0.0175 x horizontal), so
  below the horizon the sky keeps the horizon's colour. Puresky HDRIs have a flat dark lower band that showed as a hard
  line (user test).
- **Sea (REMOVED 2026-11-19 at the user's request: the sea draws as in retail under a custom sky)**: `visual_material_flags::host_sea` (1 << 11) marks every material whose shader starts with `ocean`
  (renderer/src/visual_map.cpp). map.frag discards those pixels, and the native ocean programs (VS layouts 6 / 7), while a
  custom sky shows. The sea had read as a flat navy band at the horizon (user test). An earlier Fresnel reflection of the HDRI
  on the ocean programs did not reach it.
- **Debug Camera**: Control Settings (any screen title containing CONTROL) gets row 112, saved as `debug_camera` in
  host-graphics.txt. main.cpp enables the existing F2 debug camera (config.ini [dev] debug_camera) when it is set, and a
  rising edge of D-pad Right + right thumb (both held) toggles it like F2. (Later both stick clicks; since 2026-11-28 D-pad Left
  + right stick click: research/modding/STREET_LAMPS.md.)
- **Light level** (map.frag `host_sky_level`): median x scale / 0.35, clamped 0.02..1. It multiplies the Sky Lighting tint.
- **Sky Lighting** (custom sky only): 9-term irradiance SH projected on a 256-wide copy, with the same direction mapping.
  It tints the other lit pixels: 60 % of the irradiance colour and 40 % of its direction, clamped to 0.5..1.6. With
  Dynamic Lighting on, world receivers take the sky's own light instead, at its displayed scale. The ambient is the absolute
  irradiance x scale x 0.16 / (pi 0.35). The sun is the HDRI sun x scale x 0.45 / (4 pi 0.35), capped at 0.9. With no HDRI
  sun, the game's sun x 0.45 x the light level is used. Shadows stay in the game's sun direction.
- Check: `skate3_host_graphics_check` (run from the drop-in sandbox; it restores `host-graphics.txt` and removes only the
  `zz-host-sky-check*` skies it imports). It covers the decoders on synthetic files, RGB9E5, the SH orientation and
  neutrality, the six rows, saving, the import (copy, selection, re-drop, broken-file rejection) and the publish to the
  renderer. The GPU path (shader, upload) was compiled, not run.

## Dynamic Lighting shadow colour (2026-11-19)

- **Observed:** a player screenshot shows a bright orange skater silhouette on asphalt under a dark HDRI and lit street lamps. The sandbox's Graphics Overhaul storage had Dynamic Lighting, Dynamic Shadows and Sky Lighting enabled, with Qwantani at −5 stops and Street Lamps on Auto.
- **RECOVERED:** the TU3 environment shaders apply their own near-cascade term to the squared lightmap before exposure and tone mapping. For `defaultenvironment_defaultPS` that term is `min(lightmap², s + (0.05, 0.09, 0.13))` (see `research/SHADOWS.md`).
- **INFERRED:** the old host path estimated that term with a second cascade lookup, divided it out of exposure and corrected RGB after tone mapping. That inverse only worked for matching coverage and a purely multiplicative result within the reversible part of the tone curve. It could brighten red in shadow pixels if the results disagreed, or if the input had already reached the shoulder.
- **Fix:** the world-shader adapter routes `shadowAtlasBlurred` through a separate sampling bridge. For live-lit world fragments it supplies zero caster coverage to the translated program and puts the host's single sun-only attenuation into exposure. With Dynamic Lighting off the bridge returns the original atlas sample. The regular depth and far-shadow atlas fetches keep their existing bindings. Regenerate the private world shader include when applying the source change.
- **Verification.** Regenerated all 47 render programs with unchanged translated-body hashes. Configured with `build_ce.ps1`. After the parallel MSBuild invocation stalled, `cmake --build build-ce --config Release --target skate3_deck_viewer skate3_host_graphics_check skate3_hud_colour_check skate3_mods_check -- /m:1 /nodeReuse:false` succeeded from the drop-in work directory. The rebuilt world and character fragment shaders passed `spirv-val --target-env vulkan1.3`, and all three check executables passed from the drop-in sandbox. The screenshot location still needs a visual check in FreeSkate.

- **Oversized skies** (2026-11-19): decode_radiance averages a panorama over 8192 x 4096 down by 2, 4, ... while reading the
  scanlines (each output texel the mean of its block), so a 16k sky (16384 x 8192, 270 MB file) loads; EXRs keep the size limit
  (until 2026-11-24: the EXR reader does the same now and reads PIZ, research/modding/SKY_FILES.md).
