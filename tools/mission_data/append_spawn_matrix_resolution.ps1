$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$audit = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'

$auditAppend = @'

## 2026-11-08 - Challenge WorldLocation resolves through the retail spawn matrix

**RECOVERED spawn-resolution refinement:** `cTeleportManager::TeleportLocalToWorldLocation` (`0x82864628-0x828646DC`) calls the location-manager interface stored at `cTeleportManager.this+8`; its vtable slot `+4` is `cLocationManager::GetSpawnLocation(unsigned int,int)` (`0x82910DC0-0x82910EB0`), which returns `rw::math::vpu::Matrix44Affine`. The location-manager vtable at `0x823169F0` has slot `+4` pointing directly to `0x82910DC0`. The teleport wrapper passes the incoming authored `WorldLocation` reference into that resolver, retains the challenge `tLocationID`, and then feeds the resolved matrix and location ID into its lower-level local-teleport path. Combined with the preceding `TeleportLocalPlayerStartChallenge` trace, this identifies the retail data route from selected challenge GlobalData to a spawn matrix and teleport backend.

**Limits / host comparison:** this establishes the native resolver and its input contract, not the exact resulting matrix for any particular mission or the full transform convention, loading transition, facing/camera choice, or post-teleport actor setup. We did not run retail or compare per-mission captures. The location-manager resolver can select a spawn variant using its integer parameter; the meaning/value source of that argument and fallback behavior remain open. Current host start transforms are static packed catalog data and do not yet reproduce this native method chain.

**Evidence:** `cLocationManager` vtable address `0x823169F0` and slot `+4` bytes were read from candidate `research/private/tu3/tu3-mapped.bin`; the function index names `0x82910DC0` as `GetSpawnLocation(unsigned int,int)` returning `Matrix44Affine`. `TeleportLocalToWorldLocation` and its call to that slot were reproduced from `0x82864628-0x828646DC` with image base `0x82000000`. Candidate mapped TU3 SHA-256 `F4AA113EB541BFBA03DBC108CF5AB43F58C965B20FA3B82F9C40938A0AD841C4`; full function index SHA-256 `19F23A68CF9675EC05926A7CB5B9EC665D2185C9BC1D0B03F1B45DE792B77E10`; resolved-name index SHA-256 `2658F4014A3BDD7F321E1E5E0C65B86B297228665D17364D5F6033C4AD65097F`. Static candidate-image evidence only; no build/runtime test. Base-XEX/TU3 identity/signature caveat remains.
'@

$handoffAppend = @'

Latest checkpoint (2026-11-08, spawn-matrix resolution): candidate `TeleportLocalToWorldLocation` calls `cLocationManager::GetSpawnLocation(unsigned int,int)` through vtable slot +4 (vtable `0x823169F0` -> `0x82910DC0`), producing a `Matrix44Affine`; the same path retains the challenge `tLocationID` for the lower-level teleport. This connects challenge `GlobalData.WorldLocation`/`Location` to retail spawn-matrix resolution, but per-mission outputs, variant argument, fallback and post-teleport setup remain open. Addendum appended to `research/MISSION_SYSTEM_AUDIT.md`; pre-edit snapshot `20261108-161108-513`. Static only; no build/gameplay/commit/push.
'@

[IO.File]::AppendAllText($audit, $auditAppend, [Text.UTF8Encoding]::new($false))
[IO.File]::AppendAllText($handoff, $handoffAppend, [Text.UTF8Encoding]::new($false))
Write-Output "Appended spawn-matrix evidence to $audit"
Write-Output "Appended checkpoint to $handoff"
