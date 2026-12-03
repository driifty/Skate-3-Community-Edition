# Skater setups (Edit Skaters > Swap Skater)

HOST feature, not in TU3. User, 2026-11-23: "in the edit skater menu before you actually enter edit skater have like a swap
skater thing so u can save multiple skater setups have it show up in the the same menu for free play characters but when you
swap it just swaps out that character in your main skater".

## What the player sees

- Career > Edit Skaters: the player card's menu has a third row, **Swap Skater**, under Edit Skater / Change Name (it was a
  fourth row under Import Skater until 2026-11-29, when the user had Import Skater taken off the list). The team movie places
  that menu by its row count (`team_management.apt` 0xAF84: `mMenuPicker._y` = 20 for two rows, 5 otherwise, 15 a row); three
  rows is TU3's own layout, so nothing moves it (`fit_edit_menu`, which lifted the four-row menu to -10, is gone).
- Swap Skater carries the window to the character-creator set, as Call Skater does, and opens the Free Play picker's movie
  (`cas/spawnskater`, eScreenMode_Freeskate) over it with its own rows:
  - **You**: Current Skater (A or B: back to Edit Skaters, nothing changed)
  - **Saved Skaters:** one row per setup, or "None saved yet"
  - **Options:** Save Current Skater (A: a name prompt, "Skater N" filled in, 16 characters; A saves, B cancels)
- The panel's header and button help are relabelled on the same panel calls the movie uses (`SetHeader`, `ClearButtonItems`,
  `AddButtonItem`, `RefreshButtonHelp`): "Swap Skater", A Select, B Back (the Free Play X Settings / A Go Skate! do not apply).
- The highlighted row's skater stands in the set, swapped in place the way the Free Play picker shows its pros (the
  `picker_read` worker and `DebugViewer::replace_character`). Current Skater and Save Current Skater show the skater as he came
  in; a setup is built from its record by the live Create-A-Skater builder (`skater_setup_model`, cached under
  `local/skater-setup-models/setup_<hash>.s3skater`).
- A on a setup asks (popup/sk8popup): **Swap To This Skater** / **Save Current Skater Here** / **Delete** (B cancels).
  - Swap: the setup becomes the profile's skater, his model is built as Edit Skater's Finish builds it, and the set is left
    for Edit Skaters with him on the card and in the world. When no setup holds the skater being swapped out he is first kept
    as a new setup ("Skater N"), so a swap never loses a skater.
  - Save Current Skater Here: the setup's look is replaced by the current skater's (its name stays).
  - Delete: the setup's file goes; the list is refreshed and the highlight kept where it can be.

## Where the setups live

One file per setup in a `Skater Setups` folder next to the profile save (beside `SKATER.P`; with no profile save,
`local\Skater Setups`). Ids are the file stems: `setup_001`, `setup_002`, ... in the order they were saved.

`setup_NNN.s3setup` (little-endian): `"S3SETUP\0"`, u32 version 1, u32 name length + the name (UTF-8), u32 record length + the
Create-A-Skater record (`encode_cac_record`, the profile's CAC slot 0 as the save stores it: parts worn and owned, colours,
morphs, graphics, stance, style, posture, gestures, truck / wheel settings, the recipe), u32 portrait present and when present
the Edit Skaters card photo (TeamData slot 1: u32 width, height, format, mips, u32 length + bytes), then (since 2026-12-03; absent
in older files, which read with it empty) u32 length + the **host text**.

The host text is what the profile's CAC record cannot hold, taken from the readable record (`private/cas/record.txt`,
`CasSession::saved_host_text`): the `part` / `extra` lines of the multi-select slots (the rings and necklaces stacked beside a
slot's first, research/CREATE_A_SKATER.md "Multi-select"), the zones' own tattoo `stamp` lines (keys 3 / 4) and the `tattoo` lines
(the tattoos stacked beside a zone's own one, research/CREATE_A_SKATER.md), and every `colour` line (the shop items' colours 13..20
and the hex colours of 0..12 that the save reads back as presets). User, 2026-11-29: "bug with swap skate the stacked items dont
like save with swap skaters menu": a setup used to be only the CAC record, so a skater wearing three rings came back with one
(written on branch `edit-skater-no-import` 005bda5a, ported onto main 2026-12-03 as `swap-skater-stacks` with the stacked tattoos
of 2e2070b9 added). Now:
- Save Current Skater / the kept swapped-out skater store the host text with the record; `find_record(record, host)` calls two
  setups the same only when both match, so a swap never loses stacked items.
- A setup's model (`record_text(record, host)`) is built with them (the same overlay `ensure_loaded` puts over the save's record,
  `apply_host_overlay`: extra rings / necklaces only while record.txt's first of that slot is the record's own, extra tattoos only
  while record.txt's own tattoo of that zone is the record's).
