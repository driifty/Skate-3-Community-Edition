$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$audit = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261109-003136-544'
$heading = '## 2026-11-09 - Catalog-wide owned-objective activation-mode census'

foreach ($path in @($audit, $handoff)) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing shared audit file: $path" }
}
if (-not (Test-Path -LiteralPath (Join-Path $snapshot 'snapshot.json') -PathType Leaf)) {
    throw "Required pre-edit preservation snapshot is missing: $snapshot"
}
$beforeAudit = [IO.File]::ReadAllText($audit)
if ($beforeAudit.Contains($heading)) { throw 'Activation census already exists; refusing duplicate append.' }

$section = @'

## 2026-11-09 - Catalog-wide owned-objective activation-mode census

**Evidence status: RECOVERED retail-derived objective/group references and raw activation-field values for uniquely joined owned-objective rows; symbolic meaning for raw value 5, catalog playability, runtime sequencing and HUD visibility remain INFERRED / UNKNOWN / NOT_RUN.** This expands the early-chain activation finding into the full 493-definition export, without treating the catalog as 493 playable Career missions.

The retail-derived `missions.json` contains 493 definitions. Joining each definition's `ObjectivesOwned` refs through its objective-group `Objectives` list to exact objective record IDs yields 304 group-to-objective references, 288 unique `(mission ID, objective record ID)` pairs, and 118 catalog definitions with at least one resolved owned objective. Sixteen refs repeat an identical objective pair in multiple owned groups and are deduplicated in the census. One empty `photos` group ref has no matching group record and is excluded; all 288 emitted objective rows have an activation-field value.

| Raw `eTriggerActivationMode` value | Unique owned mission/objective pairs | Catalog definitions containing the value |
| --- | ---: | ---: |
| `0x00000000` | 237 | 91 |
| `0x00000001` | 2 | 2 |
| `0x00000004` | 11 | 10 |
| `0x00000005` | 38 | 31 |

Mission coverage overlaps because a definition can own objectives with multiple modes. These are raw values; the type is `Sk8::Challenge::eTriggerActivationMode` in the retail-derived schema. Existing candidate enum metadata names values 0 through 4, while the separately traced TU3 mode-5 sequence path has no confirmed symbolic enum name. Do not label mode 5 “after previous objective” or infer that each of the 31 definitions is independently playable. `film_univ_05` is included with its authored mode-0 and mode-5 rows, matching the already-documented concrete host packing/evaluation gap. The census shows the need to preserve activation values across more than that one mission, but does not recover the event producer, native runtime order, or APT row visibility.

**Audit consequence:** keep the raw activation field through extraction/packing for all owned objective rows. Mission-specific sequence activation, `DisplayInHUD`, row status and HUD ordering remain separate contracts; use stategraph/native event evidence per family and do not derive row gating solely from the mode census.

**Reproduction / provenance:** run `python research/build_mission_objective_activation_census.py`. It writes `research/MISSION_OBJECTIVE_ACTIVATION_CENSUS.csv`. Builder SHA-256 `PENDING`; CSV SHA-256 `PENDING`. Inputs are retail-derived `private/mission-audit-regenerated-20261107/missions.json` SHA-256 `6D7D1741B562B1BBEF89211EED12D5CC566AA0E3C6AEE82F5B5F4BF7C534F7A9`, `objectives.json` SHA-256 `88F762F7E6FD9B03D03CBD829A0F2E82B91DFBEB087ACCF5D7BB2E82CD4A1079`, and the same export's 493 per-mission detail files. The current export is static retail-derived evidence with the previously recorded sibling-reader / ISO-default.xex + TU3 producer and candidate-image identity gaps. No build, gameplay, screenshot, save test, or commit/push was performed.
'@
$section = $section.Replace('Builder SHA-256 `PENDING`; CSV SHA-256 `PENDING`.', 'Builder SHA-256 `F70244233364D572241874B1E298AEF55D76089A40020756D413B024473193A4`; CSV SHA-256 `0E695C5FB1F2BBF10B819EFEBA57519161CFB44DDBE57670A0DF1419A1EC4A47`.')

$checkpoint = @'
Latest checkpoint (2026-11-09, owned-objective activation census): expanded the activation-mode field audit across the 493-definition retail-derived catalog. Exact joins yield 288 unique owned mission/objective pairs across 118 definitions: raw modes 0=237 pairs, 1=2, 4=11, and 5=38; 31 catalog definitions contain mode 5. Sixteen duplicate group references were deduplicated; one empty `photos` group ref is unresolved. This quantifies the host packing gap beyond `film_univ_05`, without inferring runtime sequencing, playability, or HUD visibility. Reproducer, row CSV, hashes and caveats are in `research/MISSION_SYSTEM_AUDIT.md`. Pre-edit audit snapshot: `private/mission-audit-backups/20261109-003136-544`. Preservation verification and post-edit snapshot pending. Static only; no build/gameplay/capture/save test or commit/push. Full audit remains active.
'@

[IO.File]::AppendAllText($audit, $section, [Text.UTF8Encoding]::new($false))
$beforeHandoff = [IO.File]::ReadAllText($handoff)
[IO.File]::WriteAllText($handoff, $checkpoint + "`r`n" + $beforeHandoff, [Text.UTF8Encoding]::new($false))
Write-Output 'Appended the activation census and prepended a shared handoff checkpoint.'
