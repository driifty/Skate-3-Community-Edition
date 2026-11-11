$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$audit = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261108-195624-823'

foreach ($path in @($audit, $handoff)) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing shared audit file: $path" }
}
if (-not (Test-Path -LiteralPath (Join-Path $snapshot 'snapshot.json') -PathType Leaf)) {
    throw "Required verified pre-edit snapshot missing: $snapshot"
}

$heading = '## 2026-11-08 - Native sequence-triggered objective activation'
$beforeAudit = [IO.File]::ReadAllText($audit)
if ($beforeAudit.Contains($heading)) { throw 'Sequence activation finding already exists; refusing duplicate append.' }

$section = @'

## 2026-11-08 - Native sequence-triggered objective activation

**Evidence status: RECOVERED candidate TU3 control flow for raw activation mode 5; symbolic enum label, event producer, HUD timing and mission-specific runtime observation remain INFERRED / UNKNOWN.** This narrows the earlier mode-5 unknown without retroactively treating the candidate enum's named values 0..4 as exhaustive.

`cChallengeObjective::ActivateObjective` (`0x82C75850-0x82C7595C`) reads `ActivationMode()` from the objective. Raw mode 0 follows a direct `SetObjectiveStatus(4)` branch; any nonzero mode follows `SetObjectiveStatus(2)` and then trigger-registration work. Keep status values raw unless the candidate status enum mapping is independently validated.

`cChallengeObjectiveGroup::OnSequenceBegin` (`0x82C6DA68-0x82C6DB4C`) iterates its objective list. For an objective whose `ActivationMode()` value is exactly 5 and current status is exactly 2, it sets status to 4 and calls `cChallengeObjective::GetAllCurrentlyCollidingTriggers(int)` (`0x82C75960`) using the integer carried at message offset `+16`. Thus raw mode 5 is concretely gated by a `cMsgSequenceBegin` callback; it is not simply equivalent to “show this after the preceding objective completes.”

`cChallengeObjectiveGroup::OnSequenceComplete` (`0x82C6DB50-0x82C6DE18`) has the matching mode-5 path: when status is 4, it calls `cChallengeObjective::ResetObjectiveStatus()` (`0x82C75740`). This establishes an activation/reset window around sequence messages in the objective group. It does not establish whether the objective HUD hides the row outside that window or which mission/stategraph emits the relevant sequence messages.

**Early-chain implication:** `film_univ_05` (“This Is How We Do It”) authors the “Grind The Second Ledge” objective with raw mode 5, while its first “Trick Off The First Ledge” objective has mode 0. Retail reference images show the first row complete and second row unchecked/current; this PPC trace explains why mode 5 must survive packing and why the host cannot evaluate every row as continuously active. It does not yet prove the exact event that switches the screenshot's visible/current row. `tut_univ_02` also contains raw mode-5 objective records but has no owned-objective membership, so the tutorial's ownership/HUD path must be traced separately.

**Host gap:** `prepare_district.py` drops the activation-mode field and the host evaluator/HUD processes every owned objective. Preserve the raw value in mission bundles, but do not implement a guessed “previous row completed” rule. The next focused trace is the source of `cMsgSequenceBegin`/`cMsgSequenceComplete` and the objective movie's status-to-row visibility binding, then compare those against `film_univ_05`'s authored objectives and the user's retail image.

**Evidence / method:** candidate TU3 mapped image SHA-256 `F4AA113EB541BFBA03DBC108CF5AB43F58C965B20FA3B82F9C40938A0AD841C4`, image base `0x82000000`; function index names and ranges from `private/symbol-research/sk83_tu3-functions.json` (SHA-256 `19F23A68CF9675EC05926A7CB5B9EC665D2185C9BC1D0B03F1B45DE792B77E10`). PPC listings reproduced with `work/ppc-listing-build/Release/skate3_ppc_listing.exe research/private/tu3/tu3-mapped.bin 82000000` over `82C75850-82C7595C`, `82C6DA68-82C6DB4C`, and `82C6DB50-82C6DE18`. Static candidate-image evidence only; no build, gameplay, capture or save test. Base-XEX/TU3 identity/signature caveat remains.
'@
[IO.File]::AppendAllText($audit, $section, [Text.UTF8Encoding]::new($false))

$checkpoint = @'
Latest checkpoint (2026-11-08, native objective mode-5 sequence window): candidate TU3 `cChallengeObjectiveGroup::OnSequenceBegin` activates raw mode-5 objectives only from status 2 to 4 and rechecks currently colliding triggers; `OnSequenceComplete` resets a mode-5 objective in status 4. `ActivateObjective` sets mode 0 directly to raw status 4 and nonzero modes to raw status 2. This explains a real activation gate for This Is How We Do It's second objective, but does not prove the HUD visibility rule or that it appears only after row 1 completes. Current host drops activation mode and continuously evaluates/shows owned rows. Exact PPC ranges, mapped-image hash and limitations are in `research/MISSION_SYSTEM_AUDIT.md`. Static candidate TU3 only; no build/gameplay/capture/save test. Pre-edit verified snapshot: `private/mission-audit-backups/20261108-195624-823`.
'@
$beforeHandoff = [IO.File]::ReadAllText($handoff)
if ($beforeHandoff.StartsWith('Latest checkpoint (2026-11-08, native objective mode-5 sequence window)')) {
    throw 'Sequence checkpoint already leads HANDOFF; refusing duplicate prepend.'
}
[IO.File]::WriteAllText($handoff, $checkpoint + "`r`n" + $beforeHandoff, [Text.UTF8Encoding]::new($false))
Write-Output 'Appended native mode-5 activation findings and prepended one handoff checkpoint.'
