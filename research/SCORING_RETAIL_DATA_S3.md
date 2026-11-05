# Skate 3 retail scoring data, HUD movies and TU3 symbols (research)

Written 2026-11-02. Read-only research. Labels: **CONFIRMED** = read directly from Skate 3 retail data (or the TU3 IDA database);
**INFERRED** = deduced from names, Skate 1/2 sources or value shapes; **UNKNOWN** = not resolved.
Throwaway tools and raw dumps live in `work/scoring/` (git-ignored); no repo source was changed.

## 0. Summary

- CONFIRMED: the gameplay scoring tuning is in `data/big/db.big` -> `data/db/skatercollections.{vlt,bin}` + `skaterschema.{vlt,bin}`
  (the same Attribulator vault the renderer already reads; no second vault is needed). Classes present: `scoring2_general` (1 collection `default`),
  `scoring2_states` (1), `scoring_wipeouts` (1), `scoring_trick` (314 collections = the trick database), `scoring_trickcategory` (9),
  `scoring_tricksubcategory` (69), `scoring_entities` (68), `scoring_tutorial` (39), `trickbook_*`. `scoring_general` (Skate 1) does NOT exist in S3.
- CONFIRMED: the in-game trick/score HUD is `data/fe/source/screens/hud2/trickdisplay2.{apt,const,geo,rx2}` (movie export `__Packages.trickdisplay2`,
  TU3 loads it as `hud2/trickdisplay2.swf`, component name `TrickDisplay`). Related: `homscoring` (Hall of Meat bail scoring), `manualmeter`, `trickanalyser`, `actionoverlay2`, `hudbase` (host that loads the others).
- CONFIRMED: headless IDA 9.5 works on a copy of the database; ~1,800 matching names and ~4,900 matching strings dumped.
- UNKNOWN: about 79 field names in the scoring classes (S3 added or renamed fields) stay `Hash_XXXX`; their values are still listed. The exact runtime formulas
  (code in `Score::ScoringMeter`, `ScoreHolder::EndSequence`, ...) were not read from disassembly.

## 1. How to extract (reproducible)

Paths are relative to the repo root `G:\Skate 3 recomp\skate3-cpp-renderer`.

1. Build helper tools (MSVC, `/MD`, link `build-viewer\assets\Release\skate3_assets.lib`): `work\scoring\build.cmd <name>` (from PowerShell: `& .\build.cmd dump2`).
   - `work/scoring/dump2.cpp`: loads `db.big` with `load_attrib_database`, adds candidate names from env var `CAND=<file>`, prints `full` (schema + own values per collection)
     or `tsv` (one row per collection, inheritance-resolved, one column per schema field). Decodes Float/Int32/UInt32/Bool/Int16/Text/enum/RefSpec/arrays,
     `Sk8::PointNegGraphData8` and `Sk8::Score::ScoreThresholdDataSet`.
   - `work/scoring/dump_all.cpp`: raw dump of every value (hex words) and a `classes` listing (329 classes, `work/scoring/classes.txt`).
   - `work/scoring/bigx.cpp`: extracts BIG entries by substring (`bigx <archive.big> <outdir> <substr>...`).
   - `work/scoring/aptdump.cpp`: `parse_apt` based dumper (characters, fonts, text fields, frame labels, placements with instance names, constant pool).
2. Run: `set CAND=work\scoring\cand2.txt`, then `dump2.exe "G:/Skate 3 recomp/data/big/db.big" full scoring2_general scoring2_states scoring_wipeouts ...` -> `work/scoring/scoring_full.txt`;
   `... tsv scoring_trick` -> `tsv_scoring_trick.tsv`; condensed trick table `tricks_summary.tsv`.
3. Field names: the vault stores only 64-bit lookup8 hashes (EA seed, see ATTRIBULATOR_MATERIALS.md 1.1). Names were recovered by hashing identifiers from
   Skate 1 `sk8generated/.../attribsys/classes/scoring*.h`, the Skate 2 rust scoring crate, and every string and symbol name from the TU3 IDA database (`cand2.txt`, 43k candidates).
   Class and collection names come from `skaterschema_summaryreport.txt`. Names not found in those sources remain `Hash_<key>`.
4. Value decoding: layout values (source 2) are fixed-offset big-endian structs at `layout + field.offset`; inline values (<=4 bytes) are left-aligned in the
   entry u32 (Bool = first byte, Int16 = first two bytes). `PointNegGraphData8` = 80 bytes = `min_x, min_y, max_x, max_y, x[8], y[8]` (piecewise-linear, Skate 1 `util/PointGraph.h`):
   size 80 is CONFIRMED from the schema, field order is INFERRED from the Skate 1 header and plausible data (x ascending).
   `ScoreThresholdDataSet` = 180 bytes = 15 x `{u32 EScoreThresholdType, f32 big, f32 huge}` (INFERRED from size and the 15-entry Skate 2 `EScoreThresholdType` enum).

## 2. Scoring tuning values (values CONFIRMED; names CONFIRMED where not `Hash_`)

A name without `Hash_` was resolved by hash match (CONFIRMED identity); its semantic meaning from the Skate 1 header comment is INFERRED.
Graph format: `bounds(min_x,min_y,max_x,max_y) pts: (x,y) ...`, evaluated piecewise-linear.

### 2.1 `scoring2_general` (class key 349215e2e817703c), collection `default` (the only one)
Skate 1 header: air height/distance and grind distance ranges, manual min speed, duplicate-trick and wipeout penalties, tap-trick and tweak scaling, line timer,
momentum meter (points per second, multipliers, thresholds), big-trick and sketchy-landing thresholds.

Schema:
```
=== CLASS scoring2_general (key 349215e2e817703c)
  FIELD TweakThreshold                               07726116a20d5bf0 EA::Reflection::Float off=0x158 size=4 max=1
  FIELD MinGrindDistance                             0c9277799a2e9de9 EA::Reflection::Float off=0x1a8 size=4 max=1
  FIELD TapTrickPointScalar                          2577df0fce5251e4 EA::Reflection::Float off=0x15c size=4 max=1
  FIELD PointRateScalarVsBaseScore                   263b277f8ca17126 Sk8::PointNegGraphData8 off=0xb4 size=80 max=1
  FIELD MomentumMeterMaxPoints                       28767a5f961c7129 EA::Reflection::Float off=0x178 size=4 max=1
  FIELD Hash_29393DF3CCC7DD23                        29393df3ccc7dd23 EA::Reflection::Float off=0x1ac size=4 max=1
  FIELD MomentumMeterThirdMultiplierPointThreshold   30aae071a7868771 EA::Reflection::Float off=0x160 size=4 max=1
  FIELD Hash_420081C3A296242D                        420081c3a296242d EA::Reflection::Float off=0x188 size=4 max=1
  FIELD MomentumMeterFirstMultiplier                 4752056364ff91fe EA::Reflection::Float off=0x180 size=4 max=1
  FIELD MinimumBankedPointsForBigTrick               4beedca4ad799796 EA::Reflection::Int32 off=0x1a4 size=4 max=1
  FIELD MinAirHorizontalDistance                     4fe4a6d49dc2eb4b EA::Reflection::Float off=0x1c0 size=4 max=1
  FIELD LineTimerMaxPoints                           57478337accfff18 EA::Reflection::Float off=0x1e0 size=4 max=1
  FIELD DuplicateTrickPenalty                        59d91eaabf033a24 Sk8::PointNegGraphData8 off=0x104 size=80 max=1
  FIELD Hash_5B1D5B4F677CAE0D                        5b1d5b4f677cae0d EA::Reflection::Float off=0x184 size=4 max=1
  FIELD Hash_63FEBE7C89F629D0                        63febe7c89f629d0 EA::Reflection::Float off=0x1b8 size=4 max=1
  FIELD MinSideSpeedForSketchyLanding                6dc5982591f80a4c EA::Reflection::Float off=0x1a0 size=4 max=1
  FIELD MinAirHeight                                 7b8c8f71d278822e EA::Reflection::Float off=0x1c4 size=4 max=1
  FIELD MomentumMeterFirstMultiplierPointThreshold   829887d8c24a5b8a EA::Reflection::Float off=0x17c size=4 max=1
  FIELD MomentumMeterPointsPerSecond                 88407506dc9780ed EA::Reflection::Float off=0x170 size=4 max=1
  FIELD Hash_9739773F95059C11                        9739773f95059c11 EA::Reflection::Float off=0x19c size=4 max=1
  FIELD ManualMinSpeed                               acf91a8e58660550 EA::Reflection::Float off=0x1d8 size=4 max=1
  FIELD WipeoutSequencePenalty                       b0b56ff046508506 EA::Reflection::Float off=0x154 size=4 max=1
  FIELD Hash_B19D46D63A0E40B6                        b19d46d63a0e40b6 EA::Reflection::Float off=0x190 size=4 max=1
  FIELD MinAirStepHeight                             b36bc7c74cfcaee3 EA::Reflection::Float off=0x1bc size=4 max=1
  FIELD MaxAirStepHeight                             bc82f7d6def7d942 EA::Reflection::Float off=0x1cc size=4 max=1
  FIELD Hash_BFA1EF35275B3327                        bfa1ef35275b3327 EA::Reflection::Float off=0x18c size=4 max=1
  FIELD Hash_D588009EC03AA21A                        d588009ec03aa21a EA::Reflection::UInt32 off=0x1b0 size=4 max=1
  FIELD MaxGrindDistance                             d981190b0b8c9638 EA::Reflection::Float off=0x1c8 size=4 max=1
  FIELD Hash_DBCBF5C18A92F66C                        dbcbf5c18a92f66c EA::Reflection::Float off=0x1b4 size=4 max=1
  FIELD MomentumMeterThirdMultiplier                 dc0c3853f6c5fc2e EA::Reflection::Float off=0x164 size=4 max=1
  FIELD MomentumMeterMinSequenceScore                e36197bfc8ea1cad EA::Reflection::Float off=0x174 size=4 max=1
  FIELD Hash_E4F1A7B85E6528E3                        e4f1a7b85e6528e3 EA::Reflection::Float off=0x194 size=4 max=1
  FIELD Hash_ED96AA62C183874E                        ed96aa62c183874e Sk8::Score::ScoreThresholdDataSet off=0x0 size=180 max=1
  FIELD MaxAirHeight                                 f12eda48314aa7dc EA::Reflection::Float off=0x1d4 size=4 max=1
  FIELD MomentumMeterSecondMultiplier                f4993a13ed7b44c1 EA::Reflection::Float off=0x16c size=4 max=1
  FIELD MaxAirHorizontalDistance                     f81b9f73dd23e50a EA::Reflection::Float off=0x1d0 size=4 max=1
  FIELD MomentumMeterSecondMultiplierPointThreshold  fb8408a15c17a9d4 EA::Reflection::Float off=0x168 size=4 max=1
  FIELD Hash_FBFCD022A138FD8D                        fbfcd022a138fd8d EA::Reflection::Float off=0x198 size=4 max=1
  FIELD LineTimerPointsPerSecond                     fe02a45231f7b06a EA::Reflection::Float off=0x1dc size=4 max=1
```

Values:
```
--- scoring2_general.default (parent -)
    TweakThreshold = 0.25
    MinGrindDistance = 0
    TapTrickPointScalar = 0.3
    PointRateScalarVsBaseScore = bounds(0,0,1000,5) pts: (20,0.5) (40,1) (60,1.5) (80,2) (100,2.25) (150,2.5) (520,4) (1000,5)
    MomentumMeterMaxPoints = 801
    Hash_29393DF3CCC7DD23 = 10
    MomentumMeterThirdMultiplierPointThreshold = 800
    Hash_420081C3A296242D = 1800
    MomentumMeterFirstMultiplier = 1.5
    MinimumBankedPointsForBigTrick = 50
    MinAirHorizontalDistance = 0
    LineTimerMaxPoints = 400
    DuplicateTrickPenalty = bounds(0,0,127,1) pts: (0,1) (1,0.5) (2,0.25) (3,0.125) (4,0.06125) (10,0.06125) (15,0.06125) (127,0.06125)
    Hash_5B1D5B4F677CAE0D = 280
    Hash_63FEBE7C89F629D0 = 100
    MinSideSpeedForSketchyLanding = 0.5
    MinAirHeight = 0
    MomentumMeterFirstMultiplierPointThreshold = 50
    MomentumMeterPointsPerSecond = 100
    Hash_9739773F95059C11 = 1000
    ManualMinSpeed = 2
    WipeoutSequencePenalty = 0
    Hash_B19D46D63A0E40B6 = 12
    MinAirStepHeight = 0
    MaxAirStepHeight = 5
    Hash_BFA1EF35275B3327 = 10
    Hash_D588009EC03AA21A = 30
    MaxGrindDistance = 20
    Hash_DBCBF5C18A92F66C = 15
    MomentumMeterThirdMultiplier = 3
    MomentumMeterMinSequenceScore = 799
    Hash_E4F1A7B85E6528E3 = 16
    Hash_ED96AA62C183874E = {type=0 big=10 huge=60} {type=1 big=10 huge=20} {type=2 big=3 huge=6} {type=3 big=4 huge=8} {type=4 big=7 huge=10} {type=5 big=7 huge=10} {type=6 big=10 huge=20} {type=7 big=4 huge=8} {type=8 big=2 huge=5} {type=9 big=5 huge=10} {type=10 big=5 huge=10} {type=11 big=2 huge=7} {type=12 big=2 huge=7} {type=13 big=4 huge=10} {type=14 big=4 huge=10} 
    MaxAirHeight = 5
    MomentumMeterSecondMultiplier = 2
    MaxAirHorizontalDistance = 10
    MomentumMeterSecondMultiplierPointThreshold = 450
    Hash_FBFCD022A138FD8D = 16
    LineTimerPointsPerSecond = 50
```

Unnamed fields (UNKNOWN names; values above): layout offsets 0x188 (1800), 0x184 (280), 0x1b8 (100), 0x19c (1000), 0x190 (12), 0x18c (10), 0x1b0 UInt32 (30),
0x1b4 (15), 0x194 (16), 0x198 (16), 0x1ac (10), and the ScoreThresholdDataSet at 0x0.

Key HUD-relevant numbers (CONFIRMED values): momentum meter max 801 points; multiplier x1.5 at 50 points, x2 at 450, x3 at 800 (min sequence score 799);
momentum gain 100 points per second; line timer 50 points per second up to 400 max points; `MinimumBankedPointsForBigTrick` 50; `TapTrickPointScalar` 0.3;
`TweakThreshold` 0.25; `ManualMinSpeed` 2; `MinSideSpeedForSketchyLanding` 0.5.
`DuplicateTrickPenalty` graph: repeat count 0..4 -> x1, 0.5, 0.25, 0.125, 0.06125 (floor stays 0.06125). `PointRateScalarVsBaseScore` maps 20..1000 to 0.5..5.
The HUD sprite labels `x1`, `x1.5`, `x2`, `x3` (section 4) match these multipliers (labels CONFIRMED; the link is INFERRED).

