> 2026-10-29 correction: native textHeight returns scaled **Ascent**, not LineHeight. The old blank-literal fix remains valid, but its historical “font-line height” description below was imprecise. See [MENU_BUTTON_LAYOUT.md](MENU_BUTTON_LAYOUT.md) for recovered getter/header addresses and the shared footer alignment fix.

# Challenge categories and career progression

Evidence checkpoint: 2026-10-28. Target is Skate 3 Xbox 360 TU3. The unresolved base-XEX/TU3 identity/signature warning still applies. RECOVERED means present in the supplied data/bytecode; INFERRED means a binding or runtime interpretation awaiting native confirmation. No Xbox hardware comparison has been completed.

## Categories used by the Challenge Map

The host executes the original map_filter Lua source against each mission's original ChallengeType and MapCategoryTags. It does not classify by filename prefixes. The numeric-to-name bindings below are INFERRED from original templates and the filter predicates, rather than a fully decoded native enum registration.

| Menu family | Type | Gameplay contract / evidence |
| --- | --- | --- |
| Training | 0 | Tutorial instruction/goal stategraphs; Pro-tagged entries excluded by the original filter. |
| Films | 7 | Authored trick, line and volume objectives; sequence and time requirements belong to the individual challenge. |
| Photos | 38 | A requested shot/trick at an authored obstacle; distinct photo stategraph. |
| Deathraces | 19 | Race through the authored course and finish ahead of opponents. |
| 1-Up | 32 | Score contest with its own 1up stategraph; turn limits and score comparisons still need native execution verification. |
| Own the Spot | 9 | Beat the spot's sequence-score target. Entry volume detection alone never awards ownership. All 16 career spots are included; online battles and debug entries are separate. |
| Own the Lot | 52 | Complete the area's collection of activities; distinct from one sequence-score spot. |
| Follow the Leader | 23 | Follow the named skater along the route; distance/failure rules belong to the challenge. |
| Hall of Meat | 31 | Authored bail/body/score goals using the dedicated stategraph. |
| Street / Tranny contests | 8 / 15 | Multi-round contest structure; individual formats and round rules are data-driven. |
| S.K.A.T.E. | 4 | Dedicated skate stategraph, not a generic photo or sequence objective. |
| Team promotional | 37 / 39 | Anywhere photo / film definitions; separate from fixed-obstacle Photos and Films. |

Pros and Getting Started are **tags**, not separate numerical challenge types. Original Film and Photo filters exclude both tags. For example, Josh Kalis - Film belongs to Pros, and This Is How We Do It belongs to Getting Started. Domination (51) and Spot Battle (53) are separate multiplayer families; they are not missing career Own the Spots.

