# Neon signs at night (2026-11-30)

User: "can u make it so all the neon signs in the game keep there neon brightness when set to night time", then (screenshot of the
University PCU Tickets OPEN sign, dark at night) "this sign is still dark".

## Why they went dark
Night is the Graphics Overhaul's night HDRI (or Sky Brightness down). `map.frag` scales every lit world pixel by the sky's light
level (`host_sky_tint`, `host_sky_level`), and Dynamic Lighting replaces the lightmap with the live (night) light. A sign was
treated as any wall. TU3 has no night, so retail has no night rule for signs.

## What retail calls a lit sign
- RECOVERED (db.big / world streams): every `material_incandescent` collection (`incandescent.default / backlit / backlituvscroll /
  videoscreen / transparent`; effects baseincandescent / scrollincandescent / videoscreen / transparentincandescent). Their pixel
  programs are unlit (i_diffuse x m_params; no lightmap, no sun). Counts per district (tools/neon_dump):
  - University: incandescent.default 19 (arrows, blue-glass lights), backlituvscroll 5 (stadium ticker), advertisement 10.
  - DownTown: incandescent.default 73, incandescent.transparent 80 (most `NEON_*` materials of texturepage_01 / 02 / 04, RCOpen).
  - Industrial: incandescent.default 9, incandescent.transparent 9.
- Two neon pages are drawn by a lit program (environmentsimple.alphatest) instead, so the incandescent rule misses them:
  `obj_Signs_GL_UN_CCshops_02_D` (OPEN / LUNCH / GATE ABCD tubes on black; University 8 materials, DownTown 1) and
  `obj_SignsAds_SP_DT_JorgenBrwRed_01_D` (red BREWERY tubes, DownTown 1). Found by exporting every sign texture of the three
  districts (180 pages) and looking at them. texturepage_02 / 03 also appear in alphatest materials, but retail made only their
  `NEON_` copies incandescent, so the alphatest copies (painted signs) are left alone.

## What the port does (HOST)
- `renderer/src/visual_map.cpp`: `incandescent.*` -> `host_emissive` (no sky tint, Dynamic Lighting, lamp light or lamp-head
  glow: drawn as by day). The two pages above -> `host_neon_page` (bit 23, in the look-slot byte, never with colorize).
- `renderer/shaders/map.frag`: on a neon page, texels with strong chroma and enough brightness (smoothstep chroma 0.18..0.40,
  peak 0.22..0.45) show at their own hue, 1.35 x brighter (capped), after all the lighting and before the fog. Grey lettering and the
  black backing stay lit as the world. Display choices, not retail data.
- Test: `skate3_rendering_tests` test_incandescent_keeps_own_light.

## Glow cards: the black square around a lantern (2026-11-30)
User (screenshot, Skate 2 Old Town alley at night): "erm why the light thing got no alpha". The wall lantern showed a black diamond
around its bulb.
- Cause: not the incandescent rule (host_emissive never changes alpha). Skate 2 has 177 `glare.default` flare cards (solflare /
  flare02 / flare03 sprites: a glow on black) and 46 `godray.spotlight` shafts. assets/src/world_district.cpp gives them alpha mode
  0, so the port drew them as opaque, lit quads: black by day and at night only the hot centre stayed (the night dims the falloff).
  Found with `skate3_neon_dump <Skate_2.iso> skate2` (the tool now also reads `skate1` / `skate2` and prints the alpha mode).
- REFERENCE (Skate 2 port docs/GRAPHICS.md, evidence/world-material-audit-2026-09-30.md, from the shipped microcode): glare_defaultPS
  returns the diffuse texel, unlit, ONE / ONE, no depth write, alpha test >= 1 / 255, camera-facing billboard scaled by glareScale;
  godrayspotlight adds diffuse^2 x |dot(normal, view)|, no fog.
- HOST: renderer/src/visual_map.cpp blends them (alpha mode 2) on host families 41 / 42; map.frag (end of main) writes the added
  light as (light / peak, peak) in the SRC_ALPHA blend pass: the black is transparent, the glow added (the background dims by the
  glow's peak, the difference from ONE / ONE), the same by day and night. The billboard is not ported (the quad stays as authored).
- Every incandescent / neon material keeps its alpha: host_emissive and host_neon_page change only colour (Skate 2's 151
  incandescentzbias and 99 backlitzbias stay alpha tested, incandescent.transparent stays blended). Test asserts both.

## Not covered
- Skate 1 worlds' `decalincandescentmap` overlays (marked only `__skate1_decal`), Skate 2 worlds, DLC parks, custom maps
  (they have their own emission). Any other sign can be lit with the Glow Painter.

## Tool
`tools/neon_dump` (local research tool, built as skate3_neon_dump): `skate3_neon_dump <data dir> <District> [out dir] [name filter]`
prints every material (shader, bindings, parameters) and with the last two arguments exports the matching diffuse textures as PNG
(private output; never commit it).
