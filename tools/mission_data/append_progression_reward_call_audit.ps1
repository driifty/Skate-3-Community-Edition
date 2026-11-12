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
## 2026-11-08 - Progression reward-unlock call coverage

**RECOVERED static handler/data join:** The 248 progression_handler record IDs in private/mission-data/progression.json match the 248 records in private/missions/research/progression-handlers.json one-to-one. The retained call index contains 851 literal call entries; 164 are named Unlock.UnlockProgressionReward calls with a string first argument, spanning 122 distinct target names. Exact name joins find 120 of those targets in the 222 retail-derived progression_rewards records. Two targets, sbm_multiple_photo and street_multiple, have no exact-name record in the current progression.json export and remain unresolved.

The matching records provide reward identity/presentation metadata, not proof that the call executes or that a save transaction commits it. For example, progression_stategraph/tutorial_unlock_stategraph/initial/stateenter contains Unlock.UnlockProgressionReward("path_tutorial", false) at PC 4; the exact progression_rewards record named path_tutorial has reward key ID_REWARD_CAC_PATH_TUTORIAL, localized text '"Toll Free" board unlocked!', and icon fe\source\images\unlocks\unlock_brand_antihero. This connects a retained state-handler call to an authored reward definition. It does not establish that the state is entered, what the Boolean parameter means, when the item becomes durable, or how the native C++ host reproduces its presentation/save behavior.

**Scope correction:** This reward API is distinct from ChallengeStatus.ActivateChallenge / ActivateChallengeGroup and was not part of the mission-availability target counts in the previous progression-membership entry. Those challenge activation counts remain valid as that API-specific census; this section adds a separate reward-call inventory. A broader reward/progression graph still needs to connect event/action conditions to the reward calls, reward effects to profile fields, and result-screen choices to durable save timing. The two unmatched names require source/schema review before claiming complete reward mapping.

**Extractor limits:** tools/mission_data/lua_literals.py performs conservative straight-line literal/register propagation over decoded Lua prototypes and descends into nested prototypes. It does not execute branches, merge register states at control-flow joins, establish reachability, or evaluate runtime arguments. A listed call is a source candidate, not an executed reward event; unlisted/dynamic calls remain possible. Do not infer grant-success or save parity from this static call index.

Evidence: private/mission-data/progression.json SHA-256 DAA5D429406A5E587D51AC08B5E2B28966E0BCCF34F97A73EBBFDDFF91FBF056; private/missions/research/progression-handlers.json SHA-256 C1D7A6A4708F0BD1CB259A21F62400249F98A68667AD30E374A1C2F52355BCB5; tools/mission_data/research_challenges.py SHA-256 95EDD315B95338DACA679B761B3751B62B3916170AD3493A48F7CA5A0BF34202; tools/mission_data/lua_literals.py SHA-256 F032AC1065F7AC5A1A54B9704E9D8C2728A5D09302D6FF4EAA2A7D6740399AE9. Private progression sources/outputs are research-only, not runtime inputs. Static retail-derived JSON and decoded handler index review only; no call execution, game, build, reward/profile/save mutation or capture test. Base-XEX/TU3 identity caveat remains.
"@
$reportText = [IO.File]::ReadAllText($reportPath)
if ($reportText.Contains('## 2026-11-08 - Progression reward-unlock call coverage')) {
    throw 'The report section already exists; refusing to duplicate it.'
}
$newline = [Environment]::NewLine
[IO.File]::AppendAllText($reportPath, $newline + $newline + $reportEntry + $newline, [Text.UTF8Encoding]::new($false))

$checkpoint = @"
Latest checkpoint (2026-11-08, progression reward-unlock call coverage): the decoded index has 248/248 progression_handler record IDs represented, 851 literal calls and 164 Unlock.UnlockProgressionReward call entries across 122 targets. Exact joins resolve 120 targets to progression_rewards metadata; sbm_multiple_photo and street_multiple remain unmatched. A path_tutorial handler call joins to the localized “Toll Free” board reward definition, but call reachability, reward effect, persistence and option timing remain unverified. Findings and extractor limitations appended to research/MISSION_SYSTEM_AUDIT.md. Snapshot before edit: 20261108-012052-943. Static only; no game/build/reward/save test/commit/push.
"@
$oldBytes = [IO.File]::ReadAllBytes($handoffPath)
$encoding = [Text.UTF8Encoding]::new($false)
$prefix = $encoding.GetBytes($checkpoint + [Environment]::NewLine + [Environment]::NewLine)
$newBytes = New-Object byte[] ($prefix.Length + $oldBytes.Length)
[Buffer]::BlockCopy($prefix, 0, $newBytes, 0, $prefix.Length)
[Buffer]::BlockCopy($oldBytes, 0, $newBytes, $prefix.Length, $oldBytes.Length)
$tempPath = $handoffPath + '.progression-rewards.tmp'
if (Test-Path -LiteralPath $tempPath) { throw "Refusing to overwrite temporary path: $tempPath" }
[IO.File]::WriteAllBytes($tempPath, $newBytes)
Move-Item -LiteralPath $tempPath -Destination $handoffPath -Force

$installed = [IO.File]::ReadAllBytes($handoffPath)
if ($installed.Length -ne $newBytes.Length) { throw 'Installed handoff length differs from prepared file' }
$suffix = New-Object byte[] $oldBytes.Length
[Buffer]::BlockCopy($installed, ($installed.Length - $oldBytes.Length), $suffix, 0, $oldBytes.Length)
$sha = [Security.Cryptography.SHA256]::Create()
$suffixHash = [BitConverter]::ToString($sha.ComputeHash($suffix)).Replace('-', '')
$originalHash = (Get-FileHash -LiteralPath (Join-Path $snapshot 'HANDOFF.md') -Algorithm SHA256).Hash
if ($suffixHash -ne $originalHash) { throw 'Installed handoff does not retain the original bytes after the new checkpoint' }
Write-Output "Appended reward-call audit and prepended checkpoint. Original handoff bytes retained exactly ($suffixHash)."
