$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$audit = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261109-004628-287'
$heading = '## 2026-11-09 - Recheck of native challenge result and reward gates'
foreach ($path in @($audit, $handoff)) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing shared audit file: $path" }
}
if (-not (Test-Path -LiteralPath (Join-Path $snapshot 'snapshot.json') -PathType Leaf)) {
    throw "Required pre-edit preservation snapshot is missing: $snapshot"
}
$beforeAudit = [IO.File]::ReadAllText($audit)
if ($beforeAudit.Contains($heading)) { throw 'Challenge reward recheck already exists; refusing duplicate append.' }

$section = @'

## 2026-11-09 - Recheck of native challenge result and reward gates

**Evidence status: RECOVERED candidate TU3 completion/result branches and reward-block gates, freshly re-listed in the current checkout; family-to-numeric-result producers, UI branch, runtime reward delivery and save effects remain UNKNOWN / NOT_RUN.** This supersedes the older 2026-11-08 audit boundary that said the mapped image/listing was unavailable in that checkout; the older note is retained as historical state.

Current `research/private/tu3/tu3-mapped.bin` exists and hashes to `F4AA113EB541BFBA03DBC108CF5AB43F58C965B20FA3B82F9C40938A0AD841C4`. Re-running the PPC listing confirms candidate `CompleteChallenge` at `0x827CDB10-0x827CDDD4` calls reward application `0x827CDDD8` only on its nonzero-result/eligible path. Its later call to the challenge recorder `0x82C1D878` passes an upgrade flag set exactly when the incoming result equals 2. Result 0 skips reward application/record-tier update but still reaches cleanup. The code consumes the result supplied by its caller; this does not recover which family handler selects 0/1/2.

The freshly listed reward helper `0x827CDDD8-0x827CE3FC` queries prior challenge status through `0x82C1D988`. If that status is 2 (decoded in `research/SAVE_CAREER.md` as no prior status), it reads reward block A (`0xBB024AB8`) and walks/applies its unlock references. It enters reward block B (`0x88712759`) only when the incoming result is 2 and the prior status is not 1. Thus the static gates separate first-clear block A from the result-2 upgrade block B; they still do not prove a particular mission reached a branch or a player received a visible reward.

**Audit correction / implementation consequence:** the current checkout does provide enough candidate TU3 material to verify this native transaction boundary; do not repeat the prior “image unavailable” limitation as current state. The larger blocker is upstream: 335/347 single-player-family candidate rows have static `CompleteChallenge` call traces, but selected branch values and caller-produced `ChallengeCompleteResult` remain unresolved. The host completion path still does not call this transaction, and the manifest still lacks retail-only mission-export/reward delivery integration. No saved profile was modified or tested.

**Reproduction / provenance:** `work/ppc-listing-build/Release/skate3_ppc_listing.exe research/private/tu3/tu3-mapped.bin 82000000 827CDB10 827CDDD4` and `... 82000000 827CDDD8 827CE3FC`. Function index SHA-256 `19F23A68CF9675EC05926A7CB5B9EC665D2185C9BC1D0B03F1B45DE792B77E10`; existing save transaction crosswalk: `research/SAVE_CAREER.md` §3.4. Static candidate image evidence only; no build, mission runtime, reward UI capture, save mutation or commit/push. Base-XEX/TU3 identity/signature caveat remains.
'@
[IO.File]::AppendAllText($audit, $section, [Text.UTF8Encoding]::new($false))

$checkpoint = @'
Latest checkpoint (2026-11-09, native result/reward recheck): freshly re-listed `CompleteChallenge` (`0x827CDB10`) and reward helper (`0x827CDDD8`) from the current candidate TU3 image, superseding the older unavailable-image boundary. Result 0 skips transaction recording; result 2 sets the native upgrade flag. Block A runs for prior status 2 (absent); block B runs for result 2 when prior status !=1. Which family branch supplies 0/1/2 and what the runtime/UI/save shows remain unverified. Evidence/commands appended to the audit. Pre-edit snapshot: `private/mission-audit-backups/20261109-004628-287`. Preservation verification and post-edit snapshot pending. Static only; no build/gameplay/capture/save test or commit/push. Full audit remains active.
'@
$beforeHandoff = [IO.File]::ReadAllText($handoff)
if ($beforeHandoff.StartsWith('Latest checkpoint (2026-11-09, native result/reward recheck)')) {
    throw 'Native result/reward checkpoint already leads HANDOFF; refusing duplicate prepend.'
}
[IO.File]::WriteAllText($handoff, $checkpoint + "`r`n" + $beforeHandoff, [Text.UTF8Encoding]::new($false))
Write-Output 'Appended the native challenge reward recheck and prepended its checkpoint.'
