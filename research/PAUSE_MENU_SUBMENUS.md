# Career pause submenu inventory

Superseding symbol checkpoint: see [PARTIAL_DEBUG_SYMBOLS.md](PARTIAL_DEBUG_SYMBOLS.md).
The earlier `sub_826004A8` crossbar-action lead below is withdrawn: it lies inside
CaC GetStringValue in this mapped image, independently checked with .pdata.
Native crossbar dispatch must be recovered anew; candidate movies remain leads.

System explanation: [knowledge guide](../docs/systems/MENU_SYSTEM.md).

Date: 2026-10-27. Scope follows the current user instruction: menus are active in
this checkout; the user's friend is handling physics. Preserve physics changes
already present and do not edit them as part of this menu work.

## Current runtime boundary

`viewer/examples/pause_menu_host.hpp` constructs the retail `core_menu` movie,
extracts Career crossbar rows from `private/menu/tu3-mapped.bin`, and loads the
user-owned APT/CONST/GEO/RX2 files below `work/retail-ui/authored`. The main
crossbar has authored labels/icons and real APT playback. `ChallengeMapScreen`
implements one complete FE state route (Career > Main > Challenge Map), though
its dynamic map listings are empty because MapListing Lua/save data is not
executed. `PauseFrontEnd::input(FeInput::select)` routes only `ChallengeMap`;
all other rows currently emit `crossbar select <name> (state not ported)`.
`CrossbarScreen::CoreMenu::InitializeSubOption` is also an explicit stub. These
are the immediate gaps, not missing artwork.

## Career > Main rows and available authored content

The exact TU3 Career labels/order are recovered in
`docs/rendering/PAUSE_MENU.md` and the XEX table parser. The authored assets are
from the extracted retail frontend package in ignored `work/retail-ui`:

| Crossbar row | Candidate owned screen/movie | Current state |
| --- | --- | --- |
| Challenge Map | `source/screens/map/challengemap.apt` | FE route exists; listing source absent |
| Edit Skaters / `MyCareerTeam` | `source/screens/TeamSkater_Selection/team_management.apt`, `team_management_boot.apt`, `import_skater.apt` | Not routed; requires team/skater data callbacks |
| `SkateProfileOffline` | `source/screens/profile/offline_skateProfile.apt` | Not routed; requires profile/career callbacks |
| Call Skater / `SkateWith` | TeamSkater_Selection assets, exact screen-template route still to recover | Not routed; depends on skater roster/mode |
| `SkateFeed` | no matching Career screen identified in the current extracted screen files | Not routed; likely online/service-dependent |
| Free Play / `SoloFreeskate` | `source/screens/main/freeskate_options.apt` is present; confirm dispatch/use before routing | Not routed |
| Party Play | TU3 row exists; no `partyplay.apt` found in the extracted screen tree so far | Not routed; screen asset/template lookup needed |

These candidate mappings are inventory leads, not verified native dispatch. Do
not send a row to a similarly named movie until checking the TU3 screen table,
`sub_826004A8` branch and its `OpenScreen`/FE state target. The user asked for
all submenus; cover each row/action and any nested settings/list selectors, not
just the one easiest screen. Every screen should use its original movie and
related controls/assets, and expose clearly disabled/unavailable actions when
the renderer lacks the source service/data instead of fabricating a successful
transition.

## Sub-option data clue

`private/menu/tu3-mapped.bin` has the real TU3 row table. The native table's
`sub_option_kind` field is `-1` for ordinary rows; observed other kinds include
`EnterSkatePark=0`, `HostOptions=2`, `SkateReel=3`. The APT implementation calls
`GetNumSubOptions`, `GetSubOptionName`, `GetCurrentSubOptionIndex`, then
`menu_picker.AddItem/SetValue/EnableWrap/Update`; the C++ `InitializeSubOption`
currently logs a stub. The complete game-produced option names/state must be
recovered from the XEX handler and relevant data, not guessed from labels.

## Implementation order

1. Recover and record the exact TU3 action/screen mapping for all Career rows
   and the data/callback requirements for each target movie.
2. Add a reusable FE screen-state/return path that preserves crossbar selection,
   menu blur, authored APT timelines, images, controller input, and close/back
   behavior. Keep Challenge Map behavior unchanged.
