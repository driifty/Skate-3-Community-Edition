# Skate 3 front end: how menus are built, and how the effects work

This is a working reference for reusing the pause-menu findings on other screens and
submenus. Every item is marked:
- **[V] verified**: read directly from game data or code
- **[I] inferred**: reasoned from evidence but not proven

Addresses are the **disc** `default.xex` image (`skate 3 recomp/.local/ida-research/retail-mapped.bin`,
base 0x82000000, file offset = address - base) unless marked TU3
(`skate 3 recomp/.local/tu3-reference/tu3-mapped.bin`).

---------------------------------------------------------------------------------------------

## 1. Where the files are

| What | Where |
|---|---|
| FE movies (APT/CONST/GEO/RX2) | `data/big/fedata.big`, `fedynamic.big` under `data/fe/source/...` [V]. Extracted copy: `skate3-cpp-renderer/work/retail-ui/authored/source/...` |
| `futuraglow` font | `data/big/miscboot.big` (`data/fe/fonts/futuraglow.*`) [V]. The other fonts are in `fedata.big` `data/fe/fonts/`. |
| Localization | `work/retail-ui/english-global.bin` + `english-histogram.bin` (EA localizer, keys hashed `h=h*33+c` from 0xffffffff) [V] |
| ScreenManager | `data/fe/source/helper/screenmanager.apt`, `screentransitionmanager.apt` [V] |
| Extract a BIG entry | `build-viewer\assets\Release\skate3_big_extract.exe <big> <entry> <out>` |
| Disassemble a movie's ActionScript | `python "G:\Skate 3 recomp\Skate 2 rust rewrite\tools\inspect_apt.py" movie.apt --scripts` (fails on `GetUrl`, opcode 131, in main.apt) |
| Dumps already made | `skate3-cpp-renderer/work/asdump/*.txt` (core_menu, screenmanager, dimmer, menu_part_text_hilite, menu_picker, menu_part_glow, fadebackground) |
| Disassemble/translate a shader | `build-viewer\renderer\Release\skate3_xenos_translate.exe "G:\Skate 3 recomp\data" <program> --disasm` (programs come from `shaders_final.big`) |
| IDA databases | disc `skate 3 recomp/.local/ida-research/retail-analysis.i64` (Hex-Rays works headless: `idat -A -S script.py`), TU3 `tu3-reference/*.i64` |

## 2. How a screen is built

### 2.1 Screen registry and lifecycle [V]
- A native screen table maps a template name to a movie, as 16-byte records {name, path, 0, -1}. For example `CrossBar -> main/core_menu.swf` (TU3 0x8302F5F8). Others in the same table: ChallengeMap, PartyPlay, SkateProfile, SkateReel*, Replay*...
- Native code calls ActionScript through a string table of `_global.*` callbacks (disc 0x82FD0868; index 6 OpenScreen, 8 CloseScreen, 10 SetScreenState, 11 UpdateInput, 12 ShowScreen, 13 ActivateDimmer...). The calls go through `sub_825BB5A0(index, ...)` and `sub_82622C18(this, index, ...)`.
- Lifecycle (`screenmanager.apt`):
  1. `OpenScreen(template)` runs `loadClip`.
  2. The movie's frame-0 script runs `screen = new <class>(this)`.
  3. The class calls `RegisterScreen`, then `ScreenManager.OnLoaded`, which calls `Game.OnScreenLoaded(id)` and `gotoAndPlay("intro")`.
  4. The intro's last frame runs `Stop` and calls `ScreenManager.IntroComplete(id)`, which calls `Game.OnScreenIntroComplete`. Native code then sends `SetScreenState(id, state)`.
  5. On close, `CloseScreen(id)` runs `gotoAndPlay("outro")`. The outro's last frame calls `OutroComplete`, which calls `Game.OnScreenOutroComplete`, then `DestroyScreen`.
- Most screens follow `intro` / `animatein` / `outro` labels on the root timeline. Check each movie's labels with the dump.

### 2.2 Screen logic lives in ActionScript classes [V]
- A movie exports `__Packages.<name>`; its init action defines the class. Example: `core_menu.apt` at 0xbfb4 defines InitializeMenu, UpdateColumn, SetCategory, SetIndex, PositionColumn and UpdateHelperText.
- Reusable controls bind classes with `Object.registerClass("<export>", class)`:
  - `HighlightText` (menu_part_text_hilite, row labels: SetTitle/SetState, colours on 0x70BBFF, off 0x385570, disabled 0x555555, highlight 0xD0B87D)
  - `glow` (menu_part_glow.setLength)
  - `Menu_Picker_Component` (menu_picker: sub-option lists)
  - `Button Item`, `Image_Renderer_Component`
