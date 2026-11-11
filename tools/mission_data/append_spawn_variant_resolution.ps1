$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$audit = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'

$auditAppend = @'

## 2026-11-08 - Location spawn-variant selection and fallback

**RECOVERED candidate TU3 resolver behavior:** `cLocationManager::GetSpawnLocation(pegasus::tLocationDesc const*,int)` (`0x82910EB0-0x82911004`) reads a transform count at descriptor offset `+96` and a transform array pointer at `+100`. When the requested index is nonnegative and below count, it selects the entry at `array + index*112` and copies its four 16-byte vectors into the returned `Matrix44Affine`. Out-of-range indexes take a fallback that copies the descriptor's base transform and adds a computed offset to the translation block; a zero-count descriptor uses a similar base-matrix-plus-offset path. The higher-level `GetSpawnLocation(unsigned int,int)` calls this helper when location info exists and synthesizes a generic matrix when it does not.

**Practical limits:** this is static method behavior, not proof that a particular mission selects an alternate spawn. The semantic source of the requested index, the exact fallback constants/axis, and any post-resolution facing/camera correction are not yet joined to per-mission runtime observations. It explains a mechanism by which one authored location can expose multiple spawn matrices and why an absent/out-of-range descriptor can differ from the host's single packed `start` transform; it does not identify every mission's correct spawn index.

**Evidence:** candidate PPC listing `0x82910DC0-0x82910EB0` (`GetSpawnLocation(unsigned int,int)`) and `0x82910EB0-0x82911004` (`GetSpawnLocation(tLocationDesc const*,int)`) reproduced from mapped TU3 with image base `0x82000000`. The latter's bounds check, 112-byte index stride, 64-byte matrix copy, and computed translation fallback are directly visible in the listing. Full function index SHA-256 `19F23A68CF9675EC05926A7CB5B9EC665D2185C9BC1D0B03F1B45DE792B77E10`; mapped candidate TU3 SHA-256 `F4AA113EB541BFBA03DBC108CF5AB43F58C965B20FA3B82F9C40938A0AD841C4`. Static candidate-image analysis only; no per-mission capture or runtime test. Base-XEX/TU3 identity/signature caveat remains.
'@

$handoffAppend = @'

Latest checkpoint (2026-11-08, spawn variant resolver): `cLocationManager::GetSpawnLocation(tLocationDesc const*,int)` selects a 112-byte-stride Matrix44Affine entry when index is in range; out-of-range/empty descriptor paths use a base transform plus a computed translation offset or generic matrix. This supplies a concrete multiple-spawn/fallback mechanism but leaves the index source, axis/constants and per-mission selection unverified. Addendum appended to `research/MISSION_SYSTEM_AUDIT.md`; pre-edit snapshot `20261108-161347-311`. Static only; no build/gameplay/commit/push.
'@

[IO.File]::AppendAllText($audit, $auditAppend, [Text.UTF8Encoding]::new($false))
[IO.File]::AppendAllText($handoff, $handoffAppend, [Text.UTF8Encoding]::new($false))
Write-Output "Appended spawn-variant evidence to $audit"
Write-Output "Appended checkpoint to $handoff"