3. Implement the retail `menu_picker` sub-option path from the exact game option
   provider; retain native titles/icons/highlight/selection behavior.
4. Route every Career row through its actual retail action. For gameplay/mode
   transitions or online rows that cannot run in this renderer, show the game's
   authored/appropriate state with an explicit unavailable action where possible.
5. Compare captures and controller navigation against supplied game references;
   update `docs/rendering/PAUSE_MENU.md` and this inventory as each route is
   verified. Keep generated/extracted assets ignored and local. No GitHub upload,
   commit, or push without explicit user instruction.

## TU3 screen registry extraction milestone (2026-10-27)

Added `CrossbarScreenTemplate` and `CrossbarTables::screen_templates` to the C++
executable-table model. The extractor locates `CrossBar` by its string pointer,
validates the 16-byte screen records (`flag`, `-1`, template string, SWF path),
walks the contiguous registry, and requires the known `ChallengeMap` mapping as a
second anchor. `screen_template(name)` now provides indexed lookup for the FE
router. This reads the already-decrypted, private `tu3-mapped.bin`; no game file
is modified.

A fresh Release build of `build-vulkan-debug/viewer/assets/skate3_assets.vcxproj`
and relink of `build-vulkan-debug/tools/deck_viewer/skate3_deck_viewer.vcxproj`
succeeded. Runtime smoke opened the Career crossbar from the authored assets,
reported 132 registry entries and the following relevant mappings:

- `FreeSkateOption` → `main/freeskate_options.swf`
- `OfflineProfile` → `profile/offline_skateProfile.swf`
- `TeamManagement` → `TeamSkater_Selection/team_management.swf`
- `PartyPlay` → `partyplay/partyplay.swf`

The one-frame run shut down with zero Vulkan validation messages. It verified
registry extraction and menu startup only; it did not exercise any submenu.
Runtime log is ignored at `private/menu-screen-registry.log`.

Archive check using the owned `fedata.big`, `fedynamic.big`, `miscload.big`,
and `miscboot.big` found the first three template movies in fedata/fedynamic.
The `PartyPlay` movie is absent from these four frontend/game archives, so a
native template record alone cannot render it; do not substitute unrelated art.
The Career row-to-template dispatch is still unverified. The next step is to
recover the `sub_826004A8` action branches / FE state ids from TU3, then wire
verified screen routes and their native callback/data requirements.

## Authored movie callback audit (2026-10-27)

Read-only `inspect_apt.py --scripts` audits of the extracted APTs confirm that the candidate movies require substantial runtime data, so simply opening them through `ScreenManager` would not make them functional:

- `main/freeskate_options.swf` contains authored traffic, pedestrian and AI skater selectors, button help, location/skater selectors, and update/input methods. Its visible rows depend on `GetTrafficSetting`, `GetPedestrianSetting`, `GetAISkatersSetting`, and state changes in its `SetState` handler. The movie and CONST/GEO are present; screen-specific source data and native setters still need tracing.
- `TeamSkater_Selection/team_management.swf` expects team/skater data, team logos, editable skater options, profile image loading, and several `Game` callbacks (`GetTeamData`, `GetSelectedTeammateData`, `GetEditSkaterOptions`, `GetNumTeamLogos`, `GetLogoAssetID`, among others). Movie and supporting files are present. It should not be opened with empty stubs as if it were a working submenu.
- `profile/offline_skateProfile.swf` builds stats, personal-best tables, progression groups, milestones, and challenge summaries from profile APIs such as `GetStatsChunk`, `GetPersonalBestChunk`, `GetOverallCareerData`, `GetOverallChallengeData`, and `GetMilestoneDotData`. Movie and supporting files are present; a default profile dataset has not yet been traced.
- Party Play still has a registry entry but its APT is not in the inspected frontend archives. SkateFeed likewise has no verified movie/action route.

These callback names are **RECOVERED from the owned APT constants**; their native implementations and Career-row dispatch targets remain **UNVERIFIED**. The immediate safe implementation boundary is therefore a shared screen lifecycle that reports missing callbacks/data clearly, followed by real data providers and verified row routing. Keep Candidate mappings above provisional.
