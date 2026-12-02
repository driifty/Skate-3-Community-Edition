# Shared project memory

Stable facts and user preferences; current execution state lives in `HANDOFF.md`.
Last reviewed: 2026-11-29. Trimmed 2026-11-29: dated and feature-by-feature write-ups are one-line footnotes at the end (title, date,
commit + line range, doc); read the old text with `git show 8c13399c:PROJECT_MEMORY.md | sed -n '<from>,<to>p'`.

## Target and approach

- **Hard requirement (user, 2026-11-03): everything must be designed so the whole
  game can be built from a user-supplied Skate 3 ISO or `default.xex` (plus the TU3
  update).** No feature may rely on files that cannot be regenerated from those.
  Rule, checklist and status: `AGENTS.md` "BUILD FROM THE USER'S OWN GAME",
  `tools/installer_manifest.json`, `research/RETAIL_BUILD_PIPELINE_AUDIT.md`.
- Native **C++**, retail **Skate 3 Xbox 360 TU3, Easy**. Physics/feel comes first.
  The long-term goal is 1:1 behavior; it has not been hardware verified.
- Use existing implementations and original Xbox evidence before approximating.
  IDA is installed and licensed at `C:\Program Files\IDA Professional 9.5`.
  Headless analysis is available. ReXGlue's VMX128 decoder is an independent
  cross-check: IDA has displayed extended-register and operand-order errors.
- The user wants one shared handoff usable by both Codex and Claude, maintained
  as work progresses. It must include failures and uncertainties, not just wins.
- **Mission-audit priority (user, 2026-11-05):** mission objective HUDs, ending/result
  screens, rewards/progression, game modes, and timers/game-time behavior are the
  highest-priority audit areas. Record mission-by-mission/family evidence and gaps
  in `research/MISSION_SYSTEM_AUDIT.md`; do not present static handler discovery as
  a passed runtime test. Keep the single current checkpoint in `HANDOFF.md`.
- **Mission-audit depth (user, 2026-11-06):** make the audit practical for starting
  mission implementation and bug testing. Cover mission families and key flows
  broadly, label evidence and unknowns, and avoid spending another day tracing
  byte-level internals when the recovered behavior is already sufficient to guide
  a focused implementation. This is not a byte-for-byte remake requirement.

- **Playtest zips are the user's job (2026-11-08):** "dont rebuild the zip idrc ill
  do that ... ill always rebuild the zip". "Put it in the playtest" means refresh
  `build-dist\Skate3Native-playtest` in place (exe, data, BUILD_ID, README "NEW in"
  line, HANDOFF entry). Never run `tools/make_playtest_zip.py` or write a zip unless
  the user asks for one in that request.
