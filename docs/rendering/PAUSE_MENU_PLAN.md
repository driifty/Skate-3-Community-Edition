# Pause menu (crossbar) parity plan

Target: Career > Main as the first acceptance frame, built the way the retail game
builds it. Everything below cites the asset or executable evidence it comes from.

## What the evidence shows

| Topic | Evidence | Status |
|---|---|---|
| Menu logic | `core_menu.apt` exports the AS2 class `__Packages.core_menu` (init action at `0xbfb4`): `InitializeMenu`, `UpdateColumn`, `SetCategory`, `SetIndex`, `PositionColumn`, `UpdateHelperText`, `UpdateInput`, `SetState` | verified (disassembly in `work/asdump/core_menu.txt`) |
| Layout constants | `MAX_SUBCATS 8`, `MAX_CATS 11`, `COLUMN_Y 225`, `BASE_SPACING 44`, `SELECT_MARGIN 9`, `SUBMENU_LINESPACING 30`, `SUBMENU_SPACING 50` (`0xcdf1`) | verified |
| Row contents | Native `coremenu` object (`GetNumMenus`, `GetMenuIconName`, `GetOptionName`, `GetOptionIconName`, `IsItemEnabled`, `GetOptionHelperDescription`, `GetCurrentModeTitle`, `GetProgressionData`) backed by the crossbar tables in the executable | verified |
| Career tables (TU3 image) | Tabs SinglePlayer, Multiplayer, Create, Learn, Options. SinglePlayer = ChallengeMap, MyCareerTeam, SkateProfileOffline, SkateWith, SkateFeed, SoloFreeskate, PartyPlay (`##Party Play`, icon `freeskate`). Disc build lacks PartyPlay, so the reference is TU3 | verified |
| Screen lifecycle | `screenmanager.apt`: `OpenScreen` loads the movie, `OnLoaded` plays `intro`, core_menu frame 4 calls `IntroComplete`, native `SetScreenState(InitialiseMenu)` runs `InitializeMenu`, which plays `animatein` (frames 5 to 34, stop). `CloseScreen` plays `outro` (35 to 46), then `OutroComplete` and `DestroyScreen` | verified |
| Blend in/out | `animatein`/`outro` animate position and alpha per frame through placement colour transforms (for example cat tabs `0x19ffffff` up to `0xffffffff`). Row highlight and help text sit at alpha 0 when unselected and fade in on `selected` | verified |
| Background | `ScreenManager.ActivateDimmer(true/false)` plays `dimmer.apt` `intro`/`outro`: a full-screen 1280x720 quad with a 256x256 dark vignette texture, alpha ramping `0x07` to `0xe5` over 29 frames | verified (asset). Whether the pause crossbar calls it: inferred, to confirm in the executable |
| Blur | The executable names `FE Blur`, `FE HBlur`, `FE VBlur` and `blur_hBlurPS`/`blur_vBlurPS` shaders | candidate only. Not used until the call site and parameters are found |
| Icons | `char160` has 40 labelled states; each label places one 64x64 DXT5 shape | verified |
| Icon "bar stacks" bug | Untiled Xenos textures keep a 32-block row pitch (every payload is `align(bw,32)*bh*16` bytes). The decoder used the unpadded width | **fixed and verified** (map pin/grid and stars now decode) |

## Why the current output is wrong

`apt_renderer.cpp` draws every placement at once. It ignores colour transforms (alpha),
clip masks, per-instance playheads, `_visible`/`_x`/`text` set by the ActionScript, and
it uses hand-tuned offsets (`+158`, `ty = 26 + 31*row`, `+62`, the fixed root frame 34).

## Proposed implementation (needs approval: large edits)

1. **Retained APT runtime** (`assets/`): one instance tree per movie, sprites with their own
   playhead and play/stop state, SWF place/move/remove replay, concatenated colour
   transforms, clip-depth masks (stencil in the Vulkan UI pass), property overrides
   (`_x`, `_y`, `_xscale`, `_visible`, `_width`), and dynamic text fields with `autoSize`.
   Frame scripts limited to what these movies use (`Stop`, `gotoAndPlay`, `gotoAndStop`,
   ScreenManager callbacks).
2. **Native translations of the ActionScript** (Skate 2 rewrite style, each function citing
   its APT offset): `core_menu`, ScreenManager open/close/dimmer flow, and the parts of
   `menu_part_text_hilite` and `menu_picker` that core_menu calls.
3. **Menu data from the game**: a `CoreMenuSource` interface matching the native `coremenu`
   calls; first implementation reads the crossbar tables from the user's executable (C++
   port of the existing locator, cached as JSON) plus the localization table. Career is
   chosen from application state, not a hardcoded row list.
4. **Integration**: the demo's hardcoded rows, frame 34 and offsets are removed. Start runs
   the open flow, D-pad/A/B go through the extracted Apt key table, close plays the outro.
5. **Timing**: the movie advances on its own `milliseconds_per_frame` (core_menu 16 ms,
   dimmer 83 ms) unless the executable shows a different tick. This is still open.
6. **Verification**: captures at 1280x720 and 2560x1440 against the reference,
   frame-by-frame captures of `animatein`/`outro`, and unit tests for timeline replay,
   colour transforms and text layout.

## Open questions (executable research)

- Frame tick the APT runtime uses for loaded movies.
- Whether the pause crossbar calls `ActivateDimmer` and uses `FE Blur`, and with which parameters.
- `GetProgressionData` and `GetCurrentModeTitle` values for the reference career state (mission banner).
