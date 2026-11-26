# Neon Indicators (Graphics Overhaul 1.11.0, HOST; 2026-11-24)

User: "make them render as like actual tubes that glow and make the color of them follow the color custom hud color if its on",
then "give them a small amount of bloom too cause its meant to be like a neon sign", then (with a night picture) "it should be
like a actual light too have a it blue light you get me" and, after the first light, "still no light" with a painted mock-up of a
strong blue pool on the ground round the skater. "Them" = the blue location ribbons: the
arrows over challenge sign-ups (and the same system's race chevrons / gates, Party Play and online indicators, skate.Park markers).

Not TU3. TU3 draws these as flat strips (SplineIndicator::Render 0x827B2200, spline_defaultVS: ribbon_spline.vert / .frag); the
port keeps those exactly and adds to them.

## What it does

- Every SplineBlock that has a default (glow) pass gets a round tube along the same cubic B-spline (the block's i_cp through
  i_matWorld), drawn after every TU3 ribbon pass so it sits inside its own glow, then a soft additive bloom shell.
- The colour is the strip texture's own (visual_indicator_blue, a race finish's red...), and the HUD Colours mod's colour when it
  has one: the glow colour, else the text colour. The swap is ui.frag's blue-theme rule (hue 170..235, saturation >= 0.25 ->
  min + chroma x colour), so red stays red and white stays white. It applies to TU3's flat strips too, with Neon Indicators off.
- Switch: Game Settings > Mods > Graphics Overhaul > Neon Indicators (On by default, storage `neon_indicators`). The bloom's
  strength is Night Lights > Light Bloom (0..10, 5 = 1.0 = a small glow; 0 = none), the same slider as the lamp halos.
- Graphics Overhaul off: neither tubes nor bloom (HostLighting::neon_indicators false). HUD Colours off: the retail colours.
- The light: the 6 arrows nearest the camera light their surroundings in the tube's colour: the world (Dynamic Lighting's live
  light, the custom sky's night tint and the plain path, as the street lamps' share), and characters / boards / props (a lit side,
  the light off the ground and a highlight, as host_lamp_dynamic; since Drifty's 026fa1b6 the highlight is scaled by the
  material's own lamp highlight strength, specular.rgb, as the lamps' is). Fully at night, 15 % by day (host_night).

## Neon paths: the follow trails and the Skater Trail mod (user: "your missing it on like trails tho, like behind reda", "do it for
## everytime this kinda rending is used", and "allow the user to enable a trail on there own skater ... a seperate mod")

