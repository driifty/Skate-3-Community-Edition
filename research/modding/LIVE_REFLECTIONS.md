# Live Reflections (HOST mod, Graphics Overhaul)

Local drop-in build only, not retail behaviour. Retail reflections (glass, water, shiny props: every world program with a cube
fetch, and the diagnostic path's `environment_maps[m3.y]` lookup) read baked cube maps from the game data, captured in daylight at
some other spot. Under a custom night sky they show bright daytime buildings that are not there (user report, 2026-11-19).

## What it does

`HostLighting::live_reflections` (Lua `game.renderer.set_lighting{live_reflections = true}`; Graphics Overhaul 1.2.0 row "Live
Reflections", On by default) replaces every cube lookup with a 256 x 256 cube rendered around the camera (128 in the first version: too blurry, user test):

- `renderer/src/vk_renderer.cpp`
  - `create_reflect_cube`: a cube-compatible `render_format` (RGBA8) image, six layers, one face view each and a cube view, plus a
    256 x 256 D32 depth target; cleared to black, shader-readable. Map binding 15 (`write_map_shadow_descriptors`).
  - Each frame (the cull block after the scene's): the next face (`reflect_face`, 0..5 round robin: a full cube every 6 frames),
    its view-projection (`reflect_face_view_projection`: 90 degrees, reverse-Z, near 0.1, at the camera position), and the map's
    opaque clusters culled with that frustum (no anti-frustums: they are the scene camera's) into `reflect_indirect[frame]`.
  - `record_reflect_face`, before the scene pass: the face layer to colour attachment, the world opaque program
    (`reflect_pipeline`: `map_world` shaders, single-sampled, dynamic cull, clockwise front faces), the scene's push values with
    `camera_position.w = 1`, then back to shader-readable. Only the map's opaque world is drawn (no props, blended triangles,
    characters or ribbons).
  - `ShadowUniform::host_reflect.x` = 1 once all six faces were drawn since the setting came on.
- `renderer/shaders/map.frag`: `s3_world_cube_grad` / `s3_world_cube_lod` (the hook every generated world program's cube fetch
  goes through) and the diagnostic lookup read `host_reflect_map` while `s3_host_live_reflect` is set:
  `host_reflect.x != 0 && camera_position.w == 0`. The capture pass keeps the retail cubes, so the cube is never read while drawn.

## Conventions

- Cube faces: Vulkan cube sampling is left-handed against the renderer's right-handed views, so each face is drawn mirrored in x
  (projection `[0]` negated) with clockwise front faces. Faces +X, -X, +Z, -Z look along their axis with +Y up; +Y uses up -Z,
  -Y up +Z. Then texel (s, t) of face f holds the scene along the direction Vulkan's cube rules give for it.
- Direction: `reflect(to_camera, n)` (the reference lookup in main()) is the reflection R negated, so the retail cube coordinates
  `vec3(-r.x, -r.y, r.z)` are (R.x, R.y, -R.z): the world reflection with z negated (the game's left-handed cube convention). The
  world programs' cube coordinates are the same; the live cube is in world directions, so the hook negates z (`s3_host_reflect_dir`)
  and the diagnostic path samples `-reflected`. The first version negated x and y instead: every lookup pointed the opposite way,
  so glass showed a blurred copy of the wall behind it, sliding as the camera moved (user test).
- Values: the cube holds the scene pass's own output (display space, after the tone chain and exposure), as the retail cubes
  hold captured display images. The programs decode it with the material's fetch format as they did the retail texel.

## Cost and limits

One extra 256 x 256 face of the culled opaque world a frame (CPU: one more cluster cull; GPU: small, fragment-light). A face is up
to 5 frames old; nothing but the map's opaque geometry appears (no skater, peds, props or glass in the reflection). Not checked
in the game yet beyond building and the headless checks; the brightness of night reflections may need a scale.
