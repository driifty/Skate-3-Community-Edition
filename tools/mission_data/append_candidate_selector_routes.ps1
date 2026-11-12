$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$audit = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'

$auditAppend = @'

## 2026-11-08 - Candidate roster selector joins: OTS, SKATE and FreeSkate

This refines the prior candidate-family roster: absence of a literal `ActivateChallenge` call is not the same as absence from a menu selector, and a type-family candidate is not proof of single-player career availability.

**RECOVERED Own the Spot menu path:** the retail `ots` filter returns true for challenge records whose `GlobalData.ChallengeType` is `OwnTheSpot`; it does not itself call `ChallengeStatus` or activate the challenge. The retained map-listing tree references that filter from the `progression_active_ots`, `progression_completed_ots`, and `progression_all_ots` listing records (and separately `online_coop_ots`). Thus the 17 OTS roster candidates have a concrete category/listing path independent of a per-record literal activation call; the already known 16/17 group membership is an additional, distinct static relationship. The listing/filter join does not reveal the challenge-status state transition that puts each challenge in Active versus Completed, nor prove every row is unlocked or launchable.

**RECOVERED S.K.A.T.E. selector join, career scope unresolved:** the retail `skate` filter accepts challenge entries with `ChallengeType.SKATE` and passes registered map commands for parent filtering. In the complete retained map-listing index, its direct filter reference is `online_competitive_skate`; that listing's initial-tab handler chooses the Online Competitive tab only when `MapMode.GetOnlineMode()` is Client or Host. The ten type-4 roster records therefore have an explicit online-competitive map route, while this export has no direct `progression_*_skate` listing join. This is evidence for an online selector path, not proof that the records cannot be reached by another single-player selector or direct challenge route; keep their single-player playability UNKNOWN.

**RECOVERED FreeSkate activity selector join, career scope unresolved:** the retail `freeskate` filter tests challenge records for `GlobalData.AvailableOnline == true` and includes only unlocked Black Box Park entries in that location; its direct map-listing join in the retained index is `online_freeskate`. That listing uses an online-mode initial-tab handler. The 131 type-42 FreeSkate activity candidates (Accumulation 18, Gap Tag 68, Simultaneous Trick 17, Survival 12, Trick List 16) use the corresponding activity subfamilies and `freeskate_ol_*` graphs in the prior census. This establishes an online FreeSkate selector for qualifying records; it does not prove these definitions have no local FreeSkate or dynamic event entry path, so do not silently drop them from the broad audit. The exact raw hash-to-`AvailableOnline` field binding and each record's evaluated value were not independently recovered in this pass.

**Current host comparison:** the roster and installer remain unchanged. The previous host audit already found the generic progression listing and selector model is incomplete. Static filter/listing membership narrows the next work: trace active/completed status transitions for OTS, confirm whether SKATE is reachable outside the online-competitive listing, and determine whether type-42 activities can be admitted in local profile/no-profile FreeSkate. Until those are resolved, the 347-row set remains a review roster, not a count of playable single-player career missions.

**Evidence / limits:** retail-derived `map-listings.json` SHA-256 `3B21F562A55893C4BA19B52A977AD2AFADF08237E99B8C79C7DDC91E50AD650F`; `map-filters.json` SHA-256 `C51444F0CE708C97AA18E14EAE51186E7C24A754D2AF4DD58757AE2EBB94E44A`; `missions.json` SHA-256 `6D7D1741B562B1BBEF89211EED12D5CC566AA0E3C6AEE82F5B5F4BF7C534F7A9`; availability/scope and the `research_challenges.py` source hashes are in the adjacent candidate-roster entry. Filter bodies are recovered retail Lua source; listing names are typed retail `map_listing -> map_filter` references. Static export inspection only; no predicate execution, map UI run, career save, build or mission gameplay. Base-XEX/TU3 identity/signature warning and ISO-only exporter gap remain.
'@

$handoffAppend = @'

Latest checkpoint (2026-11-08, candidate selector routes): joined retail map filters to listing records. OTS type filter has Active/Completed/All progression listings (plus online co-op), so its lack of per-record Activate calls is not evidence of unavailability. S.K.A.T.E. joins to the online-competitive listing; FreeSkate activity filter checks `AvailableOnline` and joins to online FreeSkate. These prove selector paths but not single-player career eligibility or that no alternate path exists. Added scoped findings and source hashes to `research/MISSION_SYSTEM_AUDIT.md`; static only, no build/gameplay/save test/commit/push.
'@

[IO.File]::AppendAllText($audit, $auditAppend, [Text.UTF8Encoding]::new($false))
[IO.File]::AppendAllText($handoff, $handoffAppend, [Text.UTF8Encoding]::new($false))
Write-Output 'Appended candidate selector-route evidence.'
