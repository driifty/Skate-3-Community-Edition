$ErrorActionPreference = 'Stop'
$repo = 'G:\Skate 3 recomp\skate3-cpp-playtest'
$audit = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'
$snapshot = Join-Path $repo 'private\mission-audit-backups\20261108-200105-470'

foreach ($path in @($audit, $handoff)) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing shared audit file: $path" }
}
if (-not (Test-Path -LiteralPath (Join-Path $snapshot 'snapshot.json') -PathType Leaf)) {
    throw "Required verified pre-edit snapshot missing: $snapshot"
}

$heading = '## 2026-11-08 - Mission pause HUD state'
$beforeAudit = [IO.File]::ReadAllText($audit)
if ($beforeAudit.Contains($heading)) { throw 'Mission pause HUD finding already exists; refusing duplicate append.' }

$section = @'

## 2026-11-08 - Mission pause HUD state

**Evidence status: RECOVERED current host composition and hide rules; retail mission-pause appearance is USER-REPORTED / NOT CAPTURED in this pass.** The user's observation that the pause HUD differs while a mission is active is now an explicit comparison item in the mission UI audit; do not infer the exact retail panels, rows or placement from the ordinary Career crossbar screenshots.

**RECOVERED host path:** `PauseMenuOptions` carries a crossbar mode string (default `Career`) and no mission ID, active objective group, challenge family or mission pause layout. `PauseMenuHost::build` constructs one `CrossbarMenuModel` and one `CrossbarScreen` from that option. In the reviewed update/render path, `hudcentral`, `hudobjective2`, `huddistance`, `hudtimer` and the generic end/fail movies are not rendered while `PauseFrontEnd::active()` is true. The host therefore suppresses the live mission HUD overlays while the regular pause frontend is open; no distinct mission-pause APT is instantiated by that path. This is a source finding, not a claim that retail keeps those exact overlays visible while paused.

**RECOVERED mission-state interaction, partial census:** authored stategraph handlers can explicitly call `Pause.DisablePauseMenuAndBackpack`; for example `challenges/skate/make_hud/stateenter` does so while building that mode's Countdown/Timer/Leaderboard/ABD/ThrowDownMessage HUD group. The audit has not yet resolved pause enable/disable timing for every family and state. A menu that is intentionally unavailable during setup/running is a separate question from the contents/layout shown in phases where pause is allowed.

**Required retail comparison:** for at least one ordinary objective mission and one multi-objective mission, capture the same frame immediately before pause and after pause opens. Record whether the mission objective/checklist, timer/distance, controls/help, mission title, retry/quit entries or other HUD layers persist or are replaced; also note whether pause input is blocked during intro, loading, active play and result states. The user's retail screenshot is still pending. Until then the visual difference is a user observation, while the exact host suppression behavior is recovered from C++ source.

**Evidence / method:** `viewer/examples/pause_menu_host.hpp` `PauseMenuOptions`, `PauseMenuHost::build` and update/render lines 423-440; `research/MISSION_SYSTEM_AUDIT.md` Skate `make_hud` census (challenge setup disables pause/backpack). Existing retail pause references cover the normal core_menu crossbar and challenge map, not an in-mission paused capture. No code/build/gameplay/capture/save test was performed in this pass.
'@
[IO.File]::AppendAllText($audit, $section, [Text.UTF8Encoding]::new($false))

$checkpoint = @'
Latest checkpoint (2026-11-08, mission-pause HUD audit): recorded the user's observation that mission pause looks different as a retail comparison requirement. The current viewer uses its regular `core_menu` crossbar (mode option defaults to Career) and hides hudcentral, objective, distance, timer and end/fail movies while paused; no separate mission-pause movie is instantiated in the reviewed host path. Some native mission handlers explicitly disable pause/backpack during setup/running, but the all-family timing and retail paused layout remain open. Details in `research/MISSION_SYSTEM_AUDIT.md`. Source-only; no build/gameplay/capture/save test. Retail screenshot requested and pending. Pre-edit verified snapshot: `private/mission-audit-backups/20261108-200105-470`.
'@
$beforeHandoff = [IO.File]::ReadAllText($handoff)
if ($beforeHandoff.StartsWith('Latest checkpoint (2026-11-08, mission-pause HUD audit)')) {
    throw 'Mission pause checkpoint already leads HANDOFF; refusing duplicate prepend.'
}
[IO.File]::WriteAllText($handoff, $checkpoint + "`r`n" + $beforeHandoff, [Text.UTF8Encoding]::new($false))
Write-Output 'Appended mission pause HUD findings and prepended one handoff checkpoint.'
