$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261108-233140-006'
$report = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'
$manifest = Get-Content -LiteralPath (Join-Path $snapshot 'snapshot.json') -Raw | ConvertFrom-Json
foreach ($relative in @('research\MISSION_SYSTEM_AUDIT.md', 'HANDOFF.md')) {
    if (-not ($manifest.files | Where-Object { $_.source -eq $relative })) { throw "Snapshot omits $relative" }
    $before = Join-Path $snapshot ([IO.Path]::GetFileName($relative))
    $after = Join-Path $repo $relative
    if ((Get-FileHash -LiteralPath $before -Algorithm SHA256).Hash -ne (Get-FileHash -LiteralPath $after -Algorithm SHA256).Hash) {
        throw "Shared audit changed since snapshot; refusing to overwrite: $relative"
    }
}
$entry = @'

## 2026-11-08 - Mission-family CompleteChallenge signature census

**Evidence status: RECOVERED static family-to-handler call signatures; the runtime branch selected, meaning of dynamic result values/extra arguments, reward tier and save outcome remain UNKNOWN / NOT_RUN.** This connects the authored result-handler census to the TU3 reward transaction boundary without interpreting `ChallengeCompleteResult` as a particular reward tier.

The refreshed `MISSION_RESULT_HANDLER_INDEX.csv` has 347 single-player-family candidate rows. Its graph-closure scan finds at least one literal `Challenge.CompleteChallenge` call in 335 rows; the 12 `own_the_lots` location records have none in their directly joined graphs. These are counts of catalog rows whose referenced graph handlers contain a call, not independent calls executed or missions proven reachable.

| Static call signature in joined handlers | Candidate rows | Family attribution |
| --- | ---: | --- |
| `Challenge.CompleteChallenge(r0, r2.ChallengeCompleteResult)` | 295 | Standard two-argument form across the candidate families with recognized calls |
| `Challenge.CompleteChallenge(r0, r2.ChallengeCompleteResult, true)` | 17 | Own the Spot |
| `Challenge.CompleteChallenge(r0, r2.ChallengeCompleteResult, r0.Persistent)` | 21 | Tutorials |
| `Challenge.CompleteChallenge(r0, r2.SimulPlayCompleteResult, true)` | 17 | Own the Spot |
| `Challenge.CompleteChallenge(r0, Challenge.EActivityCompletionType.Owned)` | 2 | `hom_ind_01`, `race_ind_01` |
| `Challenge.CompleteChallenge(r0, Challenge.EActivityCompletionType.Abandoned)` | 17 | Own the Spot |

These rows are not mutually exclusive: the Own-the-Spot handlers expose several alternative completion/abandon signatures, so the six counts sum above 335. `r2.ChallengeCompleteResult`, `r2.SimulPlayCompleteResult`, and the third arguments are retained literally because their values/meaning are not resolved by this CSV census. The tutorial's `r0.Persistent` argument must not be renamed to “online” or treated as a reward selector based only on the native function's signature. `Owned` and `Abandoned` are literal enum names; they do not by themselves establish HUD outcome, reward payout, save mutation or whether a particular mission run reaches that handler.

**Reward-path consequence:** native `CompleteChallenge` and its reward transaction are useful only after the mission-specific caller supplies a runtime result. This census recovers the shared caller shapes, but not the producer/branch assigning `ChallengeCompleteResult` or `SimulPlayCompleteResult`, nor the exact mapping to native result values 0/1/2. For end-to-end reward parity, trace those assignments from each family result branch through the native call and verify the resulting `RewardData`/challenge status in a scratch save. Current host `MissionHost::check_completion` does not invoke this native transaction.

**Reproduction / provenance:** source index `research/MISSION_RESULT_HANDLER_INDEX.csv` SHA-256 `D2494734FEEFE3A632697C05DB2C949093C204A9D91608770B75A12A8B1E9DD8`; builder `research/build_mission_result_handler_index.py` SHA-256 `25C7F999140EDB872CA9A47FDC9A7430BC41665AABD42E987FF8D317A8BF6E81`; stategraph corpus `private/mission-audit-regenerated-20261107/stategraphs.json` SHA-256 `2A768D136856C2F4410463E2EA724783F41193A99253BD2763398E9E66622787`. This is static graph-reference/call-string evidence. It does not close the sibling-reader export or base-XEX/TU3 identity caveat. No code, build, gameplay, capture, save test, commit or push.
'@
$checkpoint = @'
Latest checkpoint (2026-11-08, mission-family completion-signature census): the refreshed result index has literal `Challenge.CompleteChallenge` calls on 335/347 single-player-family candidate rows; all 12 Own-the-Lots location records lack a direct joined call. Static signatures include the standard `ChallengeCompleteResult`, Own-the-Spot `SimulPlayCompleteResult` / `Abandoned` alternatives, tutorial `r0.Persistent`, and two explicit `Owned` calls (`hom_ind_01`, `race_ind_01`). These do not reveal selected native result values 0/1/2 or reward tier. Exact counts/hashes and execution limits appended to research/MISSION_SYSTEM_AUDIT.md. Pre-edit immutable snapshot: private/mission-audit-backups/20261108-233140-006. Preservation verifier, whitespace scan and post-edit snapshot pending. Static only; no build/gameplay/capture/save test, commit or push. Full audit remains active.
'@
[IO.File]::AppendAllText($report, $entry, [Text.UTF8Encoding]::new($false))
$oldHandoff = [IO.File]::ReadAllText($handoff)
[IO.File]::WriteAllText($handoff, $checkpoint + [Environment]::NewLine + $oldHandoff, [Text.UTF8Encoding]::new($false))
Write-Output 'Appended CompleteChallenge signature census and prepended HANDOFF checkpoint.'
