$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$report = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'
$reportAppend = @'

### Correction: distinguish activation, deactivation and blank graph references

**RECOVERED correction to the preceding raw census:** the `availability.json` scanner stores both `ChallengeStatus.ActivateChallenge`, `ActivateChallengeGroup`, and `DeactivateChallenge` calls in its `activations` array. Therefore the previously cited 252 records must be read as records with any captured activation/deactivation call, not as 252 proven activation records. The call-level inventory is 124 direct activation candidates across 106 mission rows, 159 group-activation candidates across 159 rows, and 2 deactivation candidates across 2 rows; rows overlap across these sets. Separately, 276 records have group membership, 492 records have a nonempty stategraph-reference list, but only 489 contain at least one nonblank stategraph name. None of these literal counts establishes execution, reachability, or career availability. Keep the original census paragraph as history and use this correction for interpretation.

The corrected source hashes remain `availability.json` `3978CE575E342D4271F21E8E7BA597AD05BB66CF669FBFCF100D87D170933915` and `MISSION_SWEEP_LEDGER.csv` `E2BAFD42418113FEA652A49A2CA9FEF823C2A0C209F6F2EDF5CF5B1B2D3CC90A`. The correction is a fresh read-only recount of those inputs; no game/runtime claim is added.
'@
$handoffAppend = @'

Correction checkpoint (2026-11-07, mission census call counts): clarified that the 252 rows previously counted include activation and deactivation candidates; exact call census is 124 direct activation candidates across 106 rows, 159 group-activation candidates, and 2 deactivation candidates, with overlap. There are 276 group memberships; 492 nonempty graph-reference lists but only 489 records with a nonblank graph name. Appended clarification to `research/MISSION_SYSTEM_AUDIT.md`; no prior text removed. Pre-edit snapshot `private/mission-audit-backups/20261107-231208-663`. Static recount only; no build/gameplay or commit/push.
'@
[IO.File]::AppendAllText($report, $reportAppend, [Text.UTF8Encoding]::new($false))
[IO.File]::AppendAllText($handoff, $handoffAppend, [Text.UTF8Encoding]::new($false))
Write-Output 'Appended activation/deactivation and graph-count correction.'
