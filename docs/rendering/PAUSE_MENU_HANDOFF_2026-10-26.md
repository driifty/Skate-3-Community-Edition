# Pause Menu Recovery Handoff (2026-10-26)

## User goal and constraints

Reconstruct the Skate 3 in-game pause/menu screen in the C++ renderer using evidence from the supplied game data. The target is the user's reference image of **Career > Main**. The existing output is visibly broken; continue from the current renderer implementation rather than treating it as complete. The user explicitly authorized using the game data and IDA/XEX analysis. Do not interact with RPCS3. Do not commit or push changes.

## Target visual from user's reference

The reference is a 2560x1440 screenshot (displayed resized in chat) with:

- Dark, defocused gameplay behind the menu, with a skater silhouette visible on the right.
- A compact, dark purple mission banner near the upper-left quadrant, including a purple progress motif, cyan text, and a score at the right.
- Breadcrumb `Career > Main` beneath the banner.
- Five purple category tabs/icons, with the star tab selected.
- Seven vertically stacked entries, each with a purple square pictogram:
  1. `Challenge Map` — selected cyan/bright purple; help text `Access challenges and locations`
  2. `Edit Skaters`
  3. `skate.Profile: Career`
  4. `Call Skater`
  5. `skate.Feed`
  6. `Free Play`
  7. `Party Play`
- Remaining text is muted blue-grey. Menu content occupies the left third of the screen.

The previous user screenshot of the implementation showed a bright, sharp gameplay scene with debug gizmos, malformed/overlapping top HUD text, horizontal cyan bar stacks instead of menu icons, and badly composed/positioned menu content.

## Game data discoveries

### APT / Flash UI

- Relevant extracted UI assets are under the renderer repo's ignored working directory: `work/retail-ui/authored` (sourced from `fedynamic.big` / `fedata.big`).
- `core_menu.apt` is 1280x720 and has 47 root frames. Key root labels include `intro` (frame 1), `animatein` (frame 5), and `outro` (frame 35).
- `core_menu.apt` is a shared hub movie, not a standalone pause-screen movie. `freeskate_options.apt` is a settings subpanel.
- Root imports include `image_renderer`, `button_item2`, `menu_part_text_hilite`, and `menu_picker`.
- The root has eight runtime-populated slots `mSubcat0..7`. Their `char164` row movie has `mIcon`, `mHelptext`, and `mText` children. Row labels, help, and icons are populated dynamically by the game runtime/ActionScript.
- `char160` is an icon selector with 402 frames and 40 named states (e.g. `map`, `skatewith`, `partyinvite`, `settings`, `freeskate`, `resumecareer`, `skatefeed`). The icon is a state within the timeline, not an independent static icon per row.
- The exact seven row labels and selected row's help copy are available from the user's target screenshot, but they are not statically baked as a single APT page.
- Localization files contain useful standard labels such as `Resume Career` and `Map`; they do not provide the whole dynamic list as one page definition.
- The APT timeline and its runtime state are important: don't render every frame/placement as if it were simultaneously visible. Root frame 34 was used in the current demo to avoid the outro.

### RX2 textures

- `work/rx2_textures.exe` enumerates RX2 texture names; `work/ui_dump.exe` and `work/ui_dump.cpp` are existing small utilities for extracting one texture to PNG.
- `core_menu_textures/86.Texture`, `88.Texture`, and `90.Texture` are 64x64 DXT textures (`format=20`, endian=1, untiled, 8192 bytes).
- Core-menu GEO shapes 87, 89, and 91 reference texture IDs 86, 88, 90. The inspected quad for shape 89 has a 64x64 size and texture matrix offset `(32,32)`.
- The current icon rendering is wrong despite these expected square texture assets. Extract/view those actual textures, then trace RX2 vertex UV interpretation, texture index binding, icon-selector frame resolution, APT parent transforms, and clipping before adjusting coordinates by eye.

### XEX / IDA

- `G:\Skate 3 recomp\default.xex` exists (about 6.6 MB); `data\webkit\EAWebkit.xex` also exists. `default.xex` begins with `XEX2` and is not a plaintext executable image.
- IDA Professional 9.5 is installed at `C:\Program Files\IDA Professional 9.5`. The inspected IDA install includes PPC processor support and an `xbe.dll` loader, but no obvious XEX loader was found in the enumerated loader files.
- A possible decryption/load route exists in `G:\Skate 3 recomp\skate 3 recomp\.local\cpp-bootstrap\tools\xex_dump.cpp`: it uses the REX runtime, loads `game:\default.xex`, and dumps the translated image. This was discovered but not built or run. Check that approach and its scope carefully; never run against or operate RPCS3.