- The other glowing indicators are not SplineBlocks: tools/deck_viewer/follow_trail.hpp builds CPU strips from a centre line for
  the leader's trail (Trail::build), the follow endpoint arrow (the arrow at the end of a follow, MISSION_ENDPOINT) and the
  objective splines (film_univ_05's glowing grind line). While Neon Indicators is on, main.cpp points `follow_trail::neon_sink`
  at the frame's list and build_strip adds each centre line (its fades, its colour texture) as a `render::NeonPath`; the strips
  are drawn as before.
- render::NeonPath (ui.hpp): points with a fade, a texture (HUD swap as the ribbons') or an own colour, a radius (0.35 x the
  strip's half width), a light share (the leader's trail 0.6, an arrow 1). FrameParams::neon_paths, DebugViewer::set_neon_paths
  (main.cpp hands the frame's list over once a frame, before the Replay Editor block).
- vk_renderer.cpp append_neon_path: the tube on the CPU (10 sides, parallel-transport frames, 3-ring round caps, thinning to 35 %
  where it fades); neon_path.vert + ribbon_tube.frag (its own colour wins over the texture's), alpha + depth then the additive
  bloom (neon_path_layout: push = RibbonPush + camera and bloom). Drawn after the ribbon pass, so also with no ribbons at all.
- The lights: arrows and paths share the 6 slots, nearest first; a path's 5 points spread along its lit part, its mean fade x its
  light share as the strength; an own colour is capped at 1.5 x the reference blue's luminance.
- Skater Trail (modding/src/builtin_mods.cpp SkaterTrail, assets::HostSkaterTrail): its own mod, the first that starts off
  (ModInfo::default_on false; local/mods.txt keeps "on skater-trail" when switched on; config.ini `skater_trail = off`). Rows:
  Trail Colour (HUD Colour, Blue, 15 swatches), Trail Length (2..20 m, 6), Trail Thickness (Thin / Medium / Thick: 2 / 3.5 /
  5.5 cm), Trail Light. main.cpp records the back of the board every 10 cm (0.22 m behind the board body's centre along its
  smoothed horizontal travel, 0.05 m lower: under the back truck; the travel, not the board's axis, so a spinning board keeps
  the trail behind the skater; user, 2026-11-25), starts again after a 5 m jump,
  smooths it (Catmull-Rom, 3 samples a span) to the board, fades it by the distance back (length) and by age (2.5 s: a board that
  stops leaves no trail); light share 0.5. Not during the Replay Editor.

## The light (vk_renderer.cpp write_shadow_uniform, map.frag host_neon_light / host_neon_dynamic)

- ShadowUniform + host_neon_params / arrows[6] / colours[6] / points[30] (688 bytes, after Drifty's lamp temperatures, colours
  and ranges from 026fa1b6: 16 944 bytes in all, past Vulkan's guaranteed 16 384 maxUniformBufferRange; since that merge
  (2026-11-25) the block's stride is 32 768 and the renderer checks the device's limit at start: every desktop GPU has
  65 536 or more). 5 points along each tube
  (neon_curve_point at the middles of 5 equal parameter spans), colour = hue^2 x 7.5 / 5 (the shaded result is the square root of
  the light, so the lit ground takes the tube's own blue; unsquared it came out near white and the bright pool pulled TU3's auto
  exposure down for the whole picture), x TU3's FAR clip fade only (the near fade hides a sign-up you stand under, which must
  still light the ground round you: the first version faded with it and the spawn showed no light).
- A HUD colour brighter to the eye than the arrow's own colour lights at most 1.5 x its luminance (Rec. 709 of the squared hue):
  the user's Lighting folder has HUD glow Lime, which uncapped (2.8 x) clipped the ground near white-yellow; at 1 x it read
  olive. The far picture is unchanged either way (region averages: TU3's auto exposure did not move). The retail blue is
  untouched by the cap (identical pixels).
- Per point: (1 - (d / 8 m)^2)^2 / (d^2 + 0.6), wrapped facing (world) or the dynamic model (characters); unshadowed (light can
  reach a few metres through a wall: not handled).
- Each texture's hue is read once at upload (neon_hue_of: the frag's rows, averaged along u); the HUD swap on the CPU
  (neon_recolour) is ui.frag's rule.

## How

- `render::SplineBlock` + `host_tube[4]`, filled by `vk_renderer.cpp` when it uploads the frame's blocks (a copy; callers leave
  them 0): [0] plane normal (the cps' thinnest local axis in world) + radius (0.25 x the ribbon half width pos_offset[1].z x the
  mean axis scale), [1] first / last parameter (1.001 .. n + 3 - 0.001: cps 0..3 are all P0 and the last four all E_n-1, so the
  curve only moves in between; n + 4 = the strip's last pair + one step) + rings (one per strip step) + the texture, [2] camera +
  i_intensity.x, [3] Light Bloom.
- `ribbon_tube.vert`: no vertex buffer; gl_VertexIndex -> ring row, side (16) and quad corner; 4-ring hemispherical caps at both
  ends. Frame: the plane normal (a flat arrow's tube does not twist), world up / x where the curve runs along it. TU3's clip fade
  as spline_defaultVS computes it. `pc.program` 1 = the bloom pass (the shell 4 x the radius).
- `ribbon_tube.frag`: hue = the most saturated of three rows of the strip texture across its width, / alpha (premultiplied),
  normalised; neon = the hue at the edges, mix(hue, white, 0.8) along the middle (smoothstep of facing), a faint sky glint;
  opacity sqrt(fade) (the strips' brightness falls as sqrt(c^2 x fade)). Far half discarded (no culling needed). Bloom:
  exp(-6 (1 - facing^2)) x 0.3 x Light Bloom x sqrt(fade), additive, depth tested, no depth write.
- RibbonPush + `tint` (vec4; push range 80 -> 96 bytes for the ribbon layouts).
- Cost: (rings - 1 + 8) x 16 x 6 vertices a tube, twice with the bloom; an arrow ~14 000 vertices a pass; at most 22 sign-ups.

## Checked (lighting branch, build/game Release, hidden + muted, Easy, a scratch copy of the user's own skater)

- University: the only sign-up within 400 m of the spawn is ftl_univ_03 at 121.3, 66.1, -228.2 (257 m, behind buildings: not in
  the game camera's view at the spawn). Tick-paced stills (`--script-live`, a no-input script, `--fixed-camera`) at its sign-up,
  5 m and 17 m, before (the merge build) / after; HUD glow Red with Neon on and off (written into the worktree's own
  local/mod-data, removed after). validation_messages=0 in every run. ctest 222 / 222 (mods_builtin checks the row, its default and
  that it reaches the renderer).
- The light: night = the user's own Lighting-folder settings (kloofendal sky at -7, Dynamic Lighting off, lamps Auto) with a copy
  of the user's CE save (the next sign-up, PCU Tour ftl_univ_02, stands on University's spawn): game camera at the spawn and a
  fixed camera 9 m from the arrow, before / after; the same at the spawn by day (retail sky). Far regions of the picture
  unchanged (region averages), validation 0.
- Not checked: a race (chevrons, gates, the red finish), Party Play / online indicators, skate.Park markers, Dynamic Lighting
  on, a real pad / window; the cost on a slow GPU.