- The C++ approach: run timelines and frame scripts in `AptPlayer`, and port each class natively, citing its APT offset. See `assets/src/crossbar_menu.cpp` for the pattern.

### 2.3 Menu contents come from executable tables [V]
- Crossbar items are 20-byte records {name, label id, icon state, sub_option_kind, help id}, found via the "ReplayEditor" record. Categories are 12-byte {name, label, icon} records next to them.
- Per-mode tab/row lists come from mode vtables: a tab accessor, a row accessor with 8 or 9 slots, a tab count and a title. C++ port: `CrossbarTables::extract`; Rust original: `skate 3 recomp/crates/skate-data/src/menu_tables.rs`.
- TU3 adds `PartyPlay` (literal label "##Party Play (Need Loc TODO)", icon `freeskate`) to Career > SinglePlayer.
- Labels starting with `##` are untranslated literals, and `#` alone means blank [I]. A string set on a text field with a leading `#` is drawn without the `#`: core_menu sets "#" + number and the retail screen shows only the number [I, matches the reference].
- Enable/visible rules decoded in `skate 3 recomp/crates/skate-core/src/menus.rs` (install_retail_rules): Project10 is hidden until unlocked, and SkateReel/SkateWith are disabled in parks [V there].
- Settings screens (rows, 16-slot screen lists, titles) and the Apt key table (56 keys, e.g. AptStart 0x12d) are in the same extractor [V in Rust].

### 2.4 Text and fonts
- bmpFonts bind by `Family:` ("Futura Std Medium" = futuraheavy, "Futura Shadow", "Futura Overprint", "Futura Glow") [V]. "FuturaOuterGlow" has no file and falls back to Futura Std Medium [I].
- Glyph metrics are 96-dpi pixels at `Size` points, so em = Size×96/72 [I]. Bold fonts (Weight 700) need +1 px advance to match the capture [I].
- Text fields use Flash semantics: a 2 px gutter, `autoSize="left"` growing `_width`, and alignment 0/1/2 = left/right/centre [I].

### 2.5 Textures [V]
- RX2 UI textures are Xenos DXT5 (format 20), endian 8in16. Row pitch is in fetch-constant dword 0 bits 22..30, in 32-texel units. Untiled 64x64 icons are padded to 128 texels; ignoring this gives striped icons.
- Each icon "state" is a labelled frame of a selector sprite (core_menu `char160`: 40 labels such as map, profile, skatewith...).

## 3. Effects

### 3.1 Colour transforms and alpha [V]
- Placement colour transforms are ARGB words (alpha in the top byte), concatenated down the tree. Fades and slides are authored as per-frame placement changes on the timelines. No colour bias or clip masks appear in the menu movies checked so far.

### 3.2 Dimmer [V asset / I usage]
- `data/fe/source/screens/main/dimmer.apt` (83 ms/frame) is a full-screen 1280x720 quad with a 256x256 brown vignette texture (rgb ≈ 21,13,5). Its alpha ramps 0x07 to 0xe5 over 29 frames on `intro`, and back down on `outro`. It is driven by `ScreenManager.ActivateDimmer(bool)` (screenmanager.apt 0x4e9).
- [I] The pause crossbar doesn't appear to use it: the reference background is neutral dark, not brown. The FE blur tint (3.3) accounts for the darkness. Other screens and popups may use it.

### 3.3 FE background blur (pause menu) [V unless marked]
- **Controller update** `sub_825C08B0` (called from the FE manager update `sub_825C05A0`, this = FE manager). Per update:
  - while `this+0x1C5` (blur requested) is set: radius X/Y (`+0x1C8/+0x1CC`) += 0.8, up to 8.0; tint R/G/B (`+0x1D0/+0x1D4/+0x1D8`, 0..255) -= 15, down to floors **90/85/81**. If the global flag at `*(0x83027DA0)+0x7FFC` is set, every floor is **30** instead.
  - when it is cleared: radius -= 0.8 down to 0, and tint += 15 up to 255. When both reach rest, the render manager's blur-enable byte is cleared.
  - results are written to the render manager (`dword_83027DC4`): radius at `+0xDE0/+0xDE4`, tint at `+0xDF0` as (R/255, G/255, B/255, 0), enable byte at `+0xDDC`.