### 2.2 `scoring2_states` (class key 546c36b656038e04), collection `default`
Schema:
```
=== CLASS scoring2_states (key 546c36b656038e04)
  FIELD AirThresholdFor360PlayerFlips                001bf89d79fa1ccb EA::Reflection::Float off=0x634 size=4 max=1
  FIELD Hash_004A238881254FB5                        004a238881254fb5 Sk8::PointNegGraphData8 off=0x190 size=80 max=1
  FIELD Hash_04A1775CB52A8E4D                        04a1775cb52a8e4d EA::Reflection::Float off=0x604 size=4 max=1
  FIELD AirToFakieBonusScale                         05bbaf2e866e083e EA::Reflection::Float off=0x62c size=4 max=1
  FIELD Hash_092D5E5FDE988D1B                        092d5e5fde988d1b EA::Reflection::Float off=0x678 size=4 max=1
  FIELD Hash_0BA6F149F1462EB0                        0ba6f149f1462eb0 EA::Reflection::Float off=0x680 size=4 max=1
  FIELD AirFromManualBonusScale                      123e054e8895cafe EA::Reflection::Float off=0x68c size=4 max=1
  FIELD PowerslideTimeScore                          130b361b9e4d9369 Sk8::PointNegGraphData8 off=0x50 size=80 max=1
  FIELD ManualTimeScore                              156f53f56e861668 Sk8::PointNegGraphData8 off=0xa0 size=80 max=1
  FIELD Hash_16CB3F5D3D560676                        16cb3f5d3d560676 EA::Reflection::Float off=0x654 size=4 max=1
  FIELD GroundGrabTimeScore                          198f48320ebb7c3a Sk8::PointNegGraphData8 off=0x1e0 size=80 max=1
  FIELD Hash_1CA631042D292121                        1ca631042d292121 EA::Reflection::Float off=0x600 size=4 max=1
  FIELD Hash_1F647002596E4157                        1f647002596e4157 Sk8::PointNegGraphData8 off=0x550 size=80 max=1
  FIELD AirHeightToPeak                              205c814aa3aca8d4 Sk8::PointNegGraphData8 off=0x410 size=80 max=1
  FIELD AirThresholdFor180Spins                      25b11e405c140e61 EA::Reflection::Float off=0x63c size=4 max=1
  FIELD Hash_2B55A2C725912CBF                        2b55a2c725912cbf EA::Reflection::Float off=0x674 size=4 max=1
  FIELD Hash_2BE55EDC393F3D9B                        2be55edc393f3d9b EA::Reflection::Float off=0x644 size=4 max=1
  FIELD Hash_2D52116C69E3E1BE                        2d52116c69e3e1be Sk8::PointNegGraphData8 off=0x500 size=80 max=1
  FIELD GrindMomentumCountdown                       391821526c05a7f1 EA::Reflection::Float off=0x614 size=4 max=1
  FIELD Hash_3A444577C4D4661E                        3a444577c4d4661e EA::Reflection::Float off=0x5f4 size=4 max=1
  FIELD Hash_3BD67FAE1E671F26                        3bd67fae1e671f26 EA::Reflection::Float off=0x64c size=4 max=1
  FIELD AirThresholdFor360BoardFlips                 40e8618821693cd3 EA::Reflection::Float off=0x638 size=4 max=1
  FIELD Hash_44746535286E1613                        44746535286e1613 EA::Reflection::Float off=0x67c size=4 max=1
  FIELD GroundTrickMomentumCountdown                 4bea9c285a3cda06 EA::Reflection::Float off=0x60c size=4 max=1
  FIELD Hash_5A2D1476F08690EC                        5a2d1476f08690ec EA::Reflection::Float off=0x630 size=4 max=1
  FIELD AirPlayerSpin                                5a756d4b3a5036dd Sk8::PointNegGraphData8 off=0x370 size=80 max=1
  FIELD AirToSketchyLandingPointScale                62b9c3daa846e240 EA::Reflection::Float off=0x620 size=4 max=1
  FIELD AirFromGrindBonusScale                       63e61d37475e6ab9 EA::Reflection::Float off=0x690 size=4 max=1
  FIELD RevertPoints                                 66216d696eead314 EA::Reflection::Float off=0x5f0 size=4 max=1
  FIELD Hash_67EBCA6DBB3EE9F1                        67ebca6dbb3ee9f1 EA::Reflection::Float off=0x658 size=4 max=1
  FIELD AirPointsPerFlip                             694410fc8d57e794 EA::Reflection::Float off=0x640 size=4 max=1
  FIELD ManualDistScore                              6da2dfa9c8e3d863 Sk8::PointNegGraphData8 off=0xf0 size=80 max=1
  FIELD AirToGrindBonusScale                         77dd0728b4736957 EA::Reflection::Float off=0x628 size=4 max=1
  FIELD Hash_7E17CC5298BBA36E                        7e17cc5298bba36e Sk8::PointNegGraphData8 off=0x4b0 size=80 max=1
  FIELD AirTotalHeightGain                           8c24cf7b8227b348 Sk8::PointNegGraphData8 off=0x320 size=80 max=1
  FIELD PoweslideDistScore                           8d544250d732b9a8 Sk8::PointNegGraphData8 off=0x0 size=80 max=1
  FIELD Hash_91529F3BD9F4DD25                        91529f3bd9f4dd25 Sk8::PointNegGraphData8 off=0x5a0 size=80 max=1
  FIELD AirFromStationaryBonusScale                  945369ebd1e9a062 EA::Reflection::Float off=0x688 size=4 max=1
  FIELD AirGrabTimeScore                             94f7b93068fe6fb1 Sk8::PointNegGraphData8 off=0x460 size=80 max=1
  FIELD Hash_9C9EFF9DB25BF70A                        9c9eff9db25bf70a Sk8::PointNegGraphData8 off=0x140 size=80 max=1
  FIELD AirLaunchMinGroundSpeedForNonStationary      ab8eacf72b291746 EA::Reflection::Float off=0x66c size=4 max=1
  FIELD AirFromFakieBonusScale                       ac54de5c98b5dfad EA::Reflection::Float off=0x694 size=4 max=1
  FIELD Hash_AD14550EFF3920DE                        ad14550eff3920de EA::Reflection::Float off=0x608 size=4 max=1
  FIELD AirToManualBonusScale                        b0d7a3876d2d274e EA::Reflection::Float off=0x624 size=4 max=1
  FIELD Hash_B26A66F7634E760E                        b26a66f7634e760e EA::Reflection::Float off=0x5f8 size=4 max=1
  FIELD GrindLineCountdown                           b3c69aaf221f34f9 EA::Reflection::Float off=0x618 size=4 max=1
  FIELD AirHorizontalTravel                          b552fb2712a897d6 Sk8::PointNegGraphData8 off=0x3c0 size=80 max=1
  FIELD Hash_BA0B9725B1F7ABA7                        ba0b9725b1f7aba7 EA::Reflection::Float off=0x65c size=4 max=1
  FIELD AirMomentumCountdown                         bc91e9c84e099f2c EA::Reflection::Float off=0x664 size=4 max=1
  FIELD MaxSecondsGroundSequenceMaintainsLine        bfda1a507e2e55a1 EA::Reflection::Float off=0x5fc size=4 max=1
  FIELD AirLineCountdown                             c33e4aa507a2cb4c EA::Reflection::Float off=0x668 size=4 max=1
  FIELD AdditionalMinTrickTimeForTappedGrabTransitions c4bdc0cd02c83a58 EA::Reflection::Float off=0x698 size=4 max=1
  FIELD Hash_C5BEC05471041171                        c5bec05471041171 EA::Reflection::Float off=0x660 size=4 max=1
  FIELD GrindTimeScore                               d7fbbd6e5e1edf37 Sk8::PointNegGraphData8 off=0x280 size=80 max=1
  FIELD AirToSwitchedBonusScale                      e2afe1b06292209d EA::Reflection::Float off=0x61c size=4 max=1
  FIELD Hash_E5897F067B3C4F77                        e5897f067b3c4f77 EA::Reflection::Float off=0x670 size=4 max=1
  FIELD GrindLengthScore                             e78edec321055e09 Sk8::PointNegGraphData8 off=0x2d0 size=80 max=1
  FIELD AirFromSwitchBonusScale                      ee42ba52a1313fdb EA::Reflection::Float off=0x684 size=4 max=1
  FIELD Hash_F1F451420D10D2C5                        f1f451420d10d2c5 EA::Reflection::Float off=0x648 size=4 max=1
  FIELD Hash_F577378023AADAA2                        f577378023aadaa2 EA::Reflection::Float off=0x650 size=4 max=1
  FIELD GroundTrickLineCountdown                     f813b960d0450300 EA::Reflection::Float off=0x610 size=4 max=1
  FIELD GroundGrabDistScore                          f94c77a0fb410fe3 Sk8::PointNegGraphData8 off=0x230 size=80 max=1
```

Values:
```
--- scoring2_states.default (parent -)
    AirThresholdFor360PlayerFlips = 179
    Hash_004A238881254FB5 = bounds(0,0,10,1000) pts: (0,0) (3.5,0) (4,100) (5,200) (7,400) (8,500) (9,600) (10,700)
    Hash_04A1775CB52A8E4D = 0.2
    AirToFakieBonusScale = 1
    Hash_092D5E5FDE988D1B = 2
    Hash_0BA6F149F1462EB0 = 3
    AirFromManualBonusScale = 1.1
    PowerslideTimeScore = bounds(0,0,6,250) pts: (0.03440367,0) (0.6674312,0) (1.548165,0) (2.305046,0) (3.619266,0) (4.266055,0.8928571) (5.298165,0) (6,0)
    ManualTimeScore = bounds(0,0,10,250) pts: (0.1,250) (0.100001,0) (2.534405,0) (4.34633,0) (5.940368,0) (7.763762,0) (9.162843,0) (10,0)
    Hash_16CB3F5D3D560676 = 1.15
    GroundGrabTimeScore = bounds(0,0,6,5) pts: (0.006880734,0) (0.75,0) (1.5,0) (2.394495,0) (3.433486,0) (4.623853,0) (5.373853,0) (6,0)
    Hash_1CA631042D292121 = 4
    Hash_1F647002596E4157 = bounds(0,0,20,1000) pts: (0,0) (2,0) (3,50) (4,100) (5,150) (6,200) (8,300) (20,900)
    AirHeightToPeak = bounds(0,0,12,500) pts: (0,0) (2.99,0) (3,50) (4,100) (6,200) (8,300) (10,400) (12,500)
    AirThresholdFor180Spins = 80
    Hash_2B55A2C725912CBF = 2
    Hash_2BE55EDC393F3D9B = 1.5
    Hash_2D52116C69E3E1BE = bounds(0,0,20,2000) pts: (0,0) (2,0) (3,50) (4,100) (5,150) (7,250) (8,300) (20,900)
    GrindMomentumCountdown = 0.1
    Hash_3A444577C4D4661E = 1
    Hash_3BD67FAE1E671F26 = 1.5
    AirThresholdFor360BoardFlips = 90
    Hash_44746535286E1613 = 6
    GroundTrickMomentumCountdown = 0.2
    Hash_5A2D1476F08690EC = 1.1
    AirPlayerSpin = bounds(0,0,1260,3500) pts: (0,0) (180,180) (360,360) (540,540) (720,720) (900,900) (1080,1080) (1260,1260)
    AirToSketchyLandingPointScale = 0.9
    AirFromGrindBonusScale = 1.1
    RevertPoints = 10
    Hash_67EBCA6DBB3EE9F1 = 200
    AirPointsPerFlip = 300
    ManualDistScore = bounds(0,0,1000,1000) pts: (0,0) (115.1386,107.1429) (279.3177,267.8572) (501.0661,489.2858) (635.3944,610.7142) (770.7889,750) (895.5224,875) (1000,1000)
    AirToGrindBonusScale = 1.1
    Hash_7E17CC5298BBA36E = bounds(0,0,20,2000) pts: (0,0) (2,0) (3,100) (4,200) (5,300) (7,500) (8,600) (20,1800)
    AirTotalHeightGain = bounds(-12,0,12,500) pts: (-12,500) (-8.379479,319.6429) (-5,150) (-3,0) (0.75,0) (0.76,50) (5.785016,246.4286) (12,500)
    PoweslideDistScore = bounds(0,0,40,1000) pts: (0,0) (2.591743,62.5) (6.30734,176.7857) (9.885322,285.7143) (12.38532,362.5) (14.51835,421.4286) (17.52294,510.7143) (33.07339,1000)
    Hash_91529F3BD9F4DD25 = bounds(0,0,20,1000) pts: (0,0) (2,0) (3,50) (4,100) (5,150) (6,200) (8,300) (20,900)
    AirFromStationaryBonusScale = 0.2
    AirGrabTimeScore = bounds(0,0,4,1500) pts: (0,0) (0.25,40) (0.5,75) (0.75,110) (1,160) (1.5,320) (2,550) (3,1000)
    Hash_9C9EFF9DB25BF70A = bounds(0,0,1,50) pts: (0,0) (0.2052117,0) (0.3745928,0) (0.5374593,0) (0.7133551,0) (0.8355049,0) (0.9136808,0) (1,0)
    AirLaunchMinGroundSpeedForNonStationary = 4
    AirFromFakieBonusScale = 1.25
    Hash_AD14550EFF3920DE = 0.2
    AirToManualBonusScale = 1
    Hash_B26A66F7634E760E = 1
    GrindLineCountdown = 0.05
    AirHorizontalTravel = bounds(0,0,40,500) pts: (0,0) (7,0) (11.4,75) (16.88073,169.6429) (21.69725,257.1429) (26.6055,348.2143) (30.73395,430.3571) (34.44954,500)
    Hash_BA0B9725B1F7ABA7 = 1.15
    AirMomentumCountdown = 0.8
    MaxSecondsGroundSequenceMaintainsLine = 5
    AirLineCountdown = 0.5
    AdditionalMinTrickTimeForTappedGrabTransitions = 0.2
    Hash_C5BEC05471041171 = 100
    GrindTimeScore = bounds(0,0,10,40) pts: (1,40) (1.009174,0) (3.073395,0) (4.231651,0) (6.03211,0) (7.075688,0) (8.818808,0) (10,0)
    AirToSwitchedBonusScale = 1
    Hash_E5897F067B3C4F77 = 2
    GrindLengthScore = bounds(0,0,500,250) pts: (1,0) (2,8.333335) (6,62.5) (14.82225,135.7143) (18.72964,159.8214) (30.94463,181.25) (52.11726,190.1786) (500,220)
    AirFromSwitchBonusScale = 1
    Hash_F1F451420D10D2C5 = 500
    Hash_F577378023AADAA2 = 300
    GroundTrickLineCountdown = 0.2
    GroundGrabDistScore = bounds(0,0,30,10) pts: (0,0) (4.438073,0) (9.426605,0) (13.79587,0) (17.20183,0) (21.12385,0) (25.49312,0) (30,0)
```


