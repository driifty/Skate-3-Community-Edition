$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$snapshotDir = Join-Path $repo 'private\mission-audit-backups\20261110-212052-274'
foreach ($relative in @('research\MISSION_SYSTEM_AUDIT.md', 'HANDOFF.md', 'PROJECT_MEMORY.md')) {
    $current = [IO.File]::ReadAllBytes((Join-Path $repo $relative))
    $snapshot = [IO.File]::ReadAllBytes((Join-Path $snapshotDir ([IO.Path]::GetFileName($relative))))
    if (-not [Linq.Enumerable]::SequenceEqual([byte[]]$current, [byte[]]$snapshot)) { throw "Snapshot mismatch: $relative" }
}
$audit = @'

## 2026-11-10 Start Park chain gate: retail stream inventory

**RECOVERED from the user's `worldDIST_StartPark.big`, stream `DIST_StartPark`:** the native `skate3_rx2_inspect.exe` parses the Pres stream's 7 cells / 53 ATOC assets (6 model arenas, 45 textures) into 55 meshes, 55 materials, 13,176 triangles, 15,957 vertices, and 39,528 indices. All 55 material-import GUID checks passed; no RX2 warnings. The Sim stream has 7 cells / 18 ATOC assets and 18 unique Sim arenas referenced by `cSim_Global.xsf`; their records include six `tCModelData` and six `tInstanceData` blocks, plus six `0x80006` ClusteredMesh blocks. There is no `tDMOData` in this stream. The Tex stream is empty; the 45 texture assets are in Pres.

**Reproduction:** `work/telemetry-build/viewer/assets/Release/skate3_rx2_inspect.exe 'G:\Skate 3 recomp\data' StartPark`; Sim-cell inspection: `... skate3_rx2_inspect.exe 'G:\Skate 3 recomp\data' StartPark --cell cSim_Global` (the research inventory used this tool with the currently built checkout). These counts establish parseable retail data only. **INFERRED / open:** no first-party district assembler currently joins Pres meshes/materials/textures and Sim instance transforms/collision into a `SkateMap`; a renderable model census is not enough to drive missions. Do not use all ClusteredMesh blocks indiscriminately or collision from visible triangles as a playable-ground substitute. The correct instance-to-collision grouping and surface flags must be resolved first. A StartPark map is still absent from supported viewer paths, so Shingo's cross-district chain cannot yet be play-tested end to end.

**Current build:** after the sequence-gated HUD-state work and resetting the cached sequence bit on mission reset/teardown, VS 2026 CMake Release `skate3_deck_viewer` in `work/audio-focus-build` completed exit 0. No tests or game/viewer launch were performed. Pre-edit snapshot: `private/mission-audit-backups/20261110-212052-274`.
'@
[IO.File]::AppendAllText((Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'), $audit, [Text.UTF8Encoding]::new($false))
$memory = @'

## Start Park native stream census (2026-11-10)

The retail Start Park Pres stream has 6 model arenas, 55 meshes/materials, and 45 textures; Sim has 18 arenas including 6 model/instance/collision groups. Native parsing works, but no first-party assembler joins those to a playable SkateMap yet. Details and reproduction command are in the latest Start Park section of `research/MISSION_SYSTEM_AUDIT.md`.
'@
[IO.File]::AppendAllText((Join-Path $repo 'PROJECT_MEMORY.md'), $memory, [Text.UTF8Encoding]::new($false))
$handoff = Join-Path $repo 'HANDOFF.md'
$old = [IO.File]::ReadAllBytes($handoff)
$checkpoint = @'
Latest checkpoint (2026-11-10, Start Park map gate): native RX2 inspection of the user's `worldDIST_StartPark.big` recovered a bounded render stream (6 model arenas / 55 meshes / 45 textures) and 18 Sim arenas (including six instance/model/collision groups), but the in-repo world-to-SkateMap assembler is missing; collision-instance ownership remains unresolved. No StartPark.skate/map output was generated. Latest Release viewer build exit 0 includes this session's objective API, objective row state, sequence-state reset, and authored result HUD preservation. User-visible parity is NOT verified; no tests or launch. Append-only audit entry and exact evidence in `research/MISSION_SYSTEM_AUDIT.md`; prior audit bytes preserved from `private/mission-audit-backups/20261110-212052-274`. Keep working on early-chain, pause menu, and park-editor mission path; do not erase audit history.

'@
$prefix = [Text.UTF8Encoding]::new($false).GetBytes($checkpoint)
$temp = Join-Path $repo 'HANDOFF.md.startpark-additive.tmp'
$stream = [IO.File]::Open($temp, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
try { $stream.Write($prefix, 0, $prefix.Length); $stream.Write($old, 0, $old.Length); $stream.Flush($true) } finally { $stream.Dispose() }
$combined = [IO.File]::ReadAllBytes($temp)
if ($combined.Length -ne ($prefix.Length + $old.Length) -or
    -not [Linq.Enumerable]::SequenceEqual([byte[]]$combined[$prefix.Length..($combined.Length - 1)], [byte[]]$old)) { throw 'HANDOFF prior bytes mismatch.' }
Move-Item -LiteralPath $temp -Destination $handoff -Force
Write-Output "Additions preserved all pre-edit bytes from $snapshotDir."
