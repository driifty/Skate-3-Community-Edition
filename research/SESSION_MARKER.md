# Session marker (place / go to marker) and the LB quick menu

Sources:
- the TU3 partial-symbol database (a copy: `research/private/tu3/symbols/sk83_tu3-marker.i64`, decompiles in
  `research/private/tu3/symbols/marker`, `phonelist`, `phonelist2`, `phonelist3`);
- the retail `data/config/input.cfg` (in `miscboot.big`);
- the TU3 input-name table (image 0x821E6918 region);
- the retail `hud2/hudphonelist` movie (ActionScript dump `private/hud-data/actions/data_fe_source_screens_hud2_hudphonelist.txt`).

## Inputs (RECOVERED)

The cInputMap names are in index order in the image. Index 29 is `TopLeftShoulderHeld`, 42 is `SessionMarkerSet` and 43
is `SessionMarkerUse`. `input.cfg` defines them as:

```
TopLeftShoulderHeld = LBumper.held;
SessionMarkerSet = LBumper.held && DPadD.pressed;
SessionMarkerUse = LBumper.held && DPadU.held;
```

## Place and use: `Sk8::PlayerUI::UpdateSessionMarker` 82898FC8 (RECOVERED)

The function runs every frame for the local actor.

### Placing (input 42)

The game asks the marker whether setting is allowed (`SessionMarker::SetSessionMarker` 8289B6D8 with
`VerifyPosition` 8289B7E8).

`VerifyPosition` refuses a spot inside a no-skate world-painter key outside Free Skate and network games, unless a
visual-transition flag allows it. It then asks the UI input owner.

The marker stores four things:
- the actor transform (`sub_82591DA8`);
- `GetFootForwardWithFakie`;
- an on-board byte (`*(state + 28) + 75 == 0`);
- a set flag.

On success the game posts `cMsgSetMarker` (kind 0xF90E4922, the player index). The challenge / objective managers
listen for it; the Lua `JustSetSessionMarker` reads it.

The sound is 0xB91C828F when placed and 0xB602918C when refused (`GlobalFEPlaySound`).

### Using (input 43, held)

1. Nothing happens while the "used" byte is set. Releasing the button clears it, along with the timer and the "no
   marker" byte.
2. With a marker, the game adds 1/60 to the hold timer and measures `d = |marker - actor position|`.
3. If `d > 0.5` m, the hold time needed is:
   - 0.2 s while `d <= 100`;
   - `d * 0.0008888889 + 0.11111111` while `d < 1000`;
   - 1.0 s beyond that.
4. When `IsSafeToUseSessionMarker` 828977A8 allows it and the timer exceeds the hold time, the game:
   - sets the used byte;
   - sets a 3-tick counter;
   - sends `Flow::StateMessage_TeleportToPosition(transform, footForward, isOnBoard, isSessionMarkerTeleport = true,
     largeLoadRadius = false)`;
   - plays sound 0xD28F7F21.
5. Every tick in this branch it posts `cMsgTeleport` (kind 0xFAF37902) with `clamp(timer / required, 0, 1)`. The
   visual director (`VDManager`) handles it: this is the TV static that grows while the button is held. After the
   teleport it posts 1.0 for 3 more ticks.

`IsSafeToUseSessionMarker` returns:

```
!state[69] && (!state[59] || !(actor+20)[604]) && physics state != 702 (Teleporting)
```

`cTeleportManager::TeleportLocalPlayerToLastSessionMarker` 82864510 sends the same Flow message from the active game
module's marker.

The front end asks `Game.CanUseSessionMarker` and `Game.CanPlaceSessionMarker` (`GameCmdTranslator` 825A5710 /
825A5798; game-module vtable slots 6 / 5).

## The LB quick menu: `Sk8::HUD::PhonelistHUD` (RECOVERED)

Vtable 82341FA0.

**Visibility.** `PhysOutModule_Hud::UpdateHUDsAndObjectGrabbing` 82773788 keeps the "phonelist" HUD instance visible,
except:
- in physics state 104;
- while a grabbable object's sign-up HUD is up.

**Update** (`sub_82667F90`), state field +52: 2 = closed, 3 = open.
- While open, the game checks that `TopLeftShoulderHeld` (29) is still held and the menu is still allowed
  (`sub_82668BD8`). If so, it re-reads CanUse, CanPlace and a third game-module flag into +56..58, and sends
  JuiceToFE 50 when any of them changed. Otherwise it closes the menu.
- `sub_82667DD0` opens the menu when input 29 is held and the menu is allowed.

**Open** (`sub_82668A40`):
- reads the three flags;
- sets the FE focus to "phonelist";
- sends JuiceToFE 1;
- sets the state to 3.

**Close** (`sub_82668998`): sends JuiceToFE 0, clears the focus, sets the state to 2.

**Buttons while open** (`sub_826682B0`):

| Button value | Action |
|---|---|
| 8 | close |
| 64 | object dropper / photographer (`anywhere_photo`) |
| 256 | reset all objects (`ResetAllLocators`) |
| 0x8000 / 0x4000 | music next / previous |
| 4 | opens the menu when it is closed |

