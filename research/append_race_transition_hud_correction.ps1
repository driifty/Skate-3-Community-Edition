$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$pre = Join-Path $repo 'private\mission-audit-backups\20261109-010951-895'
$auditPath = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoffPath = Join-Path $repo 'HANDOFF.md'
$marker = '## 2026-11-09 - Correction: race_ind_01 central-message field evidence'
if ([IO.File]::ReadAllText($auditPath).Contains($marker)) { throw 'Correction already appended; refusing duplicate.' }
$auditCorrection = @(
'',
$marker,
'',
'**Correction to the preceding race-transition entry:** the indexed evidence supports one call shaped as `HUD2.ShowCentralMessage(r0.CentralMessageHALIDChallengeComplete)`. It does not, by itself, recover the runtime value of that field or prove the literal HAL ID `ID_CHALLENGE_CENTRAL_MESSAGE_CHALLENGE_COMPLETE`. Treat the exact localized message string as UNKNOWN until the field producer/value is joined. The timer-index row, timer durations, two handler names, no-component result and Owned completion-signature census are unchanged.',
'',
'**Evidence / limit:** `research/MISSION_HUD_TIMER_HANDLER_INDEX.csv` SHA-256 `C43594D31CB6535D12F0739F7EE6FDB232C26F2BCB469E281AB0E0B0018C2D32`; static call-string extraction only.'
) -join "`r`n"
[IO.File]::AppendAllText($auditPath, $auditCorrection, [Text.UTF8Encoding]::new($false))
$checkpoint = @(
'',
'Correction checkpoint (2026-11-09, race_ind_01 HUD text): narrowed the prior central-message claim to the recovered API call and source field; the resolved HAL ID remains UNKNOWN. Evidence correction appended to research/MISSION_SYSTEM_AUDIT.md. Pre-correction snapshot: private/mission-audit-backups/20261109-010951-895. Preservation verification pending; static only, no build/gameplay/capture/save test or commit/push.'
) -join "`r`n"
[IO.File]::AppendAllText($handoffPath, $checkpoint, [Text.UTF8Encoding]::new($false))
