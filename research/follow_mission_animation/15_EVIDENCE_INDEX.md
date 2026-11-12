# 15 — Evidence index

Priority order used: (1) retail XEX / IDA-database names and the mapped TU3 image, (2) extracted animation/skeleton/gameplay/mission data, (3) verified runtime logs, (4) C++ source and earlier audits. Every finding below is keyed to
where it is documented. "Reproduce" gives the exact command or tool.

## 1. Retail findings (F-R)

| ID | Statement | Conf. | Subsystem | Addresses / data | Reproduce | Doc |
|---|---|---|---|---|---|---|
| F-R01 | AI skaters are Actors; AI intents replace `ActionGraphInputListener::Fill` via `AIController` move vtable+28 (= `824701F8`) | VERIFIED | controller | `82594310`, `822FBA1C+28`, `825999F0` | `retail_lookup.py list 82594310 82594488`; `word 822FBA1C 12` | 03 |
| F-R02 | `PathController::Update` call order | VERIFIED (order) | controller | `8246FA30..82470718` | `retail_lookup.py calls 8246FA30 82470718` | 03 |
| F-R03 | Turn intent = clamp(`|err|`/18°) ×3 intents; K = π/180, attr `FED24A60BD8606F7`=18.0 | VERIFIED | steering | `82471070`, `8206D190`, `collections.jsonl` | `lst_turn_on_ground.txt` | 03 |
| F-R04 | `BlendToPath` → `AIPhysicsInput` → `Actor+1840`, flag `+1904|=0x08000000`; physics copies it | VERIFIED / HIGH (semantics) | controller/physics | `8246DB50`, `8246DE38`, `82592810`, `82DB4048`(`82DB4564/4588`) | listings | 03 |
| F-R05 | One physics class (`PhysicalPlayerHiLOD`, 5-phase update) → NPC shares physics/skeleton/IK path | HIGH | physics | `82328688`, `82DB4048..82DB6EC0` | `retail_lookup.py names "PhysicalPlayer"` | 03/07 |
| F-R06 | Speed control: measured ≥ adjusted → brake intents else push intents | VERIFIED | controller | `8246BAA8`, `8246B4C8`, `8246B810` | `lst_gen_speed.txt` | 03 |
| F-R07 | `AdjustDesiredSpeed` = desired + k1·desired·X + k2·desired·s; k1=0.3 (`156A65932386B08A`), k2=0.125 (`DCD5DE4BE3FC0942`); X unknown | VERIFIED (X UNKNOWN) | rubber band | `82470830` | `lst_adjust_desired_speed.txt` + `collections.jsonl` | 03 |
| F-R08 | Follow rubber band scalar `s` (min 5 m, max 15 m, behind → negative, follower wipeout → −1), challenge type 23, flag `+939` | VERIFIED | rubber band | `8246F300`, `8246F5B0`, `8284AD40` | `lst_rubber_*.txt` | 03 |
| F-R09 | Challenge type 23 = follow, 19/20 = race | VERIFIED | controller | `824681D8` | `CHALLENGE_TYPES_AND_PROGRESSION.md` | 03 |
| F-R10 | Lua `AI.*` → C++ mapping (spawn/start/reposition/pin/…) | VERIFIED | mission API | `8284A248..8284B8..` | `lst_module_ai_lua.txt` | 03/09 |
| F-R11 | Script census (2,895 chunks): `SwitchOffFollowMeRubberBanding` 0; gestures 0; `StartPath` 9; `PinAI` 55; countdown chunk `3eab71e2…` | VERIFIED | mission scripts | `private/mission-data/logic/bytecode` | `grep -l` per name | 03/09 |
| F-R12 | Four distinct "follow" notions; `FOLLOW_ANIMATION_DATA` is a `ForcePhysics` mode | VERIFIED | naming | `820DD4DC`, `8231D9D8`, `82BB2790`, `8284B108` | `retail_lookup.py str / xref` | 03 |
| F-R13 | Locomotion vocabulary in the stock graphs (`BTREE_RIDING`, push, brake, kickturn…) | VERIFIED (names) | graph | stategraph strings | python regex over `private/stock/data/state/*.stategraph` | 03/04 |
| F-R14 | Line statistics for six FTL files | VERIFIED | data | `miscload.big` rx2 | `challenge_line_stats.py`, `interp_error.py` | 03 |
| F-R15 | Recorded board/skater orientation relation varies per file/segment | VERIFIED (data) / INFERRED (meaning) | data | same | `orientation_vs_travel.py` | 03 |

