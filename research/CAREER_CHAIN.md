# Career chain: PCU Tour -> Shingo's Turn -> skate.Park (2026-11-11)

Status labels: RECOVERED (read from the user's retail data or the TU3 image), INFERRED, PROVISIONAL (HOST stand-in).
Built from the user's own `../data` and `default.xex` + TU3 image (`research/private/tu3/tu3-mapped.bin`, listings with
`work/ppc-listing-build/Release/skate3_ppc_listing.exe`); nothing retail is committed. The base-XEX/TU3 identity caveat stands.

## 1. The chain (RECOVERED, progression.json completion actions)

| Challenge | World (S3MIS020) | ObjectiveFlow | Completion action |
|---|---|---|---|
| `ftl_univ_02` PCU Tour | dist_university | {0,1} | activate `photo_univ_08`, auto sign-up `photo_univ_08` |
| `photo_univ_08` Get Your Trick On | dist_university | {0,1} | activate `film_univ_05`, auto sign-up |
| `film_univ_05` This Is How We Do It | dist_university | {0,1} | activate `ftl_univ_03`, auto sign-up (then `trigger_baton_pass` NIS: not ported) |
| `ftl_univ_03` Shingo's Turn | dist_university | {0,1} | activate `film_univ_09` + the two prog-park teleports, auto sign-up `film_univ_09` (then `trigger_reda_leave` -> `trigger_startpark_intro`: no operations) |
| `film_univ_09` Movin' On Up | dist_startpark_progression | {1,1} | activate `film_skpk_univ_01`, auto sign-up |
| `film_skpk_univ_01` DIY Skate Park | dist_startpark_progression | {1,1} | `tut_skpk_univ_01_stategraph`: rewards `thrasher_single_photo`, `tutorial_single`; activate `photo_univ_05`, `tut_skpk_01`; `meet_photographers` swaps the prog-park teleports for the training-park ones. No auto sign-up. |
| `tut_skpk_01..05` Fun-in-a-box, Connect the Pipes, Hubba Builder, Cat-walking, Make your Mark | dist_startpark_tutorialsignup | {1,1} | each: reward `tutorial_single`, activate the next |

S3MIS020 packs the multi-state graphs (`Events.DeferEventsAndChangeState` followed to `complete`) and
`Unlock.UnlockProgressionReward` (logged as `CAREER_REWARD`; the reward unlock itself is not ported). 38 completion actions are
packed now (13 before).

## 2. Objective group activation (RECOVERED, TU3)

* `challenges.ObjectiveFlow` = attrib key `CE53161A0E754F51` (getter `82C5FEE0`), `tObjectiveFlow {type, count}`, handed to
  `cChallengeObjectivesManager::AddObjectiveChallenge 82C71270` (group +96 type / +100 count).
* `cChallengeObjectiveGroup::ActivateObjectives 82C6D168`: type 0 activates every objective; type 2 the first `count`; any other
  type (1) activates objectives until `count` succeeded and puts any later Enabled/Active one back to Disabled.
* `OnObjectiveCompleted 82C6F7D8` posts `objectivecomplete` then calls `ActivateObjectives` again -> the type-1 missions are
  sequential (one objective live at a time).
* `cChallengeObjective::ActivateObjective 82C75850`: Disabled -> Active when `ActivationMode` (attrib, accessor `82C5FA58`) is 0,
  else Enabled; Enabled / Active count as activated; Complete / Failed do not.
* Absent ObjectiveFlow (295 of 420 packed definitions): INFERRED {0,1}, the value the early University missions author explicitly.
* Mode 1 (ScoringBoundary) objectives of the chain have a null boundary: INFERRED to go live at once (the boundary-enter path is not
  ported). Mode 5 stays sequence-gated as before.

Port: `missions/src/objective_runtime.cpp` (`ObjectiveStatus`, `activate`, `activate_group`, `status()`, `group_complete()`).
A definition without an authored group keeps the pre-S3MIS020 probe behaviour (every objective evaluated, never completes).

## 3. Hint callbacks (RECOVERED; corrects MISSION_SYSTEM_AUDIT 2026-11-08)