The EA-published [Xbox 360 manual](https://www.gamesdatabase.org/Media/SYSTEM/Microsoft_Xbox_360/Manual/formated/Skate_3_-_2010_-_Electronic_Arts.pdf), challenge section, independently describes race, photo, film, follow, lot and contest formats. The [official EA product description](https://careers.ea.com/games/skate/skate-3) confirms board sales as career progression and cooperative career play. Those sources corroborate broad behavior; local game records determine IDs, classification and predicates.

## Progression evidence recovered

Run `python tools/mission_data/research_challenges.py` from the checkout. It indexes 493 challenge definitions, 53 filters, 1,369 progression records, 53 groups, 248 decoded handlers and 204 progression actions. The resulting 285 activation/deactivation links are a static index, not an evaluated career schedule. All proprietary payloads and the complete per-mission report stay under ignored `private/missions/research/`.

- `AVAILABILITY.md` lists each mission's title, district, tags, group memberships and incoming literal activation/deactivation calls, including handler, instruction PC and control-flow warning.
- `availability.json` provides the same evidence for tools.
- `progression-actions.json` retains original action/stategraph associations and raw typed Observatory trigger words.
- `progression-handlers.json` records source hashes and literal calls. The scanner is not a control-flow decompiler; branched prototypes require manual/native confirmation.

RECOVERED examples (these describe calls at **state entry**, not proof of completion requirements):

| Original handler state entry | Activation call target |
| --- | --- |
| starting_stategraph / initial (also public variant) | tut_sksc_01, Riding On 4 Wheels |
| ftl_univ_02 / initial | photo_univ_08, Get Your Trick On |
| photo_univ_08 / initial | film_univ_05, This Is How We Do It |
| ftl_univ_01_stategraph / initial | film_univ_03, Josh Kalis - Film |
| photo_anyw_11_stategraph / challenge_activation (also press variant) | race_univ_01, Campus Cruiser |
| tut_sksc_int_stategraph / initial | skateschool_hard group |

The scripts pass true/false to activation calls. Their native argument meanings remain unresolved and must not be guessed. Membership of `early_game_all` alone does not establish starting availability. Own the Spot discovery/ownership is a separate flow: failure to find an ActivateChallenge call does not mean a spot starts unlocked.

Reward unlocks must be distinguished from mission unlocks. The action named `film_1_unlock_complete` references a films_all trigger with tail words 0 and 6, but its handler unlocks reward path_film_1 (a bowler hat). Calling that a six-film mission gate would be incorrect. Observatory trigger enum/comparison semantics are still raw; no arbitrary board-sales thresholds have been introduced.

Native prerequisite evidence: symbolized ActivityUtils::EvaluateActivitiesForPrereqs at 0x82BD2668 is called from signup-manager ReevaluateActivityPrereqs at 0x82D53F70 and consumes an IActivityProgressionInterface. Partial types expose ChallengePrereq levels Unknown/Amateur/Pro and paths Hero/AntiHero/ProgressionFree; the corresponding career/save interpretation is not ported yet.

## Runtime boundary and next implementation

The normal map now starts from the original starting_stategraph activations. In the packed set this exposes PCU Tour and Riding On 4 Wheels, rather than every loaded mission. Locked missions are also rejected by world-marker and map-signup admission. All 16 spot definitions remain in the bundle for later discovery/progression; their presence no longer implies starting availability. Completed remains empty until genuine completion and saved ownership are integrated. The bundle contains 157 selected definitions, not all 493 database rows. The full catalog is used explicitly by data-validation tests, not by the normal launch.

To implement retail availability, preserve native order: decode Observatory action conditions and profile counters; execute progression graphs with original callbacks; implement the native admission interface and discovery state; persist inactive/available/owned/killed state; then filter Challenges/Completed and re-evaluate signup through that interface. The new-career and opening completion-action fixtures now pass; later milestone/profile/discovery gates still need decoding. Original objective predicates alone cannot substitute for this pipeline.

Current live scoring, challenge-stategraph scheduling, race opponents and career save/progression are incomplete. A successful teleport or signup is not evidence that a mission can be won.

## Map presentation evidence

Challenges / Completed / Locations are the three root tabs; Own the Spot is a category within Challenges. Category labels, helper descriptions, tabs and bottom button layout use original APT/AS2 assets. The original SetInfo selects Futura Heavy at 20 pixels. Native RenderButton (0x825DF618) uses a 48-unit reference and texture dimensions for the local glyph quad. The map intro is rendered from its original authored frames; the UI regression checks every map-image alpha keyframe at the asset's 16 ms tick, including visible intermediate frames. Full blur/compositing, platform font metrics and frame pacing still require retail video comparison; this is not a claim of 100% hardware parity.


## 28 October: opening availability and footer correction

S3MIS007 adds the original startup activation/action calls and 11 supported single-completion actions, retaining original action IDs, target IDs and bytecode provenance. Packing accepts only terminal, unbranched initial handlers with the supported callback surface; it does not turn the static activation index into unconditional unlocks. `lua_literals.py` is a conservative literal-call scanner, not a general decompiler.

RECOVERED native checks: the ActivateChallenge registration at 0x82311624 points to 0x827D0960, which reads argument1 and calls 0x82C1D7D0 with force=0; the script's second boolean is not read by this binding. The status query 0x82C1D988 searches two completed-status lists and returns2 if absent. Observatory evaluation 0x82C1CA48 dispatches trigger kind2 at 0x82C1CC18 and succeeds when the challenge status is not2. The source PCU/photo handlers activate the next mission and its completion action. The host's isolated progression kernel reproduces those supported operations after an authoritative completion event; signup acceptance and objective-probe booleans never call that kernel. The live mission-completion owner, AI, save state and full Observatory scheduler are still missing. This corrects startup visibility, not the whole playable campaign.

RECOVERED footer issue: APT's textHeight lookup table 0x83045210 maps the property to 0x82E56B98. It returns0 for the genuinely empty-string sentinel, otherwise uses layout metrics. FE callback registration 0x825D392C binds the text-layout constructor through 0x825D6B68 to 0x82CA14D0. The constructor strips the literal marker at 0x82CA15A4, but retains a font-line text height (0x82CA1A7C -> output0x68 at0x82CA1F18). Our early marker removal had incorrectly made the blank literal report0; that moved labels down by half a line in button_menu.SetInfo. The host now preserves blank-literal measurement and the original AS2 positions the footer. A regression checks the authored centering relation and distinguishes '#' from an empty string.

University teleports now sit under the original localized University District category. Children are ordered by English display title instead of attribute-database record order. **INFERRED**: that collation still needs independent native/retail order confirmation; it is not claimed as a proven multi-language sort port. A long-description screenshot also exposed text drawn outside its field viewport; wrapped glyphs now clip to the field bounds and AS2 scroll moves the first visible line. This still needs wider native text-layout comparison.

Native-address correction: older map notes label GetStuffMenuItems as 0x8262DE10. In the currently supplied mapped TU3 image, registration 0x8264A8A8 instead binds GetStuffMenuItems to 0x8264AF28; label formatting is0x8264ACF8. Do not silently reuse old map VAs as current proof. APT script state numbers remain asset-derived. Scalar disassembly is saved privately; generic Capstone VMX128 output is not trusted. IDA headless still exits before script execution; LLVM here lacks a PowerPC backend. A local Capstone wheel was extracted in ignored private/third-party/python for read-only scalar analysis.
