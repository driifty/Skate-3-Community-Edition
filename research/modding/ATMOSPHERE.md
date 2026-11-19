# Atmosphere: fog, light bloom, window lights (HOST mod, Graphics Overhaul 1.7.0)

Local drop-in build only, not retail behaviour; every value is a HOST display choice. User request (2026-11-19): a light fog that
hides the world's edges and the horizon line, a bloom on lights at night, subtle window lights in DownTown's high-rises only, and
the Graphics Overhaul page kept short with submenus.

## Engine

- `render/host_sky.hpp` HostLighting: `fog` (0 off, 1 light, 2 medium, 3 heavy), `window_lights` (0 off, 1 auto, 2 on),
  `light_bloom`; `assets::HostGraphics` the same; Lua `game.renderer.set_lighting{fog, window_lights, light_bloom}`; reset when the
  mod that set them is switched off.
- vk_renderer.cpp: `ShadowUniform::host_atmos` (x fog, y window lights, z bloom) after `host_reflect`.
- `visual_material_flags::host_window` (1 << 11): set in visual_map.cpp on materials with an `environment.reflective*` /
  `environment.transparent` shader whose vertices span 30 m or more of height, in the map named DownTown only (`SkateMap::name`,
  the district without `DIST_`). University's window glass is `environment.reflective` (88k triangles), `reflective_simple`
  (20k), `reflective_trans` (3.8k), `transparent` (3.5k); the 30 m span keeps shopfronts and low buildings out.

## map.frag (after the lamps' glow, before the output)

- `host_night()`: 1 - smoothstep(0.25, 0.5, host_sky_level()) with a custom sky, 0 with the retail sky (as Street Lamps' Auto).
- Window lights: window glass on upright surfaces (|n.y| < 0.35), cells 1.8 m wide x 2.6 m high in the facade's plane, a hash of the
  cell (and its 50 m block) lights 34 % of them, a dark frame round each cell, warm (1.0, 0.78, 0.48)..(0.95, 0.9, 0.8), +0.16..0.28
  in display space x night.
- Light bloom (`host_light_halo`): for each of the 32 glowing heads (lamps and spots) in front of the pixel along the view ray,
  exp(-(miss / r)^2), r = 0.35 + 0.015 t (t the distance along the ray), summed (at most 2) x 0.32 x the lamps' strength, warm
  (1.0, 0.86, 0.62).
- Fog: amount = most x (1 - exp(-max(d - 40, 0) / reach)), reach 250 / 150 / 85 m, most 0.75 / 0.85 / 0.92 (Light / Medium /
  Heavy); colour = the custom sky along the view's azimuth at about 1.7 degrees (the elevation the sky dome's lookup is clamped to,
  so it matches the sky at the horizon), else (0.62, 0.66, 0.72). The sky dome takes the same colour near the horizon:
  most x (1 - smoothstep(-0.02, 0.14, elevation)), so the fogged world meets the sky without a line.

## Settings (Graphics Overhaul 1.7.0)

Page: Dynamic Lighting, Dynamic Shadows, Live Reflections, then submenus (new `submenu` row type, modding/src/mod_manager.cpp:
the target screen becomes an unlisted page `core:mods/<mod>.<screen>`): Sky & Fog (Sky, Sky Lighting, Sky Rotation, Sky
Brightness, Fog), Night Lights (Street Lamps, Lamp Brightness, Light Bloom, Window Lights), Lamp Editor (Lamp Editor, Lamp Size).
Defaults: Fog Light, Light Bloom On, Window Lights Auto. Not checked in the game yet (built, headless checks pass).

## Toned down (2026-11-19, user test: "a bit much")

Halo: r = 0.22 + 0.008 t (was 0.35 + 0.015 t), x 0.15, summed at most 1.5 (was x 0.32, at most 2). Fog: from 60 m (was 40), reach
400 / 200 / 100 m (was 250 / 150 / 85), at most 60 / 75 / 88 % (was 75 / 85 / 92); the sky dome's haze band up to 0.1 elevation
(was 0.14).

## Less pop-in (2026-11-19, user test: halos popped in near the player)

The glow list (heads and spots: the glow and the halos) is 64 long (was 32: with 464 lights in University it reached only about
30 m), and every light's distance fade covers the outer 60 % of the smoothed cut-off with a smoothstep (was a linear 35 %).

## Window lights follow the texture (2026-11-19, user test: "they don't line up with any of the buildings' windows")

The cells are the base texture's tiles (floor(uv)) instead of a 1.8 x 2.6 m world grid: the facade texture repeats once per window
module, so a lit cell follows each building's own window grid. Inset 3..8 % of the tile for the frame, strength 0.12..0.22 (was
0.16..0.28). If a tile turns out to hold several windows on some building, those light together (still on the grid lines).

## Window lights fade with distance (2026-11-19, user test: windows popped in)

Far away DownTown's towers are proxy-world stand-ins (proxyworld_defaultPS), whose glass carries no window flag, so the lights
switched on when the full-detail cell streamed in. They now fade with the camera distance: full within 90 m, none past 170 m.

## Window lights removed (2026-11-19, user's choice)

Even on texture tiles they did not read as windows: a tile of DownTown's tower facades spans a block of several windows, so whole
blocks lit up. Removed entirely (map.frag, visual_material_flags::host_window, HostLighting / HostGraphics window_lights, the Lua
field, the menu row); host_atmos.y is unused. The notes above are history.

## Dark void below the horizon (2026-11-19, user test: seams showed as bright lines)

Cracks and seams in the ground show the sky dome under the horizon, which showed the horizon's pale colour (the below-horizon clamp
of the HDRI lookup; the retail dome similar). map.frag now fades every sky-dome pixel to (0.035, 0.035, 0.04) from 2 to 12 degrees
below the camera's horizon (smoothstep(-0.035, -0.2, elevation)), with the retail sky too; the fog's horizon band comes after it.

## Bloom slider, dark clear colour (2026-11-19)

- light_bloom is a strength 0..2 (HostLighting / HostGraphics float; Lua accepts a boolean or a number); the halo is scaled by it.
  Graphics Overhaul 1.9.0: a Light Bloom slider 0..10 (5 = 1, the earlier look), stored as `bloom_level`.
- The seams still showed blue: what shows through most cracks is not the sky dome but the scene's clear colour, a flat sky-blue
  placeholder (0.45, 0.6, 0.78) in debug_viewer.cpp. With a map it is now (0.035, 0.035, 0.04), the void colour.
