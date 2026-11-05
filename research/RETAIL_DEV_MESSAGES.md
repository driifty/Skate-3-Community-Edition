# Retail developer-message finds (2026-11-03)

## Confirmed authored notes

All offsets below are byte offsets in the decompressed retail `data/big/db.big` entries. The surrounding human-readable script fragments provide the context; these are RECOVERED from the user's local game data. They do not establish when the note was written or whether the issue was fixed elsewhere.

### A developer conversation embedded in a Film challenge

`data/db/challengebanks/main.bin`, around `0x96689`, objective `film_dwtn_05_2` / `ID_CHALLENGE_FILM_DWTN_01_OBJ_KILL_1_RIBBON_FPLANT`:

- At `0x9674E`: a comment says a new Maya volume was added so a manual could count anywhere on the Owned pad.
- At `0x968AA`: **“Mike wanted it to just be ‘manual’ rather than manDistance (your HAL Argument was missing too) -Devan”**
- The code below it tests `Manual.IsManualing()` and `ObjectiveTrigger.IsInVolume(...)`; the prior `Manual.ManualDistance()` check is commented out.

This is an explicit designer/developer exchange and records a specific change in the challenge requirement. `HAL` is retained as written; its exact meaning in this note is not established.

### Grind volume still uncertain in a Downtown challenge

`data/db/challengebanks/main.bin`, `0x102278`, objective `otl_dwtn_01_gap_03_2`:

- Comment: **“not sure if vol 5 or 6 is the actual grind”**
- The adjacent code checks `DIST_DownTown|otl_dwtn_01_gap_03_volume_5` and `...volume_6` while `Grind.IsGrinding()` is true.

The note appears to document unresolved level-volume authoring or validation in this challenge record; it does not prove the shipped challenge is broken.

### Objectives awaiting Maya volume placement

`data/db/challengebanks/main.bin` contains three Downtown `otl_dwtn_01_trick_01` objective comments:

- `0x105266`, `ID_CHALLENGE_OTL_DWTN_01_TRICK_01_OBJ3`: score 500, followed by “FIX ME TO USE AREA VOLUME ONCE PLACED IN MAYA”.
- `0x1058D8`, `...OBJ6`: “Do a Boardslide” followed by the same fix-me note.
- `0x10625D`, `...OBJ4`: score 800, followed by the same fix-me note.

Each code fragment that follows references the same `...boxgap_volume_1` trigger. These comments are strong evidence that the authored trigger-volume choice was still marked for a Maya placement pass in this serialized bank.

### Hall of Meat test falls back to a simpler test

`data/db/challengebanks/main.bin`, around `0x7D835`, challenge `hom_dwtn_09_sp_1`:

- The comments first describe reading shared variables from a WorldScripting instance by GUID.
- At `0x7D8ED`: **“Since we can't really do anything with this yet...I'll revert to a simpler test.”**
- At `0x7D941`: the fallback tests whether the player hits any pedestrian in the volume where the reporter should spawn; the note says that volume conveniently matches the reporter spawn point.

The adjacent code then checks the two volumes, pedestrian-hit state and wipeout damage. The comment documents a test workaround, not a general claim about the final challenge implementation.

### Online Free Skate results placeholder

Six retail entries under `data/db/challenge_stategraph/` contain the exact comment **“#TODO: online results”**. Confirmed examples include:

- `freeskate_ol.bin` at `0x8A4D`
- `freeskate_ol_trick_list.bin` at `0x2D65`
- `freeskate_ol_survival.bin` at `0xB599`
- `freeskate_ol_accumulation.bin`, `freeskate_ol_gap_tag.bin`, and `freeskate_ol_simultaneous_trick.bin`

In `freeskate_ol.bin`, the comment is directly among result-state symbols such as `RoundResults`, `FinalResults`, and `Results_SetMainTitle`. This is a retained TODO in the online Free Skate result flow; online service availability and runtime reachability were not tested.

### UI tutorial instruction placeholder

Both `data/big/fedata.big` and `data/big/fedynamic.big` contain `data/fe/source/screens/hud2/tutorial.apt` with **“#TODO: I WILL BE SOME KINDA INSTRUCTION, ex. press A to do blah”**. This is an obvious authoring placeholder in the tutorial HUD asset, not proof that ordinary tutorials lack their actual instructions at runtime.

## Other small leads

- `data/db/challenge_stategraph/race_shared.bin` at `0x7D64` has `#Missing TeamNames. Fix Data` next to a `TeamNames` field.
- The challenge bank has test records titled `###TESTDMOFREESKATE##`, `###SMOKE TEST DMO FREESKATE##`, and `###50 DMO FREESKATE TEST##`, alongside locators and challenge data. The earlier `RETAIL_CODE_CURIOSITIES.md` documents the limitations of the `freeskate_testdmo` record.
- Near the `ID_MISSION_TEMPLATE_FOLLOW_TITLE` key in `challengebanks/main.bin` (`0xE2F`), a comment reads **“The guy will actually stand still. Good luck!”** This may relate to the follow challenge template, but the exact binding is INFERRED from adjacency only.

## Method and exclusions

- Read-only scan of the user's `default.xex`, local base and TU3 mapped images, and selected human-readable/script/database entries from the 51 `data/**/*.big` archives. The scanner evaluated 4,329 XEX/image/archive-entry payloads and retained candidate strings only under ignored `private/dev-message-scan/`.
- One archive, `data/audio/music/overlays.big`, is a different format and was not parsed. The scan targets printable ASCII and UTF-16 strings; it is not proof that no other note exists in binary/compressed media.
- Search produced many false positives: localized strings containing “TODO” as ordinary words or format placeholders, Scaleform 2.10 diagnostics, XDK/EA middleware license/debug text, and generic error messages. Those are not presented as Skate developer notes here.
- XEX strings such as `TODO: should have cancelled load of '%s'` sit beside `AptAnimationPoolData` and `AptDisplayListState` symbols plus `Apt-2.10.00 built on 11/16/2009`; these are identified as Scaleform middleware diagnostics, not Skate-specific notes.
- No commit or retail asset was added to tracked source. No code was changed.
