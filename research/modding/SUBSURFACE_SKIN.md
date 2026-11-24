# Subsurface Skin and the skater's light under the Graphics Overhaul (HOST mod)

2026-11-24. Everything here is HOST display work: none of it is retail data. The game's own skin programs are untouched
and still do the base shading.

## What the player sees

Game Settings > Mods > Graphics Overhaul > **Subsurface Skin** (On by default, saved as `subsurface_skin`).

- On: skin scatters light. The shaded side of an arm or a face turns soft and warm instead of grey, the shadow edge
  carries a little red, and thin edges lit from behind (an ear, the nose, fingers) glow faintly red. Under street lamps
  at night the skin takes their warm light.
- Off: the game's own skin shading only.

Two fixes went in with it. They are not behind the switch:

- **The skater follows the HDRI's sun.** With Dynamic Lighting on and a sky that has a clear sun, the world's light and
  every shadow already followed that sun, but the skater's programs kept the district's authored sun: he was lit from
  one side while his shadow fell another way. Now his light direction is the mod's.
- **Street lamps light the whole skater.** Lamp light on the skater, the board, pedestrians and props multiplied the
  finished shading against a flat "full daylight" level, so the side turned away from the (retail) sun stayed about four
  times too dark under a lamp: a silhouette in a lit street. It is now measured against the light that side really had.

## How it works (renderer/shaders/map.frag)

Characters are not lit by the mod's live light (`host_dynamic` is for world receivers). Their colour is what the game's
translated program made (`s3_native_character`), already through the tone curve; the mod then multiplies it by the sky
tint (`host_sky_tint`) and the lamp light. All three changes sit around that.