* The objective list the audit called "FailureObjectives" (`Hash_ECAEB8E619A68AF3`) is read by the `cChallengeObjective` ctor
  `82C726E8` (loop at `82C731A8`) into the objective's +552 list, which only `ExecuteHintObjectives 82C755B8` runs: in order, the
  first callback returning true starts its presentation group (`StartPresentation 82DBACA0`). A hint never fails anything.
* The real FailureObjectives list is key `40D40861DD9A6CC6` (`Num_FailureObjectives 82C5FB90`; `EvaluateFailureObjectives 82C75490`
  scans +408 / +264). It is empty for the whole chain; 16 objectives elsewhere author one; not packed yet.
* `DoFullCompletionTest 82C752A8`: attrib `B053106604767956` == 1 runs hints (+ failures) before the completion predicate, else
  after it while the objective is incomplete. Scripts get the objective's persistent vars (`PushVars 82E93068` by objective key):
  hints and the completion predicate share one `vars` table (authored dependency: DIY Skate Park's `hintObjective0bCompleted`).
* Consequence for the FTL missions: Reda's / Shingo's "fall behind / passing" callbacks are speech hints (event 3), not failures.

Port: one Lua state per objective holding its predicate and hints, one `vars` table; table values allowed in vars (deep copy,
4 levels, for the transaction rollback).

## 4. Presentation events (RECOVERED encoding; INFERRED timing)

`tChallengePresentationEvent` = {type, arg1, arg2}; the args are string-pool offsets into the record's vault
(`raw/db/data/db/challengebanks/main.bin`), 16 = none. S3MIS020 resolves them. ActivationEvents = `E73C9CF0F75A6FCD` (accessor
`82C5F9E8`). The host plays 20 ShowTutorialCalloutHUD (arg2 HAL id), 21 HideTutorialCalloutHUD, 3 SpeechNoWait (speaker, line id:
logged, playback not ported), 4 Wait (arg1 seconds, holds the rest of the group). Others (6, 7, 11, 12, 54, 56, 57, 60, 61, 66, 69 ...)
are logged as not run; 56 / 57 look like the callout's button / gesture rows (`General_Pan`, `Catalog_Select`): not decoded.

## 5. HUD

* Objective card (`hud2/hudobjective2`): row states from the objective status (RECOVERED mapping: Disabled -> DISABLED 4, Enabled ->
  INACTIVE 2, Active -> ACTIVE 3, Complete -> SUCCESS 1, Failed -> FAIL 0; values from the movie constants). `Mission.IsInSkateParkTutorial`
  answers true for StartPark tutorials (INFERRED).
* Tutorial callout (`hud2/hudtutorial`, new `assets::HudTutorialScreen`): RECOVERED from the movie bytecode; PushByte is signed, so
  the show / hide states are SetState(-10) (AdjustHeight + visible) and SetState(-20); SetState(11) fills the text from
  `HUDComponents.GetTutorialHalText()` (the HAL id; the label localizes it from the game's strings: "Coach Frank Says / Set Session
  Marker"). Gesture rows (state 10, `GetTutorialGesturesButtons`) are not filled.
* Central message, end screens (`endchallenge_small` / `challengefailed_small`), distance meter and FTL timer: unchanged.

## 6. Park / DMO natives (PROVISIONAL HOST adapters)

Answered by `MissionHost::native` from a per-tick `MissionWorldView` (main.cpp):
* `DMOs.AddDMOVolumeTester / IsDMOTesterReady / IsDMOInVolume / ReleaseDMOVolumeTester`: the k-th distinct GUID maps to the challenge's
  k-th placed prop. The scripts' GUIDs (e.g. `F79A7482BBF6B7E0`, `9B3BCF9A03C786CB` for Movin' On Up) sit next to the two
  `DMO_UN_DumpsterClosed` names in the compressed `missions.big tut_univ_01/cSim_Global.xsf` record, a field the mission-DMO export
  does not decode; the script tests both dumpsters the same way, so the order does not matter there.
* `DMOs.IsGrabbingDMO` = the off-board grab/push of a live prop; `IsOverDMO / IsOnDMO(type)`: Sk8::Score::EEntityType values
  (RECOVERED enum: Dumpster 18, Rail 28 ...), prop typing by catalogue name (PROVISIONAL).
* `ObjectDropper.IsInDropper / IsIn{FreeCam,Catalog,Manipulate,GroupSelect,QuickMenu}Mode` from the editor FE mode (E+68),
  `IsHoldingItemOfModelID / IsHighlightingItemOfModelID / GetNumberOfItems* / Get*ItemTerrainID`: held / hovered GodHand items, model
  id = recipe `<mod id>` (`523590938363651` = `0x0001DC3403E38703`).
* `Terrain.IsInVolume(piece, volume)`, `Grind.IsGrindingGUID(id)`: the grind's rail-header spline GUIDs (`GrindOutputFields`
  +224/+232); the DIY rail id `0x2C70170700030023` is the static rail model (INFERRED to equal its rail header GUID).
