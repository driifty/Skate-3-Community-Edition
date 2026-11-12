$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$audit = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261108-195844-150'

foreach ($path in @($audit, $handoff)) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing shared audit file: $path" }
}
if (-not (Test-Path -LiteralPath (Join-Path $snapshot 'snapshot.json') -PathType Leaf)) {
    throw "Required verified pre-edit snapshot missing: $snapshot"
}

$heading = '## 2026-11-08 - Sequence objective message routing and player scope'
$beforeAudit = [IO.File]::ReadAllText($audit)
if ($beforeAudit.Contains($heading)) { throw 'Sequence routing finding already exists; refusing duplicate append.' }

$section = @'

## 2026-11-08 - Sequence objective message routing and player scope

**Evidence status: RECOVERED candidate TU3 message payload and objective-manager dispatch; the gameplay producer of sequence messages and the APT visibility response are still UNKNOWN.** This narrows which actor's sequence activates a mode-5 objective without claiming that completion of the prior HUD row emits that event.

Candidate type metadata identifies `cMsgSequenceBegin` with a `PlayerID` field. `cMsgSequenceComplete` carries `PlayerID`, `SequenceScore`, `StartVisualGameTick`, `StartTick`, `TotalTrickCount`, `StoredTrickCount`, `Wipedout`, `UsedSessionMarker`, and `StartSimGameTick`. In `cChallengeObjectiveGroup::OnSequenceBegin`, the handler compares the group's player ID at object offset `+64` with the message player ID at message offset `+16`; a mismatch skips that group's objective loop. The corresponding OnSequenceComplete path uses the same player-scope check.

`cChallengeObjectivesManager::SequenceBeginMsg` (`0x82C71E28-0x82C71E7C`) and `SequenceCompleteMsg` (`0x82C71E80-0x82C71ED4`) iterate registered objective groups, check the group's byte at offset `+68`, and dispatch the corresponding group callback only when that byte is nonzero. The group-level mode-5 activation/reset behavior from the preceding entry is therefore behind both manager registration/enabled state and a matching PlayerID.

**Mission consequence:** a generic “sequence started” boolean is insufficient for port parity. The relevant player ID, enabled objective group, raw activation mode and status all participate. For `film_univ_05`, the retail evidence supports the first row's completion and the second row's current appearance; this manager trace identifies a sequence-message route that can gate its second objective, but it does not prove which native gameplay event emits `cMsgSequenceBegin`, exactly when the HUD row appears, or whether the screenshot's state follows the first objective's completion.

**Evidence / method:** candidate TU3 mapped image SHA-256 `F4AA113EB541BFBA03DBC108CF5AB43F58C965B20FA3B82F9C40938A0AD841C4`, image base `0x82000000`; objective manager PPC reproduced with `work/ppc-listing-build/Release/skate3_ppc_listing.exe research/private/tu3/tu3-mapped.bin 82000000 82C71E28 82C71E7C` and `... 82C71E80 82C71ED4`. Handler bodies are at `82C6DA68-82C6DB4C` and `82C6DB50-82C6DE18`. Candidate type metadata is from `private/symbol-research/sk83_tu3-types.json` (SHA-256 `5E4CD4820BC99C4B8F7A8813255E18A4994A7012DDCA29E15EE9E27C5EF70137`); function index SHA-256 `19F23A68CF9675EC05926A7CB5B9EC665D2185C9BC1D0B03F1B45DE792B77E10`. Static candidate-image/type evidence only; no build, gameplay, capture or save test. Base-XEX/TU3 identity/signature caveat remains.
'@
[IO.File]::AppendAllText($audit, $section, [Text.UTF8Encoding]::new($false))

$checkpoint = @'
Latest checkpoint (2026-11-08, sequence-message routing): sequence messages carry PlayerID (completion also carries score/tick/trick/wipeout/session-marker fields); `cChallengeObjectivesManager` dispatches begin/complete to enabled groups, and each group filters by matching PlayerID. Combined with mode-5 activation/reset, this is a player-scoped sequence gate for objective predicates. The gameplay producer and HUD visibility timing remain unknown, so this does not yet establish that the second This Is How We Do It row appears only after the first completes. PPC ranges and hashes are in `research/MISSION_SYSTEM_AUDIT.md`. Static candidate TU3/type evidence only; no gameplay/capture/build test. Pre-edit verified snapshot: `private/mission-audit-backups/20261108-195844-150`.
'@
$beforeHandoff = [IO.File]::ReadAllText($handoff)
if ($beforeHandoff.StartsWith('Latest checkpoint (2026-11-08, sequence-message routing)')) {
    throw 'Sequence-message checkpoint already leads HANDOFF; refusing duplicate prepend.'
}
[IO.File]::WriteAllText($handoff, $checkpoint + "`r`n" + $beforeHandoff, [Text.UTF8Encoding]::new($false))
Write-Output 'Appended sequence-message routing evidence and prepended one handoff checkpoint.'