### 2.3 `scoring_wipeouts` (Hall of Meat, class key 9e4c471bc6eab615), collection `default`
All field names UNKNOWN (`Hash_`). The PointNegGraphData8 curves map bail metrics (speed, drop distance, air time, bail time, rotation, per-bone damage) to points
(INFERRED from the `homscoring` movie variables `mSpeedThreshold, mDropDistanceThreshold, mAirTimeThreshold, mBailTimeThreshold, mRotationThreshold`).
Structure fields (BoneSet / BodyTweak / EntityCollision) are shown as raw words, layout UNKNOWN:
```
--- scoring_wipeouts.default (parent -)
    Hash_05B6EAA1D6A19CCE = bounds(0,0,6,20000) pts: (0,0) (0.99,0) (1,10000) (2,12000) (3,14000) (4,16000) (5,18000) (6,20000)
    Hash_1D49983B40C59E5A = bounds(0,0,6,20000) pts: (0,0) (0.99,0) (1,1000) (2,3000) (3,7000) (4,11000) (5,16000) (6,20000)
    Hash_1F9B5EA147CBEEE9 = 0(0) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 23(3.222986e-44) 0(0) 1(1.401298e-45) 1056964608(0.5) 500(7.006492e-43) 1088421888(7) 1000(1.401298e-42) 1096810496(14) 0(0) 0(0) 0(0) 0(0) 5000(7.006492e-42) 1101529088(21) 0(0) 0(0) 1(1.401298e-45) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 0(0) 1040187392(0.125) 10(1.401298e-44) 1056964608(0.5) 0(0) 0(0) 0(0) 0(0) 0(0) 0(0) 0(0) 0(0) 0(0) 0(0) 0(0) 0(0) 2(2.802597e-45) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 3(4.203895e-45) 1048576000(0.25) 4294967295(-nan) 0(0) 100(1.401298e-43) 1086324736(6) 250(3.503246e-43) 1091567616(9) 500(7.006492e-43) 1094713344(12) 750(1.050974e-42) 1097859072(15) 0(0) 0(0) 1000(1.401298e-42) 1099956224(18) 3(4.203895e-45) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 4(5.605194e-45) 1048576000(0.25) 2(2.802597e-45) 1040187392(0.125) 100(1.401298e-43) 1091567616(9) 250(3.503246e-43) 1094713344(12) 500(7.006492e-43) 1097859072(15) 0(0) 0(0) 1000(1.401298e-42) 1101529088(21) 0(0) 0(0) 4(5.605194e-45) 4294967295(-nan) 0(0) 5(7.006492e-45) 1048576000(0.25) 4294967295(-nan) 0(0) 3(4.203895e-45) 1040187392(0.125) 100(1.401298e-43) 1091567616(9) 250(3.503246e-43) 1094713344(12) 500(7.006492e-43) 1097859072(15) 750(1.050974e-42) 1099956224(18) 1000(1.401298e-42) 1101529088(21) 0(0) 0(0) 5(7.006492e-45) 4(5.605194e-45) 1040187392(0.125) 10(1.401298e-44) 1048576000(0.25) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 100(1.401298e-43) 1091567616(9) 250(3.503246e-43) 1094713344(12) 500(7.006492e-43) 1097859072(15) 750(1.050974e-42) 1099956224(18) 1000(1.401298e-42) 1101529088(21) 0(0) 0(0) 6(8.407791e-45) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 7(9.809089e-45) 1048576000(0.25) 4294967295(-nan) 0(0) 100(1.401298e-43) 1086324736(6) 250(3.503246e-43) 1091567616(9) 500(7.006492e-43) 1094713344(12) 750(1.050974e-42) 1097859072(15) 0(0) 0(0) 1000(1.401298e-42) 1099956224(18) 7(9.809089e-45) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 8(1.121039e-44) 1048576000(0.25) 6(8.407791e-45) 1040187392(0.125) 100(1.401298e-43) 1091567616(9) 250(3.503246e-43) 1094713344(12) 500(7.006492e-43) 1097859072(15) 0(0) 0(0) 1000(1.401298e-42) 1101529088(21) 0(0) 0(0) 8(1.121039e-44) 9(1.261169e-44) 1048576000(0.25) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 7(9.809089e-45) 1040187392(0.125) 100(1.401298e-43) 1091567616(9) 250(3.503246e-43) 1094713344(12) 500(7.006492e-43) 1097859072(15) 750(1.050974e-42) 1099956224(18) 1000(1.401298e-42) 1101529088(21) 0(0) 0(0) 9(1.261169e-44) 10(1.401298e-44) 1048576000(0.25) 8(1.121039e-44) 1040187392(0.125) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 100(1.401298e-43) 1091567616(9) 250(3.503246e-43) 1094713344(12) 500(7.006492e-43) 1097859072(15) 750(1.050974e-42) 1099956224(18) 1000(1.401298e-42) 1101529088(21) 0(0) 0(0) 10(1.401298e-44) 5(7.006492e-45) 1048576000(0.25) 9(1.261169e-44) 1048576000(0.25) 1(1.401298e-45) 1040187392(0.125) 11(1.541428e-44) 1056964608(0.5) 0(0) 0(0) 0(0) 0(0) 0(0) 0(0) 0(0) 0(0) 0(0) 0(0) 0(0) 0(0) 11(1.541428e-44) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 10(1.401298e-44) 0(0) 12(1.681558e-44) 1048576000(0.25) 250(3.503246e-43) 1088421888(7) 500(7.006492e-43) 1092616192(10) 0(0) 0(0) 0(0) 0(0) 1000(1.401298e-42) 1097859072(15) 2000(2.802597e-42) 1103626240(25) 12(1.681558e-44) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 11(1.541428e-44) 1048576000(0.25) 13(1.821688e-44) 1048576000(0.25) 250(3.503246e-43) 1088421888(7) 500(7.006492e-43) 1092616192(10) 0(0) 0(0) 0(0) 0(0) 1000(1.401298e-42) 1097859072(15) 2000(2.802597e-42) 1103626240(25) 13(1.821688e-44) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 12(1.681558e-44) 1048576000(0.25) 22(3.082857e-44) 1048576000(0.25) 250(3.503246e-43) 1088421888(7) 500(7.006492e-43) 1092616192(10) 0(0) 0(0) 0(0) 0(0) 1000(1.401298e-42) 1097859072(15) 2000(2.802597e-42) 1103626240(25) 14(1.961818e-44) 4294967295(-nan) 0(0) 15(2.101948e-44) 1048576000(0.25) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 100(1.401298e-43) 1088421888(7) 250(3.503246e-43) 1092616192(10) 0(0) 0(0) 500(7.006492e-43) 1095761920(13) 750(1.050974e-42) 1098907648(16) 1000(1.401298e-42) 1100480512(19) 15(2.101948e-44) 14(1.961818e-44) 1040187392(0.125) 4294967295(-nan) 0(0) 16(2.242078e-44) 1048576000(0.25) 4294967295(-nan) 0(0) 100(1.401298e-43) 1088421888(7) 250(3.503246e-43) 1092616192(10) 0(0) 0(0) 500(7.006492e-43) 1098907648(16) 750(1.050974e-42) 1100480512(19) 1000(1.401298e-42) 1102053376(22) 16(2.242078e-44) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 17(2.382207e-44) 1048576000(0.25) 15(2.101948e-44) 1040187392(0.125) 100(1.401298e-43) 1092616192(10) 250(3.503246e-43) 1095761920(13) 500(7.006492e-43) 1098907648(16) 750(1.050974e-42) 1100480512(19) 1000(1.401298e-42) 1102053376(22) 0(0) 0(0) 17(2.382207e-44) 4294967295(-nan) 0(0) 22(3.082857e-44) 1048576000(0.25) 4294967295(-nan) 0(0) 16(2.242078e-44) 1040187392(0.125) 100(1.401298e-43) 1092616192(10) 250(3.503246e-43) 1095761920(13) 500(7.006492e-43) 1098907648(16) 750(1.050974e-42) 1100480512(19) 1000(1.401298e-42) 1102053376(22) 0(0) 0(0) 18(2.522337e-44) 19(2.662467e-44) 1048576000(0.25) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 100(1.401298e-43) 1088421888(7) 250(3.503246e-43) 1092616192(10) 0(0) 0(0) 500(7.006492e-43) 1095761920(13) 750(1.050974e-42) 1098907648(16) 1000(1.401298e-42) 1100480512(19) 19(2.662467e-44) 4294967295(-nan) 0(0) 18(2.522337e-44) 1040187392(0.125) 20(2.802597e-44) 1048576000(0.25) 4294967295(-nan) 0(0) 100(1.401298e-43) 1088421888(7) 250(3.503246e-43) 1092616192(10) 500(7.006492e-43) 1095761920(13) 750(1.050974e-42) 1098907648(16) 0(0) 0(0) 1000(1.401298e-42) 1102053376(22) 20(2.802597e-44) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 21(2.942727e-44) 1048576000(0.25) 19(2.662467e-44) 1040187392(0.125) 100(1.401298e-43) 1092616192(10) 250(3.503246e-43) 1095761920(13) 500(7.006492e-43) 1098907648(16) 750(1.050974e-42) 1100480512(19) 1000(1.401298e-42) 1102053376(22) 0(0) 0(0) 21(2.942727e-44) 22(3.082857e-44) 1048576000(0.25) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 20(2.802597e-44) 1040187392(0.125) 100(1.401298e-43) 1092616192(10) 250(3.503246e-43) 1098907648(16) 500(7.006492e-43) 1098907648(16) 750(1.050974e-42) 1100480512(19) 1000(1.401298e-42) 1102053376(22) 0(0) 0(0) 22(3.082857e-44) 17(2.382207e-44) 1048576000(0.25) 21(2.942727e-44) 1048576000(0.25) 13(1.821688e-44) 1048576000(0.25) 24(3.363116e-44) 0(0) 250(3.503246e-43) 1088421888(7) 500(7.006492e-43) 1092616192(10) 0(0) 0(0) 750(1.050974e-42) 1098907648(16) 1000(1.401298e-42) 1100480512(19) 2000(2.802597e-42) 1103626240(25) 23(3.222986e-44) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 0(0) 1065353216(1) 500(7.006492e-43) 1086324736(6) 1000(1.401298e-42) 1094713344(12) 0(0) 0(0) 0(0) 0(0) 5000(7.006492e-42) 1101004800(20) 0(0) 0(0) 24(3.363116e-44) 4294967295(-nan) 0(0) 4294967295(-nan) 0(0) 22(3.082857e-44) 1065353216(1) 4294967295(-nan) 0(0) 1000(1.401298e-42) 1077936128(3) 2500(3.503246e-42) 1084227584(5) 5000(7.006492e-42) 1088421888(7) 0(0) 0(0) 10000(1.401298e-41) 1096810496(14) 0(0) 0(0) 
    Hash_2451424AD330B08F = bounds(0,0,10,15000) pts: (0,0) (4.999,0) (5,750) (5.25,1250) (5.5,2500) (6,5000) (8,10000) (9,15000)
    Hash_2E61C1BB9D8A8A95 = bounds(0,0,4000,15000) pts: (0,0) (179,0) (180,500) (360,1000) (540,1750) (1270.358,4500) (2938.111,8410.715) (4000,11785.71)
    Hash_32B1A3C2961F4E6E = bounds(0,0,50,20000) pts: (0,0) (6.99999,0) (7,750) (10.5,1250) (17.5,2500) (30,5000) (40,10000) (45,10000)
    Hash_36274FBAE087E832 = bounds(0,0,6,20000) pts: (0,0) (0.99,0) (1,1000) (2,3000) (3,7000) (4,11000) (5,16000) (6,20000)
    Hash_6CD9F0CD7675949C = bounds(0,0,4000,15000) pts: (0,0) (719.9,0) (720,750) (1080,1250) (1800,2500) (2520,5000) (3240,10000) (3500,15000)
    Hash_72A3CCC3C75697CD = 0.4
    Hash_8FB03ECD5DA26421 = 9
    Hash_95AE883C533FC1EB = bounds(0,0,10,10000) pts: (0,0) (1,100) (2,300) (3,600) (4,900) (5,2000) (6,3500) (10,10000)
    Hash_96CDCC590988982E = bounds(0,0,4,20000) pts: (0,0) (1.49999,0) (1.5,750) (2,1250) (2.5,2500) (3,5000) (3.1,10000) (3.4,10000)
    Hash_A9B81D5BF44762E4 = bounds(0,0,10,15000) pts: (0,0) (1.25,1000) (2.5,2500) (3.75,4000) (5,6000) (6.25,10000) (7.5,13000) (8.75,15000)
    Hash_B2A997F8579B1998 = bounds(0,0,100,10000) pts: (0,0) (9.9999,0) (10,750) (12.5,2500) (17.5,5000) (20,10000) (45,10000) (50,10000)
    Hash_B7514DE7EBDE9D01 = 0.75
    Hash_C2D28EFB70B37684 = bounds(0,0,50,100) pts: (0,0) (10.9,0) (11,16.78571) (21.41694,41.42857) (28.25733,49.28571) (35.09772,57.5) (42.50814,65.71429) (50,71.42857)
    Hash_D6CB5A9288BE7AC1 = 0.01
    Hash_9C494E9614FA5ED6 = 0.6
    Hash_5717CFCCCA59BD47 = [0(0) 131887(1.848131e-40) 0(0) 1065353216(1) 15(2.101948e-44) 500(7.006492e-43)  | 2(2.802597e-45) 131894(1.848229e-40) 1065353216(1) 0(0) 15(2.101948e-44) 500(7.006492e-43)  | 1(1.401298e-45) 131901(1.848327e-40) 0(0) 3212836864(-1) 15(2.101948e-44) 500(7.006492e-43)  | 3(4.203895e-45) 131908(1.848425e-40) 3212836864(-1) 0(0) 15(2.101948e-44) 500(7.006492e-43) ]
    Hash_D0E1C97AF413A1D3 = [0(0) 0(0)  | 1(1.401298e-45) 500(7.006492e-43)  | 2(2.802597e-45) 1000(1.401298e-42)  | 3(4.203895e-45) 1500(2.101948e-42) ]
    Hash_F54CF3579C22165B = 1000
    Hash_9E620977A93D37BA = [11(1.541428e-44) 500(7.006492e-43) ]
    Hash_96276C7210F1FDD2 = 1000
    Hash_FF1CED9B60B28CDA = [19(2.662467e-44) 2000(2.802597e-42)  | 20(2.802597e-44) 2000(2.802597e-42) ]
    Hash_FC8A190E55A10559 = 1500
```


### 2.4 Trick database: `scoring_trick` (314 collections), `scoring_tricksubcategory` (69), `scoring_trickcategory` (9), `scoring_entities` (68), `scoring_tutorial` (39)
`scoring_trick` schema (CONFIRMED): `BaseScore` (Int32 @0xa0), `TrickDifficulty` (@0x74), `TrickType` (ETrickType @0x70), `ScorableType` (EScorableIDCategory @0x84),
`ScorableID` (EScorableID @0x88), `FakieVariant` / `SwitchVariant` (EScorableID), `SubstituteTrickGroup` (UInt32), `MinTrickTime` (Float @0x8c), `SortingIndex`,
`ControllerGesture`, `TrickName_HAL` / `TrickDescription_HAL` (Text = localisation keys), `TrickButtonInputs` / `TrickButtonInputsGoofy` (arrays of 12-byte `tTrickGuideInputSlot`),
`MenuCategory` (RefSpec -> `scoring_tricksubcategory`), plus audio tiers and trick-guide animation/camera refs (some `Hash_`).
Inheritance: "_class" collections (revert_class, boneless_class, air_class, fingerflip_class, hippyjump_class, footplant_class, flip_class, handplant_class, nocomply_class,
grab_class, grind_class, slide_class, manual_class, latetrick_class, ...) hold defaults; tricks inherit via `parent`.
Enum values (INFERRED from the *_class collections): ETrickType 1 air, 2 flip, 3 fingerflip, 4 grab, 5 grind, 6 handplant, 7 nocomply, 8 manual, 9 slide, 10 hippyjump, 11 revert, 12 boneless, 13 footplant.
ScorableType (EScorableIDCategory, INFERRED): 0 manual/slide, 1 grind, 2 grab, 3 flip, 4 air/other, 6 handplant. TrickDifficulty 0..3 (counts 0:66, 1:60, 2:104, 3:84), meaning UNKNOWN (appears easy to hard).
BaseScore histogram (CONFIRMED): 150x99, 100x40, 50x31, 60x26, 40x25, 0x15, 80x14, 140x12, 20x11, 200x9, 250x8, 300x7, 120x5, 10x4, 225x2, 75x2, 30x2, 275x2.
Files: `work/scoring/tricks_summary.tsv`, resolved TSVs `work/scoring/tsv_scoring_*.tsv`, raw dump `work/scoring/scoring_dump.txt`.

