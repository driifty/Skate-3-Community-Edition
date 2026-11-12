$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$pre = Join-Path $repo 'private\mission-audit-backups\20261109-011317-517'
$auditPath = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoffPath = Join-Path $repo 'HANDOFF.md'
$marker = '## 2026-11-09 - race_ind_01 timer IDs resolve the wait/message/finish sequence'
if ([IO.File]::ReadAllText($auditPath).Contains($marker)) { throw 'Timer-ID trace already appended; refusing duplicate.' }
$section = @(
'',
$marker,
'',
'**RECOVERED from the four hash-matched `dummy` graph handlers:** the timer IDs resolve the earlier timer-to-result uncertainty at the authored call-flow level.',
'',
'| Handler | Recovered bytecode action |',
'|---|---|',
'| `initial/stateenter` | Calls `ChangeState("challenge_running")`. |',
'| `challenge_running/stateenter` | Calls `ChallengeTimer.AddCountdownTimer(2.0)`, stores its returned ID in `ChallengeWaitTimerID`, then starts `Effects.eChallengeEffect.FadeIn` with 0.25. |',
'| `challenge_running/timerexpired` | Compares incoming `TimerID` with `ChallengeFinishedTimerID`; a match calls `ChangeState("complete")`. Otherwise, it compares with `ChallengeWaitTimerID`; a match calls `HUD2.ShowCentralMessage(r0.CentralMessageHALIDChallengeComplete)`, adds a 1.0-second countdown, and stores that returned ID in `ChallengeFinishedTimerID`. |',
'| `complete/stateenter` | Calls `Challenge.CompleteChallenge(r0, Challenge.EActivityCompletionType.Owned)`. |',
'',
'The Lua branches therefore encode a 2-second wait, the central-message branch, a 1-second finish timer, then a transition request to `complete` and the Owned completion handler. The message field is recovered, but its resolved HAL ID remains UNKNOWN (see the preceding correction). These are authored call and ID comparisons; this does not establish whether `ChangeState` dispatches `complete/stateenter` synchronously or how the message is visually timed.',
'',
'**Reproduction:** from the repository root run `python tools/mission_data/stategraph_flow.py challenges/dummy/`; this prints the handler names and call sequence but flattens branch conditions. For the timer-ID mapping inspect the hash-matched Lua listings at `private/mission-data/logic/bytecode/91dad93de24a41dd6c81624dbd889a868769c878f37ff227e533e5d7f8dd14e7.txt`, `e41c33ffdc757378330cbff4c6537f5ebc3d392483afb7cfebfc4918260cb318.txt`, `76034e72e5be7b359f9a0a9f5f3d455374932bc8607587399bdad2d17894d3e7.txt`, and `5ad2d07fe31c7eb0954a6a05e307b10b29e57d98ce3e7e776d8520911300ef09.txt`. The `private/mission-data/stategraphs.json` corpus SHA-256 is `2A768D136856C2F4410463E2EA724783F41193A99253BD2763398E9E66622787`; `stategraph_flow.py` SHA-256 is `C9669D7AB2FDE30BCA61C60AB28823E7C16A76042ACA48728FF1F1D0DB95EF99`. The four `.luac` SHA-256 values match their content-addressed names shown above.',
'',
'**Limits:** the classification/playability of `#RaceTransition`, runtime state-change dispatch semantics, actual message lifetime/visible screen, and save/reward effects remain unverified. No build, gameplay, retail capture, or save test was performed; sibling-reader and candidate XEX/TU3 provenance caveats remain open.'
) -join "`r`n"
[IO.File]::AppendAllText($auditPath, $section, [Text.UTF8Encoding]::new($false))
$checkpoint = @(
'',
'Latest checkpoint (2026-11-09, race transition timer IDs): the dummy graph now resolves the staged sequence: 2.0 s wait ID, central-message branch, 1.0 s finish ID, then ChangeState complete and the Owned completion handler. The exact central HAL ID and runtime state-dispatch semantics remain unknown. Evidence appended to research/MISSION_SYSTEM_AUDIT.md. Pre-edit snapshot: private/mission-audit-backups/20261109-011317-517. Static only; no build/gameplay/capture/save test or commit/push; audit remains active.'
) -join "`r`n"
[IO.File]::AppendAllText($handoffPath, $checkpoint, [Text.UTF8Encoding]::new($false))