## Renderer changes already present (uncommitted workspace state)

The renderer repository was already extremely dirty before this task, with many staged/unstaged/untracked files related to physics/rendering. Preserve all of that; do not reset, clean, or stage broadly. Menu work visible in the worktree includes:

- `assets/include/skate3/assets/apt_renderer.hpp`, `assets/src/apt_renderer.cpp`: APT menu-state model and dynamic substitutions for menu labels/help; selected/unselected row and tab frame resolution; per-row icon timeline-state selection; dark overlay rendering; shape/bitmap handling and hand-tuned menu offsets.
- `renderer/shaders/ui.frag`, `renderer/src/vk_renderer.cpp`: UI texture sentinel handling so untextured overlay geometry can draw; texture index validation accommodates `UINT_MAX`.
- `viewer/include/skate3/viewer/debug_viewer.hpp`, `viewer/src/debug_viewer.cpp`: `set_gizmos_visible()` to hide physics debug gizmos; fix malformed newline text in debug output.
- `viewer/examples/physics_debug_demo.cpp`: inject the seven target rows, selected row 0, D-pad navigation, Start overlay toggle, root timeline frame 34, and hide gizmos when overlay is open.
- `docs/rendering/PAUSE_MENU.md`: initial pause menu notes.

The example was built and smoke-run in previous work. It reported `presented=120` and `validation_messages=0`, but those only establish that the Vulkan render loop presented frames without validation warnings; they do **not** establish visual correctness.

## Current rendered state / known failures

Latest inspected artifact: `work/retail-ui/career-main-reference-match.png` (1280x720). The previous smoke command auto-closed the app. The current result is still not acceptable:

- Dark overlay and correct menu strings/help are visible, and debug axes/gizmos are hidden.
- The top category breadcrumb is approximately rendered, but the banner is wrong: duplicate `307,850` values and `Downloadable Content` appear, with overlapped/garbled top artwork/text instead of the target mission banner.
- Menu list text is roughly in the intended left region, but typography/brightness and spacing need visual comparison/refinement.
- Expected purple square pictogram icons still render as long cyan horizontal-bar stacks and tiny texture fragments. This is the highest-priority root-cause issue.
- Background is darkened but not blurred; the skater silhouette is absent/unclear compared with the target. This likely needs an existing scene blur/post-process path or a deliberately softened background implementation, not simply a stronger flat tint.
- Do not call the menu finished until a new screenshot visually verifies these issues are resolved.

## Suggested next steps

1. Open the existing generated screenshot and extract the real RX2 textures 86/88/90 to PNG for direct inspection. `work/ui_dump.cpp` currently filters for names containing `\\1.Texture` or `button_A.Texture`; adapt a temporary tool or add a narrow diagnostic to dump the three core texture IDs/names. Keep temporary outputs under `work/`.
2. Trace the broken icons with data: compare decoded RX2 UVs against GEO coordinates, confirm atlas/subtexture lookup, ensure the `char160` selected state maps to the expected frame and frame depth, then validate that nested `mIcon` transforms inherit the correct row and APT root transforms. Remove ad-hoc X/Y offsets only after the transform chain is understood.
3. Inspect APT placements/timeline around `mProgressionPanel`, `mDLC`, `mMode`, `mColumn`, and `mColumnAnim`; identify which target screenshot banner is represented by `ID_CROSSBAR_MSG_MILLION` (localized target copy was found) and why the board-sales/DLC panel is being shown. Fix frame/visibility/text binding at the source.
4. Re-open the viewer with the overlay and capture at a matching 16:9 size. Compare list top-left anchor, baseline spacing, alpha/blur, selected row treatment, category tabs, and mission panel against the supplied reference. Repeat until the screenshot—not just build output—matches.
5. Keep build products and extracted diagnostics inside this renderer repo's existing `build-viewer/` / ignored `work/` areas. Avoid RPCS3 windows/processes and avoid unrelated physics changes.

## Access / environment note

A session-scoped permission was granted during this session to read `G:\Skate 3 recomp\data` and the renderer project, and write within `G:\Skate 3 recomp\skate3-cpp-renderer`. The Codex chat's generated projectless directory is not the renderer repo; the actual repo path is `G:\Skate 3 recomp\skate3-cpp-renderer`.