**The movie** (`hudphonelist`), `SetState(n)`:
- 0: `UpdateMinimizedMenu` (`mcQuickMenu` "hidden");
- 1: "maximized" + `UpdateMainMenu`;
- 2: "hidden";
- 4 / 5: the skate-park row visibility;
- 50: `UpdateMainMenu`.

Rows:

| Row | Glyph | Label | Condition |
|---|---|---|---|
| 0 | `DPad_Up_hud` | ID_PHONELIST_GOTO_MARKER | alpha 40 unless `Game.CanUseSessionMarker` |
| 1 | `DPad_Down_hud` | ID_PHONELIST_PLACE_MARKER | alpha 40 unless `Game.CanPlaceSessionMarker` |
| 2 | `B_hud` | ID_PHONELIST_PLACE_PHOTOGRAPHER / ID_PHONELIST_EDIT_PARK / ID_PHONELIST_OBJECTDROPPER | — |
| 3 | `Y_hud` | ID_PHONELIST_RESET_ALL_OBJECTS | — |
| 4 / 5 | D-pad left / right | ID_SESSIONMARKER_PREVTRACK / NEXTTRACK | only with `HUDComponents.GetPhoneListCanShowMusicOption` |

## Port (deck viewer)

- `tools/deck_viewer/session_marker.hpp` runs the place / use rules above every 60 Hz tick.
- `tools/deck_viewer/main.cpp` provides the inputs: the pad's LB and D-pad. On the keyboard, Q is LB; with Q held,
  Down places and Up returns.
- Placing stores what `SetSessionMarker` 8289B6D8 stores: the 82591E30 transform of the completed tick (off board, State75 =
  category 500, or with State59: the effective skeleton root 82BE3650; on board: the effective deck + 0.2 m, re-headed along
  the deck velocity above 0.5 m/s; the respawn observation computes both), `GetFootForwardWithFakie` 82592B68 and
  isOnBoard = !State75.
- A return follows TU3 (2026-10-31; research by a subagent, scratchpad `speed/marker_teleport_findings.md`, key points
  re-checked in the listing): `SkaterManager::OnCommand` 82597A70 case 5 runs `AdjustSpawnPosition` 82598428 (a ray from
  w + 0.75 m, 500 m down; a hit puts w at the hit + 0.15 m; constants 821814A0 / 820BD5C4 / 820994B4),
  `SpawnFootForwardStance` 82592C08 and `Actor::Teleport` 825926F8. The port feeds that into the wipeout respawn's reply
  (`respawn->reply`, `teleport_reply_pending`): the next input raises Processed1536 / 1600 / 2468 bit 1, CalcSuggestedState
  picks Teleporting 702 (82D8AFF0), 702 publishes State8 = 100 or 500, `TeleportPlayerNow` 82DB8998 places the flat deck
  + 0.1 m with the skater on it, sets the wipeout cooldown 0.4 s (82DB8DB4) and enters 100; off board, Processed2496 = 500
  -> Player1332 = 3 -> State77 (`PhysicsRequestsDismount` 82BA1680) -> the graph's dismount -> 500. TU3 trace (recomp
  TU3Trace, tu3-20261031-131529 row 4452): 702 x1 -> 100 x2 -> 500. The cooldown only runs down in the on-board ground /
  air checks, so it stays at 0.3667 s off board: the "spawn immunity" a backwards speed-glitch mount needs. Without the
  respawn owner the old HOST return (the T reset at the marked transform) runs.
- Scripted replays (`--script-input`) drive the marker from the script's LB / D-pad; `--marker-preset X,Y,Z,YAW` places an
  off-board mark at startup (HOST test placement for replays of recorded marker returns).
- `assets/phone_list.{hpp,cpp}` runs the original `hudphonelist` movie, loaded by `viewer/examples/pause_menu_host.hpp`.
  It opens while LB is held and closes when LB is released or the pause menu opens.
  - "Go To Marker" is enabled once a marker exists.
  - Object dropper, photographer, reset-all and music answer false (not ported).
- Dev check: `--marker-test A,B` places at tick A, holds LB + D-pad up from tick B for 2 s, and logs `MARKER tick N placed` /
  `MARKER tick N teleport`.

HOST (not ported yet):
- **Checks:** `VerifyPosition` / `VerifyChallengeOkToSet` always pass, and the safe check is only "not Teleporting".
- **Return:** the on-board mark uses the deck body as the stand-in for `GetEffectiveDeckTransform` 82592A00 (a PhysOut
  matrix; only its heading survives the ground snap and the flat placement); the use distance compares mark positions
  (TU3 reads PhysOutSkeleton+416, producer not found); no `cMsgUseMarker`, living-world `ClearPoint` or Flow streaming.
- **Sounds:** no FE sounds.
- **Static effect:** the TV static is a screen blur growing with the hold progress (`PauseMenuHost::set_teleport_progress`).
- **Quick menu buttons:** the menu's own B / Y / D-pad left / right actions do nothing.
- **When the menu may open:** `sub_82668BD8` is not traced; here the menu is allowed whenever the pause menu is closed.