All 314 collections (collection | parent | BaseScore | difficulty | ETrickType | ScorableType | ScorableID | MinTrickTime | name loc key; English text in `loc_resolved.tsv`):
```
revert_class | - | 0 | diff 3 | type 11 | cat 0 | id -1 | min 0 | 
boneless_class | - | 0 | diff 3 | type 12 | cat 4 | id -1 | min 0 | 
air_class | - | 0 | diff 3 | type 1 | cat 4 | id -1 | min 0 | 
fingerflip_class | - | 0 | diff 0 | type 3 | cat 4 | id 0 | min 0 | 
hippyjump_class | - | 0 | diff 3 | type 10 | cat 4 | id -1 | min 0 | 
footplant_class | - | 0 | diff 3 | type 13 | cat 4 | id -1 | min 0.2 | 
flip_class | - | 300 | diff 3 | type 2 | cat 3 | id -1 | min 0 | 
handplant_class | - | 0 | diff 3 | type 6 | cat 6 | id -1 | min 0.2 | 
nocomply_class | - | 0 | diff 3 | type 7 | cat 4 | id -1 | min 0 | 
grab_class | - | 0 | diff 3 | type 4 | cat 2 | id -1 | min 0.2 | 
grind_class | - | 0 | diff 3 | type 5 | cat 1 | id -1 | min 0.2 | 
slide_class | - | 0 | diff 3 | type 9 | cat 0 | id -1 | min 0.4 | 
manual_class | - | 0 | diff 3 | type 8 | cat 0 | id -1 | min 0.2 | 
grindwilly | grind_class | 60 | diff 3 | type 5 | cat 1 | id 47 | min 0.2 | ID_TRICK_GRIND_WILLIE
grindcrooks | grind_class | 40 | diff 3 | type 5 | cat 1 | id 40 | min 0.2 | ID_TRICK_GRIND_KROOKED
grindovercrooks | grind_class | 40 | diff 3 | type 5 | cat 1 | id 43 | min 0.2 | ID_TRICK_GRIND_OVER_KROOKS
grindnose | grind_class | 20 | diff 3 | type 5 | cat 1 | id 42 | min 0.2 | ID_TRICK_GRIND_NOSE
grindfeeble | grind_class | 120 | diff 3 | type 5 | cat 1 | id 41 | min 0.2 | ID_TRICK_GRIND_FEEBLE
grindsmith | grind_class | 120 | diff 3 | type 5 | cat 1 | id 46 | min 0.2 | ID_TRICK_GRIND_SMITH_GRIND
grindsalad | grind_class | 40 | diff 3 | type 5 | cat 1 | id 45 | min 0.2 | ID_TRICK_GRIND_SALAD
grindoverwilly | grind_class | 120 | diff 3 | type 5 | cat 1 | id 44 | min 0.2 | ID_TRICK_GRIND_FEEBLE_WILLIE
hardflip | flip_class | 225 | diff 2 | type 2 | cat 3 | id 91 | min 0 | ID_TRICK_FLIP_HARDFLIP
laserflip | flip_class | 250 | diff 2 | type 2 | cat 3 | id 99 | min 0 | ID_TRICK_FLIP_LASER_FLIP
kickflip4 | flip_class | 250 | diff 3 | type 2 | cat 3 | id 135 | min 0 | ID_TRICK_FLIP_QUADRUPLE_KICKFLIP
kickflip3 | flip_class | 200 | diff 3 | type 2 | cat 3 | id 98 | min 0 | ID_TRICK_FLIP_TRIPLE_KICKFLIP
latetrick_class | flip_class | 300 | diff 3 | type 2 | cat 3 | id -1 | min 0 | 
mutegrab_down | grab_class | 140 | diff 2 | type 4 | cat 2 | id 71 | min 0.2 | ID_TRICK_GRAB_MUTE_GRAB_TAIL_BONE
mutegrabtobsgrab_fingerflip | fingerflip_class | 150 | diff 2 | type 3 | cat 4 | id 241 | min 0 | ID_TRICK_FINGERFLIP_MUTE_TO_BSGRAB
mutegrab | grab_class | 120 | diff 1 | type 4 | cat 2 | id 70 | min 0.2 | ID_TRICK_GRAB_MUTE_GRAB
kickflip2 | flip_class | 150 | diff 0 | type 2 | cat 3 | id 97 | min 0 | ID_TRICK_FLIP_DOUBLE_KICKFLIP
heelflip3 | flip_class | 200 | diff 3 | type 2 | cat 3 | id 94 | min 0 | ID_TRICK_FLIP_TRIPLE_HEELFLIP
heelflip2 | flip_class | 150 | diff 0 | type 2 | cat 3 | id 93 | min 0 | ID_TRICK_FLIP_DOUBLE_HEELFLIP
heelflip | flip_class | 100 | diff 0 | type 2 | cat 3 | id 92 | min 0 | ID_TRICK_FLIP_HEELFLIP
heelflip4 | flip_class | 250 | diff 3 | type 2 | cat 3 | id 134 | min 0 | ID_TRICK_FLIP_QUADRUPLE_HEELFLIP
kickflip | flip_class | 100 | diff 0 | type 2 | cat 3 | id 96 | min 0 | ID_TRICK_FLIP_KICKFLIP
inwardheelflip | flip_class | 225 | diff 1 | type 2 | cat 3 | id 95 | min 0 | ID_TRICK_FLIP_INWARD_HEELFLIP
hippyjump | hippyjump_class | 60 | diff 0 | type 10 | cat 4 | id 234 | min 0 | ID_TRICK_HIPPYJUMP
grind5_o | grind_class | 20 | diff 3 | type 5 | cat 1 | id 38 | min 0.2 | ID_TRICK_GRIND_5_0
fs_noseblunt_tailgrab | grind_class | 150 | diff 3 | type 5 | cat 1 | id 203 | min 0.2 | GRIND_FS_NOSEBLUNT_TAILGRAB
fs_nosegrind | grind_class | 40 | diff 3 | type 5 | cat 1 | id 30 | min 0.2 | GRIND_FS_NOSE
fs_lip_tail | grind_class | 50 | diff 0 | type 5 | cat 1 | id 264 | min 0.2 | GRIND_FS_LIP_SLIDE_TAIL
fs_noseblunt | grind_class | 150 | diff 2 | type 5 | cat 1 | id 29 | min 0.2 | GRIND_FS_NOSE_BLUNT
fs_noseslide | grind_class | 80 | diff 1 | type 5 | cat 1 | id 31 | min 0.2 | GRIND_FS_NOSE_SLIDE
fs_noseslide_tailgrab | grind_class | 80 | diff 3 | type 5 | cat 1 | id 201 | min 0.2 | GRIND_FS_NOSESLIDE_TAILGRAB
fs_nosegrind_bsgrab | grind_class | 40 | diff 3 | type 5 | cat 1 | id 196 | min 0.2 | GRIND_FS_NOSEGRIND_BSGRAB
fs_nosegrind_tailgrab | grind_class | 60 | diff 3 | type 5 | cat 1 | id 195 | min 0.2 | GRIND_FS_NOSEGRIND_TAILGRAB
fs_handplant_onefoot_front | handplant_class | 150 | diff 1 | type 6 | cat 6 | id 144 | min 0 | ID_TRICK_FS_HANDPLANT_ONEFOOT_FRONT
fs_handplant_right | handplant_class | 150 | diff 1 | type 6 | cat 6 | id 141 | min 0.2 | ID_TRICK_FS_HANDPLANT_RIGHT
fs_handplant_nofoot | handplant_class | 150 | diff 1 | type 6 | cat 6 | id 146 | min 0 | ID_TRICK_FS_HANDPLANT_NOFOOT
fs_handplant_onefoot_back | handplant_class | 150 | diff 1 | type 6 | cat 6 | id 145 | min 0 | ID_TRICK_FS_HANDPLANT_ONEFOOT_BACK
fs_lip_double | grind_class | 50 | diff 0 | type 5 | cat 1 | id 263 | min 0.2 | GRIND_FS_LIP_SLIDE_DOUBLE
fs_lip_nose | grind_class | 50 | diff 0 | type 5 | cat 1 | id 265 | min 0.2 | GRIND_FS_LIP_SLIDE_NOSE
fs_handplant_up | handplant_class | 150 | diff 1 | type 6 | cat 6 | id 140 | min 0.2 | ID_TRICK_FS_HANDPLANT_UP
fs_lip | grind_class | 50 | diff 0 | type 5 | cat 1 | id 28 | min 0.2 | GRIND_FS_LIP_SLIDE
fs_tailslide_nosegrab | grind_class | 80 | diff 3 | type 5 | cat 1 | id 211 | min 0.2 | GRIND_FS_TAILSLIDE_NOSEGRAB
fs_willy | grind_class | 20 | diff 1 | type 5 | cat 1 | id 37 | min 0.2 | GRIND_FS_WILLY
fs_smith | grind_class | 150 | diff 2 | type 5 | cat 1 | id 35 | min 0.2 | GRIND_FS_SMITH
fs_tailslide | grind_class | 80 | diff 1 | type 5 | cat 1 | id 36 | min 0.2 | GRIND_FS_TAIL_SLIDE
gnd_fsgrab | grab_class | 0 | diff 3 | type 4 | cat 2 | id 69 | min 0.2 | ID_TRICK_GROUND_TRICK_FS_GRAB
grind5050 | grind_class | 20 | diff 3 | type 5 | cat 1 | id 39 | min 0.2 | ID_TRICK_GRIND_50_50
gnd_bsgrab | grab_class | 0 | diff 3 | type 4 | cat 2 | id 67 | min 0.2 | ID_TRICK_GROUND_TRICK_BS_GRAB
gnd_dblgrab | grab_class | 0 | diff 3 | type 4 | cat 2 | id 68 | min 0.2 | ID_TRICK_GROUND_TRICK_DOUBLE_GRAB
fs_overcrook_bsgrab | grind_class | 40 | diff 3 | type 5 | cat 1 | id 249 | min 0.2 | GRIND_FS_OVERCROOK_BSGRAB
fs_overcrook_tailgrab | grind_class | 60 | diff 3 | type 5 | cat 1 | id 248 | min 0.2 | GRIND_FS_OVERCROOK_TAILGRAB
fs_onefoot_right | grab_class | 100 | diff 2 | type 4 | cat 2 | id 162 | min 0.4 | ID_TRICK_GRAB_FS_ONEFOOT_RIGHT
fs_overcrook | grind_class | 60 | diff 1 | type 5 | cat 1 | id 32 | min 0.2 | GRIND_FS_OVER_CROOKED
fs_salad_fsgrab | grind_class | 40 | diff 3 | type 5 | cat 1 | id 207 | min 0.2 | GRIND_FS_SALAD_FSGRAB
fs_salad_nosegrab | grind_class | 60 | diff 3 | type 5 | cat 1 | id 208 | min 0.2 | GRIND_FS_SALAD_NOSEGRAB
fs_overwilly | grind_class | 80 | diff 3 | type 5 | cat 1 | id 33 | min 0.2 | GRIND_FS_OVER_WILLY
fs_salad | grind_class | 60 | diff 3 | type 5 | cat 1 | id 34 | min 0.2 | GRIND_FS_SALAD
mutegrab_fingerflip | fingerflip_class | 150 | diff 2 | type 3 | cat 4 | id 177 | min 0 | ID_TRICK_FINGERFLIP_MUTEGRAB_FLIP
slideboard | grind_class | 50 | diff 3 | type 5 | cat 1 | id 49 | min 0.2 | ID_TRICK_GRIND_BOARD_SLIDE
slidelip | grind_class | 50 | diff 3 | type 5 | cat 1 | id 50 | min 0.2 | ID_TRICK_LIP_SLIDE
seatbelttonose_fingerflip | fingerflip_class | 150 | diff 2 | type 3 | cat 4 | id 255 | min 0 | ID_TRICK_FINGERFLIP_SEATBELTGRAB_TO_NOSE
slideblunt | grind_class | 100 | diff 3 | type 5 | cat 1 | id 48 | min 0.2 | ID_TRICK_GRIND_BLUNT_SLIDE
slidetail | grind_class | 75 | diff 3 | type 5 | cat 1 | id 53 | min 0.2 | ID_TRICK_GRIND_TAIL_SLIDE
stalegrab | grab_class | 120 | diff 1 | type 4 | cat 2 | id 78 | min 0.2 | ID_TRICK_GRAB_STALE_GRAB
slidenblunt | grind_class | 100 | diff 3 | type 5 | cat 1 | id 51 | min 0.2 | ID_TRICK_GRIND_NOSE_BLUNT
slidenose | grind_class | 75 | diff 3 | type 5 | cat 1 | id 52 | min 0.2 | ID_TRICK_GRIND_NOSE_SLIDE
ollie_onefoot_front | air_class | 30 | diff 0 | type 1 | cat 4 | id 170 | min 0 | ID_TRICK_FLIP_OLLIE_ONEFOOT_FRONT
popshuvit | flip_class | 100 | diff 0 | type 2 | cat 3 | id 124 | min 0 | ID_TRICK_FLIP_POP_SHUVIT
ollie | air_class | 10 | diff 0 | type 1 | cat 4 | id 128 | min 0 | ID_TRICK_FLIP_OLLIE
ollie_onefoot_back | air_class | 30 | diff 0 | type 1 | cat 4 | id 171 | min 0 | ID_TRICK_FLIP_OLLIE_ONEFOOT_BACK
seatbeltgrab_left | grab_class | 100 | diff 2 | type 4 | cat 2 | id 191 | min 0.2 | ID_TRICK_GRAB_BS_SHIFTY_SEATBELT_GRAB
seatbeltgrab_right | grab_class | 100 | diff 2 | type 4 | cat 2 | id 192 | min 0.2 | ID_TRICK_GRAB_FS_SHIFTY_SEATBELT_GRAB
rocketair | grab_class | 300 | diff 2 | type 4 | cat 2 | id 77 | min 0.2 | ID_TRICK_GRAB_ROCKET_AIR
seatbeltgrab | grab_class | 80 | diff 1 | type 4 | cat 2 | id 190 | min 0.2 | ID_TRICK_GRAB_SEATBELT_GRAB
tailgrab_onefoot_behind | grab_class | 140 | diff 2 | type 4 | cat 2 | id 169 | min 0.4 | ID_TRICK_GRAB_TG_ONEFOOT_BEHIND
tailgrab_onefoot_front | grab_class | 140 | diff 2 | type 4 | cat 2 | id 168 | min 0.4 | ID_TRICK_GRAB_TG_ONEFOOT_FRONT
tailgrab_fingerflip | fingerflip_class | 150 | diff 2 | type 3 | cat 4 | id 176 | min 0 | ID_TRICK_FINGERFLIP_TAILGRAB_FLIP
tailgrab_left | grab_class | 100 | diff 2 | type 4 | cat 2 | id 83 | min 0.2 | ID_TRICK_GRAB_BS_SHIFTY_TAIL_GRAB
varialheelflip | flip_class | 200 | diff 1 | type 2 | cat 3 | id 125 | min 0 | ID_TRICK_FLIP_VARIAL_HEELFLIP
varialkickflip | flip_class | 200 | diff 1 | type 2 | cat 3 | id 126 | min 0 | ID_TRICK_FLIP_VARIAL_KICKFLIP
tailgrab_right | grab_class | 100 | diff 2 | type 4 | cat 2 | id 84 | min 0.2 | ID_TRICK_GRAB_FS_SHIFTY_TAIL_GRAB
tailmanual | manual_class | 40 | diff 3 | type 8 | cat 0 | id 3 | min 0.2 | ID_TRICK_GROUND_TRICK_MANUAL
stalegrab_fingerflip | fingerflip_class | 150 | diff 2 | type 3 | cat 4 | id 178 | min 0 | ID_TRICK_FINGERFLIP_STALEGRAB_FLIP
stalegrab_left | grab_class | 140 | diff 2 | type 4 | cat 2 | id 80 | min 0.2 | ID_TRICK_GRAB_STALE_GRAB_TUCK_KNEE
stalegrabtofsgrab_fingerflip | fingerflip_class | 150 | diff 2 | type 3 | cat 4 | id 240 | min 0 | ID_TRICK_FINGERFLIP_STALE_TO_FSGRAB
stalegrab_down | grab_class | 140 | diff 2 | type 4 | cat 2 | id 79 | min 0.2 | ID_TRICK_GRAB_STALE_GRAB_TAIL_BONE
tailgrab | grab_class | 80 | diff 1 | type 4 | cat 2 | id 82 | min 0.2 | ID_TRICK_GRAB_TAIL_GRAB
tailgrab_airwalk | grab_class | 140 | diff 2 | type 4 | cat 2 | id 172 | min 0.2 | ID_TRICK_GRAB_TG_AIRWALK
stalegrab_up | grab_class | 140 | diff 2 | type 4 | cat 2 | id 81 | min 0.2 | ID_TRICK_GRAB_STALE_GRAB_NOSEBONE
superman | grab_class | 50 | diff 1 | type 4 | cat 2 | id 252 | min 0.01 | ID_TRICK_GRAB_SUPERMAN
n_varialkickflip | flip_class | 200 | diff 1 | type 2 | cat 3 | id 123 | min 0 | ID_TRICK_FLIP_NOLLIE_VARIAL_KICKFLIP
nosegrab_onefoot_front | grab_class | 140 | diff 2 | type 4 | cat 2 | id 166 | min 0.4 | ID_TRICK_GRAB_NG_ONEFOOT_BEHIND
nosegrab_right | grab_class | 100 | diff 1 | type 4 | cat 2 | id 76 | min 0.2 | ID_TRICK_GRAB_FS_SHIFTY_NOSE_GRAB
nosegrab_left | grab_class | 100 | diff 1 | type 4 | cat 2 | id 75 | min 0.2 | ID_TRICK_GRAB_BS_SHIFTY_NOSE_GRAB
nosegrab_onefoot_behind | grab_class | 140 | diff 2 | type 4 | cat 2 | id 167 | min 0.4 | ID_TRICK_GRAB_NG_ONEFOOT_FRONT
n_360hardflip | flip_class | 300 | diff 2 | type 2 | cat 3 | id 107 | min 0 | ID_TRICK_FLIP_NOLLIE_360_HARDFLIP
n_360inwardheelflip | flip_class | 300 | diff 2 | type 2 | cat 3 | id 108 | min 0 | ID_TRICK_FLIP_NOLLIE_360_INWARD_HEELFLIP
nosemanual | manual_class | 40 | diff 3 | type 8 | cat 0 | id 2 | min 0.2 | ID_TRICK_GROUND_TRICK_NOSE_MANUAL
n_360flip | flip_class | 275 | diff 2 | type 2 | cat 3 | id 106 | min 0 | ID_TRICK_FLIP_NOLLIE_360_FLIP
nocomply | nocomply_class | 200 | diff 0 | type 7 | cat 4 | id 229 | min 0 | ID_TRICK_NOCOMPLY
nofoot_air | grab_class | 100 | diff 2 | type 4 | cat 2 | id 138 | min 0.4 | ID_TRICK_GRAB_NO_FOOT_AIR
mutegrab_left | grab_class | 140 | diff 2 | type 4 | cat 2 | id 72 | min 0.2 | ID_TRICK_GRAB_MUTE_GRAB_TUCK_KNEE
mutegrab_up | grab_class | 140 | diff 2 | type 4 | cat 2 | id 73 | min 0.2 | ID_TRICK_GRAB_MUTE_GRAB_NOSEBONE
nosegrab_airwalk | grab_class | 140 | diff 2 | type 4 | cat 2 | id 254 | min 0.2 | ID_TRICK_GRAB_NG_AIRWALK
nosegrab_fingerflip | fingerflip_class | 150 | diff 2 | type 3 | cat 4 | id 175 | min 0 | ID_TRICK_FINGERFLIP_NOSEGRAB_FLIP
nollie | air_class | 10 | diff 0 | type 1 | cat 4 | id 127 | min 0 | ID_TRICK_FLIP_NOLLIE
nosegrab | grab_class | 80 | diff 1 | type 4 | cat 2 | id 74 | min 0.2 | ID_TRICK_GRAB_NOSE_GRAB
n_kickflip2 | flip_class | 150 | diff 0 | type 2 | cat 3 | id 118 | min 0 | ID_TRICK_FLIP_NOLLIE_DOUBLE_KICKFLIP
n_kickflip3 | flip_class | 200 | diff 3 | type 2 | cat 3 | id 119 | min 0 | ID_TRICK_FLIP_NOLLIE_TRIPLE_KICKFLIP
n_inwardheelflip | flip_class | 250 | diff 2 | type 2 | cat 3 | id 116 | min 0 | ID_TRICK_FLIP_NOLLIE_INWARD_HEELFLIP
n_kickflip | flip_class | 100 | diff 0 | type 2 | cat 3 | id 117 | min 0 | ID_TRICK_FLIP_NOLLIE_KICKFLIP
n_popshuvit | flip_class | 100 | diff 0 | type 2 | cat 3 | id 121 | min 0 | ID_TRICK_FLIP_NOLLIE_POP_SHUVIT
n_varialheelflip | flip_class | 200 | diff 1 | type 2 | cat 3 | id 122 | min 0 | ID_TRICK_FLIP_NOLLIE_VARIAL_HEELFLIP
n_kickflip4 | flip_class | 250 | diff 3 | type 2 | cat 3 | id 137 | min 0 | ID_TRICK_FLIP_NOLLIE_QUADRUPLE_KICKFLIP
n_laserflip | flip_class | 275 | diff 2 | type 2 | cat 3 | id 120 | min 0 | ID_TRICK_FLIP_NOLLIE_LASER_FLIP
n_fspopshuvit | flip_class | 100 | diff 0 | type 2 | cat 3 | id 111 | min 0 | ID_TRICK_FLIP_NOLLIE_FS_POP_SHUVIT
n_hardflip | flip_class | 250 | diff 2 | type 2 | cat 3 | id 112 | min 0 | ID_TRICK_FLIP_NOLLIE_HARDFLIP
n_360popshuvit | flip_class | 150 | diff 1 | type 2 | cat 3 | id 109 | min 0 | ID_TRICK_FLIP_NOLLIE_360_POP_SHUVIT
n_fs360popshuvit | flip_class | 150 | diff 1 | type 2 | cat 3 | id 110 | min 0 | ID_TRICK_FLIP_NOLLIE_FS_360_POP_SHUVIT
n_heelflip3 | flip_class | 200 | diff 3 | type 2 | cat 3 | id 115 | min 0 | ID_TRICK_FLIP_NOLLIE_TRIPLE_HEELFLIP
n_heelflip4 | flip_class | 250 | diff 3 | type 2 | cat 3 | id 136 | min 0 | ID_TRICK_FLIP_NOLLIE_QUADRUPLE_HEELFLIP
n_heelflip | flip_class | 100 | diff 0 | type 2 | cat 3 | id 113 | min 0 | ID_TRICK_FLIP_NOLLIE_HEELFLIP
n_heelflip2 | flip_class | 150 | diff 0 | type 2 | cat 3 | id 114 | min 0 | ID_TRICK_FLIP_NOLLIE_DOUBLE_HEELFLIP
bs_lip_double | grind_class | 50 | diff 0 | type 5 | cat 1 | id 266 | min 0.2 | GRIND_BS_LIP_SLIDE_DOUBLE
bs_lip_nose | grind_class | 50 | diff 0 | type 5 | cat 1 | id 268 | min 0.2 | GRIND_BS_LIP_SLIDE_NOSE
bs_handplant_up | handplant_class | 150 | diff 1 | type 6 | cat 6 | id 150 | min 0.2 | ID_TRICK_BS_HANDPLANT_UP
bs_lip | grind_class | 50 | diff 0 | type 5 | cat 1 | id 12 | min 0.2 | GRIND_BS_LIP_SLIDE
bs_lip_tail | grind_class | 50 | diff 0 | type 5 | cat 1 | id 267 | min 0.2 | GRIND_BS_LIP_SLIDE_TAIL
bs_nosegrind | grind_class | 40 | diff 0 | type 5 | cat 1 | id 14 | min 0.2 | GRIND_BS_NOSE
bs_nosegrind_bsgrab | grind_class | 40 | diff 3 | type 5 | cat 1 | id 245 | min 0.2 | GRIND_BS_NOSEGRIND_BSGRAB
bs_noseblunt | grind_class | 150 | diff 2 | type 5 | cat 1 | id 13 | min 0.2 | GRIND_BS_NOSE_BLUNT
bs_noseblunt_tailgrab | grind_class | 150 | diff 3 | type 5 | cat 1 | id 204 | min 0.2 | GRIND_BS_NOSEBLUNT_TAILGRAB
bs_handplant | handplant_class | 100 | diff 1 | type 6 | cat 6 | id 149 | min 0.2 | ID_TRICK_BS_HANDPLANT
bs_handplant_down | handplant_class | 150 | diff 1 | type 6 | cat 6 | id 153 | min 0.2 | ID_TRICK_BS_HANDPLANT_DOWN
bs_darkslide_tail | grind_class | 50 | diff 0 | type 5 | cat 1 | id 272 | min 0.2 | GRIND_BS_DARK_SLIDE_TAIL
bs_feeble | grind_class | 150 | diff 2 | type 5 | cat 1 | id 11 | min 0.2 | GRIND_BS_FEEBLE
bs_handplant_left | handplant_class | 150 | diff 1 | type 6 | cat 6 | id 152 | min 0.2 | ID_TRICK_BS_HANDPLANT_LEFT
bs_handplant_onefoot_front | handplant_class | 150 | diff 1 | type 6 | cat 6 | id 154 | min 0 | ID_TRICK_BS_HANDPLANT_ONEFOOT_FRONT
bs_handplant_right | handplant_class | 150 | diff 1 | type 6 | cat 6 | id 151 | min 0.2 | ID_TRICK_BS_HANDPLANT_RIGHT
bs_handplant_nofoot | handplant_class | 150 | diff 1 | type 6 | cat 6 | id 156 | min 0 | ID_TRICK_BS_HANDPLANT_NOFOOT
bs_handplant_onefoot_back | handplant_class | 150 | diff 1 | type 6 | cat 6 | id 155 | min 0 | ID_TRICK_BS_HANDPLANT_ONEFOOT_BACK
bs_salad_nosegrab | grind_class | 60 | diff 3 | type 5 | cat 1 | id 210 | min 0.2 | GRIND_BS_SALAD_NOSEGRAB
bs_smith | grind_class | 150 | diff 2 | type 5 | cat 1 | id 19 | min 0.2 | GRIND_BS_SMITH
bs_salad | grind_class | 60 | diff 1 | type 5 | cat 1 | id 18 | min 0.2 | GRIND_BS_SALAD
bs_salad_fsgrab | grind_class | 40 | diff 3 | type 5 | cat 1 | id 209 | min 0.2 | GRIND_BS_SALAD_FSGRAB
bs_tailslide | grind_class | 80 | diff 1 | type 5 | cat 1 | id 20 | min 0.2 | GRIND_BS_TAIL_SLIDE
christ_air | grab_class | 100 | diff 2 | type 4 | cat 2 | id 59 | min 0.4 | ID_TRICK_GRAB_CHRIST_AIR
coffin | grab_class | 20 | diff 1 | type 4 | cat 2 | id 60 | min 0.5 | ID_TRICK_GRAB_COFFIN
bs_tailslide_nosegrab | grind_class | 80 | diff 3 | type 5 | cat 1 | id 212 | min 0.2 | GRIND_BS_TAILSLIDE_NOSEGRAB
bs_willy | grind_class | 20 | diff 1 | type 5 | cat 1 | id 21 | min 0.2 | GRIND_BS_WILLY
bs_noseslide_tailgrab | grind_class | 80 | diff 3 | type 5 | cat 1 | id 202 | min 0.2 | GRIND_BS_NOSESLIDE_TAILGRAB
bs_onefoot_behind | grab_class | 100 | diff 2 | type 4 | cat 2 | id 165 | min 0.4 | ID_TRICK_GRAB_BS_ONEFOOT_BEHIND
bs_nosegrind_tailgrab | grind_class | 60 | diff 3 | type 5 | cat 1 | id 244 | min 0.2 | GRIND_BS_NOSEGRIND_TAILGRAB
bs_noseslide | grind_class | 80 | diff 1 | type 5 | cat 1 | id 15 | min 0.2 | GRIND_BS_NOSE_SLIDE
bs_onefoot_front | grab_class | 100 | diff 2 | type 4 | cat 2 | id 164 | min 0.4 | ID_TRICK_GRAB_BS_ONEFOOT_FRONT
bs_overcrook_tailgrab | grind_class | 60 | diff 3 | type 5 | cat 1 | id 250 | min 0.2 | GRIND_BS_OVERCROOK_TAILGRAB
bs_overwilly | grind_class | 80 | diff 3 | type 5 | cat 1 | id 17 | min 0.2 | GRIND_BS_OVER_WILLY
bs_overcrook | grind_class | 60 | diff 1 | type 5 | cat 1 | id 16 | min 0.2 | GRIND_BS_OVER_CROOKED
bs_overcrook_bsgrab | grind_class | 40 | diff 3 | type 5 | cat 1 | id 251 | min 0.2 | GRIND_BS_OVERCROOK_BSGRAB
bsgrab_fingerflip | fingerflip_class | 150 | diff 2 | type 3 | cat 4 | id 174 | min 0 | ID_TRICK_FINGERFLIP_BSGRAB_FLIP
bsgrab_fs_footplant | footplant_class | 100 | diff 2 | type 13 | cat 4 | id 219 | min 0.4 | ID_TRICK_GRAB_BSGRAB_BS_FOOTPLANT
bsgrab_bs_footplant | footplant_class | 100 | diff 2 | type 13 | cat 4 | id 220 | min 0.4 | ID_TRICK_GRAB_BSGRAB_FS_FOOTPLANT
bsgrab_down | grab_class | 60 | diff 0 | type 4 | cat 2 | id 55 | min 0.2 | ID_TRICK_GRAB_JAPAN
bsgrab_left | grab_class | 60 | diff 0 | type 4 | cat 2 | id 56 | min 0.2 | ID_TRICK_GRAB_CROSS_BONE
bspowerslide | slide_class | 40 | diff 3 | type 9 | cat 0 | id 1 | min 0.4 | ID_TRICK_GROUND_TRICK_BS_POWERSLIDE
bsrevert | revert_class | 10 | diff 3 | type 11 | cat 0 | id 5 | min 0 | ID_TRICK_GROUND_TRICK_BS_REVERT
bsgrab_right | grab_class | 60 | diff 0 | type 4 | cat 2 | id 57 | min 0.2 | ID_TRICK_GRAB_METHOD
bsgrab_up | grab_class | 60 | diff 0 | type 4 | cat 2 | id 58 | min 0.2 | ID_TRICK_GRAB_MELON
360inwardheelflip | flip_class | 300 | diff 2 | type 2 | cat 3 | id 87 | min 0 | ID_TRICK_FLIP_360_INWARD_HEELFLIP
360popshuvit | flip_class | 150 | diff 1 | type 2 | cat 3 | id 88 | min 0 | ID_TRICK_FLIP_360_POP_SHUVIT
360flip | flip_class | 250 | diff 2 | type 2 | cat 3 | id 85 | min 0 | ID_TRICK_FLIP_360_FLIP
360hardflip | flip_class | 300 | diff 2 | type 2 | cat 3 | id 86 | min 0 | ID_TRICK_FLIP_360_HARDFLIP
bsboneless | boneless_class | 100 | diff 0 | type 12 | cat 4 | id 216 | min 0 | ID_TRICK_BS_BONELESS
bsgrabtomutegrab_fingerflip | fingerflip_class | 150 | diff 2 | type 3 | cat 4 | id 239 | min 0 | ID_TRICK_FINGERFLIP_BSGRAB_TO_MUTE
bsgrabvarial_fingerflip | fingerflip_class | 150 | diff 2 | type 3 | cat 4 | id 180 | min 0 | ID_TRICK_FINGERFLIP_BSGRAB_VARIAL
bsfastplant | boneless_class | 100 | diff 0 | type 12 | cat 4 | id 218 | min 0 | ID_TRICK_BS_FASTPLANT
bsgrab | grab_class | 20 | diff 0 | type 4 | cat 2 | id 54 | min 0.2 | ID_TRICK_GRAB_BS_GRAB
bs_board_tail | grind_class | 50 | diff 0 | type 5 | cat 1 | id 261 | min 0.2 | GRIND_BS_BOARD_SLIDE_TAIL
bs_crook | grind_class | 60 | diff 1 | type 5 | cat 1 | id 10 | min 0.2 | GRIND_BS_CROOKED
bs_board_double | grind_class | 50 | diff 0 | type 5 | cat 1 | id 260 | min 0.2 | GRIND_BS_BOARD_SLIDE_DOUBLE
bs_board_nose | grind_class | 50 | diff 0 | type 5 | cat 1 | id 262 | min 0.2 | GRIND_BS_BOARD_SLIDE_NOSE
bs_crook_bsgrab | grind_class | 40 | diff 3 | type 5 | cat 1 | id 200 | min 0.2 | GRIND_BS_CROOK_BSGRAB
bs_darkslide_double | grind_class | 50 | diff 0 | type 5 | cat 1 | id 271 | min 0.2 | GRIND_BS_DARK_SLIDE_DOUBLE
bs_darkslide_nose | grind_class | 50 | diff 0 | type 5 | cat 1 | id 273 | min 0.2 | GRIND_BS_DARK_SLIDE_NOSE
bs_crook_tailgrab | grind_class | 60 | diff 3 | type 5 | cat 1 | id 199 | min 0.2 | GRIND_BS_CROOK_TAILGRAB
bs_darkslide | grind_class | 50 | diff 0 | type 5 | cat 1 | id 269 | min 0.2 | GRIND_BS_DARK_SLIDE
bs_50_50_fsgrab | grind_class | 40 | diff 3 | type 5 | cat 1 | id 242 | min 0.2 | GRIND_BS_50_50_FSGRAB
bs_5_o | grind_class | 40 | diff 0 | type 5 | cat 1 | id 6 | min 0.2 | GRIND_BS_5_0
bs_50_50 | grind_class | 20 | diff 0 | type 5 | cat 1 | id 7 | min 0.2 | GRIND_BS_50_50
bs_50_50_bsgrab | grind_class | 40 | diff 3 | type 5 | cat 1 | id 243 | min 0.2 | GRIND_BS_50_50_BSGRAB
bs_5_o_fsgrab | grind_class | 40 | diff 3 | type 5 | cat 1 | id 246 | min 0.2 | GRIND_BS_5_O_FSGRAB
bs_blunt_tailgrab | grind_class | 150 | diff 3 | type 5 | cat 1 | id 214 | min 0.2 | GRIND_BS_BLUNT_NOSEGRAB
bs_board | grind_class | 50 | diff 0 | type 5 | cat 1 | id 9 | min 0.2 | GRIND_BS_BOARD_SLIDE
bs_5_o_nosegrab | grind_class | 60 | diff 3 | type 5 | cat 1 | id 247 | min 0.2 | GRIND_BS_5_O_NOSEGRAB
bs_blunt | grind_class | 150 | diff 2 | type 5 | cat 1 | id 8 | min 0.2 | GRIND_BS_BLUNT_SLIDE
fsgrab_up | grab_class | 60 | diff 0 | type 4 | cat 2 | id 66 | min 0.2 | ID_TRICK_GRAB_NOSEBONE
fspopshuvit | flip_class | 100 | diff 0 | type 2 | cat 3 | id 90 | min 0 | ID_TRICK_FLIP_FS_POP_SHUVIT
fsgrab_right | grab_class | 60 | diff 0 | type 4 | cat 2 | id 65 | min 0.2 | ID_TRICK_GRAB_TUCK_KNEE
fsgrab_fs_footplant | footplant_class | 100 | diff 2 | type 13 | cat 4 | id 221 | min 0.4 | ID_TRICK_GRAB_FSGRAB_FS_FOOTPLANT
fsgrab_left | grab_class | 60 | diff 0 | type 4 | cat 2 | id 64 | min 0.2 | ID_TRICK_GRAB_STIFFY
fs_50_50_bsgrab | grind_class | 40 | diff 3 | type 5 | cat 1 | id 194 | min 0.2 | GRIND_FS_50_50_BSGRAB
fs_50_50_fsgrab | grind_class | 40 | diff 3 | type 5 | cat 1 | id 193 | min 0.2 | GRIND_FS_50_50_FSGRAB
fs_50_50 | grind_class | 20 | diff 3 | type 5 | cat 1 | id 23 | min 0.2 | GRIND_FS_50_50
fspowerslide | slide_class | 40 | diff 3 | type 9 | cat 0 | id 0 | min 0.4 | ID_TRICK_GROUND_TRICK_POWERSLIDE
fsrevert | revert_class | 10 | diff 3 | type 11 | cat 0 | id 4 | min 0 | ID_TRICK_GROUND_TRICK_FS_REVERT
fsfastplant | boneless_class | 100 | diff 0 | type 12 | cat 4 | id 217 | min 0 | ID_TRICK_FS_FASTPLANT
fsgrab | grab_class | 20 | diff 0 | type 4 | cat 2 | id 62 | min 0.2 | ID_TRICK_GRAB_FS_GRAB
fs_handplant_left | handplant_class | 150 | diff 1 | type 6 | cat 6 | id 142 | min 0.2 | ID_TRICK_FS_HANDPLANT_LEFT
dblgrab | grab_class | 20 | diff 1 | type 4 | cat 2 | id 61 | min 0.2 | ID_TRICK_GRAB_DOUBLE_GRAB
fs360popshuvit | flip_class | 150 | diff 1 | type 2 | cat 3 | id 89 | min 0 | ID_TRICK_FLIP_FS_360_POP_SHUVIT
fsgrab_down | grab_class | 60 | diff 0 | type 4 | cat 2 | id 63 | min 0.2 | ID_TRICK_GRAB_TAILBONE
fsgrab_fingerflip | fingerflip_class | 150 | diff 2 | type 3 | cat 4 | id 173 | min 0 | ID_TRICK_FINGERFLIP_FSGRAB_FLIP
fsgrab_bs_footplant | footplant_class | 100 | diff 2 | type 13 | cat 4 | id 222 | min 0.4 | ID_TRICK_GRAB_FSGRAB_BS_FOOTPLANT
fsgrabtostalegrab_fingerflip | fingerflip_class | 150 | diff 2 | type 3 | cat 4 | id 238 | min 0 | ID_TRICK_FINGERFLIP_FSGRAB_TO_STALE
fsgrabvarial_fingerflip | fingerflip_class | 150 | diff 2 | type 3 | cat 4 | id 179 | min 0 | ID_TRICK_FINGERFLIP_FSGRAB_VARIAL
fs_darkslide | grind_class | 50 | diff 0 | type 5 | cat 1 | id 270 | min 0.2 | GRIND_FS_DARK_SLIDE
fs_darkslide_double | grind_class | 50 | diff 0 | type 5 | cat 1 | id 274 | min 0.2 | GRIND_FS_DARK_SLIDE_DOUBLE
fs_crook_tailgrab | grind_class | 60 | diff 3 | type 5 | cat 1 | id 197 | min 0.2 | GRIND_FS_CROOK_TAILGRAB
fs_crook | grind_class | 60 | diff 1 | type 5 | cat 1 | id 26 | min 0.2 | GRIND_FS_CROOKED
fs_crook_bsgrab | grind_class | 40 | diff 3 | type 5 | cat 1 | id 198 | min 0.2 | GRIND_FS_CROOK_BSGRAB
fs_handplant | handplant_class | 100 | diff 1 | type 6 | cat 6 | id 139 | min 0.2 | ID_TRICK_FS_HANDPLANT
fs_handplant_down | handplant_class | 150 | diff 1 | type 6 | cat 6 | id 143 | min 0.2 | ID_TRICK_FS_HANDPLANT_DOWN
fs_feeble | grind_class | 150 | diff 2 | type 5 | cat 1 | id 27 | min 0.2 | GRIND_FS_FEEBLE
fs_darkslide_nose | grind_class | 50 | diff 0 | type 5 | cat 1 | id 276 | min 0.2 | GRIND_FS_DARK_SLIDE_NOSE
fs_darkslide_tail | grind_class | 50 | diff 0 | type 5 | cat 1 | id 275 | min 0.2 | GRIND_FS_DARK_SLIDE_TAIL
fs_backfoot | grab_class | 100 | diff 2 | type 4 | cat 2 | id 163 | min 0.4 | ID_TRICK_GRAB_FS_BACKFOOT
fs_blunt | grind_class | 150 | diff 2 | type 5 | cat 1 | id 24 | min 0.2 | GRIND_FS_BLUNT_SLIDE
fs_5_o_nosegrab | grind_class | 60 | diff 3 | type 5 | cat 1 | id 206 | min 0.2 | GRIND_FS_5_O_NOSEGRAB
fs_5_o | grind_class | 40 | diff 3 | type 5 | cat 1 | id 22 | min 0.2 | GRIND_FS_5_0
fs_5_o_fsgrab | grind_class | 40 | diff 3 | type 5 | cat 1 | id 205 | min 0.2 | GRIND_FS_5_O_FSGRAB
fs_board_nose | grind_class | 50 | diff 0 | type 5 | cat 1 | id 259 | min 0.2 | GRIND_FS_BOARD_SLIDE_NOSE
fs_board_tail | grind_class | 50 | diff 0 | type 5 | cat 1 | id 258 | min 0.2 | GRIND_FS_BOARD_SLIDE_TAIL
fs_board_double | grind_class | 50 | diff 0 | type 5 | cat 1 | id 257 | min 0.2 | GRIND_FS_BOARD_SLIDE_DOUBLE
fs_blunt_tailgrab | grind_class | 150 | diff 3 | type 5 | cat 1 | id 213 | min 0.2 | GRIND_FS_BLUNT_NOSEGRAB
fs_board | grind_class | 50 | diff 0 | type 5 | cat 1 | id 25 | min 0.2 | GRIND_FS_BOARD_SLIDE
crailtotail_fingerflip | fingerflip_class | 150 | diff 2 | type 3 | cat 4 | id 256 | min 0 | ID_TRICK_FINGERFLIP_CRAILGRAB_TO_TAIL
darkslideout_bsleft | flip_class | 100 | diff 0 | type 2 | cat 3 | id 326 | min 0 | ID_TRICK_FLIP_DSOUTBSLEFT
darkslideout_fsright | flip_class | 100 | diff 0 | type 2 | cat 3 | id 330 | min 0 | ID_TRICK_FLIP_DSOUTFSRIGHT
crailgrab_right | grab_class | 100 | diff 1 | type 4 | cat 2 | id 189 | min 0.2 | ID_TRICK_GRAB_FS_SHIFTY_CRAIL_GRAB
crailgrab | grab_class | 80 | diff 1 | type 4 | cat 2 | id 187 | min 0.2 | ID_TRICK_GRAB_CRAIL_GRAB
crailgrab_left | grab_class | 100 | diff 1 | type 4 | cat 2 | id 188 | min 0.2 | ID_TRICK_GRAB_BS_SHIFTY_CRAIL_GRAB
darkslideout_fsstraight | flip_class | 100 | diff 0 | type 2 | cat 3 | id 328 | min 0 | ID_TRICK_FLIP_DSOUTFSSTRAIGHT
darkslideout_bsright | flip_class | 100 | diff 0 | type 2 | cat 3 | id 327 | min 0 | ID_TRICK_FLIP_DSOUTBSRIGHT
fsboneless | boneless_class | 100 | diff 0 | type 12 | cat 4 | id 215 | min 0 | ID_TRICK_FS_BONELESS
darkslideout_fsleft | flip_class | 100 | diff 0 | type 2 | cat 3 | id 329 | min 0 | ID_TRICK_FLIP_DSOUTFSLEFT
darkslideout_bsstraight | flip_class | 100 | diff 0 | type 2 | cat 3 | id 325 | min 0 | ID_TRICK_FLIP_DSOUTBSSTRAIGHT
popshuvit_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 293 | min 0 | ID_TRICK_FLIP_POPSHUV_UNDERFLIP
kickflip3_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 303 | min 0 | ID_TRICK_DARKCATCH_KICKFLIP3
fspopshuvit_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 294 | min 0 | ID_TRICK_FLIP_LATE_KICKFLIP
kickflip3_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 283 | min 0 | ID_TRICK_FLIP_KICKFLIP3_UNDERFLIP
heelflip_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 277 | min 0 | ID_TRICK_FLIP_HEELFLIP_UNDERFLIP
heelflip_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 297 | min 0 | ID_TRICK_DARKCATCH_HEELFLIP
kickflip2_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 282 | min 0 | ID_TRICK_FLIP_KICKFLIP2_UNDERFLIP
kickflip2_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 302 | min 0 | ID_TRICK_DARKCATCH_KICKFLIP2
360inwardheelflip_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 315 | min 0 | ID_TRICK_DARKCATCH_360INWARDHEEL
latebackfootheelflip | latetrick_class | 150 | diff 1 | type 2 | cat 3 | id 100 | min 0 | ID_TRICK_LATE_BACKFOOT_HEELFLIP
latebackfootkickflip | latetrick_class | 150 | diff 1 | type 2 | cat 3 | id 101 | min 0 | ID_TRICK_LATE_BACKFOOT_KICKFLIP
laserflip_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 316 | min 0 | ID_TRICK_DARKCATCH_LASERFLIP
kickflip_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 281 | min 0 | ID_TRICK_FLIP_KICKFLIP_UNDERFLIP
360flip_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 313 | min 0 | ID_TRICK_DARKCATCH_360FLIP
360hardflip_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 314 | min 0 | ID_TRICK_DARKCATCH_360HARDFLIP
latebsshuv | latetrick_class | 150 | diff 1 | type 2 | cat 3 | id 102 | min 0 | ID_TRICK_FLIP_LATE_SHUVIT
kickflip_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 301 | min 0 | ID_TRICK_DARKCATCH_KICKFLIP
kickflip4_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 284 | min 0 | ID_TRICK_FLIP_KICKFLIP4_UNDERFLIP
kickflip4_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 304 | min 0 | ID_TRICK_DARKCATCH_KICKFLIP4
latekickflip | latetrick_class | 150 | diff 1 | type 2 | cat 3 | id 105 | min 0 | ID_TRICK_FLIP_LATE_KICKFLIP
lateflip_darkcatch | latetrick_class | 150 | diff 1 | type 2 | cat 3 | id 331 | min 0 | ID_TRICK_FLIP_LATEFLIP_DARKCATCH
latefsshuv | latetrick_class | 150 | diff 1 | type 2 | cat 3 | id 103 | min 0 | ID_TRICK_FLIP_LATE_FS_SHUVIT
lateheelflip | latetrick_class | 150 | diff 1 | type 2 | cat 3 | id 104 | min 0 | ID_TRICK_FLIP_LATE_HEELFLIP
heelflip4_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 280 | min 0 | ID_TRICK_FLIP_HEELFLIP4_UNDERFLIP
n_heelflip_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 285 | min 0 | ID_TRICK_FLIP_N_HEELFLIP_UNDERFLIP
n_heelflip_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 305 | min 0 | ID_TRICK_DARKCATCH_N_HEELFLIP
n_heelflip4_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 288 | min 0 | ID_TRICK_FLIP_N_HEELFLIP4_UNDERFLIP
darktolightbsshuv | latetrick_class | 50 | diff 1 | type 2 | cat 3 | id 321 | min 0 | ID_TRICK_FLIP_DARKTOLIGHT_SHUVIT
n_kickflip2_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 290 | min 0 | ID_TRICK_FLIP_N_KICKFLIP2_UNDERFLIP
n_kickflip2_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 310 | min 0 | ID_TRICK_DARKCATCH_N_KICKFLIP2
heelflip2_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 298 | min 0 | ID_TRICK_DARKCATCH_HEELFLIP2
n_heelflip4_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 308 | min 0 | ID_TRICK_DARKCATCH_N_HEELFLIP4
n_heelflip2_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 286 | min 0 | ID_TRICK_FLIP_N_HEELFLIP2_UNDERFLIP
n_heelflip2_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 306 | min 0 | ID_TRICK_DARKCATCH_N_HEELFLIP2
darktolightkickflip | latetrick_class | 50 | diff 1 | type 2 | cat 3 | id 324 | min 0 | ID_TRICK_FLIP_DARKTOLIGHT_KICKFLIP
darktolightfsshuv | latetrick_class | 50 | diff 1 | type 2 | cat 3 | id 322 | min 0 | ID_TRICK_FLIP_DARKTOLIGHT_FS_SHUVIT
n_fspopshuvit_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 296 | min 0 | ID_TRICK_FLIP_LATE_KICKFLIP
n_heelflip3_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 287 | min 0 | ID_TRICK_FLIP_N_HEELFLIP3_UNDERFLIP
n_heelflip3_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 307 | min 0 | ID_TRICK_DARKCATCH_N_HEELFLIP3
n_360inwardheelflip_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 319 | min 0 | ID_TRICK_DARKCATCH_N_360INWARDHEEL
n_360flip_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 317 | min 0 | ID_TRICK_DARKCATCH_N_360FLIP
n_popshuvit_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 295 | min 0 | ID_TRICK_FLIP_N_POPSHUV_UNDERFLIP
n_laserflip_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 320 | min 0 | ID_TRICK_DARKCATCH_N_LASERFLIP
heelflip3_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 299 | min 0 | ID_TRICK_DARKCATCH_HEELFLIP3
heelflip4_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 300 | min 0 | ID_TRICK_DARKCATCH_HEELFLIP4
darktolightheelflip | latetrick_class | 50 | diff 1 | type 2 | cat 3 | id 323 | min 0 | ID_TRICK_FLIP_DARKTOLIGHT_HEELFLIP
heelflip3_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 279 | min 0 | ID_TRICK_FLIP_HEELFLIP3_UNDERFLIP
n_360hardflip_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 318 | min 0 | ID_TRICK_DARKCATCH_N_360HARDFLIP
heelflip2_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 278 | min 0 | ID_TRICK_FLIP_HEELFLIP2_UNDERFLIP
n_kickflip3_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 291 | min 0 | ID_TRICK_FLIP_N_KICKFLIP3_UNDERFLIP
n_kickflip3_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 311 | min 0 | ID_TRICK_DARKCATCH_N_KICKFLIP3
n_kickflip4_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 312 | min 0 | ID_TRICK_DARKCATCH_N_KICKFLIP4
n_kickflip_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 289 | min 0 | ID_TRICK_FLIP_N_KICKFLIP_UNDERFLIP
n_kickflip_darkcatch | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 309 | min 0 | ID_TRICK_DARKCATCH_N_KICKFLIP
n_kickflip4_underflip | latetrick_class | 150 | diff 2 | type 2 | cat 3 | id 292 | min 0 | ID_TRICK_FLIP_N_KICKFLIP4_UNDERFLIP
```


