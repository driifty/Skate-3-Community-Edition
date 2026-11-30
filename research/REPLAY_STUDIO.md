# The Community Edition Replay Editor ("replay studio")

User, 2026-11-30: "this is now going to be the session for reworking the replay editor, firstly anything you implement you should be
able to do with a keyboard and mouse in replay editor, i want u to be able to keyframe properly, custom camera support like the mod for
skater xl has where you can add custom effects loaded from fx packs as a mod, implement anything you think would be good in a modern
replay editor". Branch `replay-editor-rework`, worktree `..\skate3-ce-replay-editor`. Everything here is HOST (Community Edition), not
TU3. Then (same day): "can we have a complete implementation of the normal skate 3 replay editor and then have this as the advanced
editor, can we make so theres like a recording project that packs the demo in and the project along with the cool shi and have a
button thats the render that uses the demo render shi".

## 1. What it is

- The normal editor is the game's own (research/REPLAY_EDITOR.md, REPLAY_EDITOR_SKATE_CREATE.md), as before: Back during play,
  Create > Replay Editor, a demo's clip. Its menu (X with Skate.Create, the editor menu otherwise) starts with a HOST row
  "Advanced Editor": `replay::studio::StudioScreen` opens over it on the same recording (`EditorHost::frame` -> `studio_frame`; the
  retail movie stays the FE screen, hidden: `EditorScreen::set_suppressed`), and the Advanced Editor's "Normal Editor" button goes back
  (the edit is kept while the editor is open). config.ini `replay_editor = advanced` (or `--advanced-replay-editor`) opens the
  Advanced Editor first; `normal` is the default.
- Everything works with the mouse and keyboard; a pad does the main things (sticks fly, triggers scrub, RB play, A key, B back,
  X camera kind, Y hide, D-pad keys / lens, Back leave). The help (H, ?, or the Help button) lists every control.
- The trim and the FX clips by hand (user, 2026-11-30: "need to be able to trim a clip, also you cant disable a effect once youve
  turned it on"). The trim's ends are green brackets on the ruler, always there (before, they showed only once I / O had set them):
  drag one (the playhead follows it to show that frame; a click puts the playhead there); the transport has Set In (I), Set Out (O)
  and Clear Trim (Shift+I / Shift+O clear one end). An FX clip's start / end go to the playhead with [ / ] (the FX tab's Start Here /
  End Here, its right-click menu); with no FX clip selected, [ / ] set the trim's in / out. FX clips switch off and on without being
  deleted (`FxClip::enabled`): M (the selected clips, else the ones at the playhead); the FX tab's "Effects at <time>" (each clip at
  the playhead with On / Off and X); its preset buttons, lit while that preset is on at the playhead (a click on a lit one switches it
  off, on one switched off here on again, else adds a clip); the clip's menu. An off clip is grey, "(off)", on its lane. The normal
  editor trims as the game does (LB held + the left / right stick moves the start / end head; no keyboard there).
