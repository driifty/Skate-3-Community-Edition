# Playtest bug pass 2026-11-20 (branch bugfix-nov20)

Side session for the coordinator. Worktree `..\skate3-bugfix-nov20` off main 9651413; test build
`.TESTING BUILDS\builds\bugfix-nov20`. Hidden runs: scratch profile under `M:\S3T\bugfix` (deleted at the end).
The worktree's `private` is a folder of junctions to main's `private\*` except `private\cas`, which is a copy
(CAS runs write `private\cas\preview` / `custom.*`; they must not land in the main checkout).

## 1. "Option 2 of the jumper renders very broken (a vertex spike)" - FIXED

The user, after the first search: "it was a hoodie on option 2 that was broken". It is the hoodie's STYLE option 2: Edit Skater
> Merchandise > Hoodies > (any zip-up, e.g. option 2 adidas Trefoil, `hoodie_zipup_male` 9ca4468c26d40737) > Accept > Edit
Clothing "Option 2" = the hood-up wear style `hoodie_zipup_male_hood_up` (9ca58a8c26abbf5a). Reproduced on a copy of the
user's playtest save: a long hoodie-coloured spike from the head to the set's origin.

- Cause: the hood-up models (hoodie_zipup_male_hood_up, hoodie_zipup_logoable_male_hood_up, windbreaker_hoodie_hood_up_male:
  51 joints) skin the hood to the face rig's 15 `Offset_*` joints (Offset_LeftLowerLip .. Offset_UpperLip), which the
  canonical parent table (rx2_skeleton.CANONICAL_PARENT, kept as the old pipeline wrote it) does not know: parent -1. Edit
  Skater swaps parts in place (DebugViewer::replace_character); joints the set's pose does not cover ride on their nearest
  posed ancestor (set_character_joint_poses / ride_on_posed_ancestor), and a joint with no parent got the identity skin matrix:
  its vertices stayed at their model-space bind position while the skater stands at the cac_body spot.
- TU3 resolves bone names against the presentation skeleton (Sk8::RemapBones over SkaterPresentationDB.abin, 131 bones); the
  port already does that for the player, the picker, Party Play and the actors ("==== skin ancestry ====",
  helpers::presentation_skin_parents). The CAS swap now does it too (main.cpp, before replace_character): 19 palette roots
  re-parented for the hood-up hoodie (Offset_* -> Jaw / Face / Head as the presentation skeleton has them, the 4 helpers).
- Check: hidden run on a copy of the user's save, Hoodies > option 2 > Accept > Style option 2 / 3 / 4: hood up over the head,
  open, closed, no spike (before: the spike). Finish -> team photo with the hood up; gameplay load repairs the same 19.
  compose_cas_skater / the saved S3SKTR06 parents are unchanged (cas_geometry_tests compares them with the old pipeline).

### First search (Sweaters, before the user's correction)

- The Sweaters list (Edit Skater > Merchandise > Sweaters; filter TopType "sweater", PruneWearStyles, SortPartList)
  with the playtest's DLC (cas_db `_015`): male 5 entries, option 2 = DLC Analog "Nimrod" `v_neck_male`
  (model f21d52091f1773ba, material 2c7f381700460015, in player1p_00000000.big); female 11 entries, option 2 =
  `v_neck_female` (9e193069b33ef1f4). Without DLC: male option 2 = sweater_pullover_male (Fallen Vertigo material),
  female option 2 = longsleeve_mens_shirt_vneck_female (the only ROPA cloth sweater).
- Every sweater model's reader output checked (scratch tool `cas_scan`): bind-pose positions, edge lengths, palette
  (22 slots, all < bone count), joint table (36 canonical joints), morph streams (fat / thin, dense, remap words 0,
  factor 1.0, max delta 0.16 m like the base sweaters). Nothing out of place.
- In-game (hidden runs, CAS set, `--mission-shot-at` captures): every male entry on the default skater and on a copy of
  the user's playtest save (male, plaid ROPA shirt, cap), every female entry 1..9: all render cleanly at the chest camera.

## 2. Volume sliders only apply after leaving the menu

(in progress)