## 3. Other vault classes relevant to scoring (CONFIRMED present; values not analysed)
`physics_wipeout` (80 fields), `physics_wipeout_control` (6 collections), `anim_wipeout`, `visualtreatments_bail`, `fe_hudstate` (89 collections), `challenge_trick_group` (87),
`trickbook_camera_tracks`, `trickbook_loadingscreen_animations`. All 329 classes: `work/scoring/classes.txt`. Challenge vaults (`data/db/challengebanks/main.*`,
`progressionbanks/main.*`, `data/db/challenge_local_data/*`) are separate small vaults inside the same db.big.

## 4. HUD movies (CONFIRMED structure; `parse_apt` dumps in `work/scoring/apt_*.txt`, condensed `c_*.txt`)

Location: `data/fe/source/screens/hud2/` in `fedata.big` (apt/const/geo) and `fedynamic.big` (also rx2). Extract with
`bigx "G:/Skate 3 recomp/data/big/fedata.big" <out> screens/hud2/`. All are APT movies, stage 1280x720, 16 ms/frame (TU3 strings call them `.swf`).
TU3 strings (CONFIRMED): `hud2/trickdisplay2.swf` @0x8220F60C + `TrickDisplay` @0x8220F624; `hud2/homscoring.swf` @0x8220EFD4 + `HOMScoringHUD`;
`hud2/manualmeter.swf` @0x8220F79C + `ManualMeterHUD`; `hud2/trickanalyser.swf` @0x8220F7C4 + `TrickAnalyzerHUD`; `tricks/trickguide.swf` @0x8220FA24 + `TrickTutorial`.

