$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$audit = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261109-004138-190'
$heading = '## 2026-11-09 - Native objective status to HUD row boundary'
foreach ($path in @($audit, $handoff)) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing shared audit file: $path" }
}
if (-not (Test-Path -LiteralPath (Join-Path $snapshot 'snapshot.json') -PathType Leaf)) {
    throw "Required pre-edit preservation snapshot is missing: $snapshot"
}
$beforeAudit = [IO.File]::ReadAllText($audit)
if ($beforeAudit.Contains($heading)) { throw 'Objective status finding already exists; refusing duplicate append.' }

$section = @'

## 2026-11-09 - Native objective status to HUD row boundary

**Evidence status: RECOVERED candidate TU3 objective status values, setter field writes, completed-objective count predicate, and status-bearing HUD-row construction path; exact mission runtime sequence, status-array population and APT/movie checkbox mapping remain UNKNOWN / NOT_RUN.** This advances the checklist state audit without treating a native static call path as a live-game test.

The candidate type/symbol export names `Sk8::Challenge::eObjectiveStatus` values as `Disabled=1`, `Enabled=2`, `Active=4`, `Complete=8`, and `Failed=16`. `cChallengeObjective::SetObjectiveStatus(eObjectiveStatus)` at `0x82C73FC8-0x82C74154` compares the old value at `this+1272`, stores the new value there, and on a change clears byte `+1280`, writes integer `60` at `+1276`, and sets byte `+1584`. The numeric `60` is recovered as a field write; its unit and presentation purpose are not established. The routine has separate downstream branches for new status values 4 and 8, so Active and Complete are not only labels in the symbol export.

`cChallengeObjectiveGroup::GetNumCompletedObjectives(bool,bool)` at `0x82C6F5A8-0x82C6F670` walks the group's objectives and increments its return count only when the stored status at objective `+1272` is exactly 8. Additional predicates depend on both boolean arguments and group/objective fields; those flags' names and meaning are not assigned here. This is a recovered native completion-count rule, not proof of a particular mission's displayed checkbox or reward result.

The previously identified `GetDisplayedObjectives` caller (`0x82664CC8-0x82665024`) consumes the filtered objective pointers and reads each objective's status at `+1272` while constructing row data. For each returned row it copies a 96-byte block from objective `+1292` into a 96-byte-stride row region beginning at caller `+208`; a status-indexed dispatch path also executes during row construction. `HUDComponentsCmdTranslator::sMethod_Objective_GetObjectiveState` (`0x8265CF20-0x8265CF9C`) indexes a 32-bit state array using `(index + 180) * 4` and returns an Apt integer. The getters establish that the APT API exposes an objective count and indexed row-state integers, but no recovered native producer directly proves that this caller fills that state array or maps `eObjectiveStatus_Complete=8` to the movie's checked-row value. Keep the native status and movie/host row code separate until that writer/translator binding is recovered.

**Implementation/audit consequence:** model the candidate native lifecycle with distinct Disabled, Enabled, Active, Complete and Failed states, then recover the group's masks and the exact row-state writer before assigning retail UI meanings. The host's current predicate-only `ObjectivesOwned` rows cannot claim checkbox parity from predicate success alone. The supplied `film_univ_05` screenshot is a useful target (first row checked, second current/unchecked), but there is no captured native status trace for that mission.

**Reproduction / provenance:** candidate mapped image SHA-256 `F4AA113EB541BFBA03DBC108CF5AB43F58C965B20FA3B82F9C40938A0AD841C4`; function index SHA-256 `19F23A68CF9675EC05926A7CB5B9EC665D2185C9BC1D0B03F1B45DE792B77E10`; type/symbol export SHA-256 `5E4CD4820BC99C4B8F7A8813255E18A4994A7012DDCA29E15EE9E27C5EF70137`. PPC listings reproduced with `work/ppc-listing-build/Release/skate3_ppc_listing.exe research/private/tu3/tu3-mapped.bin 82000000 82C73FC8 82C74154`, `... 82000000 82C6F5A8 82C6F670`, `... 82000000 82664CC8 82665024`, and `... 82000000 8265CF20 8265CF9C`. Static candidate-image evidence only; no build, mission run, HUD capture or save test. Base-XEX/TU3 identity and user-retail-input producer gate remain open.
'@
[IO.File]::AppendAllText($audit, $section, [Text.UTF8Encoding]::new($false))

$checkpoint = @'
Latest checkpoint (2026-11-09, objective status/HUD row trace): candidate enum values are Disabled=1, Enabled=2, Active=4, Complete=8 and Failed=16. `SetObjectiveStatus` writes status at objective `+1272`; `GetNumCompletedObjectives` counts exact status 8. The native HUD caller copies a 96-byte objective payload per filtered row and runs a status-indexed path, while the APT getter reads indexed row-state integers. The producer/mapping between those pieces and the retail checkbox codes remains UNKNOWN. Evidence and commands appended to `research/MISSION_SYSTEM_AUDIT.md`. Pre-edit snapshot: `private/mission-audit-backups/20261109-004138-190`. Preservation verification and post-edit snapshot pending. Static only; no build/gameplay/capture/save test or commit/push. Full audit remains active.
'@
$beforeHandoff = [IO.File]::ReadAllText($handoff)
if ($beforeHandoff.StartsWith('Latest checkpoint (2026-11-09, objective status/HUD row trace)')) {
    throw 'Objective status checkpoint already leads HANDOFF; refusing duplicate prepend.'
}
[IO.File]::WriteAllText($handoff, $checkpoint + "`r`n" + $beforeHandoff, [Text.UTF8Encoding]::new($false))
Write-Output 'Appended the native objective status/HUD boundary and prepended the shared checkpoint.'
