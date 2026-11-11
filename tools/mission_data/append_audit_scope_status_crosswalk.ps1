$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$audit = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'

$auditAppend = @'

## 2026-11-08 - Audit scope status crosswalk (static evidence vs acceptance)

This crosswalk reconciles the current findings with `research/MISSION_AUDIT_SCOPE_MERGE.md`. Status describes evidence gathered, not implementation parity. **No domain below is parity-complete**: the ledger has no completed retail/native mission-run outcomes, and the current candidate base-XEX/TU3 identity/signature warning remains open.

| Required domain | Evidence currently in this report | Audit status / still needed |
|---|---|---|
| Mission inventory and playability | 493 catalog records, 347 provisional single-player family candidates, stategraph/family mappings, activation and progression-group indices. | **Partial / UNKNOWN per record.** Root/template/support rows and stand-alone activities still need resolution through actual career selectors, prerequisites and discovery. No defensible count of playable solo missions yet. |
| Signup, lifecycle and progression | Early-career chain, input acceptance and partial native teleport bridge; progression-action and challenge-filter cross-checks. | **Partial.** Full prerequisite/unlock graph, all admission/acceptance/retry/abandon/continue transitions, auto-signup and exactly-once career-state changes are not joined for each candidate. |
| Spawn, actors and presentation | 3,051 authored locator records, per-definition joins, six-slot spawn selection, FTL player/leader distinctions, some AI/NIS setup handlers. | **Static partial.** Actor-to-slot assignment, per-mission transforms, spectator/camera/audio behavior, runtime placement and repeat/alternate-start paths remain mostly unverified. |
| Objectives, events and scoring | University objective/volume exports; unsupported active predicate volumes and objective API gaps; shared objective event-to-HUD path; representative contest, SKATE and other family handlers. | **Partial / blocking implementation gaps.** Coverage is not exhaustive per record; event delivery/order, value/fraction updates, unsupported volumes, trick validation, score banking and fail/retry behavior lack a complete retail/native matrix. |
| HUD, objectives and timers | HUD component recipes across 14 handlers; objective APT geometry/state art; distance threshold contract; central-message timing investigation; per-family timers and several result contracts. | **Strong static samples, incomplete family/mission coverage.** Recipe membership is not visible presentation. Exact selector, attachment, row data, show/hide timeline, timebase, pause/FPS behavior and retail image comparison are still open across families. |
| Results, rewards and persistence | Generic success/failure APT contracts; native result-screen registry routes; Contest, OneUp, SKATE, tutorial and other result-handler traces; reward block decode and native reward transaction notes. | **Partial.** Mission/result-branch-to-screen and result-data joins are incomplete; reward selection, save timing, replay/repeat, continue/retry, reload and scratch-save outcomes are not verified end-to-end. |
| Death Race gates and race HUD | 129 distinct authored gate volumes; candidate gate flags/increments and separate split-time progress path; race timer/HUD setup. | **Static partial / runtime open.** Gate ordering, route-arrow transitions, what gate passage changes, finish/win/fail rules, result rows and cleanup still need a complete producer-consumer and controlled-run trace. |
| Indicators, splines and boundaries | Authored visual-indicator/spline inventories, follow-trail work, objective/contest indicator calls, bounds and trigger-volume exports. | **Partial.** Per-family creation/decay/clear semantics, retail geometry/timing, collision/bounds consumers and screenshot comparisons are incomplete. |
| DMO and contest environment | 980 mission DMO instances / 85 data records; round-specific prop groups; reset-operation records and candidate manager path. | **Static partial.** Three placed model IDs lack direct geometry joins; exact activation/visibility/collision/map restoration and per-event world diffs are not established. No bleacher/sign absence claim beyond the scanned DMO names. |
| ISO/default.xex + TU3 build provenance | Existing retail build-pipeline audit, installer manifest and source/exporter review. | **Open acceptance gate.** Several mission outputs depend on sibling Rust/VLT readers or extracted intermediate data; clean regeneration from only the user's ISO/default.xex plus TU3 has not been proven. |
| Mission-by-mission and regression verification | Fillable 493-row ledger/scope roster and scoped static exports. | **Not started as a complete run sweep.** Runtime result/evidence columns are blank; classify the actual playable solo set first, then record success, fail, retry, abandon, reload and cleanup on scratch careers for retail and native builds. |

**Practical reading:** this work is already useful for implementation triage: it identifies concrete absent host producers (family HUD/results, objective value updates, mission DMO lifecycle, progression/reward paths) and the retail data/handlers they must consume. It is not yet a reliable checklist of every playable mission's expected behavior. The next audit work should close selectors and event/result/reward dependencies across the playable roster, then populate the per-mission evidence ledger; runtime/build gates must remain marked unavailable until actually run.

**Basis and limits:** this is a synthesis of the dated evidence entries in this file and `research/MISSION_AUDIT_SCOPE_MERGE.md`, not new retail behavior evidence. Its status intentionally remains below acceptance when any relevant evidence is static-only or indirect. No build, retail/native gameplay, save/reload, HUD capture, source code change, commit or push was performed for this crosswalk.
'@

$handoffAppend = @'

Latest checkpoint (2026-11-08, audit scope crosswalk): appended a requirement-by-requirement status matrix to `research/MISSION_SYSTEM_AUDIT.md`, reconciling inventory/playability, lifecycle/progression, spawns/actors, objective/scoring, HUD/timers, results/rewards/persistence, Death Race, indicators/splines, DMO/map changes, retail build provenance and mission-run verification against `research/MISSION_AUDIT_SCOPE_MERGE.md`. It explicitly labels all domains incomplete for parity acceptance; the 493-row ledger is still static and runtime fields are blank. The crosswalk is a synthesis, not new retail behavior evidence. No build/gameplay/save test/commit/push. Prior report content preserved from pre-edit snapshot; see the post-edit snapshot in `private/mission-audit-backups`.
'@

[IO.File]::AppendAllText($audit, $auditAppend, [Text.UTF8Encoding]::new($false))
[IO.File]::AppendAllText($handoff, $handoffAppend, [Text.UTF8Encoding]::new($false))
Write-Output "Appended scope status crosswalk to $audit and $handoff"
