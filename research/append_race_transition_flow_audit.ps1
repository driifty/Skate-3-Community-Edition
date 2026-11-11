$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$pre = Join-Path $repo 'private\mission-audit-backups\20261109-010725-832'
$auditPath = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoffPath = Join-Path $repo 'HANDOFF.md'
$marker = '## 2026-11-09 - Distinct race transition timer/result flow: race_ind_01'
$audit = [IO.File]::ReadAllText($auditPath)
if ($audit.Contains($marker)) { throw 'Race transition flow finding already exists; refusing duplicate append.' }
$section = @(
'',
$marker,
'',
'**RECOVERED from the current retail-derived export (static):** `race_ind_01` is titled `#RaceTransition`, belongs to the `races` template and challenge type 19, and references the `dummy` challenge stategraph. Its regenerated detail records world `dist_industrial`, zero objectives, zero triggers, no authored time limit, and playability UNKNOWN (`private/mission-audit-regenerated-20261107/missions/race_ind_01-17BBFA6CB742CB41.json`). The existing mission race-gate census also records no gate-array entries for this ID; that describes the authored data and does not classify the record as non-playable.',
'',
'**RECOVERED handler-index evidence:** `research/MISSION_HUD_TIMER_HANDLER_INDEX.csv` has one row for `race_ind_01`: 11 matched graph records, two UI handlers (`challenges/dummy/challenge_running/stateenter` and `.../timerexpired`), six hash-checked Lua disassemblies, no HUD components, a central `ID_CHALLENGE_CENTRAL_MESSAGE_CHALLENGE_COMPLETE` call, and countdown additions of 1.0 s and 2.0 s. The row is a static template/child-state join and is marked runtime NOT_RUN.',
'',
'**RECOVERED result boundary:** the family completion-signature census lists `Challenge.CompleteChallenge(r0, Challenge.EActivityCompletionType.Owned)` for exactly two candidates: `hom_ind_01` and `race_ind_01`. This confirms a distinct Owned completion argument exists in the joined handler corpus; it does not resolve which timer branch reaches it or what result, HUD, reward or save effect follows.',
'',
'**INFERRED investigation priority:** because this record has a dummy graph and a much smaller timer/message surface than the authored Death Race gate routes, it should be traced as a separate race-transition flow rather than absorbed into the generic race-gate audit. Whether it is an internal support transition or a user-selectable/playable mission remains UNKNOWN.',
'',
'**Next evidence needed:** connect the two countdown IDs and timer-expiry handler to the Owned completion callback in branch order; determine whether the central message is shown before or after completion; then compare visible poster/transition/result behavior in retail if a safe capture is available. Do not infer screen parity from the central message call.',
'',
'**Reproduction / provenance:** inspect `research/MISSION_HUD_TIMER_HANDLER_INDEX.csv` row `mission_id=race_ind_01` and `research/MISSION_RESULT_HANDLER_INDEX.csv`; regenerate the timer index with `python research/build_mission_hud_timer_handler_index.py`; inspect the mission detail and matched `dummy` bytecode under `private/mission-audit-regenerated-20261107/logic/bytecode/`. SHA-256: timer index `C43594D31CB6535D12F0739F7EE6FDB232C26F2BCB469E281AB0E0B0018C2D32`; timer-index builder `0D94679E6CE1D06AC9D109DC196F2480D1DD3A68085E6400CF98AF9E50DABF01`; stategraph corpus `2A768D136856C2F4410463E2EA724783F41193A99253BD2763398E9E66622787`; mission detail `A006AC87368CCC73E10ABBA0D4E01F7E4BFC7B2AB9FD6644A1F6A7271FCE2306`; result-handler index `D2494734FEEFE3A632697C05DB2C949093C204A9D91608770B75A12A8B1E9DD8`.',
'',
'**Limits:** no timer-to-result branch execution, runtime capture, build, save test or direct user-retail confirmation was performed. The data exports still have the recorded sibling-reader provenance gap, and the candidate base-XEX/TU3 identity/signature caveat remains open.'
) -join "`r`n"
[IO.File]::AppendAllText($auditPath, $section, [Text.UTF8Encoding]::new($false))
$checkpoint = @(
'',
'Latest checkpoint (2026-11-09, race transition flow): separately recorded `race_ind_01` (`#RaceTransition`), whose static handler index shows a dummy graph, two countdown handlers (1 s and 2 s), one central-complete message, no HUD components, and an Owned completion signature. Timer-to-result ordering and playability are UNKNOWN; do not merge this with Death Race gates. Full evidence and limits are in `research/MISSION_SYSTEM_AUDIT.md`. Pre-edit snapshot: `private/mission-audit-backups/20261109-010725-832`. Static only; no build/gameplay/capture/save test or commit/push; audit remains active.'
) -join "`r`n"
[IO.File]::AppendAllText($handoffPath, $checkpoint, [Text.UTF8Encoding]::new($false))