### 4.1 `trickdisplay2` - in-game trick name / score / line / multiplier display
apt 109,450 B, const 3,195 B, geo 4,592 B, rx2 113,544 B. Exports: `mcTrickNameAnimation` (char 5), `__Packages.trickdisplay2` (char 86, class code).
87 characters; fonts: char 1 `Futura Shadow`, char 6 `FuturaOuterGlow`, char 9 `Futura Std Medium`.

Root timeline (char 0, 36 frames): frame 0 places the permanent instances; labels `intro` (f1), `outro` (f22); frame actions at f21 and f35. Root instances (depth, char, name, x,y):
```
d1  c18 mcScoreModes       (230,604)   score text + clean/sketchy modes
d3  c24 mcLinescoreHolder  (232,614)   "LINE:" counter (show/hide)
d5  c34 mcSwitch           (163.9,604) switch/fakie text
d7  c78 multiplier_mc      (164,604)   momentum multiplier + timer
d40 c5  mcTrickAnim2  (645,328.1) scale 0.80   four trick-name animation slots
d42 c5  mcTrickAnim3  (645,328.1) scale 0.80   (exported char 5 `mcTrickNameAnimation`)
d44 c5  mcTrickAnim1  (645,328.4) scale 0.80
d46 c5  mcTrickAnim0  (645,328.4) scale 0.80
d48..d60 c85 bigTrick_mc0..6 at x=122, y = 404,372,340,308,276,244,212 (32 px step; context / big-trick list)
INITACTION @103204 (class registration), ACTION @102944 (frame 0)
```
Sub-timelines (labels):
- char 5 `mcTrickNameAnimation` (260 f): `0` (f1) -> `0Outro` (f8) -> `0-1` (f102; slide/scale 1.36 -> 1.0, x 205 -> -20) -> `1Outro` (f117) -> `1-2` (f175) -> `2Outro` (f190). Holds `mcTrickName` (char 4, scale 1.45 at (258.4,-29.3)).
- char 4 (trick name holder): label `regular`; holds `mcText` -> char 3 -> text field `labelText` (char 2: Futura Shadow, 22 pt, colour 0xFFFFFEEC, left aligned, rect 504x30, placeholder 'Late Backfoot Heelflip BS Half Cab').
- char 18 `mcScoreModes` (126 f): labels `none`, `hold` (f1), `set` (f9), `hide` (f23); holds `mcScore` (char 17 at y=-42).
- char 17 `mcScore` (90 f): labels `none`, `clean` (f10), `sketchy` (f50); instances `mScoreGlow` (c8, FuturaOuterGlow 44 pt), `mScoreText` (c11, Futura Std Medium 44 pt white, '1,234', rect 154x58),
  `mCleanColor` / `mCleanPale` / `mCleanText` (c13; Futura Std Medium 22 pt; key `ID_SCORING_HUD_CLEAN`) at (-0.5/-4, 14), `mSketchy` (c16 at (120.9,14.1), key `ID_SCORING_HUD_SKETCHY`, 3 jittering copies, labels `none`/`sketchy`).
- char 24 `mcLinescoreHolder` (30 f): labels `show` (f0), `hide` (f15); holds `mcLinescore` (c23 at (0,10); labels `large`, `small`) with `labelGlow` / `labelText` (20 pt 'Large Score', glow 0xFF081D47 / text 0xFF91C7DB) and `mcLineGlow` / `mcLineTitle` ('Line:' -> `ID_SCORING_HUD_LINE`).
- char 34 `mcSwitch` (1 f) holds `mcTextSwitch` (c33 at (-73,-34), 30 f): labels `switch`, `fakie`, `empty`.
- char 78 `multiplier_mc` (140 f): labels `all`, `clear` (f20), `cleared` (f42), `clearlong` (f49). Children: `multiTimer_mc` (c49, 501 f, label `end` f498; children `mFill`, `mFillTop` = chars 41/48 with labels `x1`, `x1.5`, `x2`, `x3` every 5 frames),
  `mGlow` (c66, 115 f, labels `x1` f0, `x1.5` f5, `x2` f10, `x3` f30), `multiBG_mc` (c77, 150 f, labels `x1` f0, `x1.5` f9, `x2` f18, `x3` f35; includes char 76 text key 'ID_TRICKDISPLAY_15' = 'x1.5', Futura 27 pt, align 2, 0xFF001238 shadow / white).
  Also `mBlueGlow` (c59), `mFlicker` (c70).
- char 85 `bigTrick_mcN` (82 f): labels `hidden`, `intro` (f14), `idle` (f29), `outro` (f43), `moveup` (f73); holds `dmo1_mc` (c84) -> `title` text (c83, Futura Shadow 18 pt white, '#', rect 424x25, at (6,6)) over backing c82.

Script names in the constant pool (CONFIRMED strings; behaviour INFERRED): class `trickdisplay2` registered via `RegisterScreen`; methods `UpdateMultiplier`, `UpdateTrickScoring`, `UpdateStance`,
`UpdateLineDisplay`, `UpdateEntityTricks`, `UpdateTrickNames`, `SetState`, `ScreenShow`, `Clear`, `ResetLastClean`, `ResetLastSketchy`; host callbacks `TrickDisplay.RefreshTrickName`, `RefreshTrickNameOnly`, `CloseTrickDisplay`, `ContextTrickDone`, `CurrentTrickModified`;
C++ bridge calls via `HUDComponents`: `TrickDisplay_GetSequenceMultiplier`, `TrickDisplay_GetAllTrickData`, `GetGeneralInfo`, `GetLineScore`, `GetLineTimeRemaining`, `GetLineTimerMaxPoints`, `GetCurrentTrickName`, `GetCurrentTrickStance`, `GetCurrentTrickMetrics`; state vars `mLineTimerMaxPoints`, `mLastTimeRemainingSeconds`, `mMultiplierOpen`, `mScoreModeAnimState` ('clean'/'sketchy'), `kBIGTRICK_DISTANCE/POINTS/NUMBER/TIME`, `mMaxNumContextTricks`, `mPendingTricks`, `mNumTricksDisplayed`. Multiplier label strings: `x1`, `x1.5`, `x2`, `x3`.
No "Bailed" text lives in this movie (bail text is elsewhere; see section 5).

### 4.2 `homscoring` (Hall of Meat bail scoring)
apt 23,376 B; export `__Packages.homscoring`; 69 chars; fonts `Futura Shadow` (21), `FuturaOuterGlow` (49), `Futura Std Medium` (51). Root (64 f): labels `everything`, `intro` (f1), `outro` (f53); instances `mScore` (c25 at (53,506)),
`mMetric0..4` (c44 at x=112, y=499, 465, 431, ...), `mBonus`, `mThrasher_bg` (35,79), `mActual` (-16.5,134), `mCategory` (62,117; key `ID_TAG_CATEGORY_HALLOFMEAT` = 'Hall of Meat', 18 pt). Score field: Futura Shadow 48 pt, right aligned, 0xFFF5F2E2, '88888888', rect 358x63.
Metric sprite labels `duration`, `air`, `drop`, `rotation`, `speed`; bonus labels `car`, `dmo`, `tweak`, `ped`, `skater`; panel labels `hide`, `scoring`.
Host calls: `HOM_GetScore`, `HOM_GetBonusCollisionData`, `HOM_GetBonusCollisionScore`, `HOM_GetBonusData`, `HOM_GetBonusScores`; strings `ID_HOM_SPEED_VALUE`, `ID_COMMON_METRIC_METERS`, `ID_COMMON_METRIC_TIME`; sounds `FE_SOUND_HOM_TRANSITION`, `FE_SOUND_HOM_SCORE_RED`.

### 4.3 Other HUD movies
- `manualmeter` (apt 4,924 B, 21 chars): root labels `intro` (1), `outro` (15), `none` (29); instances `mArrow`, `mSweetspotNose`, `mSweetspotTail`, `mBacker`, `mBackerBorder`; sprite labels `off` / `rollover` / `on`; states AllOff / NoseRollover / NoseOn / TailRollover / TailOn.
- `trickanalyser` (apt 3,842 B): imports `source/controls/gesture_item :: Gesture Item`; root labels `intro` / `outro` / `none`; instance `mGestureComp` at (70.5,97.5) scale 1.5; labels `gestureOn` / `gestureOff`; host call `HUDComponents.TrickAnalyzer_GetTrickData`.
- `actionoverlay2` (apt 12,284 B): labels `none, button_intro/outro, dmo_intro/outro, ots_intro/outro, newItems_intro/outro`; imports `source/controls/button_item2`.
- `hudbase` (apt 4,958 B): loads `source/screens/hudComponents/centralhud.swf`; hosts messenger, countdown and trick display; calls `HUDHooks.RefreshTrickDisplay`, `SetTrickDisplayMode`, `UpdateStance`, `ResetTrickDisplay`; loads `trickdisplay` and `minimap`; root labels `intro` (f1), `outro` (f18).
- `hudcentral` (88 KB apt) already sits in `work/retail-ui`; not analysed here.
Full dumps: `work/scoring/apt_<name>.txt` (everything) and `c_<name>.txt` (labels, actions, new placements only). Frame-action bytecode (offsets such as `ACTION@107404`) was NOT disassembled; only the constant pool is listed.