- Round 5 (user, 2026-11-30: "good fishey (no limit on zoom basically) bottom limit 10", "pitch and roll", "trip clips with
  shifting timeline", "save replay files"; then "all those things i said were for the non advanced editor": the normal editor got
  them too, research/REPLAY_EDITOR.md "Community Edition: lens, roll / pitch, the trimmed timeline, saved replays"; the Advanced
  Editor keeps its versions):
  - Field of view 10 to 170 degrees (`kFovMin` / `kFovMax`; was 5 to 150): the slider, the wheel, the pad's D-pad. The Fisheye
    (the look's `fisheye`, also on the Camera tab as "Fisheye (Look)") is a lens now, not a barrel: the picture keeps the camera's
    vertical field, and a point theta off the middle lands between a plain lens's radius (tan theta, at 0) and a fisheye's (in
    proportion to theta, at 1), so the corners see further and lines bend. The frame is rendered rectilinear wider than that
    (`lens_render_fov`: enough for the frame's corners, the look's frame shape included) and the replay_fx pass bends it back
    (`ReplayFx::lens_tan` / `lens_half`). Past 82 degrees off the middle it is black, a fisheye's image circle: at 170 degrees and
    1 a round picture, at 90 a full-frame fisheye with dark corners. One rendered picture limits it: a strong fisheye blows its middle
    up 2.5 to 4 x (soft in the editor; Render Video's Supersampling 2x to 4x renders it sharp, since the pass runs at the supersampled
    size). A sharp extreme fisheye live needs several pictures per frame (a cube map): not done.
  - Pitch on every camera kind (the Camera tab's Pitch slider, -89 to 89): Free / Head their own pitch; Follow, Orbit, Tripod and
    Game a tilt off the skater / the game's aim (`CameraValue::yaw` / `pitch` for Orbit / Tripod / Game too; `key_from_pose` keeps the
    turn, an orbit drag keeps it). Roll -180 to 180 on the slider (Z / X unlimited).
  - Ripple (R, the transport's Ripple; on by default): with a trim, the timeline is the trimmed clip alone. The ruler, the top
    bar's clock and the inspector's times count from the in point; the view stays on the clip with room for its handles, and shifts
    there (eased) when the trim changes. A trim end dragged past the timeline's end scrolls the view on. Off: the whole recording
    with the cut parts darkened. While rippled the playhead stays on the clip. (Fixed on the way: `set_recording`, called every
    frame, reset the view, so the timeline's zoom (+ / - / wheel / Fit) never held.)
  - Saved replays: the normal editor's menu has Save Replay and Load Replay (HOST rows after Advanced Editor; TU3's own Save Replay
    needs a signed-in profile). Both use the projects (section 6): Save Replay writes `replay-<date>.s3replay` (the ride, the Advanced
    Editor's edit of this ride, the normal editor's take); Load Replay lists them (newest first, five a page) and opens one as Ctrl+O
    does. A project carries the normal editor's take (`take.txt`, `take_text`); opening one gives it back
    (`EditorScreen::load_take`: applied as the editor opens on the ride, its edit timeline as A from the instant replay; dropped
    when the lengths differ).
- Reference designs (web research, 2026-11-30): Skater XL's XL Graphics (Babbo: free camera keys with the mouse, FOV wheel, preset
  folders of camera + post-processing settings, fisheye), XLShredReplayEditor (orbit / tripod / free cameras, smoothed key paths),
  Replay Plus for EA skate. (lens / frame / colour looks, overlays, keyed focus / shake / light, preset import / export), EA skate.'s
  own editor (camera types blended with each other, keyed speed, exposure / temperature / saturation / fisheye / vignette effects).

## 2. The model (`replay/studio`, library `skate3_replay_studio_model`, no game code; `replay_studio_tests`)

- `keys.hpp`: a `Track<T>` of keys at any time of the recording (seconds from its first frame), each key with an id (kept across moves
  and undo) and its own ease into the next key: Smooth (Catmull-Rom tangents through the neighbours, flat at the ends, no overshoot of
  a peak), Linear, Ease In, Ease Out, Ease In Out, Hold (a jump at the next key).
- `camera_rig.hpp`: a camera key is one of six kinds: Free (eye + direction in the world), Orbit (an offset from the skater in world
  axes, looking at them), Follow (an offset in the skater's travel frame, turning with them; yaw / pitch on top), Tripod (a fixed eye
  turning to the skater), Game (the recorded game camera), Head (the skater's eyes; INFERRED head = hips + 0.72 m). Each key is first
  placed in the world at the playhead's time (so Orbit / Follow keys move with the skater), then the eye and the aim point of the keys
  around are blended (the same Smooth curve or the key's ease) and the camera aims from one to the other: keys of different kinds blend
  into each other. A key marked Cut starts a new shot (no blend into it). Per key: FOV (10..170), pitch, roll, lag (the skater's place averaged over the
  last N seconds), aim height, avoid walls. `key_from_pose` writes the camera on screen as a key of any kind (round-trip tested).
- Shake: its own track (amount, speed): a smooth wobble of angle and place, the same at the same time every run (renders match).
- Speed: a track of percentages (5..400); playback and the play length follow it (`advance`, `play_length`, sub-stepped so a ramp is
  followed).
- `fx.hpp`: a Look is every effect value of a frame (exposure, contrast, saturation, temperature, tint, vignette, grain, chromatic
  aberration, fisheye, frame shape, sharpen, scan lines, bloom, a LUT + strength, an overlay picture + opacity), keyed on its own track.
  FX clips (a preset over a time range, intensity, fade in / out, two lanes, on / off) are laid over the look track; a clip switched
  off stays on the timeline and adds nothing (the edit file's "enabled": false).
- `project.hpp`: the trim (in / out), the tracks, the clips; `evaluate` (one frame); `History` (undo / redo of whole copies); the edit
  file (JSON, "format": "skate3-replay-edit", version 1).

## 3. FX packs (installable mods)

- A pack is a folder with `info.json` (`"type": "replay_fx"`), its presets (look values, a LUT, an overlay) and cameras (a camera key's
  settings, a shake, a preset it brings). Format and an example: docs/MODDING.md "Replay FX packs", launcher/examples/example_replay_fx.
- The game reads every pack folder in its FX roots: `--replay-fx-dir` (repeatable; the playtest layout passes `gamedata\replay_fx`),
  else `replay_fx` beside the exe and `local\replay-fx`. A broken pack is skipped with its reason (FX tab "PACKS NOT LOADED", the log).
  Files must be inside the pack (no "..", no root), looked for under `mod/` first (the .sce layout).
- The launcher: `replay_fx` is a mod type (backend/replay_fx.py: the checks, `sync_replay_fx` into `gamedata\replay_fx` at every
  launch, exactly as cosmetics packs, a hand-placed pack left alone). launcher tests `test_replay_fx.py`.
- LUTs: `.cube` (3D, any size up to 128), or LUT pictures 1024 x 32 (the game's own layout), 256 x 16 (Unreal / Unity) or 512 x 512
  (8 x 8 grid of 64), resampled to the renderer's 32^3 (`pictures.hpp`, WIC). Overlays: PNG / JPEG with alpha, fitted to the frame.
- Built-in pack ("Community Edition"): presets Fisheye, VX Fisheye 4:3, Camcorder, Film, Black & White, Warm, Cool, Dream, Punchy,
  Widescreen 2.39, 4:3 Frame; cameras Fisheye Filmer, Long Lens Filmer, Orbit, Chase, Tripod, Head Cam, Game Camera.

## 4. Drawing

- The look is a pass of its own, `renderer/shaders/replay_fx.frag` (`FrameParams::replay_fx`, `DebugViewer::set_replay_fx`, one frame):
  the finished frame copied and drawn back after the post effects and TU3's lens pass, before the FE blur and the UI (so the editor's
  panels are untouched): barrel lens with colour fringes, sharpening, exposure, white balance, contrast, saturation, the LUT, vignette,
  scan lines, grain, the overlay, the frame shape. Skipped while the look is neutral. Bloom is the game's own (ReplayLook bloom).
- The UI: `ui.hpp` (rectangles, lines, diamonds and the front end's "Futura Std Medium" bitmap font as UI triangles in UI units, 720
  high, clipped), drawn by the screen in `frame()` and handed to the pause stack in `render()`, one batch, over the Apt screens.
- Mouse: `Win32Window::mouse()` (cursor, left / middle / right held, captured while held) and `DebugViewer::mouse_input()` (the pointer
  in UI units through the presented rectangle; the frame's wheel and right-drag, which the game's viewer no longer throws away).

## 5. Checks

- `replay_studio_tests` (ctest): eases, smooth curves through keys without overshoot, every camera kind written and placed back (same
  eye and direction), Follow turning with the skater, a track through orbit / free / orbit keys continuous (no jump over 5 cm per ms),
  cuts and holds, shake deterministic, packs (comments allowed; unknown look values, files outside the pack, other mod types refused),
  presets over a look, clips with fades, speed ramps (50 % = twice the play length), undo / redo, the edit file round trip, JSON.
- The camera path (P: while you fly a camera of your own / always / never): the track's eye positions every 1/30 s and its keys
  (with their times) drawn into the picture from the current camera.
- Test hook for hidden runs: `SKATE3_STUDIO_INPUT="F:command;..."` (key=, hold=, move=, click=, dclick=, rclick=, drag=, look=,
  wheel= at editor frames F) and `--replay-trace` (one `STUDIO` line per frame).

## 6. Projects and Render Video

- A project (`.s3replay`, `bundle.hpp`): "S3REPLAY 1", a JSON manifest (format "skate3-replay-project", name, created, map, the
  edit, the packs it carries) and files: `clip.s3demo` (the ride: the demo the editor shows, else this run's history over the
  recording's ticks via `History::save` with the recorded frames as its track) and `fx/<pack>/...` (each used pack's info.json and
  its presets' LUT / overlay files) and `take.txt` (the normal editor's take). Save (Ctrl+S, or the normal editor's Save Replay) writes it into the projects folder (`--replay-edits-dir`; the playtest:
  `gamedata\replay-edits`); Open (Ctrl+O) lists projects (and plain edit .json files), unpacks its files to
  `<projects>\.open\<name>\`, adds its packs after the installed ones, puts its clip in the editor (Load Demo's path: its recorded
  frames, same map only) and applies its edit when that clip is the recording.
- Render Video (Ctrl+R) uses the demo renderer: the ride as a demo (the live recording first goes into the demos folder as
  `<map> edit` clip), the Render Video settings (resolution, fps, quality, HUD, sound) over the editor (the Advanced Editor is covered
  meanwhile), then a headless copy re-runs the demo with `--render-edit <edit json>` (+ `--render-fx-dir` for a project's packs):
  `studio_play::EditRender` builds the skater's path from the demo's own track (the editor's path to the frame), sets each rendered
  frame's camera and look, and the clock (`accumulator`) runs at the edit's speed track inside the clip, so slow motion is rendered
  frames, with sound. Trim = the edit's in / out.
- An edit without camera or shake keys renders through the demo's own game camera (the editor shows the recorded game camera,
  the same one when the re-run matches the recording). Keyed cameras follow the recorded skater: a re-run that drifts from the
  recording ("DEMO differs from tick N" in the copy's log) shows its skater elsewhere. Seen in the hidden scripted test runs
  (research/demo/clip_ride.txt, both before and after the Graphics tab: "differs from tick 0"), not looked into here.
- Quick Export (Ctrl+E) stays: in the game itself, no sound, any recording (section 8). Render Video uses the Graphics tab (section 7).

## 7. Graphics tab (the Graphics Overhaul and Render Video's quality)

User, the same day: "allow toggle of graphics overhaul in this and have all the graphics overhaul settings even add stuff in that
realistically tanks frame rate but is fine for rendering if we want it to look better". The inspector's fifth tab, one setting for
the whole edit (not keyed), saved in the edit (`"graphics"` in the edit JSON, `studio/graphics.hpp`; defaults are not written).

- Overhaul: Game's (the game's own settings: Game Settings > Mods > Graphics Overhaul) / Off (the retail look, as the mod switched
  off) / On (this edit's settings; the first On starts from the game's). On shows every setting the mod has, in
  `assets::HostGraphics` units: Dynamic Lighting, Dynamic Shadows, Live Reflections, Ambient Occlusion, Sun Colour (kelvin, Default),
  the sky (the mod's skies folder `local/mod-data/graphics-overhaul/skies`, < > to pick; a sky dropped on the window lands there),
  Sky Lighting, Sky Rotation, Sky Brightness (Auto or EV), Street Lamps (Auto / On / Off), Lamp Brightness, Lamp Colour, Light
  Bloom, Fog (Off / Light / Medium / Heavy), Foliage Season, Subsurface Skin, Surface Detail, Neon Indicators, Scene Refinements;
  From the Game / Mod Defaults.
- Shown live: `EditorHost::studio_frame` holds the edit's settings over the game's (`studio_play::GraphicsOverride`:
  `host_graphics_for(edit, game's)`) while the Advanced Editor is open, and gives the game its own back on Normal Editor, Exit or
  the editor closing. Render Video's headless copy does the same each frame (`EditRender::graphics`, the first time
  `host_graphics_settle` so the first frame has the sky decoded). A project carries its sky (`sky/<file>` in the bundle, up to
  512 MB; Open points the edit at the unpacked copy).
- Render Video quality (only the video; the editor's picture stays the game's): Supersampling Off / 2x / 3x / 4x (the frame
  rendered at N x the video's width and height: `--render-supersample N` sets the fixed internal size, the sink averages N x N
  boxes down), Anti-aliasing (MSAA) Game's / Off / 2x / 4x / 8x (`--msaa`), Texture Filter 8x / 16x (`--anisotropy 16`:
  `VulkanRenderer::Options::max_anisotropy`, the map samplers), Motion Blur Off / 4 / 8 / 16 / 32 exposures with a Shutter angle
  (`--render-motion-blur E,DEG`: `blur_plan` renders ceil(E x 360 / shutter) images per video frame evenly over the frame, the
  offline clock steps 1 / (fps x renders), and the first E are averaged). `studio::FrameBlender` does both averages in linear light
  (sRGB decoded / encoded); `render_plan` lowers supersampling / MSAA until the frame fits (each side <= 16384, <= 64 M pixels,
  <= 134 M samples). Best Quality = 2x, 8x MSAA, 16x textures, 16 exposures at 180 degrees (32 renders of 4 x the pixels: about 128 x the work of a frame).
  The flags work on any demo render (`--render-supersample`, `--render-motion-blur`, `--anisotropy`).

## 8. Quick Export

- Quick Export (top bar, Ctrl+E): 24 / 30 / 60 frames a second, Normal / High quality, into `videos` beside the edits folder (the
  playtest: `gamedata\videos`, as Render Video; the dev viewer: `local\videos`). The editor steps its playhead one video frame at a
  time from the in point to the out point (`advance`: the speed track's slow motion becomes more frames, each a blend of the two
  recorded ticks around it) and `EditorHost::studio_export` writes each drawn frame's scene without the UI
  (`DebugViewer::set_offline_render(1 / fps, sink, without_ui)`: fixed frame time, textures waited for) through `replay::video::Writer`
  (Media Foundation / ffmpeg). Esc cancels (nothing is left). No sound: the recording has none.
- The retail editor's Render Video (a demo re-run by a headless copy, with sound) is still there with `replay_editor = classic`.

## 9. Open / not done yet

- The Graphics tab is one setting per edit (not keyed: no time-lapse of the sun or the sky yet); Quick Export has none of Render
  Video's quality options.
- Quick Export has no sound (Render Video has it). Saving a project packs the ride synchronously (a short pause).
- A project recorded on another map does not open there (go to that map first). The normal editor's Save Replay / Load Replay are
  HOST rows over the projects; TU3's own CanSaveMedia rows (Upload, its Save Replay, Take Photo) are still not ported.
- The fisheye is one rendered picture bent: soft in the middle when strong (Render Video's Supersampling sharpens it), nothing past
  82 degrees off the middle. The camera path overlay (P) is drawn as a plain lens.
- The head camera's head is hips + 0.72 m (INFERRED), not the rig's head joint. Focus / depth of field is not keyed yet (the park
  post-fx DOF planes are only partly decoded). Audio is not edited (the recording has none).
