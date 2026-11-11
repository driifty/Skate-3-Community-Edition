$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261108-231734-719'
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
$csv = Join-Path $repo 'research\MISSION_SPLINE_INDICATOR_CROSSWALK.csv'
$builder = Join-Path $repo 'research\build_mission_spline_indicator_crosswalk.py'
if ((Get-FileHash -LiteralPath $csv -Algorithm SHA256).Hash -ne '8F8901C45CDD2156FEF7ECB54B63243909F61504DD0D2BE0902EB520210D0959' -or
    (Get-FileHash -LiteralPath $builder -Algorithm SHA256).Hash -ne 'AE490F1788B0A769B575F91ADA1E146133888A2E883B78022DCF561B0FB0D27F') {
    throw 'Spline crosswalk hashes do not match the reviewed output.'
}
$entry = @'

## 2026-11-08 - Mission spline indicator packer lookup gap

**Evidence status: RECOVERED authored payload joins and current packer lookup; choosing StartLocation's arena group as a fallback is INFERRED; district bundle regeneration and runtime glow are NOT_RUN.** This refines the earlier 493-definition spline census and distinguishes payload absence from a join mismatch in the current `prepare_district.py`.

The row-level crosswalk contains 182 kind-1 objective `VisualIndicators` references. Of those, 155 resolve by the exact `(mission ID, GUID)` key that the packer currently uses. Another 25 have exactly one nonempty spline payload when the GUID is joined to the arena group inferred from `challenge_local_data.StartLocation`; two authored rows contain a zero GUID and no geometry reference. No nonzero GUID is missing from the fresh spline catalog. Those 25 are not evidence of absent retail spline data: they are current packer join misses.

| Association | Refs | Definition world-stream counts |
| --- | ---: | --- |
| Exact mission-ID + GUID payload | 155 | Black Box 3; Downtown 37; Industrial 47; Maloof 2; Skate School 40; University 26 |
| Unique StartLocation-derived arena-group + GUID payload | 25 | Downtown 6; Start Park 16; University 3 |
| Zero-GUID empty reference | 2 | Downtown 1; Industrial 1 |

**Current packer behavior recovered from source:** `prepare_district.py` builds its spline dictionary by `(spline group, GUID)` and queries only `(mission ID, GUID)` for kind-1 indicators. A resolved exact hit with segments is emitted. A nonzero exact miss produces the `Kind-1 indicator spline not in mission-splines.json` warning and is omitted even when the crosswalk finds the unique StartLocation-group payload. A zero GUID is silently skipped by the `elif guid` warning guard and is not emitted. The 25 misses span 12 mission definitions: `hom_dwtn_02_sp`, `hom_dwtn_04_sp`, `hom_dwtn_07_sp`, `film_skpk_univ_01`, `film_univ_09`, `tut_skpk_01` through `tut_skpk_05`, `hom_univ_06_sp`, and `hom_univ_08_sp`. The packer's selector includes tutorial definitions in every district package; therefore the 14 tutorial references plus three University HoM references explain the previously recorded 17 University package warnings. The other eight fallback refs occur in Downtown / Start Park selections. This follows from the current source selection predicate; no district bundle was regenerated here.

**Audit consequence:** for reconstruction, retain the authored `StartLocation` and spline-group association as separate evidence; a candidate packer repair must resolve the arena group from the referenced start locator, require one unique GUID payload with segments, and handle zero/ambiguous references explicitly. This audit did not change the packer or claim the chosen fallback rule is natively proven. Packer repair and bundle regeneration should be separate implementation work, followed by a rendered retail comparison for visibility, material, shape, lifetime and occlusion.

**Reproduction / provenance:** `python research/build_mission_spline_indicator_crosswalk.py`. Builder SHA-256 `AE490F1788B0A769B575F91ADA1E146133888A2E883B78022DCF561B0FB0D27F`; output SHA-256 `8F8901C45CDD2156FEF7ECB54B63243909F61504DD0D2BE0902EB520210D0959`. Inputs: `private/mission-audit-regenerated-20261107/missions.json` SHA-256 `6D7D1741B562B1BBEF89211EED12D5CC566AA0E3C6AEE82F5B5F4BF7C534F7A9`; `mission-splines.json` SHA-256 `5719AD7CA4702F104A72A1C3CC4CDD03184CA5A6F6A039EA71A57B47123A9243`; current `tools/mission_data/prepare_district.py` SHA-256 `C6A8766D1C80C78497F57882D031A87030F78A3B611C9FE401359D240BDBF4A5`. Static retail-derived export and source review only; no build, bundle generation, runtime, screenshot, save test, commit or push. The sibling-reader producer and ISO/default.xex + TU3 gate remain open.
'@
$checkpoint = @'
Latest checkpoint (2026-11-08, mission spline indicator packer audit): built a 182-row crosswalk: 155 kind-1 refs resolve under the exact mission/GUID key used by prepare_district.py; 25 resolve uniquely under the StartLocation-derived arena group but the current exact-only packer warns/omits them; two zero-GUID refs are silently skipped. This accounts for all 17 existing University package warning cases (14 tutorial + 3 University HoM refs) and separates them from missing spline payloads. Detailed joins, source hash, script/output hashes and limitations are appended to research/MISSION_SYSTEM_AUDIT.md. Pre-edit immutable snapshot: private/mission-audit-backups/20261108-231734-719. Preservation verifier and whitespace scan pending; no code fix, bundle rebuild, runtime, commit or push. Full audit remains active.
'@
[IO.File]::AppendAllText($report, $entry, [Text.UTF8Encoding]::new($false))
$oldHandoff = [IO.File]::ReadAllText($handoff)
[IO.File]::WriteAllText($handoff, $checkpoint + [Environment]::NewLine + $oldHandoff, [Text.UTF8Encoding]::new($false))
Write-Output 'Appended spline packer-gap audit and prepended HANDOFF checkpoint.'
