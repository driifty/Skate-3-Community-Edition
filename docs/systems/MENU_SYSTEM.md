# Menu and frontend system

Knowledge checkpoint: 27 October 2026. This explains the recovered menu model
and current implementation. Menu development is not being resumed by writing
this guide. [Detailed renderer evidence](../rendering/PAUSE_MENU.md) and
[submenu investigation](../../research/PAUSE_MENU_SUBMENUS.md).

## Three layers determine a working menu

The pause crossbar combines executable tables, authored frontend movies and
native game services. Tables determine available categories/items for a mode.
Movies determine appearance, animation, selection presentation and script calls.
The frontend host supplies navigation, screen state, progression/profile values
and actions. A correct icon and title do not establish a functional action.

The current C++ menu uses the original `main/core_menu` movie, identified by the
`CrossBar` screen template. `CrossbarTables::extract` reads executable-backed
items/categories and mode information; `CrossbarScreen` supplies native ports of
relevant script behavior. `AptPlayer`/`AptInstance` replay authored timelines and
`apt_script.cpp` executes supported script behavior for the Challenge Map path.
`viewer/examples/pause_menu_host.hpp` connects this frontend to the playtest.

## Mode, category, row and screen are different identifiers

A crossbar mode describes a gameplay context such as Career or Free Play. A
category is a tab in that mode. A row identifies a selectable action. A screen
template names a loadable movie. The row's action handler decides which frontend
state or gameplay operation follows selection; row and movie names alone do not
establish that dispatch.

Career has five recovered tabs: singleplayer, multiplayer, create, learn and
options. Its Main rows are Challenge Map, Edit Skaters, offline skate.Profile,
Call Skater, skate.Feed, Free Play and Party Play. Original internal identifiers
and localized labels remain in the executable/data; use those rather than
reconstructing labels or ordering by hand. The supplied purple reference capture
has a color mod; the decoded original icon/plate art is steel-blue/grey.

The HUD export now retains 133 canonical screen-registry records, beginning at
mapped VA `0x8302F1A8`: name pointer, movie pointer, flags, sentinel. Earlier
menu extraction reported 132 entries from an anchored/shifted record view.
These are different extraction checkpoints, not evidence that a submenu was
implemented. Prefer the canonical raw registry when investigating coverage and
retain the existing C++ extractor's explicit validation requirements.

## Authored lifecycle

The recovered crossbar flow is:

1. OpenScreen constructs the movie; registration plays its intro.
2. The intro stops and signals IntroComplete; the host requests InitialiseMenu.
3. InitializeMenu fills tabs/rows and plays the authored animate-in sequence.
4. Navigation changes selection/category, then refreshes the appropriate state.
5. Close plays outro; OutroComplete allows screen destruction.

For core_menu the documented stops/transitions are intro frame4, animate-in
frames5–34 and outro frames35–46. These belong to that movie, not a universal
frame schedule for every screen. Playback must respect each movie's stored frame
duration and each instance's play/stop state. Backward jumps rebuild timeline
state while preserving surviving instances as supported by the current player.

The host also maintains a frontend state stack. Opening Challenge Map closes the
crossbar presentation and pushes the map frontend state; Back pops it and
reopens the crossbar with selection retained. Pause blur remains active during
the transition. Destroying a movie and leaving gameplay pause are separate events.

## Rendering lessons from the broken menu

The striped icons had a concrete texture-decoding cause: untiled RX2 rows must
use the fetch constant's row pitch. Reading only tightly packed visible-width
rows sampled the wrong bytes. Preserve the original fetch metadata and decoded
art rather than redrawing the icons.

Layout comes from authored placements and script behavior. The documented
crossbar column uses COLUMN_Y225, BASE_SPACING44 and SELECT_MARGIN9; selection
help and highlight animate through color transforms. Text layout needs original
bitmap font metrics, wrapping, alignment and dynamic width. The breadcrumb uses
measured text width, so a font/layout error shifts neighboring elements too.

Some font choices remain inferred: the bold advance adjustment, Flash-style
text gutter/em conversion and missing-family fallback. They must not become
undocumented claims about the native renderer.

Pause darkness/blur is a scene pass before the frontend. The recovered blur ramp,
shader weights and tint are partly implemented, but original target resolution
and a possible extra pass remain unresolved. Matching average darkness does
not establish matching softness. The dimmer movie and pause scene blur are
separate mechanisms; the crossbar currently leaves its dimmer off by default.

## Current routes and missing contracts

| Feature | What exists | Remaining boundary |
| --- | --- | --- |
| Crossbar | Original rows/icons, navigation and lifecycle | Save-driven values, some input/sub-option behavior and full parity |
| Challenge Map | Original movie/map/legend; local University mission listing, selected CIC details and Teleport host flow | Native filters/unlocks/save gating, marker projection and travel admission remain pending; see research/MISSION_ENTRIES.md |
| Edit Skaters | TeamManagement registry mapping and owned team-management movies | Exact row dispatch and team/skater/logo/edit callbacks |
| Offline profile | OfflineProfile mapping and owned profile movie | Exact dispatch and stats/personal-best/progression data |
| Free Play | FreeSkateOption mapping and owned options movie | Exact dispatch, state-dependent rows and traffic/pedestrian/AI setters |
| Call Skater | Candidate team/skater assets | Actual frontend route and roster/mode provider |
| skate.Feed | Crossbar row | Verified action/movie/service path |
| Party Play | Registry mapping | Movie absent from the four inspected frontend archives; dispatch still unverified |

Only Challenge Map is routed by the current crossbar select implementation;
other rows report `state not ported`. Available movies must not be described as
working submenus. Party Play's four-archive search is narrower than the later
HUD missing-import scan; no broader absence claim has been established here.

The authored team movie names callbacks such as GetTeamData and
GetSelectedTeammateData. The profile movie requests statistics, personal bests,
career summaries and milestones. Free Play asks for traffic/pedestrian/AI
settings. Those names are recovered script expectations; native signatures,
return structures and effects still require tracing.

Sub-options are a second unfinished path. The APT asks for option count, names
and current index, then uses menu_picker to add/select/wrap items. The C++
InitializeSubOption remains a stub. Executable row kinds include ordinary -1
and special kinds for EnterSkatePark, HostOptions and SkateReel; full option
providers are not yet recovered.

## Practical continuation

Recover Career row dispatch through validated native crossbar references and
frontend state targets before routing candidate movies. The earlier lead
`sub_826004A8` has been withdrawn: supplied annotations place it inside CaC
GetStringValue, with function-boundary confirmation in the original .pdata. Then recover each
movie's callback contract, implement the real provider and preserve intro/outro,
Back and selection state. Challenge Map listings should draw from parsed mission
map-listing/progression data plus runtime career state, not fabricated entries.

Historical flow tests and startup captures establish only their stated paths.
Online services, sounds, park modes and unavailable original assets remain
separate gaps. The current guides do not claim a newly rebuilt or tested menu.

The [symbol inspection](../../research/PARTIAL_DEBUG_SYMBOLS.md) now provides
ChallengeMapCmdTranslator and FreeSkateOptionCmdTranslator method leads and
frontend type/member names. Their existence does not complete row dispatch or
establish compatible runtime data structures.