* Mission props come from the challenge's `missions.big` group: S3MIS020 `asset_group`, INFERRED from the Location locator
  (`tut_univ_01_challengelocator_01` -> `tut_univ_01`).
* Script-referenced trigger volumes missing from the record (they live in the world stream) are joined from `triggers.json` by GUID
  (187 across the bundle).
* Not answered (missing telemetry; the scripts that need them do not advance): `Terrain.Spawn / Lock / LockTerrainPiecesInVolume /
  CullTerrainPiecesInVolume / GetTintColour`, `ObjectDropper.IsLocatorHeightSimilarToSelectedItem / IsOrientationSimilarToSelectedItem /
  IsInVisualCustomization`, `DMOs.IsTemporaryDMOInVolume`, `Dmo.GetGuid`, `WorldScripting.GetSharedVars`. Side-effect requests
  (`SetCatalogFilter`, `SetCachedOrientation`, `Terrain.Lock` ...) are logged (`MISSION_REQUEST`), not applied.

## 7. Travel and pause menu

* Shingo's Continue: the cross-district auto sign-up accepted only a converted `.skate` on disk; it now accepts the district's retail
  world stream (`viewer::map_available`), and enters the stream as the challenge's world (`--world dist_startpark_progression` ->
  `startpark_progression.park`, 251 pieces). The training-park tutorials use `dist_startpark_tutorialsignup` (256 pieces, 3 objects).
* Career Challenge crossbar: Restart Challenge runs `global/restartchallenge` (the challenge again from its start locator); Quit
  Challenge runs `global/abandonchallenge` (no pass, no end screen; the quit speech is not played). Challenge Objectives maps to the
  retail `challenge/challenge_objectives` movie, which is not ported (logged).

## 8. Verification (hidden, muted runs; scratch profile + career sidecar)

`--mission-entry-input FRAME:force_objective|force_complete` is a HOST test hook (TU3's debug `Objectives.ForceObjectiveComplete`
82C61838): it completes the live objective and everything after it runs as a predicate's completion would.
* Fresh profile, University: PCU Tour -> Get Your Trick On -> This Is How We Do It -> Shingo's Turn, each Continue opening the next
  sign-up poster (SignUp.SetAutoSignUp).
* Shingo's Continue travels to Start Park (`dist_startpark_progression`) and opens Movin' On Up's poster.
* Start Park: Movin' On Up objectives activate one at a time with their callouts; Continue -> DIY Skate Park -> rewards logged,
  `tut_skpk_01` activated; Fun-in-a-box in its own park world completes and activates `tut_skpk_02`.
* Screenshots: the objective card (active / disabled rows), the Coach Frank callout, the Career Challenge pause menu.
* `skate3_mission_tests` (flow, hints, host natives, force, retail-bundle walk through Movin' On Up) pass.
* Not verified by hand: real gameplay completion of each objective (following Reda / Shingo, pushing the dumpster, the editor steps),
  callout gesture rows, speech.

## 9. Open items

1. Park tutorials: `Terrain.Spawn` and the locator-based dropper checks need the DIST_StartPark global locators at run time.
2. Challenge Objectives screen (`challenge/challenge_objectives`).
3. Speech playback (event 3), the callout's button rows (56/57), the unnamed event types, the NIS transitions.
4. Real FailureObjectives (`40D40861DD9A6CC6`) for the 16 objectives that author them.
5. Retail tutorials end in `show_results` (OwnedItHUD 3.5 s) rather than the film end screen; the host uses the film end screen.
6. The mission-DMO GUID join (section 6) needs the undecoded tDMOData field.