- **Request** `sub_825C6C28(feManager, bool on, bool reset)`: sets `+0x1C5`. With `on` and `reset` it snaps to tint 255 and radius 0.
  - Call sites: 0x825FB7FC (on), 0x8261BC6C (off), 0x825B60A4 (on, reset), 0x8263662C (off).
  - [I] Which FE states these belong to (pause hub enter/leave) is not pinned down yet.
- **Render** `sub_827D15D0` → `sub_827D3740(renderMgr, f1=radiusX, f2=radiusY, ..., r6=&tint)`:
  - skipped when both radii are < 0.01.
  - creates the effect with `fnv1("blur")` = 0x4F06857E through the effect factory `sub_82C7BB38`.
  - sets `i_BlurRadius` = (rx, ry, 0, 0) and `i_TintColour` = tint, then draws the `hBlur` and `vBlur` techniques.
- **Shaders** `blur_hBlurPS` / `blur_vBlurPS` (`shaders_final.big`): 11 taps at UV offsets k × 0.0003125 × radius (k = -5..5). That is 1/3200 of the screen per radius unit, so 16 px at 1280 wide for radius 8 and k = 5.
  - weights: centre 0.200565, then ±1 0.176998, ±2 0.121649, ±3 0.0651141, ±4 0.0271436, ±5 0.00881223 (they sum to 1).
  - each pass ends with `mul oC0, sum, i_TintColour`.
  - [I] Both passes get the same tint, so the darkening is tint²: (90,85,81)/255 squared is about ×0.125. This matches the reference's dark level.
- Update rate [I]: once per FE manager update, assumed to be the game's 30 Hz frame. The ramp takes about 10 updates.

### 3.4 Shader parameters are looked up by FNV-1 name hash [V]
- Material and technique names and shader constants are hashed with **FNV-1 32** (offset basis 0x811C9DC5, prime 0x01000193, multiply then xor). Examples: "postfx" 0x3D70D4ED, "uber" 0x49D79E31, "hBlur" 0x10C0CB58, "default" 0x2EA8FB98, "blur" 0x4F06857E.
- To find the code that sets a constant: hash its CTAB name (shown by `skate3_xenos_translate --disasm`), then scan `.text` for `lis rX,hi` + `ori rX,lo`. Hits found this way:

  | Constant | Set at |
  |---|---|
  | `i_BlurRadius` | 0x827D3A38 |
  | `i_TintColour` | 0x827D3A60 |
  | `f_FinalMult` | 0x827C9490 |
  | `f_bTint` | 0x827C9244 |
  | `f_dof_texture` | 0x827C941C |
  | `f_jitter_blur_Params` | 0x82761098, 0x827C9634 |
  | `f_Hom_Params` | 0x827C9678 |
- Post-process effects (postfx uber, bloom_dof, blur, ...) are effect types built by the factory `sub_82C7BB38` (switch on the type hash). Their technique setters upload constants from instance fields (for example uber: `sub_82CB6848`).
- The **uber** postfx (`postfx_uberPS`) has a DOF texture, `f_FinalMult`, `f_bTint` with a 3D colour-cube tint texture, an overlay, HOM vignette parameters and `f_ScanlineOffset`. Colour cubes are in `data/colourcubes/*.rgb`.

