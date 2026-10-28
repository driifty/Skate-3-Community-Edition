# Recovered frontend, HUD and mission systems

Knowledge checkpoint: 27 October 2026. Read these guides before implementing
features from the parsed data. They explain the relationships and current C++
boundaries; the research reports retain extraction counts, addresses and checks.

| Guide | Explains |
| --- | --- |
| [HUD and tricks](HUD_SYSTEM.md) | Authored HUD assets, scoring records, trick IDs, script/native boundary and renderer requirements |
| [Menus](MENU_SYSTEM.md) | Crossbar data, screen lifecycle, submenu routing, callbacks and known rendering defects |
| [Missions](MISSION_SYSTEM.md) | Vault/schema records, inheritance, challenge graphs, Lua, progression and spatial data |

## How the systems fit together

Menus and HUD share frontend asset formats. An APT movie contains characters,
timelines, text definitions and script actions; companion files provide constants,
geometry, textures and fonts. Loading this art is one layer. A screen manager,
script execution and game-data callbacks supply the behavior and changing values.

Mission data supplies challenge definitions, objective/stategraph references,
logic and progression relationships. The Challenge Map is a concrete connection:
its movie can render, but its list entries and icons require map-listing logic,
attribute records and career state. The pause progression banner and profile
screen likewise need career/profile values. Parsing those records makes them
inspectable; a runtime still has to evaluate them and publish the correct values.

The trick display has a similar boundary. We recovered native trick IDs, matching
scoring records, localized labels and authored display scripts. Gameplay must
still decide which event occurred, compute its score/context, and deliver the
correct calls to the movie. The complete live event path is not yet established.

## Reading evidence correctly

**RECOVERED** means directly observed original bytes, typed records, script names
or an implemented path with the stated verification. **INFERRED** means a role or
relationship supported by clues/reference research but not fully established in
the native implementation. **PROVISIONAL** means a host choice used to make the
current playtest run. Passing parser checks establishes data agreement within
the compared scope; it does not establish Xbox runtime or hardware parity.

The mapped image is the supplied candidate used for TU3 research. Its original
base-XEX/TU3 media/signature identity remains unresolved. Do not transfer an
address to a different executable without checking its identity.

## Where to look

- [HUD evidence](../../research/HUD_DATA.md) and local `private/hud-data/README.md`.
- [Mission evidence](../../research/MISSIONS.md) and local `private/mission-data/README.md`.
- [Menu inventory](../../research/PAUSE_MENU_SUBMENUS.md) and
  [renderer/lifecycle detail](../rendering/PAUSE_MENU.md).
- [Current handoff](../../HANDOFF.md) for active work and newer checkpoints.

Original extracted assets, source strings, bytecode/disassembly, tables and
database exports remain in ignored private directories. These guides contain
explanations and links rather than copies of proprietary payloads. Nothing in
this documentation task authorizes a commit or upload.

New evidence: [supplied partial debug symbols](../../research/PARTIAL_DEBUG_SYMBOLS.md)
provides type/member spellings and native callback leads, and corrects the old
menu-dispatch address and three trick-export aliases. Read its coverage limits
before using transferred annotations or enums.