- **The Community Edition testing folder (2026-11-23):** user: "merge the launcher into the code too as they are pretty
  linked tbf and make a workflow that puts a testing folder together for this". The launcher lives in `launcher/` (from
  github.com/l-S4M-l/skate-3-community-launcher); `MAKE_TEST_FOLDER.cmd` (tools/make_test_folder.py) builds the playtest
  game and the launcher into `.TESTING BUILDS\Skate 3 Community Edition` with the build stamp `sce-build.json` the launcher
  verifies. Refresh it in place after changes (the user's config.ini and launcher state are kept); docs/TEST_FOLDER.md.
  Hidden test runs from it pass a scratch `--profile-dir` (the folder's own save is the user's).

- **CE test builds (2026-11-19):** start each new piece of work on a separate local branch and merge into
  `main` after the user confirms. Build into `.TESTING_BUILDS\builds\<name>` and give each workflow a
  descriptive `.TESTING_BUILDS\<name>.bat` launcher, such as `60hzcont.bat`. All launchers read the same
  `.TESTING_BUILDS\config.ini`, then apply specific command-line overrides for that launch. Keep interactive
  audio on and use silent `--hidden` runs for automation. Test sessions use their own profile and mod-data
  copies and the prepared ISO/TU3 data. The testing folder is ignored by Git. The project's standard
  `build-main`, `build-vulkan-debug` and `build-dist` paths are reserved for the main build, tooling and
  playtest. Separate worktrees, when needed, live beside the checkout.

## Reference locations on Manni's machine

Workspace parent: `M:\Skate 3 Modding and saves\Native build`.

| Folder | Role |
| --- | --- |
| `skate 3 cpp` | Active C++ repository, origin `https://github.com/l-S4M-l/skate3-cpp.git` |
| `skate 3 recomp` | Skate 3 Rust reference; read only |
| `skate 2 rust rewrite` | Skate 2 Rust port, workspace version 0.2.8 when inspected; read only |
| `skate 1 codebase` | Partial reconstructed Skate 1 source; structure/symbol clues; Skate 1's real shader source in `Skate 1 Shaders\Source\xbox2` (charactercloth.psh, hairnormalspec.psh: research/CREATE_A_SKATER.md) |
| `Skate3Recomp-Windows` | Existing ReXGlue Skate 3 build/reference |
| `skate 3 data`, `recomp build` | Existing extracted/converted private data and playable package (superseded by `skate 3 files`, research/DEV_SETUP.md) |

The actual Skate 2 tree was copied into its named folder during the 2026-10-25
review; an earlier observation of a stale C++ copy no longer applies.

## Developer setup: game files and no private inputs (2026-11-17, research/DEV_SETUP.md)

User rule: a GitHub clone plus your own game files must be everything a developer needs; nobody shares files outside
GitHub. Your files go in the ignored `skate 3 files\` (ISO / extracted disc, Title Update, DLC); `SETUP.cmd` hashes them
(`tools/setup/known_files.json`), extracts them unchanged into `skate 3 files\prepared`, fetches the pinned ReXGlue
disassembler source into `.deps\`, and builds / tests the `game` preset (`build\game`). The game and the build map
`default.xex` + TU3 with the in-repo XEX2 reader (`xex/`, research/XEX_READER.md): no ReXGlue SDK, no `rexruntime.dll`. The build makes the TU3
transcriptions and native world / shadow shaders into `build\<preset>\generated` (no more stale `src/generated`); the game
builds its stock tree and skater / board / camera profiles at startup into `local\cache\retail` (deck viewer PROFILE
`retail`); your own files (saves, profile, career progress, icon, online key) live in `local\`. Worktrees: set the env var
`SKATE3_FILES` to one prepared `skate 3 files` instead of junctions. Never add a read of `private/`, a sibling folder or an
absolute path (ctest `no_new_private_reads`). Both disc editions (media IDs 1488D4E4 and 5C087C2C) give the same TU3 image.

## Save files (2026-11-01)

- The port's profile is a real Skate 3 `SKATER.P` (`assets/profile_save.hpp`), the same payload on Xbox (MC02-wrapped,
  inside a console-signed STFS `ALIAS_SKATER` package) and PS3 (bare). Overview, code map and how to add a system:
  `research/SAVE_FORMAT.md`. Every component has a lossless typed codec and a documented `on_*` hook (`save_hooks.hpp`).
- The game's loader matches the top-level groups in registry order, lock step: never drop or reorder a group.
- Sample saves (read only, the user's): `M:\Skate 3 Modding and saves\logos\THE NEW WEBSITE\saves` (PS3 profiles),
  `...\xbox modding` (Xbox packages, `SPARK_SKATER`), `...\ps3 modding` (PS3 savedata incl. REPLY / CFOTO); ctest
  `memcard_save_tests` runs over them. Test with copies only.

## Skate 2 reference: what to remember

See `research/SKATE2_REFERENCE.md` for the inspected source map and limitations.

- Its source identifies the **17 January 2009 Skate 2 Xbox debug build**
  `sk82_na_m.xex` as its main reference. These addresses are not Skate 3 TU3 VAs.
- Particularly useful next: six-joint board construction, truck transforms and
  drives, attached-part mass, Horus contact/joint/drive ordering, and input history
  flowing through animation into queued forces. Search these before starting a
  fresh Skate 3 implementation, then verify against the Skate 3 image/data.
- `docs/evidence/drive-normalization-source.md` describes a pre-Build drive-frame
  normalization stage. This is a concrete investigation lead, **not an explanation
  yet** for our default-policy drive-builder scaling mismatch.
- Read integration caveats in each module: several inspected functions still
  explicitly say they await scheduling/admission or are unregistered drafts.
  Source presence and focused tests do not prove a path is used by the live game.
- Its README calls it work in progress. Playable online uses **replacement
  replay-frame netcode**, not the original deterministic input lockstep. Do not
  store the user's near-100% estimate as a measured result or assume original
  networking parity. No runtime/online validation was performed during review.
- The checkout carries an MIT license. Preserve applicable attribution/notices
  if source is reused; that license does not turn external game assets into
  redistributable project files.

## Standing cautions (digest of the 2026-10 physics / rendering notes; full text in the footnotes)

- Physics edits are allowed in this repo (the user lifted "Drifty owns physics" on 2026-10-27).
- The native body / contact / feature / world-query kernels, joint / drive passes and row builders exist: do not rewrite them from scratch.
- Never hide a mismatch with an invented fix: no guessed physics changes to fix render poses, no axis flip or height constant for the ollie
  COM (compose RIG_TPOSE first), no invented normalization or anchor offsets for the initial joint separation. Native arithmetic stays
  native (fused ops); Rust's split subtraction is an explicit differential policy, not something to force a match with.
- IDA symbol types drift: trust code offsets over symbol layouts (AudioPresentation::SkaterData is 544 bytes in TU3, the type says 512).
- TU3 candidate provenance is unresolved (base media ID `1488D4E4` vs update reference `5C087C2C`, plus the post-loader signature warning):
  matching reconstructed outputs are candidate evidence, not Xbox verification.

## Supplied Skate 3 annotation databases (27 October 2026)

On frdri's machine, `G:\Skate 3 recomp\s3 partial debug symbols` contains two
IDA databases and their input XEX. Treat them read-only. The fuller database has
substantial type information as well as method names; see
[PARTIAL_DEBUG_SYMBOLS.md](research/PARTIAL_DEBUG_SYMBOLS.md) and
`private/symbol-research/README.md`. Offline inspection works even though the
local idalib initialization exits2. Original IDB input hashes match the supplied
XEX; mapped code/data aboveoffset1000 match our earlier image exactly.

Names/types are supplied annotations, not automatically compiler-verified truth.
Some data labels conflict with original bytes and some enum definitions omit
retail additions. Verify field-name hashes, native function boundaries, callback
registration and actual values before transferring behavior. Float literal
names are a known trap (2026-11-07): 43 of the 254 `__real@XXXXXXXX` names do
not hold the value they spell (0x82257308 `__real@40a14518` is 4.0, not 5.04;
0x8206D108 `__real@4e6e6b28` is FLT_MAX, not 1e9; 0x820B4124 is 12.0, not 11.0),
and Hex-Rays prints the name. Read every constant from the TU3 image (`build\<preset>\generated\tu3\tu3-mapped.bin`,
base 0x82000000); the stale list is research/private/tu3/symbols/stale_real_names.txt (checker check_real_names.py). The old826004A8
crossbar handler lead is withdrawn by new boundary/symbol evidence. The user's
physics cleanup remains in force; symbol availability is not authorization to
restore archived physics implementations. All original/derived payloads stay
ignored and local; no commits/uploads without explicit instruction.

## Worlds and DLC (2026-11-03)

- 17 loadable worlds (10 base + 7 DLC), all reachable as TU3 travels: research/WORLDS.md. The world table is data
  (`world` collections of db.big + each DLC pack's db -> private/missions/worlds.tsv); never hard-code district lists.
  Base maps come from the recomp install's maps/, DLC maps from private/maps/ (reference converter, read only).
- DLC packs: Xenia-extracted `.big`s at `M:\Skate 3 Modding and saves\xbox modding\Skate_3_DLC_(Xenia)\0000000000000000\454108E6\00000002\<hash>\`
  (STFS originals in `skate 3 data\dlc`, byte-identical). Catalogue: research/DLC_CONTENT.md; exporters tools/dlc/ and
  tools/mission_data/export_dlc.py. Edit Skater reads them at run time (assets/src/cas_sources.cpp, cumulative cas_db _015).
- Promo-code CAS items are always unlocked as a PORT POLICY (assets/include/skate3/assets/cas_unlock_policy.hpp), at the user's request
  (the codes are no longer sold). Not retail behaviour.

- 2026-11-05 (branch `skate3-scoring`): trick scoring must match TU3 1:1 (competition use). The engine is a port of TU3's
  ScoreModule (0x82DA14A0..0x82DB0E00); tunables are read from the vault layout images at TU3's own offsets, base scores
  per lower-cased scoring_trick collection name, and the scorable table (0x820862A8) from the user's TU3 image
  (mapped from default.xex + TU3 at run time). Keep TU3's float order (fused ops, fsel, truncation). Rules, evidence and open
  inputs: `research/SCORING_1TO1.md`.
- 2026-11-13: that older `skate-audio` build is NOT Wispp's Skate 2 Rust rewrite (`..\skate 2 rust rewrite\crates\skate2-audio`), which the user told us to follow for the sound engine ("Sound" section at the end of this file).
- 2026-11-02: user said the Rust skate-audio build is "way off" and must not be used as an audio reference. Use the retail binary (IDA on a scratch copy of the TU3 i64), retail data files and retail captures instead.

## Mission audit (2026-11-07)

- Scope: the complete single-player mission / career experience (audit, then implement evidence-backed gaps, then verify observable
  behavior). Multiplayer and Party Play are out of scope for it. `research/MISSION_AUDIT_SCOPE_MERGE.md`, `research/MISSION_SYSTEM_AUDIT.md`.
- User rule (2026-11-07): never delete, truncate or overwrite an existing audit finding in `research/MISSION_SYSTEM_AUDIT.md`; correct old
  statements with a dated appended correction. Run `tools/mission_data/snapshot_audit.ps1` before editing it and
  `verify_audit_preservation.ps1 -SnapshotDirectory <snapshot>` after. The same rule once covered `HANDOFF.md` and this file; on the user's
  word (2026-11-29) both were trimmed to footnotes, the old text is in git (8c13399c), so those two files fail the verifier against
  pre-trim snapshots. The rule's full text: footnote below.

## Text entry (2026-11-12)

- RULE (user, 2026-11-12): any UI that needs typing uses the one text-entry framework. Do not add per-screen key handling and
  do not type on a menu screen. The framework is three parts:
  - `assets::TextEntryPopup` (pause_submenus.hpp): the port's stand-in for TU3's keyboard state 46 (which shows the console's
    keyboard), on the retail `popup/sk8popup` movie, drawn over the screen that asked. A accepts, B cancels.
  - `assets::TextEdit` (assets/include/skate3/assets/text_edit.hpp, ctest `text_edit_tests`): the editing behind it: caret,
    selection, clipboard, length limit, valid characters.
  - the key queue: `Win32Window::set_text_keys / consume_text_keys / text_clipboard` (through `DebugViewer::set_text_input /
    consume_text_keys / text_clipboard`): characters (WM_CHAR, so the user's keyboard layout) and editing keys in the order
    typed, with Windows' key repeat.
- Users today: Extras > Enter Cheat Code (`ExtrasScreen::code_popup`), Edit Skaters' team name and teammate name
  (`TeamManagementScreen::name_popup`), Create > Save Park (`PauseMenuHost::save_park_`), Edit Skaters > Swap Skater > Save
  Current Skater's name (`SwapSkaterScreen::name_popup`, research/SKATER_SETUPS.md). The new career's team / profile names
  (`skate3_startup_viewer`, viewer/src/startup_preview.cpp) keep their own framed sk8popup rows but edit through the same
  `TextEdit` and key queue.

## Confirmation menus (2026-12-01)

- RULE (user, 2026-12-01, after the online Leave / Quit Session confirmation ignored the first presses: "the interaction of the leave menu
  should be able to be interacted with instantly ... any confirmation menus should be immidiatly interactable"): every confirmation or
  choice popup accepts input from the frame it opens. `RetailScreen::ready()` normally waits for the movie's `Game.IntroComplete`;
  `assets::ChoicePopup` (pause_submenus.hpp: the crossbar's No / Yes confirmations via `PauseMenuHost::confirm_crossbar_row`, the park
  flows' and the other `show_park_popup` choices) sets `waits_for_intro_ = false`. Up / down pressed during the intro change the option
  at once and are replayed to the movie's picker when it is up, so the highlight shows what A will pick; the picker's own starting
  `OnMenuHilight` is ignored then. A new confirmation uses ChoicePopup, or does the same.

## Pictures use the game's own renderer; closing never hangs (2026-12-01)

- RULE (user, 2026-12-01: "rendering a preview should turn off the custom renderer same with the edit skater photo"): the Edit Skater
  photo and the Cosmetic Builder's pictures / previews are drawn without the Graphics Overhaul, Skater Trail or Performance Mode. An
  off-screen picture holds `render::GameRendererScope` (render/host_sky.hpp) over its draw; a picture run (`--cosmetic-preview`,
  `--cosmetic-thumbnail`) starts with those mods off. A new kind of picture does the same.
- RULE (user, 2026-12-01: "make sure the game actually handles its closes so it doesnt just hang when you click close"): the window's
  close hides it at once, a background job never holds the exit (a running pipeline compile is left to the process's end), a close
  during a load is a quit, not an error, and a watchdog ends the process 30 s after the close (render/game_closing.hpp). Anything new
  that runs on its own thread must not be waited for at exit for longer than a save takes.

## Sound (2026-11-13, branch `sounds`, merged)
- Every gameplay and FE sound plays on `viewer/src/rwac/`: a C++ port of TU3's sound engine (RenderWare Audio Core, Splicer,
  AEMS, Nicotine MixMap, GlobalEffects) taken from Wispp's Skate 2 Rust rewrite (GPL-3.0, credit Wispp; user 2026-11-13: "see
  how its doing and then do that for all our sound") and corrected to TU3 where TU3 differs. It reads the retail audio files at
  run time. `SKATE3_OLD_AUDIO=1` = the old per-class renderers (decoded `private\game-audio`). Music playback, world emitters
  and the startup FE are still on the old paths. Plan, TU3 addresses and probes: `research/AUDIO_CORE_PORT.md`.
- TU3 has ONE mixer (the MixMap, `MixMapSK8.mxb`): a sound class must read the game's instance (BoardRollingAudio's). A private
  copy with pinned inputs misses the SFX slider (Master DMix input 2), the jitterers, the music VU duck and the combo
  multiplier; that was the "mix is off" bug of 2026-11-13 (flips + cloth 20 dB loud at the user's 10 % SFX).
- Test sound on a COPY of the user's save (SFX 10 %, music off), not a fresh one, and compare with retail by replaying a
  TU3Trace pad (`--script-realtime --script-input`, `--hidden --audio-out wav:<file>`; `SKATE3_AUDIO_CAPTURE`,
  `SKATE3_ENGINE_STEMS=1`). Levels are compared over each recording's ambience floor (capture gains differ).
- A `--hidden` run is muted unless `--hidden-audio` (the real device, audio work only) or `--audio-out <null | wav:path>`
  (sound objects live, nothing reaches the speakers). `--script-live` = one scripted tick a frame; `--script-realtime` =
  scripted ticks at game speed (use this one for anything about sound).
- The game spells its multiplier FE sounds "multiplyer" (`multiplyer_2`, `multiplyer_3`): search the data for both spellings.

## Online play (2026-11-15 .. 17; detail in research/ONLINE.md, older text in the footnotes)

- HOST feature: a client of the Skate 2 Rust port's dedicated servers (not TU3's lockstep online). `online/` is the wire layer (a C++ port
  of skate2-net's client half), `tools/deck_viewer/online_play.hpp` the game's session. Online is Community Edition only since 2026-11-23.
- USER DECISION (2026-11-15): the game starts OFFLINE and never joins a session by itself; going online is TU3's route (pause,
  Multiplayer, Online Challenge Map). Tests that need a game at start pass `--online-join` or `--online-challenge NAME`.
- Online rounds follow the Rust port's rules, not TU3's: keep everything the script sees a function of the tick and the facts, never of
  the wall clock or local-only state; never "fix" the online host toward TU3's timing. Check a change by running the Rust game as a peer
  and comparing state changes tick by tick (research/ONLINE.md "Testing against the Rust game").
- S.K.A.T.E., Spot Battle and Hall of Meat games shared with the Rust port run SKATE 2'S graph (grafted at run time from the user's Skate 2
  db.big), behind `skate2_graph` / `skate2_rules` switches so TU3's own graphs (Party Play, the port's own online games, 1-Up) do not
  change; everything the script sees must come out the way the Rust port computes it, however odd.
- The Rust port's release key is private (see AGENTS.md): read only at build time, only the derived secret reaches the exe.
- Everything in a received recipe comes from strangers: check counts before allocating, never put a received name in a path before it is
  checked against this game's own archive.
- Tests must not make public games on the live server. Loopback: the Rust `skate2-server` built with the release key
  (`SKATE2_RELEASE_SECRET`, `CARGO_TARGET_DIR` outside its repo) on 127.0.0.1, hidden viewers with `--online --online-server`.

## Online in the Community Edition (2026-11-23; research/ONLINE.md)
- skate 3 cpp's `online` branch lives on here (merged 29da793) and was deleted in skate 3 cpp, never merged into its main: online
  play is Community Edition only. The release key is never in the repo: online/CMakeLists.txt reads local/online, else
  private/online (both ignored), or -DSKATE3_ONLINE_KEY_DIR; only the derived secret goes into the exe.
- Material flag bits: 13..15 = Skate 2 world (lightmap, sky, decal), 16..23 = actor look slot, 24 = blend_depth_write (CPU only),
  25 = host_sun_lit (custom maps). A new flag needs a free bit in visual_map.hpp AND the same number in map.frag / map.vert.
- A sky's `detail` texture is Skate 2's only (build_world_sky skate2 = true): Skate 3's skies name one too, unused.

## Button prompts by the pad in use (2026-11-23, Community Edition, HOST; research/BUTTON_PROMPTS.md)
- Every controller glyph the UI draws comes from ONE table: `PauseMenuHost::fe_images["button_<name>.Texture"]`, looked up by name
  on every draw (movie button items and the `<B:name>` tags inside texts). Rewriting those bindings in place switches all screens.
- The PS3 release has the same 66 glyph names (button_A = Cross) in its `fedynamic.big` (`.../buttons/ps3/buttons.rps3`), so the
  PlayStation set needs no name mapping. It is read from the player's PS3 copy at run time (`assets/src/ps3_buttons.cpp`), never
  shipped. A PS3 `.big` is the same EB v3 container; an `.rps3` / `.psg` is an RW4 arena with a CellGcmTexture descriptor and
  plain DDS-order pixels (no Xbox tiling or byte swap).
- The style = the pad that last gave an input (`input/button_style.hpp`), from `pad::Manager::slot_handler`. The movies' platform
  globals stay Xbox.

- 2026-11-28: the stock PS3 set is built into the exe (`assets/art/ps3_buttons`, `built_in_ps3_buttons()`); a PS3 copy the player names
  still wins. The "never shipped" line above is out of date (HANDOFF footnote PLAYSTATION BUTTON PICTURES BUILT INTO THE GAME).

## Custom maps from Blender (2026-11-23, Community Edition, branch `custom-maps`; research/CUSTOM_MAPS.md)
- A map is a `.blend`. The game runs Blender in the background on it (the exporter `tools/blender/skate3_map_tools/export_map.py`
  is compiled into the exe), caches the export in `local/cache/maps` until the file changes, and reloads the map when it is saved.
  Nothing retail is converted: sky / sun come from a donor world, sounds and challenge scripts from the player's game.
- Collision goes through the park editor's TU3 mesh builder (`bake_world_collision`); one HOST stage matches an open edge that
  rests on another face, so pieces need not share vertices. Seams measured flat (0.00000 m step) on the example map.
- A challenge box = a retail challenge of its type as TEMPLATE (`viewer/examples/custom_challenges.hpp`): the template's volume
  ids and locator names with the box's shapes, a `challenge::ChallengeAlias` that puts the box's values over the records
  (`assets::ChallengeDb::override_*`) while it runs, results in `local/custom-maps/<map>.results` (never the career).
  One alias's overrides are in place at a time. ctest `custom_challenge_*` runs every type headless on a test map made in code.
- AI lines for a custom Follow the Leader / Death Race are made from the drawn curve (`custom_challenge_lines.hpp`) and handed
  over through `challenge_lines_hook()`; the leader is the physical Reda, the racers the retail race riders.
- Grind rails are made by the EXPORTER (`export_map.py`), not the game: every curve, hand-marked edges (`s3_grind`), and the
  auto-spliner's found lines (`auto_grind_lines`: bars and convex up-facing edges of solid meshes). The add-on's overlay draws
  the same lines through `preview_rails`, and a test holds the two equal. Drawn / solid come from `s3_role` or from Blender's
  restriction toggles (`hide_render` = not drawn, `hide_select` = not solid): an add-on cannot add an Outliner column.
- Custom maps are districts of the Challenge Map's Locations tab (`custom_challenges::map_district`, ids `fe:cm_<map>_<spawn>`).
- A fresh clone has no `private/retail-board/board.s3skater`: no visible skater and no AI skaters (leader, racers) until it
  is there. Hidden in-game checks need it in the working folder and `--character private/npcs/pros_f/<pro>.s3skater`.

- 2026-11-28 map packs: a map can be shared as a one-way sealed `.s3map` (`skate 3.exe --pack-map`; research/CUSTOM_MAPS.md "Map packs",
  HANDOFF "MAP PACKS").

## Custom cosmetics (2026-11-26, Community Edition, branch `custom-cosmetics`; research/modding/CUSTOM_COSMETICS.md)
- A `cosmetics_texture` pack (the user's launcher layout: info.json `cosmetic_data` items with `image_file`, `model`, `name`,
  optional `thumbnail` / `cosmetic_category` (also `comsetic_category`) / `material` / `id`) adds Edit Skater items: a retail
  model with the image as its diffuse, the other maps from one of its own variants. `model` = an alias, a cas_db model name or
  a 0x model id. Aliases name retail model NAMES and live in TWO lists kept equal by a launcher test: `kAliases`
  (assets/src/custom_cosmetics.cpp) and `MODEL_ALIASES` (launcher/backend/cosmetics.py).
- Item ids are marked (material 0xCE5C.., texture 0xCE5D..) and stable (FNV-1a of pack id + item key + model); a saved skater
  wearing an item whose pack is gone wears the slot's default part.
- The game reads packs from `local/cosmetics` (checkout) or `<exe folder>\cosmetics` (playtest, `--cosmetics-dir`); the
  library reads none until `set_custom_cosmetics_dir`, so tools and tests see retail data only. The launcher syncs its enabled
  cosmetics mods into the game's `cosmetics` folder at a Community Edition launch (marker `.sce-launcher.json`; other folders
  there are the player's and are never touched).
- `skate3_cosmetics_tool aliases | list [text] | template MODEL OUT.png | check FOLDER` (built with the game). Retail deck,
  shirt and jeans diffuse maps are 512 x 512, caps 256 x 256; a deck is grip on the top half, graphic on the bottom half, ply
  edge in a strip on the right.

FOOTNOTES: OLDER SECTIONS, FULL TEXT IN GIT
Format: title (date) - commit and line range of PROJECT_MEMORY.md at that commit; doc. Example:
`git show 8c13399c:PROJECT_MEMORY.md | sed -n '436,470p'` prints the Replay Editor section.
- PREFERENCES: startup-sequence parity, default viewer gain 2%, Sol 6.1 / Luna delegation notes (2026-10) - 8c13399c L31-37
- Consolidation to main, old feature branches deleted (2026-10-25) - 8c13399c L38-40
- Test builds live in .TESTING BUILDS (user rule, launcher conventions) (2026-11-09) - 8c13399c L52-67
- Cleanup of merged branches and stray build folders (2026-11-09) - 8c13399c L76-78
- Living world: measure it, and where its animation data is (2026-11-12) - 8c13399c L79-87; research/LIVING_WORLD.md
- The ambient AI skaters are the pros (2026-11-12) - 8c13399c L88-95; research/LIVING_WORLD.md; an extra actor without its own material maps gets the PLAYER's maps: check that first when an NPC looks wrong
- Existing C++ boundaries: physics lab, board / skater / world / sky rendering notes (2026-10) - 8c13399c L161-322; research/PHYSICS_RETURN.md, research/BOARD_ASSEMBLY.md, docs/rendering/WORLD_MATERIALS.md, docs/rendering/NATIVE_CHARACTER.md, research/SHADOWS.md, research/WORLD_STREAMING_TEXTURES.md, research/LOADING_TIMES.md, research/CULLING.md
- Skater hands (2026-10-28) - 8c13399c L323-339; research/HAND_ANIMATION.md
- World shader bridge (2026-10-27) - 8c13399c L341-350; docs/rendering/WORLD_FIXES_WATER.md
- Mission audit scope and append-only preservation rule, in full (three copies) (2026-11-07) - 8c13399c L395-405; research/MISSION_AUDIT_SCOPE_MERGE.md
- Text entry: adding one, HOST parts, testing (2026-11-12) - 8c13399c L423-434; research/PAUSE_SUBMENUS.md
- Replay Editor (2026-11-06) - 8c13399c L436-470; research/REPLAY_EDITOR.md, research/REPLAY_EDITOR_SKATE_CREATE.md
- Follow leader stance facts (2026-11-10) - 8c13399c L472-477; research/CAREER_CHAIN.md
- World DMOs (2026-11-10) - 8c13399c L479-482; research/WORLD_DMOS.md
- Active mission scope, startup mission HUD, result HUD fix, sequence-gated rows, Start Park census (2026-11-10) - 8c13399c L485-500; research/MISSION_SYSTEM_AUDIT.md
- Particles; career chain facts; mission bundle S3MIS020; team bundle import (2026-11-11) - 8c13399c L502-514; research/PARTICLES.md, research/CAREER_CHAIN.md
- FE movies and the park editor: rules found on park-editor-ui (2026-11-13) - 8c13399c L516-540; research/FE_TEXT_FIELD_RULE.md, research/park_editor/fe.md
- Online play: Skate 2 script rounds, offline-start decision, round screens (2026-11-15) - 8c13399c L559-583; research/ONLINE.md
- Online play: branch "never merged into main, ever" (superseded 2026-11-23: online lives in CE main) (2026-11-15) - 8c13399c L585-586; research/ONLINE.md
- Online play: HOST feature, release key, pose rig, other players' skaters, loopback tests (2026-11-17) - 8c13399c L588-610; research/ONLINE.md
- Online challenges: lockstep of facts; rounds follow the Rust port's rules (2026-11-15) - 8c13399c L611-630; research/ONLINE.md
- Party Play / TU3 challenge stategraphs (2026-11-14) - 8c13399c L632-644; research/PARTY_PLAY.md
- Custom cosmetics, details: PBR, thumbnails and cameras, wear styles, hex colours, every item recolourable (2026-11-26) - 8c13399c L699-736; research/modding/CUSTOM_COSMETICS.md
