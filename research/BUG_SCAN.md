# Bug scan: the port's code checked against TU3 (running log)

Branch `bug-scan` (worktree `..\skate3-bug-scan`, off main 1363d6b), build `skate 3 cpp\.TESTING BUILDS\builds\bug-scan`
(Release, all modules ON, gesture tests from main's build-vulkan-debug). Started 2026-11-10 (user: "setup a bug scanning
session its only job scower the code weve already got inplace double check it against tu3 code").

Method: every TU3 address the code cites is decompiled in one batch (IDA 9.5 on the copy
`research/private/tu3/symbols/sk83_tu3-bugscan.i64`, script `research/private/tu3/symbols/bugscan/bugscan_dump.py`;
output `bugscan/phys/` and `bugscan/all/`: `F_<start>.c` pseudocode, `F_<start>.s` disassembly, `index.tsv`, `data.tsv`).
Sonnet reviewers compare code and TU3 per area; every finding is checked here on the code and the TU3 listing (address
quoted) and, where it changes behaviour, with a unit test or a hidden run. Unconfirmed findings are dropped (listed).
Riding changes are checked with the regression scripts (`tools/deck_viewer/scripts/*.txt` minus the 4 marked "Not part of
the 37-script regression set": 39 scripts, hidden, Easy, University, `--advance-ticks 60` where the script says,
`--frames 2`, scratch profile + career save), baseline = main 1363d6b's exe.

Labels: RECOVERED (read in TU3 code / data), INFERRED, PROVISIONAL.

Baseline (main 1363d6b, this build dir): build clean; ctest 162 / 162.

## Subsystems

| # | subsystem | status |
| --- | --- | --- |
| 1 | skating physics / ground / air / landings / grinds / manuals | in progress |
| 2 | tricks, gestures, animation graph | |
| 3 | bails, ragdoll | |
| 4 | camera | |
| 5 | scoring, trick display | |
| 6 | off-board / walking | |
| 7 | front end, pause menus, Edit Skater | |
| 8 | park editor / object dropper | |
| 9 | Replay Editor | |
| 10 | living world | |
| 11 | controllers / input | |
| 12 | renderer, shaders | |
| 13 | saves | |

## Findings

(Fixed: commit; not fixed: why; dropped: why.)

## Findings on other unmerged branches (not edited)

## Next
