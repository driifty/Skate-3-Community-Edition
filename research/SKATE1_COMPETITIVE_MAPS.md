# Skate (2007) Spot Battle audit and playtest checklist

## Retail roster and names

The Xbox 360 disc supplies 26 local records under `ownthespot_multi_offline` and 26 under `ownthespot_online`. The local Spot Battle row of `BackEndState_PartyPlay::mLocations` confirms the 26 entries and their original ordering. Each row selects world `BAM`. The 20 numbered `mp_fp_u1_ownspot*` records are included in that same menu row. The previous importer required the internal name to contain `spotbattle_`, which hid all 20.

The original menu resolves `challenges.LocationID` in `GetLocationName` at 0x838B58C8. CE now reads that key in the game's `english.big` Global archive with its own histogram. `Title` is an activity label that can be shared across multiple spots. For example, the retail record for The Claw has `DEVIL'S FINGERTIP` as its activity title and `THE CLAW` as its Party Play location name. The CE picker adds the existing Skate 1 prefix to the retail location string.

The original registration's unlock checks are in `NextLocation` and `PreviousLocation`. They use the registered unlock IDs and Own the Spot career ownership. CE exposes every installed Spot Battle from its own picker, since the Skate 1 career save and unlock system are outside this import.

## Spawn assignments

Retail Xbox 360 Spot Battle's offline setup in `skater.bin` (`h_F5B06A99D52C161C` at `0x1C4628`, PCs 11–48) initializes each player's score to zero. It places Player 1 at `SkateAttemptSpawnPoint` sub-location 0 and puts the other players at `Location` using their player index. On each handoff the offline `challenge_setup` handler (`h_5B921EA652ECCE25` at `0x268F74`, PCs 22–55) selects the active skater from `OrderList`, passes the skater's zero-based ID to `SetPlayer`, and explicitly passes sub-location 0 to `AI.RepositionAI`. It updates the camera, active player indicator and that player's current score after placement. The timeout handler (`h_F86CC7A7A8DA0133` at `0x1F5B64`, PCs 34–42) sends the outgoing rider back to `Location`. The binding at `0x82FB7448` defaults an omitted position argument to the zero-based player ID. `StartLocation` and `MapStartLocation` resolve to empty inherited values for the local Claw record.

`cLocationManager::AddLocationData` at `0x829DC5A8` registers the compiled RW4 location descriptors. `GetSpawnLocation` at `0x829B3720` uses their indexed matrices for turn placement and falls back to world-Z spacing if the requested index is absent. `BAM.loc` carries the streamer position for the name but omits these matrices. Both high and low retail copies of The Claw's descriptors in `BAM.xsf` (asset IDs `6b6039f3857f77ed` and `7b8c47cf06ffea95`) agree. The attempt has one sub-location. Its base position was 16.07 m away horizontally and 2.36 m lower. The observer has eight sub-locations. The first four correspond to the local player slots.

| Player | Active sub-location and position (X, Y, Z) | Waiting sub-location and position (X, Y, Z) |
| --- | --- | --- |
| 1 | 0 (608.447, -57.211, 1012.101) | 0 (614.801, -57.720, 1000.165) |
| 2 | 0 (608.447, -57.211, 1012.101) | 1 (612.804, -56.508, 1020.506) |
| 3 | 0 (608.447, -57.211, 1012.101) | 2 (614.648, -58.208, 1009.24) |
| 4 | 0 (608.447, -57.211, 1012.101) | 3 (614.964, -58.490, 1014.34) |

CE now reads the compiled locations with the existing RW4 reader and gives the authored slot matrices to the turn graph. The picker places the loading arrival at observer slot 0. The table below lists the authored slot-0 transforms for each role. Heading is measured from world +Z toward +X. The local ground probe still runs from 0.75 m above the locator to 500 m below, with a 0.15 m lift above the hit, as in Skate 1's `SkaterManager::AdjustSpawnPosition` at `0x82A41240`.

## Manual playtest checklist

For each row, launch the spot from **Party Play → Spot Battle**, confirm the menu title and compare the first ride against the attempt position and heading. With two players, finish or time out a turn and verify that the next rider uses the same attempt marker while the previous rider moves to the observer area. Try a trick inside and outside the scoring zone, then compare the banked points and the leaderboard. Use **Mods → Party Play+ → Skip 3-2-1 Countdown** to check both starts.

| # | Retail English title | Local record | Active locator and authored pose | Observer locator and authored pose | Previous CE title |
| --- | --- | --- | --- | --- | --- |
| 1 | THE WALRUS | `mp_spotbattle_oldtown_warehouststeps` | `ol_spotbattle_financial_walrus_challengelocator` (456.83, -39.35, 437.88), 179.4° | `ol_spotbattle_financial_walrus_observer_locator` (454.29, -39.17, 430.07), 53.5° | Warehouse Steps |
| 2 | 30 STAIR RAIL | `mp_spotbattle_financial_matrixrail` | `OL_spotbattle_financial_matrixrail_challengelocator` (460.31, -43.00, 590.12), -24.8° | `OL_spotbattle_financial_matrixrail_observer_locator` (452.04, -42.72, 599.32), 115.7° | Matrix Rail |
| 3 | MINI MEGA | `mp_spotbattle_urbanres_minimega` | `ol_spotbattle_urbanres_minimega_challengelocator` (461.46, 102.08, -842.82), 28.8° | `ol_spotbattle_urbanres_minimega_observerlocator` (459.40, 102.60, -846.05), 21.8° | Mini Mega |
| 4 | DUMPSTER DIVING | `mp_spotbattle_suburbs_dumpsters` | `OL_spotbattle_suburbs_dumpsters_challengelocator` (245.95, 173.07, -1614.97), -171.5° | `OL_spotbattle_suburbs_dumpsters_observerlocator` (236.67, 174.20, -1638.20), 63.3° | Dumpsters |
| 5 | X GAMES | `mp_spotbattle_financial_xgames` | `OL_SpotBattle_XGames_ChallengeLocator` (5.54, 8.69, 2003.49), -90.1° | `OL_SpotBattle_XGames_ObserverLocator` (-104.18, -14.12, 2002.04), 89.2° | X Games |
| 6 | MEGA COMPOUND | `mp_spotbattle_outskirts_megapark` | `OL_SpotBattle_megapark_challengelocator` (-139.85, 143.06, -968.61), 43.8° | `OL_SpotBattle_megapark_observerchallengelocator` (-66.84, 125.83, -886.82), -134.1° | Mega Park |
| 7 | JUNK JIVING | `mp_fp_u1_ownspot01` | `suburbs_fp_u1_ownspot01_challengelocator01` (-822.78, 220.82, -1746.70), 115.6° | `suburbs_fp_u1_ownspot01_observerlocator` (-795.94, 215.89, -1776.34), 7.1° | New |
| 8 | THE RIGHT GRIND | `mp_fp_u1_ownspot02` | `fp_u1_ownspot02_challengelocator` (227.60, 172.56, -1602.49), -89.2° | `fp_u1_ownspot02_observerlocator` (183.55, 169.46, -1611.12), 5.2° | New |
| 9 | ROOF TO ROUGH | `mp_fp_u1_ownspot03` | `fp_u1_ownspot03_challengelocator` (-312.53, 185.50, -1811.62), 86.2° | `fp_u1_ownspot03_observerlocator` (-292.71, 185.79, -1813.55), -23.6° | New |
| 10 | BOMB THE BANK | `mp_fp_u1_ownspot_04` | `fp_u1_ownspot04_ChallengeLocator_1000` (134.57, 129.95, -996.61), 45.0° | `fp_u1_ownspot04_ObserverLocator01` (142.27, 128.92, -994.69), 3.0° | New |
| 11 | NO MAN'S LAND | `mp_fp_u1_ownspot_05` | `fp_u1_ownspot05_ChallengeLocator_1000` (387.90, 122.88, -1095.58), 70.8° | `fp_u1_ownspot05_ObserverLocator01` (397.44, 123.05, -1099.59), 32.0° | New |
| 12 | THE OLD POOL | `mp_fp_u1_ownspot_06` | `fp_u1_ownspot06_ChallengeLocator_1000` (347.40, 65.88, -617.82), 105.9° | `fp_u1_ownspot06_ObserverLocator01` (349.55, 66.30, -614.07), 122.4° | New |
| 13 | BIG ASS WALL | `mp_fp_u1_ownspot_07` | `fp_u1_ownspot07_ChallengeLocator_1000` (458.89, 101.02, -869.86), 45.2° | `fp_u1_ownspot07_ObserverLocator01` (465.52, 100.20, -870.42), 49.6° | New |
| 14 | ARE YOU NUTS? | `mp_fp_u1_ownspot08` | `fp_u1_ownspot08_challengelocator` (1272.51, -6.80, 572.56), 53.3° | `fp_u1_ownspot08_ObserverLocator` (1278.81, -6.80, 572.83), 19.6° | New |
| 15 | RAMPED UP | `mp_fp_u1_ownspot_09` | `fp_u1_ownspot09_challengelocator` (1447.15, -25.84, 832.72), -75.0° | `fp_u1_ownspot09_ObserverLocator1` (1443.53, -27.01, 830.69), -23.7° | New |
| 16 | CLANKITY CLANK | `mp_fp_u1_ownspot10` | `fp_u1_ownspot10_ChallengeLocator` (1064.08, -58.91, 946.01), -86.3° | `fp_u1_ownspot10_ObserverLocator` (1058.51, -59.01, 942.47), -37.5° | New |
| 17 | GRIND IN THE PARK | `mp_fp_u1_ownspot11` | `dist_oldtown_fp_u1_ownspot11_challengelocator1` (1185.24, -9.84, 606.30), 41.3° | `dist_oldtown_fp_u1_ownspot11_ObserverLocator` (1190.28, -10.12, 605.12), 0.4° | New |
| 18 | LAKESIDE | `mp_fp_u1_ownspot12` | `fp_u1_ownspot12_challengelocator` (806.24, -53.42, 729.04), 134.4° | `fp_u1_ownspot12_ObserverLocator` (811.37, -53.55, 728.15), 176.5° | New |
| 19 | THE CLAW | `mp_fp_u1_ownspot13` | `fp_u1_ownspot13_ChallengeLocator_1001` (608.45, -57.21, 1012.10), 90.9° | `fp_u1_ownspot13_ObserverLocator` (614.80, -57.72, 1000.17), 43.3° | New |
| 20 | SNAKE'S BANK | `mp_fp_u1_ownspot14` | `fp_u1_ownspot14_ChallengeLocator_1000` (329.64, -41.82, 821.84), 53.5° | `fp_u1_ownspot14_ObserverLocator1` (358.22, -40.99, 833.64), -38.1° | New |
| 21 | CLAUSTROPHOBIA | `mp_fp_u1_ownspot15` | `fp_u1_ownspot15_ChallengeLocator_1000` (514.03, -49.63, 870.37), 1.1° | `fp_u1_ownspot15_ObserverLocator1` (512.21, -49.88, 873.62), 24.7° | New |
| 22 | THE GAUNTLET | `mp_fp_u1_ownspot_16` | `fp_u1_ownspot16_ChallengeLocator_1002` (237.27, -39.44, 584.03), 43.5° | `fp_u1_ownspot16_ObserverLocator1` (240.33, -39.44, 583.94), 12.4° | New |
| 23 | CURVATURE | `mp_fp_u1_ownspot_17` | `fp_u1_ownspot17_ChallengeLocator_1001` (284.60, -38.39, 514.17), 133.6° | `fp_u1_ownspot17_ObserverLocator1` (286.15, -39.57, 508.90), 103.3° | New |
| 24 | A SPOT TO STAIR | `mp_fp_u1_ownspot_18` | `fp_u1_ownspot18_ChallengeLocator_1000` (219.24, -37.39, 866.99), -45.2° | `fp_u1_ownspot18_ObserverLocator1` (196.69, -37.52, 883.18), 45.2° | New |
| 25 | TRAFFIC JAM | `mp_fp_u1_ownspot19` | `fp_u1_ownspot19_challengelocator` (-298.44, 184.34, -1591.27), 56.0° | `fp_u1_ownspot19_observerlocator` (-313.50, 186.48, -1609.96), -12.8° | New |
| 26 | HELLAVATOR | `mp_fp_u1_ownspot_20` | `fp_u1_ownspot20_challengelocator` (917.91, 17.16, 259.54), 65.9° | `fp_u1_ownspot20_ObserverLocator` (921.81, 17.34, 259.45), 24.6° | New |

## Integration and limits

The importer reads both variant families and all three classes of world-box reference from the user's game data. The local menu registers the 26 local variants in the original order. The existing CE Spot Battle graph handles input, score ownership, ready prompts and turns with Skate 3 physics. Score eligibility uses the imported scoring boxes and the main challenge boundary uses the imported trigger box. Full Skate 1 activity-state, physical spot-zone and reset parity remains unverified. This build covers the local variants.

The original `NISFlyThroughScene` references resolve to a camera take for every spot. The Skate 1 ICE reader uses the 34-channel layout and 132 element IDs from `ICE::RegisterElements` at 0x839535F0. CE plays the positions, aim points, lens, roll, cuts and time scale through its intro player. It uses its existing interpolation and transitions. Original scene audio, overlays and post-processing are outside this playback path.

The release uses the earlier local Party Play scoring change. Sequences bank at 1× throughout local Party Play, including the imported spots. Career and Free Skate retain their existing scoring rules. The lead-in skip is optional and starts off.

## Verification and build

- The Release x64 workspace launcher verifies build `local-b266ae36ad` in the existing `Skate 3 CE Lamp Editor Rework 610601` workspace package. The San Vanelona lamp list and launcher config retained their hashes.
- The retail data audit resolved all 52 active and observer names from compiled RW4 records. Duplicate copies of the selected descriptors agreed on both the base matrix and every sub-location. The August preview still resolves both locators and all three volume roles for its six playable local spots.
- The automated turn test completed all three rounds at each of the 26 retail spots with one, two, three and four players. It checked the active slot-0 matrix sent to the physical teleport callback, each waiting player's observer slot and matrix, a single physical placement per turn, and score-zone gating. Logs are in `build/party-games-check/slot-turns-*.log`.
- The hidden game selected The Claw from the normal Party Play picker, played its fly-through and recorded one physical placement for each of the four riders at deck position (608.447, -58.2388, 1012.10) and heading 90.8661°. The waiting players used the corresponding compiled observer slots. The countdown capture shows the retail screenshot's parking deck. The test presented 4,300 destination frames with zero Vulkan validation messages. See `build/party-games-check/claw-4p.log`.
- CTest passed `long_paths_runtime_opens`, `no_new_private_reads` and `scoring_rules`. Earlier checks decoded all 26 camera takes and exercised both in-game countdown settings. The retail turn path was recovered from disc scripts and native source. The physical placements were measured in CE.

## Retail record crosswalk

These online records share the local variants’ attempt locators. The table records the English localization key used by the local Party Play menu.

| # | Local menu key | Paired online record | Intro take |
| --- | --- | --- | --- |
| 1 | `ID_LOCATION_MP_WAREHOUSESTEPS` | `ol_spotbattle_oldtown_warehouststeps` | `OL_spotbattle_oldtown_warehousesteps` |
| 2 | `ID_LOCATION_MP_SPOTBATTLE_FINANCIAL_MATRIXRAIL` | `ol_spotbattle_financial_matrixrail` | `OL_spotbattle_financial_matrixrail` |
| 3 | `ID_LOCATION_MP_SPOTBATTLE_MINIMEGA` | `ol_spotbattle_urbanres_minimega` | `OL_spotbattle_urbanres_minimega` |
| 4 | `ID_LOCATION_MP_SPOTBATTLE_GARBAGECHUTE` | `ol_spotbattle_suburbs_dumpsters` | `OL_spotbattle_suburbs_dumpsters` |
| 5 | `ID_LOCATION_MP_X_GAMES` | `spotbattle_financial_xgames` | `OL_spotrace_financial_xgames` |
| 6 | `ID_LOCATION_MP_D_WAY_MEGAPARK` | `spotbattle_outskirts_megapark` | `OL_spotbattle_UrbanRes_Megapark` |
| 7 | `ID_LOCATION_MP_FP_U1_OWNSPOT_01` | `ol_fp_u1_ownspot01` | `Fp_u1_ownspot_01_intro` |
| 8 | `ID_LOCATION_MP_FP_U1_OWNSPOT_02` | `ol_fp_u1_ownspot02` | `Fp_u1_ownspot_02_intro` |
| 9 | `ID_LOCATION_MP_FP_U1_OWNSPOT_03` | `ol_fp_u1_ownspot03` | `Fp_u1_ownspot_03_intro` |
| 10 | `ID_LOCATION_MP_FP_U1_OWNSPOT_04` | `ol_fp_u1_ownspot_04` | `Fp_u1_ownspot_04_intro` |
| 11 | `ID_LOCATION_MP_FP_U1_OWNSPOT_05` | `ol_fp_u1_ownspot_05` | `Fp_u1_ownspot_05_intro` |
| 12 | `ID_LOCATION_MP_FP_U1_OWNSPOT_06` | `ol_fp_u1_ownspot_06` | `Fp_u1_ownspot_06_intro` |
| 13 | `ID_LOCATION_MP_FP_U1_OWNSPOT_07` | `ol_fp_u1_ownspot_07` | `Fp_u1_ownspot_07_intro` |
| 14 | `ID_LOCATION_MP_FP_U1_OWNSPOT_08` | `ol_fp_u1_ownspot08` | `Fp_u1_ownspot_08_intro` |
| 15 | `ID_LOCATION_MP_FP_U1_OWNSPOT_09` | `ol_fp_u1_ownspot09` | `Fp_u1_ownspot_09_intro` |
| 16 | `ID_LOCATION_MP_FP_U1_OWNSPOT_10` | `ol_fp_u1_ownspot10` | `Fp_u1_ownspot_10_intro` |
| 17 | `ID_LOCATION_MP_FP_U1_OWNSPOT_11` | `ol_fp_u1_ownspot11` | `Fp_u1_ownspot_11_intro` |
| 18 | `ID_LOCATION_MP_FP_U1_OWNSPOT_12` | `ol_fp_u1_ownspot12` | `Fp_u1_ownspot_12_intro` |
| 19 | `ID_LOCATION_MP_FP_U1_OWNSPOT_13` | `ol_fp_u1_ownspot13` | `Fp_u1_ownspot_13_intro` |
| 20 | `ID_LOCATION_MP_FP_U1_OWNSPOT_14` | `ol_fp_u1_ownspot14` | `Fp_u1_ownspot_14_intro` |
| 21 | `ID_LOCATION_MP_FP_U1_OWNSPOT_15` | `ol_fp_u1_ownspot15` | `Fp_u1_ownspot_15_intro` |
| 22 | `ID_LOCATION_MP_FP_U1_OWNSPOT_16` | `ol_fp_u1_ownspot_16` | `Fp_u1_ownspot_16_intro` |
| 23 | `ID_LOCATION_MP_FP_U1_OWNSPOT_17` | `ol_fp_u1_ownspot_17` | `Fp_u1_ownspot_17_intro` |
| 24 | `ID_LOCATION_MP_FP_U1_OWNSPOT_18` | `ol_fp_u1_ownspot_18` | `Fp_u1_ownspot_18_intro` |
| 25 | `ID_LOCATION_MP_FP_U1_OWNSPOT_19` | `ol_fp_u1_ownspot19` | `Fp_u1_ownspot_19_intro` |
| 26 | `ID_LOCATION_MP_FP_U1_OWNSPOT_20` | `ol_fp_u1_ownspot_20` | `Fp_u1_ownspot_20_intro` |
