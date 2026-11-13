$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$audit = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'

$auditAppend = @'

## 2026-11-08 - Signup manager to authored challenge teleport data

**RECOVERED candidate TU3 teleport contract:** the named `cTeleportManager::TeleportLocalPlayerStartChallenge(unsigned __int64)` method (`0x82864D20-0x82864DF8`) resolves the challenge activity, reads `Attrib::Gen::challenge_global_data::WorldLocation()` and `Location()`, then calls its own `TeleportLocalToWorldLocation(world_location, location, true, true)` implementation at `0x82864628`. This is a concrete native path showing that start teleport uses the selected challenge's authored GlobalData location fields rather than an arbitrary UI-only coordinate. The mapped `cTeleportManager` vtable is at `0x82315370`; slot `+56` contains `0x82864D20`, confirming the call target by direct image bytes and the named function index.

**Signup-manager connection and boundary:** candidate `cChallengeSignUpManager` constructor stores the supplied `ITeleportManager` at `this+24`. Its unnamed update routine `0x82D531A0-0x82D53B38` dispatches on `SignUpState` at `this+8472`; the branch at `0x82D5379C-0x82D53840` calls that stored interface's vtable `+56` with a challenge-derived 64-bit key, then sets the state field to 1. The branch is reachable as raw numeric state 12 in the routine's switch table (the switch covers values 1 through 13); state 12 has no name in the recovered `eSignUpState` enum, whose named last member is `StartChallenge=10`. The previous acceptance finding proves `PlayerAcceptChallenge` sets state 10 and the update routine advances state 10 to 11 after an operation-completion loop, but this pass does **not** prove the subsequent state-11-to-12 transition or all gates on that route. Therefore the native challenge-data-to-teleport call is RECOVERED, while the full acceptance→teleport sequence remains **INFERRED / partially unresolved**.

**Host parity comparison:** the host catalog already carries retail-derived location/start data, but the selection/acceptance code still enters a generic ObjectiveRuntime probe and does not model this named native teleport-manager sequence. Exact transform resolution, loading/transition timing, spawn actor/camera setup and whether every mission family uses this same route remain open.

**Evidence / limits:** PPC ranges reproduced with image base `0x82000000`: signup manager update `0x82D531A0-0x82D532C0`, state-10 callback path `0x82D53698-0x82D537E0`, state-12 teleport call `0x82D537D0-0x82D538B0`, teleporter method `0x82864D20-0x82864DF8`; use `work/ppc-listing-build/Release/skate3_ppc_listing.exe research/private/tu3/tu3-mapped.bin`. Candidate `cTeleportManager` vtable bytes at `0x82315370+56` resolve to `0x82864D20`; function index names the called `WorldLocation`, `Location`, and `TeleportLocalToWorldLocation` methods. SHA-256: mapped candidate TU3 `F4AA113EB541BFBA03DBC108CF5AB43F58C965B20FA3B82F9C40938A0AD841C4`; function index `19F23A68CF9675EC05926A7CB5B9EC665D2185C9BC1D0B03F1B45DE792B77E10`; type index `5E4CD4820BC99C4B8F7A8813255E18A4994A7012DDCA29E15EE9E27C5EF70137`; enum validation `A5083FD008EDC47C93EF00FE71F08610B8BD7BC650BBFC4868BB1D029C0C4FA4`; resolved-name index `2658F4014A3BDD7F321E1E5E0C65B86B297228665D17364D5F6033C4AD65097F`. Static candidate-image analysis only; no fresh game/build test. Base-XEX/TU3 identity/signature caveat remains.
'@

$handoffAppend = @'

Latest checkpoint (2026-11-08, signup-to-teleport data bridge): candidate TU3 `cTeleportManager::TeleportLocalPlayerStartChallenge` reads the selected challenge's `GlobalData.WorldLocation` and `GlobalData.Location`, then calls `TeleportLocalToWorldLocation(..., true, true)`. The signup manager stores its teleport interface at `this+24`; an unnamed update branch calls its vtable slot +56 (confirmed by the mapped vtable to be `TeleportLocalPlayerStartChallenge`) with challenge-derived data. The branch is raw state 12; the known enum ends at `StartChallenge=10`, and the state-11-to-12 transition remains unproven, so do not claim the entire accept-to-spawn chain is closed. Detailed evidence/hashes appended to `research/MISSION_SYSTEM_AUDIT.md`. Pre-edit snapshot `20261108-160816-042`; static only, no game/build/commit/push.
'@

[IO.File]::AppendAllText($audit, $auditAppend, [Text.UTF8Encoding]::new($false))
[IO.File]::AppendAllText($handoff, $handoffAppend, [Text.UTF8Encoding]::new($false))
Write-Output "Appended teleport evidence to $audit"
Write-Output "Appended checkpoint to $handoff"
