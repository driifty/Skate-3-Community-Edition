# Neon Indicators (Graphics Overhaul 1.11.0, HOST; 2026-11-24)

User: "make them render as like actual tubes that glow and make the color of them follow the color custom hud color if its on",
then "give them a small amount of bloom too cause its meant to be like a neon sign". "Them" = the blue location ribbons: the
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
- Not checked: a race (chevrons, gates, the red finish), Party Play / online indicators, skate.Park markers, a night sky, a real
  pad / window; the cost on a slow GPU.
