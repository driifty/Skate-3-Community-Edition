# Park grind checks (research/PARK_GRINDS.md)

Run from the worktree root, hidden, Easy, a scratch profile copy (`--profile-dir`, `--career-progress-save`):

    skate3_deck_viewer.exe private/board-v4.s3deck "<install>/maps/StartPark.skate" --world dist_startpark_full
      --physical-skater --anim-assets "<install>/assets" --game-data "<skate 3 data>/game/data/big" --hidden --no-controller
      --frames 60 --spawn -110,2.07,25.02 --spawn-yaw 90 --spawn-ground --script-input research/park_grinds/park_side.txt
      --park-commit-test ca_LedgePlanter,-102,0,24.53,1.5708,100            (terrain piece, 82868860)
      --park-commit-test bf_DMO_Glbl_RailLongFlatLow,-99,0,24.62,1.5708,100 (park DMO, 82C4C4E0)

Add `--host-park-grinds` for the old behaviour. Expect `GRIND tick 314` / `GRIND tick 319: enter GrindFiftyFifty` after, no
grind before.