## 5. Localisation (CONFIRMED English strings)
Source: `data/fe/languages/english/LANGUAGE_English_Global_skate3ng.BIN` + histogram in `miscboot.big` (already extracted as `work/retail-ui/english-global.bin`). Keys are hashed (`h=h*33+c`, init 0xFFFFFFFF, see `assets/src/apt_localization.cpp`),
so key names were recovered by hashing candidates. 13,606 entries; 2,051 keys resolved (`work/scoring/loc_resolved.tsv`); keyword scan of all values in `loc_keyword.tsv`. HUD-relevant resolved keys:
```
ID_HOM_BREAK	'Break'
ID_HOM_BREAK_MULT	'Broken (x{0:d})'
ID_HOM_BRUISED	'Bruised'
ID_HOM_BRUISED_MULT	'Bruised (x{0:d})'
ID_HOM_DISLOCATED	'Dislocated'
ID_HOM_DISLOCATED_MULT	'Dislocated (x{0:d})'
ID_HOM_SCRAPED	'Scraped'
ID_HOM_SCRAPED_MULT	'Scraped (x{0:d})'
ID_HOM_SPEED_VALUE	'{0:speed}'
ID_HOM_SPRAINED	'Sprained'
ID_HOM_SPRAINED_MULT	'Sprained (x{0:d})'
ID_RECORD_BESTS_01	'Highest Sequence Score'
ID_RECORD_BESTS_02	'Longest Sequence Time'
ID_RECORD_BESTS_03	'Most Tricks In a Sequence'
ID_SCORING_HUD_CLEAN	'CLEAN'
ID_SCORING_HUD_LINE	'LINE:'
ID_SCORING_HUD_SKETCHY	'SKETCHY'
ID_TRICKDISPLAY_15	'x1.5'
ID_TRICKDISPLAY_CONTEXTTYPE_OFF	'Off:'
ID_TRICKDISPLAY_CONTEXTTYPE_ON	'On:'
ID_TRICKDISPLAY_CONTEXTTYPE_OVER	'Over:'
ID_TRICK_TYPE_AIR_GRABS_DESC	'Grab then tweak or tweak then grab. Either hand or both. Every combination is a different grab you can do in the air.'
ID_TRICK_TYPE_AIR_TRICKS	'Grab Tricks'
ID_TRICK_TYPE_AIR_TRICKS_DESC	'Grabs, One-Foots, Fingerflips, Footplants, and more!'
ID_TRICK_TYPE_BACKFLIP	'Back Flip'
ID_TRICK_TYPE_BACKFLIP_DESC	'Start grabbing the board and pull down just as you take off into the air to start a back flip. Let go at the right time to land.'
ID_TRICK_TYPE_BANK	'Bank'
ID_TRICK_TYPE_BANK_DESC	'A Bank is a flat angled surface good for doing tricks on.'
ID_TRICK_TYPE_BONELESS	'Boneless'
ID_TRICK_TYPE_BONELESS_DESC	'Boneless tricks are triggered when you push during a ground grab.'
ID_TRICK_TYPE_BREAK	'Brake'
ID_TRICK_TYPE_BREAK_DESC	'Press and hold the button to slow yourself down. If you want to.'
ID_TRICK_TYPE_CANNONBALL	'Cannonball'
ID_TRICK_TYPE_CANNONBALL_DESC	'During a wipeout push forward to tuck yourself into a Cannonball. Tucking up will also help you spin or flip faster.'
ID_TRICK_TYPE_COPING	'Coping'
ID_TRICK_TYPE_COPING_DESC	'Coping is the grindable edge at the top of a transition, including pools and halfpipes. That is where you can do handplants.'
ID_TRICK_TYPE_DARK_CATCHES	'Dark Catches'
ID_TRICK_TYPE_DARK_CATCHES_DESC	'Catch the board with your feet while it is upside down.'
ID_TRICK_TYPE_DROP	'Drop'
ID_TRICK_TYPE_DROP_DESC	'A Drop is a big change in vertical height, airing off and dropping a long distance. The bigger the drop the bigger the points.'
ID_TRICK_TYPE_FAKIE	'Fakie'
ID_TRICK_TYPE_FAKIE_DESC	'Fakie is when a skater is riding backwards or a trick that is done while backwards.'
ID_TRICK_TYPE_FINGER_FLIPS	'Fingerflips'
ID_TRICK_TYPE_FINGER_FLIPS_DESC	'Fingerflips are flip tricks you can do when you are grabbing the board.'
ID_TRICK_TYPE_FLIP_TRICKS	'Flip Tricks'
ID_TRICK_TYPE_FLIP_TRICKS_DESC	'The core of your skating tricks. Master your board control with Flick-it.'
ID_TRICK_TYPE_FOOT_PLANTS	'Foot Plants'
ID_TRICK_TYPE_FOOT_PLANTS_DESC	'Footplants are easy as landing during a one foot.'
ID_TRICK_TYPE_FREELOOK	'Freelook'
ID_TRICK_TYPE_FREELOOK_DESC	'You can look up or down while off board and invert the controls in the Game Settings.'
ID_TRICK_TYPE_FRONTFLIP	'Front Flip'
ID_TRICK_TYPE_FRONTFLIP_DESC	'Your flips will be straight or off to the side depending on the angle you start them.'
ID_TRICK_TYPE_FS_AND_BS	'Frontside & Backside'
ID_TRICK_TYPE_FS_AND_BS_DESC	'FS stands for frontside. BS stands for Backside. Referring to the side that a trick is done on or how the skater approaches an obstacle.'
ID_TRICK_TYPE_GAP	'Gap'
ID_TRICK_TYPE_GAP_DESC	'An air between two points over something in between, including an air over grass, between two ramps or over a set of stairs.'
ID_TRICK_TYPE_GRABS	'Grabs'
ID_TRICK_TYPE_GRINDS_EDGE_TRICKS	'Grinds and Lip Tricks'
ID_TRICK_TYPE_GRINDS_EDGE_TRICKS_DESC	'All the grinds, slides, and lip tricks in the book and how to do them.'
ID_TRICK_TYPE_GRIND_GRABS	'Grind Grabs'
ID_TRICK_TYPE_GRIND_GRABS_DESC	'Mix in a few board grabs while grinding.'
ID_TRICK_TYPE_GROUND_GRABS	'Ground Grabs'
ID_TRICK_TYPE_GROUND_GRABS_DESC	'Easiest tricks in your bag. Just grab the board. No airtime required.'
ID_TRICK_TYPE_HAND_PLANTS	'Hand Plants'
ID_TRICK_TYPE_HAND_PLANTS_DESC	'Handplants are also called inverts.'
ID_TRICK_TYPE_HIPPY_JUMPS	'Hippy Jumps'
ID_TRICK_TYPE_HIPPY_JUMPS_DESC	'Not technically a plant, Hippy Jump is a trick unlike any other.'
ID_TRICK_TYPE_HOM	'Hall of Meat'
ID_TRICK_TYPE_HOM_DESC	"All the Hall of Meat actions you'll ever need."
ID_TRICK_TYPE_HUBBA	'Hubba'
ID_TRICK_TYPE_HUBBA_DESC	'Hubba is a type of ledge, a steep, fat ledge that slopes down beside a set of stairs, bank, transition or gap.'
ID_TRICK_TYPE_INTENTIONAL_BAIL	'Intentional Wipeout'
ID_TRICK_TYPE_INTENTIONAL_BAIL_DESC	'Press these at the same time to wipeout. In the air during a wipeout you can control your body and tweak into different positions.'
ID_TRICK_TYPE_JUMP	'Jump'
ID_TRICK_TYPE_JUMP_DESC	'Hit the button to jump while off your board.'
ID_TRICK_TYPE_KARATE_KICK	'Judo Kick'
ID_TRICK_TYPE_KARATE_KICK_DESC	'During a wipeout tweak to the right to get into a Judo Kick pose then see if you can line up a target.'
ID_TRICK_TYPE_LATE_FLIPS	'Late Flips'
ID_TRICK_TYPE_LATE_FLIPS_DESC	'Most flip tricks start on the ground, but you can also throw down tricks while you are in the air.'
ID_TRICK_TYPE_LEDGE	'Ledge'
ID_TRICK_TYPE_LEDGE_DESC	'Ledge is a square edge that a grind can be done on.'
ID_TRICK_TYPE_MANNY_PAD	'Manny Pad'
ID_TRICK_TYPE_MANNY_PAD_DESC	'Manny Pad is raised surface that is good for doing manual tricks across.'
ID_TRICK_TYPE_MANUALS	'Manuals'
ID_TRICK_TYPE_MANUALS_DESC	'Manuals at one time were called wheelies.'
ID_TRICK_TYPE_MOUNT_DISMOUNT	'Mount and Dismount'
ID_TRICK_TYPE_MOUNT_DISMOUNT_DESC	"You can dismount your board at almost anytime. On the ground, in the air and mid-trick. Grab onto it first if you don't want it to fly away."
ID_TRICK_TYPE_MOVNIG_OBJECTS	'Moving Objects'
ID_TRICK_TYPE_MOVNIG_OBJECTS_DESC	'Push, pull, slide and turn it into position then let go. You also have other options that appear when available.'
ID_TRICK_TYPE_NOLLIE_FLIPS	'Nollie Flips'
ID_TRICK_TYPE_NOLLIE_FLIPS_DESC	'Nollie tricks are done off the nose of the board.   Push forward then flick all the way down.'
ID_TRICK_TYPE_NO_COMPLYS	'No Complys'
ID_TRICK_TYPE_NO_COMPLYS_DESC	'No Comply is also called a Step Off by some, and may be the only good reason to push mongo.'
ID_TRICK_TYPE_NO_FOOTS	'No Foots'
ID_TRICK_TYPE_OFFBOARD_ACTIONS	'Offboard Actions'
ID_TRICK_TYPE_OFFBOARD_ACTIONS_DESC	'Want to have fun while you are off your board? Check out this step by step guide.'
ID_TRICK_TYPE_OLLIE_FLIPS	'Ollie Flips'
ID_TRICK_TYPE_OLLIE_FLIPS_DESC	'Pull down then flick up and you are in the world of ollie tricks.'
ID_TRICK_TYPE_ONE_FOOTS	'One Foots'
ID_TRICK_TYPE_ONE_FOOTS_DESC	'Add even more variety to your tricks by taking off either foot or both.'
ID_TRICK_TYPE_OTHER_TRICKS	'Other Tricks'
ID_TRICK_TYPE_OTHER_TRICKS_DESC	"Hippy Jumps, Coffins, Wallrides, and more. Here's the how-to."
ID_TRICK_TYPE_POWERSLIDE	'Powerslide'
ID_TRICK_TYPE_POWERSLIDE_DESC	'While moving, pull straight down or pull down from a turn to do a powerslide. Experiment with different angles, speeds and tricks.'
ID_TRICK_TYPE_PUSHOFF	'Push Off'
ID_TRICK_TYPE_PUSHOFF_DESC	'Use push-offs to extend your bails by pushing off the ground with your feet. For best results, push-off when upright in a cannonball pose!'
ID_TRICK_TYPE_RAILS	'Rails'
ID_TRICK_TYPE_RAILS_DESC	'Rails come in many sizes and shapes, but they are all skinny things to grind.'
ID_TRICK_TYPE_RETRIEVE	'Retrieve / Throw Board'
ID_TRICK_TYPE_RETRIEVE_BOARD_DESC	'You can retrieve your board by pressing board grab while on the ground. You can drop it or throw it, too.'
ID_TRICK_TYPE_REVERT	'Revert'
ID_TRICK_TYPE_REVERT_DESC	'A revert is a quick 180 powerslide. With the left stick moved to the left or right, quickly move it down and around to the other side. '
ID_TRICK_TYPE_SESSION_MARKER	'Session Marker'
ID_TRICK_TYPE_SESSION_MARKER_DESC	'Session Marker is a place you can set and then return to, but you only get one at a time.'
ID_TRICK_TYPE_SKITCHING	'Skitching'
ID_TRICK_TYPE_SKITCHING_DESC	'Hold the button when behind a vehicle to skitch. If it’s too far away keep holding the button as you approach to make the car slow down.'
ID_TRICK_TYPE_SPREAD_EAGLE	'Spread Eagle'
ID_TRICK_TYPE_SPREAD_EAGLE_DESC	'During a wipeout pull down to spread out your arms and legs. This will slow down your spin or flip. It can also be used for gliding!'
ID_TRICK_TYPE_SPRINT	'Sprint'
ID_TRICK_TYPE_SPRINT_DESC	'No world records here, but sprint does help you go just a little faster when you are off board.'
ID_TRICK_TYPE_STEPUP	'Step-up'
ID_TRICK_TYPE_STEPUP_DESC	'Step Up is when a skater airs up to a higher landing point. The higher the Step Up the higher the points.'
ID_TRICK_TYPE_SWITCH	'Switch'
ID_TRICK_TYPE_SWITCH_DESC	'Switch is when a skater is riding in the opposite stance from how they normally ride.'
ID_TRICK_TYPE_TERMINOLOGY	'Terminology'
ID_TRICK_TYPE_TERMINOLOGY_DESC	'Some definitions for those who might be wondering what a Hubba is.'
ID_TRICK_TYPE_TORPEDO	'Torpedo'
ID_TRICK_TYPE_TORPEDO_DESC	'During a wipeout tweak to the left to get yourself into a Torpedo.'
ID_TRICK_TYPE_TRANSFER	'Transfer'
ID_TRICK_TYPE_TRANSFER_DESC	'A Transfer is when a skater airs to a different riding area, including a transfer over a spine or from one ramp to another.'
ID_TRICK_TYPE_TRANSITION	'Transition / Tranny'
ID_TRICK_TYPE_TRANSITION_DESC	'Transition is a curved surface and is also a style of skating that includes pools, halfpipes and bowls. Any transition can be used for pumping.'
ID_TRICK_TYPE_TWEAKS	'Tweaks'
ID_TRICK_TYPE_UNDER_FLIPS	'Underflips'
ID_TRICK_TYPE_UNDER_FLIPS_DESC	'Quickly and smoothly flip the board in the opposite direction to perform an underflip.'
ID_TRICK_TYPE_WALK	'Walk'
ID_TRICK_TYPE_WALK_DESC	"Getting off board lets you get to places you can't while skating. Hint: Look for stairs."
```

Keys unresolved but values found: 0f7ac614 'Bailed!', 017e973c 'You Bailed!', 3c47b67e 'You bailed!', 367b9737 'You bailed', 30a21078 '{0:s} bailed!', 26178cff 'Momentum',
362ac4b8 'Get a score multiplier to help with the points'. Trick name keys are the `TrickName_HAL` values in section 2.4 (e.g. ID_TRICK_FLIP_HARDFLIP 'Hardflip', ID_TRICK_GRIND_WILLIE 'Willie').
The 'x1' / 'x2' / 'x3' multiplier art is movie-internal (frame labels); only 'x1.5' has a key (ID_TRICKDISPLAY_15).

## 6. IDA - CONFIRMED
Method: copied `s3 partial debug symbols\sk83_tu3.i64` to `work/scoring/ida_copy.i64` (original untouched) and ran
`"C:\Program Files\IDA Professional 9.5\idat.exe" -A -S"work\scoring\ida_dump.py" work\scoring\ida_copy.i64`. Headless works. Outputs: `ida_names.txt` (1,828 matching names, 873 functions),
`ida_strings_match.txt` (4,933 strings with xrefs), `ida_strings_all.txt` (91,315 strings). Image base 0x82000000 (Xbox 360 TU3).

Strings (CONFIRMED): `Score::MomentumMeter` @0x82084BE0 (xref ScoreModule ctor 0x82DA2D84), `Score::HoM::WipeoutScorer` @0x82084BF8, `TrickDisplayHUD` @0x82192C6C and @0x82231F4C, `HOMScoringHUD` @0x82192CC0, `TrickAnalyzerHUD` @0x82192D40,
`ManualMeterHUD` @0x82192D70, `GetMomentumScore` @0x82222208, `GetSequenceMultiplier` @0x82222258, `GetMomentumMaxPoints` @0x822222C4, `TrickDisplay_GetSequenceMultiplier` @0x821F4064, `TrickDisplay_GetAllTrickData` @0x82222340,
`Multiplier:  %.2f` @0x821EBD1C, `ActivateMinimalScoringHUD` @0x8207FCAC, `DeactivateMinimalScoringHUD` @0x8207FC90, `_global.TrickDisplay.RefreshTrickName` @0x8221C2F4, `ID_SCORE_NOT_COUNTED` @0x821F4AE4.