### 3.6 How a submenu opens: Career > Challenge Map (implemented 2026-10-26)
Addresses are disc unless marked.
- **Row select** [V]: crossbar input handler `sub_825FFDE0` (FE input codes: 2 A/select, 3 B, 12/13 up/down, 14/15 left/right) calls `sub_826004A8` on A. That switches on the item's index in the item table (ReplayEditor 0, ChallengeMap 1, OnlineChallengeMap 2, ...). ChallengeMap sets FE data `+80 = 0x9076EB0573D8260D` and calls `sub_825FF7B0(state 17, push=1)`, which pushes FE state 17 (`sub_82CDFFB8`) over the crossbar. Rows with a sub-option kind go through `sub_82602928` instead.
- **Leaving the crossbar** [V]: crossbar OnLeave `sub_825FF880` plays a cue and calls `vt+60` (CloseScreen, the core_menu outro). The pause blur is owned above both states (its request sites are other states), so it stays up [I].
- **FrontEndState_ChallengeMap** vtable 0x8230040C [V]: OnEnter `sub_82628B28` allocates the 59448-byte MapListingManager (`sub_82CE0A98`, which runs a Lua "MapListing" state + BinaryScriptExecuter) and a `cIconGroup` for map icons. It calls `vt+56(68)` = OpenScreen(template 68 = ChallengeMap; CrossBar is 67, the same table order) and sets render manager `+0x110` (the map component flag). OnExit `sub_82629AF0`: SetScreenState 70, CloseScreen, frees both.
- **Intro complete** `vt[27] sub_82629870` [I: role]: SetScreenState 10, 90, 21, 33, 41.
- **Input** `sub_82629CD8` [V]: 3 B = hide the legend (130) or back (`sub_8262A4B8`: pop a pushed listing, else pop the FE state); 4 Y = legend (120); 5 X = online difficulty (24); 7/19/27 and 10/18/26 = next/previous super tab (`sub_8262A680`); each plays a native cue (`sub_825C7300(hash)`). [I] which pad buttons 7/10/18/19/26/27 are.
- **Movie** `map/challengemap.swf` [V]: imports image_renderer, button_menu (button_item2), scrollbar, menu_picker, pick_teammate, challenge_info, tabs, panel. `screen = new challengemap(this)` → RegisterScreen → `ScreenManager.OnLoaded(mScreen, this)` → intro (frames 1..27, 16 ms) → `IntroComplete`. Outro 29..41.
- **SetState codes** [V]: 10 RefreshStuffMenu, 20 ShowCIC, 21 ShowStuffMenu, 22 TeammateSelect, 23 ActivitySelector, 24 UpdateCICDifficulty, 33 LoadDefaultMapTexture, 34 RefreshMapTexture, 40/41 Show/HideStuffTitle, 50/51 leaderboard, 52 HideInfoComponent, 55 ShowHelperText, 80 UpdateStuffTitle, 90 UpdateDistrictTitle, 100 UpdateCurrentSuperTab, 110 UpdateCursor, 120/130 legend, 140 RefreshButtonHelp. Names: kChallengeMap_* table 0x82FCA1C0.
- **`_global.FEChallengeMap`** natives (bindings `sub_8262D9C0`) [V]: GetStuffMenuItems `sub_8262E040` = [count, selected, text[], isHeader[], icon[], secondIcon[]] (empty listing: one `false` per column); GetDefaultMapTexture = "map1024"; GetMapTexture = [state+236 or "map_missing", +240, +241]; IsUsingDefaultMap = state+236 is null; GetMapDistrictText = the literal "#GetMapDistrictText"; GetSuperCategories = localized names; GetCurrentSuperCategoryIndex = manager+408; cursor = state+256/+260 (truncated to int). Listing text is localized by `sub_8262DE10` (h*33 hash, "%s (%d)").
- **Map image** [V]: `fe\source\images\map\map1024` is `data/fe/source/images/map/map1024.rx2` in **fedynamic.big** (1024x1024 DXT5).
- **Not recovered** [incomplete]: listing contents (tabs, challenge rows, map icons, cursor) come from the MapListing Lua script over the attrib database and the career save.

### 3.7 Native render components [V unless marked]
- A clip tagged with `_type` (by a construct clip event, e.g. `_type = "ImageRenderComponent"`) is drawn by the FE render manager, not by its placeholder FillQuad. The type names (CustomButton, MiniMapComponent, PictureComponent, ImageRenderComponent, MapRenderComponent, SwatchRenderComponent, CustomTimeline, ...; strings at 0x822078E8) are hashed with h*33+c at 0x825BB850 into globals 0x8300B2B4..0x8300B408, and dispatched at 0x825BC364.
- ImageRenderComponent `sub_825C9888`: parses the trailing digits of the clip name as the image index (< 40). image_renderer.apt renames its render clip to `Game.ImageRenderer_ReserveNextFreeIndex()` and calls `Game.ImageRenderer_Load(name, index)` (name first).
- CustomButton (`sub_825C6E28`): draws `button_%s.Texture` from `buttons.rx2`. [I] %s is the Button Item's `mButtonImage` ("A", "B_hud"...), and the 64x64 glyph is drawn at texel size from the clip origin.
- MapRenderComponent `0x825C9E78`: writes its screen rect to the ChallengeMap state (+0x110..+0x11C) and draws the `cIconGroup` icons (`sub_8266FB78`) in it. It does not draw the map image (image_renderer does).