## 2. Current C++ findings (F-C)

| ID | Statement | Conf. | Location | Doc |
|---|---|---|---|---|
| F-C01 | Position/orientation come from `sample_path` and overwrite the clip's root motion every update | VERIFIED | `living_world_system.hpp:1511-1532`, `living_world.hpp:314-327,431` | 02 |
| F-C02 | Clip choice = 12-state `Move` machine with literal clip names | VERIFIED | `:653`, `:1212-1397` | 02/04 |
| F-C03 | Riding = looped `R_IDLE_RIDE_N_0_CYC`, random start time | VERIFIED | `:1198-1201` | 02/04 |
| F-C04 | Push rule constants 0.97 / 40° / 30 frames / 6 m/s (HOST HSP vs LSP) | VERIFIED | `:126-136`, `:1364-1380` | 02 |
| F-C05 | Blend: snapshot smoothstep 0.15 s; hard cuts at CYC2/_A/trick cycle; join ease 0.5 s | VERIFIED | `living_world.hpp:303-335`, `:1330,1345,1377-1386,1523` | 05 |
| F-C06 | Clip rate 1× (air half 0.5..3×) | VERIFIED | `:1340` | 05 |
| F-C07 | Rubber band applied as path-time rate `1+0.125 s` (same `s` as retail) | VERIFIED | `:1481-1493` | 02/03 |
| F-C08 | Leader rooted in recorded skater frame; board = recorded board quaternion × rest | VERIFIED | `:1304-1314, 1519-1537` | 02/07 |
| F-C09 | No NPC IK/ground conformity | VERIFIED | grep | 07 |
| F-C10 | `dt = Δticks × timestep`; pose only if `dt>0` | VERIFIED | `main.cpp:7239-7257` | 06 |
| F-C11 | Trick/grab/grind/slide/revert leaf bridges (INFERRED mapping) | VERIFIED | `:1212-1296` | 04/08 |
| F-C12 | No obstacle avoidance, bail, gestures, off-board locomotion, branch parsing for the leader | VERIFIED | grep / source | 10 |
| F-C13 | Ambient AI models and packed district lines not present in this checkout | VERIFIED | `private/livingworld/` listing | 01 |
| F-C14 | Run log: rate 1 → 0.875 with 15 m lag; exact pops 0→6 over 71 s | VERIFIED (log) | `work/ftl-final-route-verify-20261103/run.log` | 02 |
| F-C15 | Source comment cites non-TU3 addresses for rubber band | VERIFIED | `:237-238` | 02/10 |

## 3. Hypotheses tested (not findings)
H-INTERP refuted for position (`interp_error.py`); H-FPS refuted for position; H-DECODE not independently re-tested; others in `11`.

## 4. Retail evidence classes and limits
* Disassembly: scalar flow, call targets, offsets, constants. VMX128 instructions appear in length/normalise code (`vmsum3fp128`, `vrsqrtefp128`): treated as vector length/dot/normalise only; no VMX128 numeric claim is made.
* Names from the user's database are not retail symbols; two imported-name uncertainties noted in `PARTIAL_DEBUG_SYMBOLS.md` (identity of XEX/TU3) still apply.
* No retail runtime capture of NPC locomotion was available; no retail "observation" is stated anywhere in this audit.
* Third-party sibling trees (Skate 2 Rust rewrite, Skate 1 partial source) were **not** used as evidence for Skate 3 behaviour here (only the repo's already-cited reference stand-ins appear through earlier docs).