- Swapping one in (`swap_in(record, host)`) applies it and rewrites `record.txt` for the swapped-in skater, so Edit Skater and the
  next start wear him as saved (before, the last skater's shop-item colours and extras stayed in that file); an older setup (no host
  text) clears them.
- The teammates' records (Call Skater) still carry the first ring / necklace and the zones' own tattoos only.

A swap writes only CAC slot 0 and the card photo (when the setup has one) into the profile save, then the same files Edit
Skater's Finish leaves (`private/cas/custom.profile.txt`, `private/cas/custom.s3skater`), so the next start plays him without
a rebuild (`CAS_SAVE playing the saved skater`).

## Code

- `assets/include/skate3/assets/skater_setups.hpp`, `assets/src/skater_setups.cpp`: the file format and the folder
  (`SkaterSetups`: list / load / add / write / remove / next_name / find_record). Test: `skater_setups_tests`.
- `assets/src/create_skater.cpp`: `CasSession::slot_record`, `record_text`, `saved_host_text`, `swap_in` (slot 0 replaced,
  record.txt rewritten, undo / closet / preview reset); `apply_host_overlay`, `host_overlay_text`. ==== foreign cosmetics ==== (2026-12-01) a setup can hold Skate 2 / Skate 1 items (their marked model ids, kept
  byte for byte by the setup file); `record_text` (the preview) and `swap_in` give one whose game is not set up its slot's default
  part (`default_unloaded_foreign`, logged "CAS_RECORD ... is an item of another game that is not set up"), as the saved skater's
  load does (research/ONLINE.md "Skate 2 and Skate 1 items online").
- `assets/src/pause_submenus.cpp`: the third menu row (`TeamManagementScreen::swap_skater`, `GetEditSkaterOptions`).
- `assets/src/spawn_skater.cpp`: `SwapSkaterScreen` (the rows' choices, popups, relabelled panel, `rows_changed`).
- `viewer/examples/pause_menu_host.hpp`: the screen, its rows (`build_swap_rows`), `skater_setups_dir`, the name entry in
  `typing()` (keyboard typing and the scripted `type=`).
- `tools/deck_viewer/main.cpp`: `--swap-skater` (the set runs Swap Skater), the travel there and back, the previews and the
  choices (`SKATER_SETUPS` log lines).
- `assets/tools/skater_setup_tool.cpp` (`skate3_skater_setup_tool`): `list <profile dir>` (the five CAC slots, morphs),
  `setups <dir>`, `export <profile dir> <slot> <setups dir> <name> [--wear <part slot> <owned index>] [--morph <zone> <value>]`
  (a look that differs, for tests).

## Checked (2026-11-23)

Hidden muted runs on a scratch copy of a profile save (`skate 3 cpp\private\profile\SKATER.P`) in a scratch working folder, a
second setup made with the tool (`--morph 0 1 --morph 2 1 --morph 3 1 --morph 4 1`, a heavier skater):

- Edit Skaters menu with four rows: all on the card (screenshot).
- Team > Swap Skater > highlight the setup (previewed in place, ~18 ms read) > A > Swap To This Skater: profile written,
  the old skater kept as setup_002 "Skater 1", the new model built, back on Edit Skaters; the next start played him from the
  saved files.
- Save Current Skater with a typed name (`key=selectall`, `type=Kickflip_Kid`): setup_003 "Kickflip Kid"; the highlight
  stayed on the row; up > A > Delete: file gone; B: back with nothing changed.

Not checked: a real pad / keyboard in the hand, Save Current Skater Here (same write path as Save, `SkaterSetups::write`), a
profile with no skater (Save Current Skater then only logs that the profile holds none).

Test script shape (`--menu-input`, one "|" part per scene): `--saved-skater --menu-open 1 --menu-screen MyCareerTeam
--menu-input "150:down,170:down,190:down,210:select|250:down,...|"` (the second part runs in the set).