### 3.8 ActionScript runtime (renderer)
- `assets/src/apt_script.cpp` runs the movies' AS2 bytecode as authored: init actions (class definitions, `Object.registerClass`), frame scripts, clip events and class methods, with prototypes, super, registers, closures, Array/Math/MovieClip/TextFormat builtins and attachMovie (with init objects). Natives (`ScreenManager`, `Game`, `Audio`, `FEChallengeMap`, Apt key codes) come from the host's `global()` / `invoke()`. New submenus need a host for their native objects, not ports of their controls.
- Opcode notes [V from the movies]: `PushString<Op>` pushes its operand and runs Op, so `PushStringSetVar 'X'` assigns the *value* "X" to the name already on the stack. 62 is Return (0 is End). DefineFunction2 flags: bit0 preload this, 2 arguments, 4 super, 6 _root, 7 _parent, 8 _global (registers from 1); the high 16 bits are the register count.
- The Apt key table (TU3 0x83027BF0, 20-byte {action, name, key, released, kind}) gives the key codes the movies compare (`AptUp` 0xE, `AptStart` 0x12D...).

### 3.6a Challenge Map research notes
- [V] Screen table (TU3 0x8302F608): `ChallengeMap -> map/challengemap.swf`. Files: `data/fe/source/screens/map/challengemap.{apt,const,geo,rx2}` in fedata/fedynamic.big, extracted to `skate3-cpp-renderer/work/retail-ui/authored/source/screens/map/`. AS dump: `work/asdump/challengemap.txt`.
- [V] Imports: image_renderer, button_menu (-> button_item2), scrollbar, menu_picker (-> menu_part_text_hilite), pick_teammate, challenge_info, tabs, panel (all `source/controls/`, extracted). Class `__Packages.challengemap` (init action 0x99f8); root labels `intro` (frame 1) and `outro` (frame 29), 16 ms/frame.
- [V] Root clips: mDefaultMapImage, mMapImage (image_renderer; map RX2 loaded from `fe\source\images\map\<name>` via `FEChallengeMap.GetDefaultMapTexture/GetMapTexture`), mcMapPanel, mCursor, mcStuffPanel (menu_picker list + scrollbar + button help), mPick_teammate, mcChallengeInfo, mSkatepark, mSuperTabs (tabs, width 816), mLegend (panel 342x150).
- [V] SetState codes (challengemap.apt 0xa6a6) match the native enum strings at disc 0x821F50EC.. (table 0x82FCA1C0): 10 RefreshStuffMenu, 20 ShowCIC, 21 ShowStuffMenu, 22 ShowTeammateSelect, 23 ShowActivitySelector, 24 UpdateCICDifficulty, 33 LoadDefaultMapTexture, 34 RefreshMapTexture, 40/41 Show/HideStuffTitle, 50/51 Show/UpdateLeaderboard, 52 HideInfoComponent, 55 ShowHelperText, 80 UpdateStuffTitle, 90 UpdateDistrictTitle, 100 UpdateCurrentSuperTab, 110 UpdateCursor, 120/130 Show/HideLegend, 140 RefreshButtonHelp [I: pairing by order].
- [V] Constants: 11 list rows, scrollbar 439 (345 with info shown), leaderboard colours 0x385570 / 0xC1B498.
- [V] Native side (disc): `FEChallengeMap` registered at 0x8258A308; method name refs GetStuffMenuItems 0x8262D9FC, GetDefaultMapTexture 0x8262DAAC, GetMapTexture 0x8262DAD0, GetSuperCategories 0x8262DCC4 (the AS binding table `sub_8262D9C0`); `FrontEndState_ChallengeMap::MapListingManager` 0x82628B8C. Decompiled: see 3.6.

### 3.5 Other leads (not traced yet)
- The crossbar FE state's vtable is at 0x822FE948 (OnEnter `sub_825FF570` enables the "CrossBar" state context; OnLeave `sub_825FF880`).
- `Sk8::ThePauseMan` singleton `dword_83073544` (vtable 0x823071A0).
- The camera/NIS DOF parameters (FOCAL_DISTANCE, BLUR_INTENSITY, FADE_TO_COLOR) are parsed in `sub_82C65630`.