### 6.1 HUD bridge (TrickDisplayCmdTranslator, HUD components, TrickDisplayManager)
```
823018C0  const Sk8::FE::TrickDisplayCmdTranslator::`vftable'
825C23B0  public: virtual void __cdecl Sk8::FE::TrickDisplayCmdTranslator::Initialize(void)
825C2700  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_GetCurrentTrickStance(class AptValue *,int)
825C27C0  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_GetCurrentTrickMetrics(class AptValue *,int)
825C2888  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_GetCurrentSequenceScore(class AptValue *,int)
825C28A0  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_GetFormattedCurrentSequenceScore(class AptValue *,int)
825C28E0  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_GetMomentumScore(class AptValue *,int)
825C28F8  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_GetLineScore(class AptValue *,int)
825C2910  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_GetLineTimeRemaining(class AptValue *,int)
825C2950  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_GetSequenceMultiplier(class AptValue *,int)
825C29C8  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_GetGestureString(class AptValue *,int)
825C2A08  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_GetLineTimerFirstThreshold(class AptValue *,int)
825C2A48  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_GetLineTimerSecondThreshold(class AptValue *,int)
825C2A88  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_GetLineTimerThirdThreshold(class AptValue *,int)
825C2AC8  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_GetMomentumMaxPoints(class AptValue *,int)
825C2AE0  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_GetLineTimerMaxPoints(class AptValue *,int)
825C2AF8  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_GetLineTimerPoints(class AptValue *,int)
825C2B10  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_GetFormatLineScore(class AptValue *,int)
825C2B50  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_IsSketchyLanding(class AptValue *,int)
825C2B80  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_TrickDisplay_GetAllTrickData(class AptValue *,int)
825C2D48  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_GetCurrentTrickName(class AptValue *,int)
825C2D60  public: static class AptValue * __cdecl Sk8::FE::TrickDisplayCmdTranslator::sMethod_IsStanceTrickGesturesFlipped(class AptValue *,int)
825E4D00  public: bool __cdecl Sk8::FE::TrickDisplayManager::GetNollieTrick(void)
825E4F40  public: void __cdecl Sk8::FE::TrickDisplayManager::Update(unsigned int)
825E51A0  private: void __cdecl Sk8::FE::TrickDisplayManager::RefreshTrickDisplay(void)
8265D988  public: static class AptValue * __cdecl Sk8::HUD::HUDComponentsCmdTranslator::sMethod_TrickDisplay_GetCurrentTrickName(class AptValue *,int)
8265D9E8  public: static class AptValue * __cdecl Sk8::HUD::HUDComponentsCmdTranslator::sMethod_TrickDisplay_GetSequenceMultiplier(class AptValue *,int)
8265DA20  public: static class AptValue * __cdecl Sk8::HUD::HUDComponentsCmdTranslator::sMethod_TrickDisplay_GetFormatDistance(class AptValue *,int)
82773548  private: void __cdecl Sk8::Physics::PhysOutModule_Hud::UpdateAirContextData(struct Sk8::Physics::PhysOut const *,class Sk8::BE::StatsBackEnd *,class Sk8::BE::TricksBackEnd *)
82773788  private: void __cdecl Sk8::Physics::PhysOutModule_Hud::UpdateHUDsAndObjectGrabbing(struct Sk8::Physics::PhysOut const *,class Sk8::BE::StatsBackEnd *)
82774648  private: void __cdecl Sk8::Physics::PhysOutModule_Hud::ReactivateScoring(class Sk8::BE::TricksBackEnd *)
82774DA0  private: void __cdecl Sk8::Physics::PhysOutModule_Hud::UpdateWipeouts(struct Sk8::Physics::PhysOut const *,class Sk8::BE::TricksBackEnd *,class Sk8::BE::StatsBackEnd *)
82774E88  private: void __cdecl Sk8::Physics::PhysOutModule_Hud::StartWipeout(struct Sk8::Physics::PhysOut const *,class Sk8::BE::TricksBackEnd *)
82852A20  int __cdecl Lua::ModuleHUD2::ShowTrickDisplayContext(struct lua_State *)
82DA4EE8  private: bool __cdecl Sk8::FE::TrickDisplayManager::IsNollieTrick(enum Sk8::Score::EScorableID)
```

### 6.2 Scoring core (ScoreModule, collectors, meters, wipeout scorers, attribute classes), first 400 matches
```
820862A8  private: static class Sk8::Score::TrickDatabase * SingletonHolder<class Sk8::Score::TrickDatabase,class DynamicMemorySingletonTypeTraits<class Sk8::Score::TrickDatabase>>::sInstance
821F4D28  aHomscoring_2
821F4D34  aHomscoring_3
821F4D40  aHomscoring_4
821F4D4C  aHomscoring_5
821F4D58  aHomscoring_6
821F4D64  aHomscoring_7
8220C02C  aHomscoring_0
8220C10C  aHomscoring_1
8232812C  const Sk8::Score::HandplantCollector::`vftable'
82328154  const Sk8::Score::OffboardCollector::`vftable'
8232817C  const Sk8::Score::Nursary::`vftable'
823281A4  const Sk8::Score::AirCollector::`vftable'
823281CC  const Sk8::Score::GrindCollector::`vftable'
823281F4  const Sk8::Score::GroundCollector::`vftable'
82328254  const Sk8::Score::MomentumMeter::`vftable'
82328264  const Sk8::Score::ScoringMeter::`vftable'
82328274  const Sk8::Score::HoM::EntityWipeoutScorer::`vftable'
8232827C  const Sk8::Score::HoM::PedestrianWipeoutScorer::`vftable'
82328284  const Sk8::Score::HoM::VehicleWipeoutScorer::`vftable'
823294E4  const Sk8::Physics::PhysOutConditioner_Scoring::`vftable'
82380128  public: virtual void __cdecl Attrib::Attrib_Gen_ClassRefSpec_scoring_trick_TypeHandler::Assign(void *,void const *)
8245F120  public: __cdecl Attrib::Gen::scoring_trick::scoring_trick(unsigned __int64,unsigned int)
825E7B40  public: struct Sk8::FE::tTrickGuideInputSlot const & __cdecl Attrib::Gen::scoring_trick::TrickButtonInputs(unsigned int)const
826187E8  public: __cdecl Attrib::Gen::scoring_trickcategory::scoring_trickcategory(unsigned __int64,unsigned int)
82618850  public: __cdecl Attrib::Gen::scoring_tricksubcategory::scoring_tricksubcategory(unsigned __int64,unsigned int)
826DCE80  public: static void __cdecl DynamicMemorySingletonTypeTraits<class Sk8::Score::TrickDatabase>::Construct(class Sk8::Score::TrickDatabase * &,char const *)
8289D428  public: __cdecl Attrib::Gen::scoring2_general::scoring2_general(unsigned __int64,unsigned int)
82DA1AB8  public: virtual void * __cdecl Sk8::Score::TrickDatabase::`vector deleting destructor'(unsigned int)
82DA1B20  public: virtual __cdecl Sk8::Score::TrickDatabase::~TrickDatabase(void)
82DA1BF0  private: void __cdecl Sk8::Score::TrickDatabase::CollectTrickData(void)
82DA2228  public: __cdecl Sk8::Score::TrickScoringSettings::TrickScoringSettings(void)
82DA22A8  public: __cdecl Sk8::Score::TrickScoringSettings::TrickScoringSettings(unsigned int)
82DA2340  public: void __cdecl Sk8::Score::TrickScoringSettings::Set(class Attrib::Gen::scoring_trick const &,unsigned int)
82DA25B8  public: void __cdecl Sk8::Score::TrickScoringSettings::LookupTrick(char const *)
82DA2720  public: __cdecl Attrib::Gen::scoring2_states::scoring2_states(unsigned __int64,unsigned int)
82DA27B8  public: virtual void * __cdecl Sk8::Score::ScoringMeter::`scalar deleting destructor'(unsigned int)
82DA28B8  public: __cdecl Attrib::Gen::scoring_wipeouts::scoring_wipeouts(unsigned __int64,unsigned int)
82DA2930  public: __cdecl Sk8::Score::ScoreModule::ScoreModule(struct Sk8::Physics::PhysOut *)
82DA2E10  public: __cdecl Sk8::Score::ScoreModule::~ScoreModule(void)
82DA3070  public: void __cdecl Sk8::Score::ScoreModule::Reset(void)
82DA33E0  public: void __cdecl Sk8::Score::ScoreModule::Update(struct Sk8::Physics::PhysOutConditionerExternalInput const &)
82DA37B0  private: void __cdecl Sk8::Score::ScoreModule::CheckSequence(void)
82DA3C68  private: void __cdecl Sk8::Score::ScoreModule::DigestExternalInput(struct Sk8::Physics::PhysOutConditionerExternalInput const &)
82DA3D58  private: enum Sk8::Score::EScorableIDCategory __cdecl Sk8::Score::ScoreModule::GetCurrentScorableCategory(void)const
82DA3DD8  private: enum Sk8::Score::EScoreCollectorType __cdecl Sk8::Score::ScoreModule::CalculateScoreCollectorType(void)
82DA4010  private: void __cdecl Sk8::Score::ScoreModule::ManageCurrentCollector(void)
82DA4238  private: void __cdecl Sk8::Score::ScoreModule::FillPhysOut(void)
82DA4728  public: __cdecl Sk8::Score::Sequence::Sequence(struct Sk8::Physics::PhysOut *,class Sk8::Score::GlobalMetrics const *)
82DA4838  public: void __cdecl Sk8::Score::Sequence::Reset(void)
82DA48B8  private: void __cdecl Sk8::Score::Sequence::End(void)
82DA4A48  public: void __cdecl Sk8::Score::Sequence::FillPhysOut(void)
82DA4BA8  public: __cdecl Sk8::Score::ScoringMeter::ScoringMeter(struct Sk8::Physics::PhysOut *)
82DA5B98  public: __cdecl Sk8::Score::ScoreHolder::ScoreHolder(struct Sk8::Physics::PhysOut *,class Sk8::Score::GlobalMetrics const *)
82DA5C78  public: void __cdecl Sk8::Score::ScoreHolder::Reset(void)
82DA5D18  public: float __cdecl Sk8::Score::ScoreHolder::CalcPointPenalty(enum Sk8::Score::EScorableID)const
82DA5DE0  public: bool __cdecl Sk8::Score::ScoreHolder::AttemptToAnnounceTrickBeginning(class Sk8::Score::Scorable &)
82DA5EF0  public: bool __cdecl Sk8::Score::ScoreHolder::UpdateActiveScorable(class Sk8::Score::Scorable &)
82DA60F0  public: void __cdecl Sk8::Score::ScoreHolder::AnnounceTrickCancelled(class Sk8::Score::Scorable &)
82DA6198  private: void __cdecl Sk8::Score::ScoreHolder::EndTrickGeneric(enum Sk8::Score::EScorableID)
82DA6260  public: void __cdecl Sk8::Score::ScoreHolder::EndAirTrick(enum Sk8::Score::EScorableID,float)
82DA6408  public: void __cdecl Sk8::Score::ScoreHolder::OffboardRunout(void)
82DA6468  public: void __cdecl Sk8::Score::ScoreHolder::RewaredAirSequence(float)
82DA6538  public: void __cdecl Sk8::Score::ScoreHolder::EndSequence(float,bool)
82DA6630  public: void __cdecl Sk8::Score::ScoreHolder::FillPhysOut(void)
82DA6898  public: enum Sk8::Score::EEntityType const & __cdecl Attrib::Gen::scoring_entities::EntityType(void)const
82DA7C78  public: __cdecl Sk8::Score::AirCollector::AirCollector(struct Sk8::Physics::PhysOut *,class Sk8::Score::GlobalMetrics *,class Sk8::Score::ScoreHolder *)
82DA7DA0  public: virtual void __cdecl Sk8::Score::AirCollector::Reset(void)
82DA8078  public: virtual void __cdecl Sk8::Score::AirCollector::Enter(void)
82DA8360  private: void __cdecl Sk8::Score::AirCollector::FillAirPeriodData(struct Sk8::Score::AirPeriodData &)
82DA88E8  private: float __cdecl Sk8::Score::AirCollector::CalculateGapScore(void)const
82DA89A0  private: float __cdecl Sk8::Score::AirCollector::UpdateGapDetection(void)
82DA8A70  public: virtual void __cdecl Sk8::Score::AirCollector::Update2_TrickAnalysis(void)
82DA8BE0  private: float __cdecl Sk8::Score::AirCollector::UpdateSpinMetric(void)
82DA8EB8  private: float __cdecl Sk8::Score::AirCollector::UpdateFlipMetric(void)
82DA8FF8  private: float __cdecl Sk8::Score::AirCollector::UpdateTrajectoryMetrics(void)
82DA91C0  private: void __cdecl Sk8::Score::AirCollector::UpdateScorableList(void)
82DA9218  private: void __cdecl Sk8::Score::AirCollector::EndCurrentTrick(void)
82DA92B8  private: void __cdecl Sk8::Score::AirCollector::StartNewTrick(enum Sk8::Score::EScorableID,unsigned int,float)
82DA93D8  private: float __cdecl Sk8::Score::AirCollector::UpdateTricks(void)
82DA9920  private: void __cdecl Sk8::Score::AirCollector::UpdateScoreThresholds(bool)
82DA9A18  public: virtual void __cdecl Sk8::Score::AirCollector::FillPhysOut(void)
82DA9A70  public: virtual void __cdecl Sk8::Score::GrindCollector::Reset(void)
82DA9B08  public: virtual void __cdecl Sk8::Score::GrindCollector::Exit(bool)
82DA9C88  private: void __cdecl Sk8::Score::GrindCollector::EndCurrentTrick(void)
82DA9D68  public: virtual void __cdecl Sk8::Score::GrindCollector::Update2_TrickAnalysis(void)
82DAA078  public: __cdecl Sk8::Score::GroundCollector::GroundCollector(struct Sk8::Physics::PhysOut *,class Sk8::Score::GlobalMetrics *,class Sk8::Score::ScoreHolder *)
82DAA188  public: virtual void __cdecl Sk8::Score::GroundCollector::Reset(void)
82DAA2D8  public: virtual void __cdecl Sk8::Score::GroundCollector::Exit(bool)
82DAA4C0  public: virtual void __cdecl Sk8::Score::GroundCollector::Update2_TrickAnalysis(void)
82DAA550  private: void __cdecl Sk8::Score::GroundCollector::EndCurrentPowerslide(void)
82DAA5E8  private: float __cdecl Sk8::Score::GroundCollector::UpdatePowerslide(void)
82DAA868  private: void __cdecl Sk8::Score::GroundCollector::EndCurrentManual(void)
82DAA8E0  private: float __cdecl Sk8::Score::GroundCollector::UpdateManual(void)
82DAAC10  private: float __cdecl Sk8::Score::GroundCollector::UpdateRevert(void)
82DAAE60  private: void __cdecl Sk8::Score::GroundCollector::StartNewGrab(enum Sk8::Score::EScorableID)
82DAAEC8  private: float __cdecl Sk8::Score::GroundCollector::UpdateGrabs(void)
82DAB2A8  public: virtual bool __cdecl Sk8::Score::GroundCollector::IsActivitySequenceWorthy(bool)const
82DAB588  private: void __cdecl Sk8::Score::GroundCollector::UpdateScoreThresholds(void)
82DAB5E8  public: virtual void __cdecl Sk8::Score::GroundCollector::FillPhysOut(void)
82DAB6A8  public: virtual void __cdecl Sk8::Score::HandplantCollector::Exit(bool)
82DAB7D0  private: void __cdecl Sk8::Score::HandplantCollector::UpdateHeight(void)
82DAB8B0  public: virtual void __cdecl Sk8::Score::HandplantCollector::Update2_TrickAnalysis(void)
82DAB910  private: void __cdecl Sk8::Score::HandplantCollector::EndCurrentHandplant(void)
82DAB9A8  private: void __cdecl Sk8::Score::HandplantCollector::StartNewHandplant(enum Sk8::Score::EScorableID,unsigned int)
82DABA10  private: void __cdecl Sk8::Score::HandplantCollector::UpdateHandplants(void)
82DABD48  public: virtual void __cdecl Sk8::Score::OffboardCollector::Exit(bool)
82DABE48  public: virtual void __cdecl Sk8::Score::OffboardCollector::Update2_TrickAnalysis(void)
82DABFB0  private: float __cdecl Sk8::Score::OffboardCollector::UpdateHippyJumps(void)
82DAC390  public: __cdecl Sk8::Score::Nursary::Nursary(struct Sk8::Physics::PhysOut *,class Sk8::Score::GlobalMetrics *,class Sk8::Score::ScoreHolder *)
82DAC408  public: virtual void * __cdecl Sk8::Score::GroundCollector::`vector deleting destructor'(unsigned int)
82DAC498  private: void __cdecl Sk8::Score::Nursary::ProcessAnimData(void)
82DAC698  protected: void __cdecl Sk8::Score::Nursary::StartScorable(class Util::FastString<36> const &,enum Sk8::Score::EScorableID,float,class Sk8::Score::Scorable *,unsigned int,float)const
82DAC710  public: void __cdecl Sk8::Score::Nursary::UpdateScoreThreshold(enum Sk8::Score::EScoreThresholdType,float)
82DAC780  protected: void __cdecl Sk8::Score::Nursary::CheckForHippyFlip(void)
82DACE30  public: virtual void * __cdecl Sk8::Score::HoM::VehicleWipeoutScorer::`scalar deleting destructor'(unsigned int)
82DACEB0  public: __cdecl Sk8::Score::HoM::WipeoutScorer::WipeoutScorer(struct Sk8::Physics::PhysOut *)
82DAD0A8  public: void __cdecl Sk8::Score::HoM::WipeoutScorer::Reset(void)
82DAD368  private: unsigned int __cdecl Sk8::Score::HoM::WipeoutScorer::GetBoneScoreForDamageLevel(enum Sk8::Score::HoM::EDamageLevel)const
82DAD448  private: unsigned int __cdecl Sk8::Score::HoM::WipeoutScorer::GetBoneScore(void)const
82DAD728  private: void __cdecl Sk8::Score::HoM::WipeoutScorer::UpdateBodyTweaks(void)
82DADC48  private: void __cdecl Sk8::Score::HoM::WipeoutScorer::OutputBailData(void)const
82DAE230  private: void __cdecl Sk8::Score::HoM::WipeoutScorer::UpdateCharacterDamage(struct Sk8::Physics::PhysOutConditionerExternalInput const &)
82DAE6F0  private: void __cdecl Sk8::Score::HoM::WipeoutScorer::DamageBone(class Sk8::Score::HoM::BoneInfo &,enum Sk8::Score::HoM::EBoneIndex,enum Sk8::Score::HoM::EBoneIndex,float)
82DAE7A8  private: void __cdecl Sk8::Score::HoM::WipeoutScorer::PreUpdateBones(void)
82DAE9A8  private: void __cdecl Sk8::Score::HoM::WipeoutScorer::UpdateBones(void)
82DAEBC0  private: void __cdecl Sk8::Score::HoM::WipeoutScorer::EndAir(void)
82DAF890  public: __cdecl Sk8::Score::HoM::EntityWipeoutScorer::EntityWipeoutScorer(void)
82DAF948  public: virtual void __cdecl Sk8::Score::HoM::PedestrianWipeoutScorer::Update(struct Sk8::Physics::PhysOutConditionerExternalInput const &)
82DAFAB0  private: unsigned int __cdecl Sk8::Score::HoM::PedestrianWipeoutScorer::GetPointValueFromEntityType(enum Sk8::Score::EEntityType)const
82DAFBC0  public: virtual void __cdecl Sk8::Score::HoM::VehicleWipeoutScorer::Update(struct Sk8::Physics::PhysOutConditionerExternalInput const &)
82DAFD28  private: unsigned int __cdecl Sk8::Score::HoM::VehicleWipeoutScorer::GetPointValueFromEntityType(enum Sk8::Score::EEntityType)const
82DE4188  public: __cdecl Sk8::Physics::PhysOut_Scoring2::PhysOut_Scoring2(void)
82DE43C0  private: void __cdecl Sk8::Physics::PhysOut_Scoring2::SetResetValues(void)
82DEF720  public: virtual void * __cdecl Sk8::Physics::PhysOutConditioner_Scoring::`scalar deleting destructor'(unsigned int)
82DEF788  public: virtual __cdecl Sk8::Physics::PhysOutConditioner_Scoring::~PhysOutConditioner_Scoring(void)
82DEF808  public: virtual void __cdecl Sk8::Physics::PhysOutConditioner_Scoring::Reset(void)
82DEF810  public: virtual void __cdecl Sk8::Physics::PhysOutConditioner_Scoring::Update(struct Sk8::Physics::PhysOutConditionerExternalInput const &)
```

Key entry points: `ScoreModule::Update` 0x82DA33E0, `ScoreModule::CheckSequence` 0x82DA37B0, `ScoreHolder::EndSequence` 0x82DA6538, `ScoreHolder::CalcPointPenalty` 0x82DA5D18 (duplicate-trick penalty candidate, INFERRED),
`ScoringMeter::ScoringMeter` 0x82DA4BA8, `AirCollector::CalculateGapScore` 0x82DA88E8, `TrickScoringSettings::Set(scoring_trick)` 0x82DA2340, `TrickDatabase::CollectTrickData` 0x82DA1BF0,
`scoring2_general` ctor 0x8289D428, `scoring2_states` ctor 0x82DA2720, `scoring_wipeouts` ctor 0x82DA28B8, `scoring_trick` ctor 0x8245F120.
These are where to start disassembling to turn the tuning values into exact formulas (not done; UNKNOWN).

## 7. UNKNOWN / next steps
- Names for about 79 `Hash_` fields (mostly new in S3). Route: disassemble the generated accessor stubs of `Attrib::Gen::scoring2_general/states/wipeouts` (each passes the field key hash), or follow layout offsets in `ScoreModule` / `ScoringMeter` code.
- Exact runtime formulas (how `PointRateScalarVsBaseScore`, `DuplicateTrickPenalty`, momentum thresholds combine; units of `AirHeightToPeak` etc.).
- AS2 bytecode of the HUD frame actions and class methods (`AptScript` in `assets/src/apt_script.cpp` can run them).
- rx2 texture pages for `trickdisplay2` extracted (`work/scoring/hud/`) but not decoded.
