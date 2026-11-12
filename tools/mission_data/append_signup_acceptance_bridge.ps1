$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$audit = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoff = Join-Path $repo 'HANDOFF.md'

$auditAppend = @'

## 2026-11-08 - Retail challenge acceptance input to signup manager

**RECOVERED candidate TU3 acceptance bridge:** the selected-function index records an incoming code reference at `0x825ED908` to `Sk8::Challenge::cChallengeSignUpManager::PlayerAcceptChallenge` (`0x82D52C98-0x82D52D68`). The containing FE input handler is `0x825ED410-0x825EDB4C`; its input-value-2 path reaches the call at `0x825ED908` after checking input state. `PlayerAcceptChallenge` writes value 10 into the manager's signup-state field at `this+8472`, runs registered signup subcontroller callbacks first, and resets associated signup fields. Candidate type metadata orders `eSignUpState` with `eSignUpState_StartChallenge` at value 10. This is strong static evidence that an accepted input advances the retail signup manager into its StartChallenge phase.

**Special branch / inference limit:** the FE handler has a separate path when the current challenge type is numeric 42 and the manager's state is numeric 7; it calls a different virtual method rather than `PlayerAcceptChallenge`. The candidate enum names state 7 `eSignUpState_RunLowPriorityAcceptOperations`, but the semantic identity of challenge type 42 and the alternate callback's effect are not established here. The APT `challenge_signup` ActionScript separately calls `SignUpPoster.CanSignUpToChallenge()` before adding `ID_COMMON_ACCEPT` on A and `ID_COMMON_DECLINE` on B. Joining the native input-value-2 path to that A action is **INFERRED** from the poster's authored button contract and the native call edge, not directly observed in a running retail game.

**Host comparison:** the current C++ viewer opens a confirmation through `MissionHost::map_signup` / `EntryController::open`. On accept, `MissionHost::input` creates `ObjectiveRuntime` and advances the local entry controller to active, while logging “objective probe; native mission admission pending”. That does not reproduce the recovered retail signup manager's StartChallenge state/subcontroller sequence. Whether retail StartChallenge immediately loads mission gameplay, starts a teleport/intro, or first waits on an additional state transition remains **UNKNOWN**; this trace ends at the state write and does not prove spawn, HUD activation, or objective start.

**Evidence / limits:** the FE call edge is recorded in `sk83_tu3-selected-functions.json`; the named manager function and enum are in the candidate TU3 function/type indexes. PPC ranges reproduced with image base `0x82000000`: FE input handler `0x825ED410-0x825ED4A0` and `0x825ED8A0-0x825ED938`; manager accept `0x82D52C98-0x82D52D68`, using `work/ppc-listing-build/Release/skate3_ppc_listing.exe research/private/tu3/tu3-mapped.bin`. Signup APT text and host source were read statically. SHA-256: mapped candidate TU3 `F4AA113EB541BFBA03DBC108CF5AB43F58C965B20FA3B82F9C40938A0AD841C4`; full function index `19F23A68CF9675EC05926A7CB5B9EC665D2185C9BC1D0B03F1B45DE792B77E10`; selected-function index `B96A03DF5709AB72A5253367D53D008EA4BF94F743FB4B796932D0287977E16D`; type index `5E4CD4820BC99C4B8F7A8813255E18A4994A7012DDCA29E15EE9E27C5EF70137`; signup APT text `AED8846EA97292B983DA716D6AFE8AED37DD95156434AB800B2655E1D7438CD4`; `mission_host.hpp` `2276EE8165DAB4BC5C68277DB3068387CC4F214CBC3BE62191929F76C303E241`; `missions/src/entry.cpp` `7A1CE7DAC288BC55469531C2CE19D5CF6E08383C3AD142FCCF9B67E75F30A136`. Static candidate-image analysis only; no fresh runtime/build test. Base-XEX/TU3 identity/signature caveat remains.
'@

$handoffAppend = @'

Latest checkpoint (2026-11-08, retail signup acceptance bridge): candidate TU3 FE input handler `0x825ED410-0x825EDB4C` has a code reference at `0x825ED908` to `cChallengeSignUpManager::PlayerAcceptChallenge` (`0x82D52C98`), which advances the manager to enum value 10, `StartChallenge`; one special type-42/state-7 branch calls another virtual method. APT accept-button mapping to that input is inferred. Host accept instead enters ObjectiveRuntime and explicitly logs native admission pending. Exact StartChallenge consumer and proof of gameplay spawn/HUD start remain open. Detailed evidence, SHA-256 hashes, and caveats appended to `research/MISSION_SYSTEM_AUDIT.md`. Audit was 378,529 bytes before this pass (snapshot `20261108-155641-764`, SHA-256 `7A60D1CD8DF86A678134DC7FA7E9E43FB0F6E50F6DD99D6EB8BEAC9B471DA74B`); the older 335,965-byte preservation checkpoint above describes an earlier state. Static only; no build/gameplay/commit/push.
'@

[IO.File]::AppendAllText($audit, $auditAppend, [Text.UTF8Encoding]::new($false))
[IO.File]::AppendAllText($handoff, $handoffAppend, [Text.UTF8Encoding]::new($false))
Write-Output "Appended signup acceptance evidence to $audit"
Write-Output "Appended current checkpoint to $handoff"