1. **g_vLightDir.** A character bank's word 16 is the register of `g_vLightDir` plus one (assets/src/cas_part_material.cpp).
   `s3_native_constant` returns the mod's sun (`s3_frame.host_sun`, flipped above the horizon) for that register while
   `host_light.x` (Dynamic Lighting) and `host_light.y` (the HDRI's sun is in use) are set. Every character program gets
   it, not only skin. Checked: rotating the sky 180 degrees flips the skater's lit side together with his shadow.
2. **host_full_light.** `colour *= sqrt(t^2 + lamps / full)`: `full` was 0.6 for everything. For a dynamic pixel
   (`FLAG_DYNAMIC_LIT`) it is now `0.16 + 0.45 max(N.L, 0)` with L the sun its own shading used (`dynamic_sun`: the bank's
   g_vLightDir, the parameter strip's light, or the stand-in's fixed sun). 0.16 / 0.45 are host_dynamic_light's ambient
   and sun. Measured on the retail skin shader: shaded skin is about 0.24 of sunlit skin in the tone curve's input, and
   0.16 / 0.61 = 0.26.
3. **Subsurface Skin** (`host_skin_response`, `host_skin_lamps`; switch in `s3_frame.host_atmos.y`). Only for the three
   skin programs (bank word 7: `character_skin` 1897772462, `cacstamp_skin` 720833128, `cac_face` 175798905; the
   `skatepark` variants share the bank's default id). Pedestrians use `livingworld_stamp` and are left alone. Per light
   it adds, in linear light:
   - *carried*: a wrapped facing term with a different reach per colour (0.55 red, 0.30 green, 0.18 blue), less the
     facing the base shading already has. Under the sun the base is plain N.L and the wrapped curve is raised to
     `1 + reach`, so a surface facing the light gains nothing and the gain sits at and just past the terminator, red
     furthest. The lamps' light is already wrapped by 0.4, so only what reaches further than that counts (red only).
   - *through*: `pow(dot(v, -normalize(l + 0.4 n)), 4) x (1 - N.V)^3` in blood red: light behind the skin, seen at the
     silhouette.
   - Strengths 0.55 and 0.22 (the first try, 1 and 0.5, washed a sunlit arm out pink and outlined it in red).
   The sun's share is the retail day's sun (0.45) along `dynamic_sun`, shadowed by the static world-shadow map only (the
   light past the terminator is inside the skater's own shadow by definition, so the cascades would remove all of it).
   It is added before the sky tint, which then dims and colours it with the rest of the skater. The lamps' share is
   added after their light. The skin colour is the diffuse map squared (`albedo`), scaled by the frame exposure.
   Both are added in the tone curve's input: `tone_out(host_tone_in(colour) + extra)`, `host_tone_in` being the curve's
   inverse below white, so a bright arm rolls off instead of clipping.
   The shading normal is half way between the normal map's and the surface's (scattering blurs fine detail).

Cost: a few dot products per skin pixel, plus one pass over the lamp list (at most 64, range-culled) at night. No extra
passes or targets.

## Night: street lamps on the skater (second pass, 2026-11-24)

User after the first build: "the skater at night time still looks flat man, in good lighting its fine but at night it looks
off". Cause: lamp light reached a body through the world's formula, which is made for ground and walls (a 0.4 wrap on the
surface normal, no shadow, no highlight). After fix 2 above the lamps did light him, but every side a little: a flat cut-out.

`host_lamp_dynamic` (map.frag) is the lamp light of every dynamic pixel now (`FLAG_DYNAMIC_LIT`: skater, board, actors,
props); world pixels keep `host_lamp_light`.

- The shading normal is the normal map's where the pixel has one (`char_n`), wrap 0.15 (`host_dynamic_wrap`).
- The three lamps that light the skater most already had shadow tiles (his shadow on the ground, `fit_lamp_shadows`). He
  receives them too: an arm shades the chest, and other dynamic things take his shadow. Because the receiver is the caster,
  the look-up is moved 3 cm out along the geometric normal with a 4 cm depth bias and the shadow fades out where the surface
  turns edge-on to the lamp (`smoothstep(0.05, 0.3, N.L)`). Without that fade a shirt's back was striped (first try).
- Ground bounce: the lamp light an upward surface at the pixel would get, x 0.3, on faces that look down or sideways
  (`0.5 - 0.5 n.y`). Without it the side away from a lamp was black beside a brightly lit floor.
- A Blinn highlight per lamp (exponent 28) x 0.6 x gloss^2 (the specular map's red, 0.3 without one, none on props),
  added through the tone curve.
- Subsurface Skin's lamp share is measured against the 0.15 wrap and halved (beside a lamp the full amount outlined an
  arm in orange).

Checked with the user's night settings on a scratch copy, the default skater 4 m from a University plaza lamp, three camera
sides: a lit side, a dark side with a warm fill, a soft red rim on the arm, no stripes. In the middle of the plaza (the
nearest lamp 22 m away) there is less light to shape him, but the back and arms shade where they were even before.

One of about twenty hidden runs ended at frame 2 with `vkQueueSubmit2 failed (VkResult -4)` (device lost). The same run
repeated cleanly and the other runs of that build were clean; OBS and HandBrake were running. Not explained.

## Wiring

`Settings::skin` (modding/src/builtin_mods.cpp) -> `assets::HostGraphics::subsurface_skin` -> `publish()`
(assets/src/host_graphics.cpp) -> `render::HostLighting::skin_scatter` (0 / 1) -> `ShadowUniform::host_atmos[1]`
(renderer/src/vk_renderer.cpp) -> `s3_frame.host_atmos.y`. The mod is version 1.10.0. tests/rendering/mods_check.cpp
checks the default, the row and that the switch reaches the renderer.

## Checked (hidden runs, University plaza, the default skater)

| Setup | Result |
| --- | --- |
| Retail sky, switch off / on | off is the retail picture; on: warm soft shade on the arm, faint red edge, ear and nose tip a little red |
| Day HDRI + Dynamic Lighting, sky rotation 0 / 180 | the skater's lit side and his shadow turn together |
| Night HDRI (the user's settings: Dynamic Lighting, lamps Auto), old build / new | old: near-black silhouette; new: shirt, arm and face read under the lamps; with the switch on the skin is warmer |

## Not done

- No thickness map, so "through" is a silhouette term: a thick arm's edge glows a little as well as an ear.
- The skater's base light at night is still the retail sun scaled down by the sky tint (moonlight from the retail
  sun's direction), and where that sun is shadowed on him the lamp light is under-counted (the lamps multiply the
  program's result). Only the three nearest lamps shadow him; the rest light him unshadowed.
- (Fixed the same day: PIZ-compressed .exr skies were not read and showed the retail sky, research/modding/SKY_FILES.md.)
