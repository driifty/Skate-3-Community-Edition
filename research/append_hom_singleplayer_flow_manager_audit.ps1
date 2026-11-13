$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261108-232310-882'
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
$entry = @'

## 2026-11-08 - Hall of Meat single-player HUD/result graph boundary

**Evidence status: RECOVERED authored graph calls and catalog separation; attaching the separate flow-manager record to `hom_ind_01` remains INFERRED; visible HUD, result movie and runtime ordering remain UNKNOWN / NOT_RUN.** This resolves more of the earlier “Hall of Meat single-player/flow-manager pair” review lead without assigning the 25-record `hom_challenge` results contract to `hom_ind_01`.

The catalog gives `hom_ind_01` the `hall_of_meat_sp` challenge graph. Its graph sequence is `initial -> challenge_running`; `challenge_running/stateenter` calls `Objectives.MakeObjectives(0.0)` and `Challenge.NotifyChallengeRunning`; `challenge_running/objectivecomplete` changes to `complete`; and `complete/stateenter` calls `Challenge.CompleteChallenge(r0, Challenge.EActivityCompletionType.Owned)`. The HUD index's one selected handler for this row is only that `MakeObjectives(0.0)` call: the refreshed corpus has no recognized HUD-component or timer API call on this graph. `MakeObjectives(0.0)` plus a run notification does not reveal whether native HUD elements are started elsewhere, what the player sees, or whether a score/points/time display is present.

A separate catalog record, `hall_of_meat_sp_flow_manager` (template `flow`), has its own `hall_of_meat_sp_flow_manager` graph. The recovered handler sequence creates a `HighlightGroup`, enters `highlight_reel`, obtains HOM replay start frame, last written frame and HOM score, adds GREAT/GOOD/AVERAGE highlight definitions, plays the reel, then destroys the group and enters `complete`. `complete/stateenter` calls `Challenge.CompleteChallenge(r0)`; `complete/hudcontinue` calls `Challenge.CompleteChallenge(r0, ChallengeCompleteResult)`. This is a distinct authored candidate for the HoM highlight/result continuation path. The flow-manager record's own global/local/stategraph references resolve internally, but the inspected database has no direct field/reference from the `hom_ind_01` challenge record to this flow-manager record. The name and calls support an association hypothesis, not proof that this manager runs for `hom_ind_01` or that its `hudcontinue` handler represents the visible results menu.

**Audit consequence:** the 25 `hom_challenge` records, `hom_ind_01`'s `hall_of_meat_sp` graph, and the `flow`-template manager must remain three separate evidence rows until native registration or runtime confirms their link. HUD census coverage for `hom_ind_01` is still a real gap; the flow manager adds a recovered replay/result callback candidate but contains no recovered HUD-component API in the reviewed handlers. Do not infer missing HUD content from that absence, and do not route this mission through the standard HoM result menu based on the shared family label.

**Reproduction / provenance:** `python tools/mission_data/stategraph_flow.py challenges/hall_of_meat_sp/` and `python tools/mission_data/stategraph_flow.py challenges/hall_of_meat_sp_flow_manager/`. Retail-derived catalog SHA-256 `6D7D1741B562B1BBEF89211EED12D5CC566AA0E3C6AEE82F5B5F4BF7C534F7A9`; graph corpus SHA-256 `2A768D136856C2F4410463E2EA724783F41193A99253BD2763398E9E66622787`; `hom_ind_01` detail SHA-256 `CBA3175FAF26B73F710E4DC25246486082C071282622DF3F4D5270DE9A93453B`; `mission-data.sqlite` SHA-256 `7DBA752D44391B932D1AD5805F28CAF95BAD0221C171B3D91BC5E80852FD8C25`; `stategraph_flow.py` SHA-256 `C9669D7AB2FDE30BCA61C60AB28823E7C16A76042ACA48728FF1F1D0DB95EF99`. The five flow-manager Lua chunks are content-hash checked against their `.luac` filenames: `10CA7BAC53A4AFAC48D6B17B5865CD99140FB7159B9EB591175B7C76F4004379`, `225F939452D0FDE9BD61900DA4025C621650E5402EB8036ACD3B72B0CEC32F2C`, `B566170181BAAE612139E5698A74163E7FC1523EFC9496F03EC43DA460E4F560`, `098F61F48613627A6BDCDA4231D6C62A56D0FD1EBD404E818B4607073C91B5D1`, `7ABC7F05C1A4C6B2AA98FA559149B7E3E7EC8690B88A6F53C2D83528F5FD841E`. Static retail-derived graph/source review only; no build, gameplay, capture, save test, commit or push. Candidate-image/base-XEX/TU3 identity caveat and sibling-reader provenance gap remain.
'@
$checkpoint = @'
Latest checkpoint (2026-11-08, Hall of Meat single-player/flow-manager boundary): `hom_ind_01`'s graph makes zero objectives, notifies challenge-running, and completes as Owned; its indexed graph has no recognized HUD-component/timer API. A separate `flow` catalog record recovers the HOM replay/highlight path and `ChallengeCompleteResult` callback, but no direct authored reference connects it to `hom_ind_01`, so the binding and visible result remain inferred/unknown. Details and content hashes appended to research/MISSION_SYSTEM_AUDIT.md. Pre-edit immutable snapshot: private/mission-audit-backups/20261108-232310-882. Preservation verifier, whitespace scan and post-edit snapshot pending. Static only; no build, runtime, capture, save test, commit or push. Full audit remains active.
'@
[IO.File]::AppendAllText($report, $entry, [Text.UTF8Encoding]::new($false))
$oldHandoff = [IO.File]::ReadAllText($handoff)
[IO.File]::WriteAllText($handoff, $checkpoint + [Environment]::NewLine + $oldHandoff, [Text.UTF8Encoding]::new($false))
Write-Output 'Appended Hall of Meat graph boundary and prepended HANDOFF checkpoint.'
