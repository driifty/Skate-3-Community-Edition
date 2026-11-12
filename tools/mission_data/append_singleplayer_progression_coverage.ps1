param(
    [Parameter(Mandatory = $true)]
    [string] $SnapshotDirectory
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$reportPath = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoffPath = Join-Path $repo 'HANDOFF.md'
$snapshot = (Resolve-Path -LiteralPath $SnapshotDirectory).Path
$manifest = Get-Content -LiteralPath (Join-Path $snapshot 'snapshot.json') -Raw | ConvertFrom-Json

foreach ($relative in @('research\MISSION_SYSTEM_AUDIT.md', 'HANDOFF.md', 'PROJECT_MEMORY.md')) {
    $entry = $manifest.files | Where-Object { $_.source -eq $relative }
    if (-not $entry) { throw "Snapshot does not contain $relative" }
    $source = Join-Path $repo $relative
    $actualHash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
    $actualLength = (Get-Item -LiteralPath $source).Length
    if ($actualHash -ne $entry.sha256 -or $actualLength -ne $entry.bytes) {
        throw "Source changed after snapshot; refusing to edit $relative"
    }
}

$reportEntry = @"
## 2026-11-08 - Single-player candidate progression membership coverage

**RECOVERED authored-reference census:** Joined the 347 rows classified as SINGLE_PLAYER_FAMILY_CANDIDATE in private/missions/research/SINGLE_PLAYER_SWEEP_SCOPE.csv to the 493-record private/missions/research/availability.json. The generator resolves each challenge's transitive membership in the 53 decoded progression groups and expands literal ChallengeStatus.ActivateChallengeGroup calls to their named members. In this candidate-only join: 234 records have both group membership and at least one expanded activation reference; 41 have group membership but no such activation reference; 1 has an activation reference but no group membership; and 71 have neither in the scanned sources. Thus 275/347 occur in at least one decoded group and 235/347 receive at least one scanned literal activation reference. These are authored static relationships, not evaluated unlock states.

The activation index contains 103 expanded direct-challenge references and 158 per-mission references produced by recursively expanding group-call targets (261 mission-target links total). The 158 count is not a count of distinct retail call sites. Literal arguments are retained in the private JSON, but their Boolean meaning is not assigned here. The referenced handler may be conditional, unreachable, or depend on progression/profile state. The scan does not establish that a mission is available at a given career state; a missing literal call does not establish that it is always available, locked, or unplayable.

| Catalog family | Candidate records | In progression group | Has literal activation target |
|---|---:|---:|---:|
| Freeskate Gap Tag | 68 | 58 | 48 |
| Films | 26 | 23 | 22 |
| Hall of Meat (type-31 cohort) | 26 | 24 | 20 |
| Photos | 23 | 21 | 20 |
| Tutorials | 21 | 16 | 16 |
| Freeskate Accumulation | 18 | 15 | 13 |
| Own the Spot | 17 | 16 | 0 |
| Freeskate Simultrick | 17 | 16 | 13 |
| Freeskate Trick List | 16 | 14 | 12 |
| 1-Up | 15 | 5 | 4 |
| Death Race | 13 | 10 | 10 |
| Tranny contests | 13 | 9 | 10 |
| Street contests | 12 | 9 | 9 |
| Own the Lot | 12 | 12 | 11 |
| Freeskate Survival | 12 | 0 | 0 |
| Anywhere Photos | 10 | 10 | 10 |
| Anywhere Films | 10 | 10 | 10 |
| S.K.A.T.E. | 10 | 0 | 0 |
| Follow the Leader | 7 | 6 | 6 |
| Demos | 1 | 1 | 1 |

**Important join limits:** The classifier first excludes root/template/support rows; counts above are joined by the actual candidate IDs, not merely by ChallengeType. The family-specific absences (notably Own the Spot, Survival and S.K.A.T.E.) show that this literal handler scan is not a complete availability implementation map. They must remain open for other selectors, generic category paths, non-literal calls or incomplete bytecode extraction; do not classify them as unavailable based on these zeros.

**Hall-of-Meat boundary refinement:** The 26 type-31 Hall-of-Meat candidates split from the 16 type-33 HOMBATTLE records already recorded above. In this index, 24/26 type-31 candidates belong to decoded progression groups and 20/26 have literal activation references. hom_ind_01 is one of the type-31 candidates with neither group membership nor a scanned activation reference, despite its separately recovered three-state hall_of_meat_sp graph; this is a concrete unresolved availability join. None of the 16 HOMBATTLE/type-33 records appears in the decoded group memberships or expanded literal activation targets. The latter remain career/single-player inclusion UNKNOWN: their turn-based graph/filter and lack of matches in this particular progression scan do not prove that they are unavailable or multiplayer-only in every retail context.

**Example of a positive link, not a full chain:** ftl_univ_02 (PCU Tour) belongs to early_game_all and has a literal ChallengeStatus.ActivateChallenge("ftl_univ_02", false) reference at PC 50 in progression_stategraph/starting_stategraph/initial/stateenter. The call location and group membership are recovered from the generated index; argument semantics, state reachability, prerequisite evaluation and the full early-career transition are outside what this join proves. Existing chain findings remain as separately scoped in the earlier audit entries.

Evidence inputs and SHA-256: SINGLE_PLAYER_SWEEP_SCOPE.csv 3843A52A8315F5A8AF6AA071DD13FDCEF7F6A0240CBCF34E9C0C0D97B333E904; availability.json 3978CE575E342D4271F21E8E7BA597AD05BB66CF669FBFCF100D87D170933915; progression-groups.json 2638C2B5082A32113E44C814097837CD69BA1BA76234B56BF45664891FD0B10C; progression-handlers.json C1D7A6A4708F0BD1CB259A21F62400249F98A68667AD30E374A1C2F52355BCB5; retail-derived source private/mission-data/progression.json DAA5D429406A5E587D51AC08B5E2B28966E0BCCF34F97A73EBBFDDFF91FBF056; mission catalog private/mission-data/missions.json 6D7D1741B562B1BBEF89211EED12D5CC566AA0E3C6AEE82F5B5F4BF7C534F7A9. Generator logic: tools/mission_data/research_challenges.py and the family/type classifier tools/mission_data/classify_singleplayer_mission_scope.py. Private outputs are research-only and are not runtime inputs. Static JSON/CSV and decoded-handler index inspection only; no build, runtime, career-save, mission-selection or retail-capture test. Base-XEX/TU3 identity caveat remains.
"@
$reportText = [IO.File]::ReadAllText($reportPath)
if ($reportText.Contains('## 2026-11-08 - Single-player candidate progression membership coverage')) {
    throw 'The report section already exists; refusing to duplicate it.'
}
$newline = [Environment]::NewLine
[IO.File]::AppendAllText($reportPath, $newline + $newline + $reportEntry + $newline, [Text.UTF8Encoding]::new($false))

$checkpoint = @"
Latest checkpoint (2026-11-08, single-player progression membership coverage): joined the 347 family/type candidates to the decoded 53-group/handler index. 275/347 have a progression-group membership, 235/347 have at least one literal activation reference, and 71 have neither in the scanned sources; all remain playability UNKNOWN. Own the Spot, Survival and S.K.A.T.E. demonstrate major unresolved availability paths. For Hall of Meat, 24/26 type-31 candidates have group membership and 20/26 have literal activation references; hom_ind_01 has neither despite its separate recovered graph. None of the 16 type-33 HOMBATTLE entries matched this progression scan, which does not prove they are unavailable. Full table, source hashes and limits appended to research/MISSION_SYSTEM_AUDIT.md. Snapshot before edit: 20261108-011227-028. Static catalog/handler-index review only; no build/game/career test/commit/push.
"@
$oldBytes = [IO.File]::ReadAllBytes($handoffPath)
$encoding = [Text.UTF8Encoding]::new($false)
$prefix = $encoding.GetBytes($checkpoint + $newline + $newline)
$newBytes = New-Object byte[] ($prefix.Length + $oldBytes.Length)
[Buffer]::BlockCopy($prefix, 0, $newBytes, 0, $prefix.Length)
[Buffer]::BlockCopy($oldBytes, 0, $newBytes, $prefix.Length, $oldBytes.Length)
$tempPath = $handoffPath + '.progression-checkpoint.tmp'
if (Test-Path -LiteralPath $tempPath) { throw "Refusing to overwrite temporary path: $tempPath" }
[IO.File]::WriteAllBytes($tempPath, $newBytes)
[IO.File]::Replace($tempPath, $handoffPath, $null)
Write-Output "Appended report section and prepended checkpoint. Original handoff bytes retained after $($prefix.Length) new bytes."
