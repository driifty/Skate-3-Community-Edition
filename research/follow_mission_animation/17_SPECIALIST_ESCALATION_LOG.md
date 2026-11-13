# 17 — Specialist / model escalation log

Policy recap (task): Sonnet is the coordinator and workhorse; Opus only for narrow evidence-rich hard problems (difficult state reconstruction, ambiguous PPC/XEX flow or virtual dispatch, contradictory evidence, high-impact architecture
review, final review of high-impact conclusions) with a defined question, known facts, references, hypotheses and prior attempts; Haiku only for mechanical indexing; scripts preferred for repetitive work; no fabricated usage claims.

## What was actually used in this audit (factual)

| Role | Used? | Detail |
|---|---|---|
| Coordinator / workhorse | **Yes — Sonnet 5.5** (`claude-sonnet-5-5`, this session) | all reading, tracing, disassembly review, data analysis and writing |
| Subagents (Agent tool) | **No** | none were spawned. The work was a single serial trace whose context (listings, constants, source excerpts) would have been re-derived by a cold subagent; per the policy "avoid duplicate investigations" no delegation was justified |
| Opus | **No** | never run; see decision table below |
| Haiku | **No** | no mechanical-indexing task large enough to delegate; scripts were used instead |
| Scripts used in place of delegation | Yes | `retail_lookup.py` (names/calls/xref/list), `dump_retail_ai_listings.ps1`, `challenge_line_stats.py`, `interp_error.py`, `orientation_vs_travel.py` (all in `research/follow_mission_animation/tools/`) |
| Token statistics | **Not reported** | the session does not expose reliable per-model token counts; none are stated |
| Model selection limitation | none encountered: the Agent tool accepts a `model` override, but no override was needed | — |

## Escalation decisions

| # | Candidate question | Meets Opus criteria? | Decision | Reason / evidence |
|---|---|---|---|---|
| E-01 | Is the retail NPC pose driven by intents/graphs rather than a recorded pose? | contradiction/ambiguity? no | not escalated | resolved directly from code: `GenerateActionGraphIntents` branch (`82594310`), `BlendToPath` → `AIPhysicsInput` (`8246DB50`), `Update1_ProcessInput` copy (`82DB4564/4588`) — consistent with earlier `LIVING_WORLD.md` R7 |
| E-02 | Follow rubber-band semantics and formula | ambiguous PPC? no | not escalated | scalar flow + decoded hashes; formula matches CE's block and the guide's db values |
| E-03 | Value and producer of `X` in `AdjustDesiredSpeed` (U-03) | possibly: hard indirect object tracing | **deferred**, not escalated | would need tracing of the object at `PathController+4` through resets and the AI profile; not required for the spec (default 0 flagged PROVISIONAL); recorded as U-03 with the exact method. If R0 cannot find the writer in one focused pass, escalate with: question = "what stores to `(PathController+4)->+52` and with what values for challenge leaders", known = `82470830` reads it, `82468AC8/82468C10` set `+4`, `ai_skater_profiles` (193) exist, hypotheses = per-skater skill factor / zero |
| E-04 | Meaning of line flag `0x01` and skater-frame convention (U-07) | contradictory evidence (F-R15) | **deferred**, candidate for Opus | contradictory data across files is real (board↔skater 0° vs 178°). Needs `Node::GetMatrix 82453AD0/C58`, `GetEffectiveBoardOrientationAsMatrix 82453A58` and the recorder reconstruction. Defined brief for escalation: *question* — what do flag bit 0 and the two compressed quaternions mean per recorded line; *known* — F-R15 table, matrix functions named, `FTL_LEADER.md` claims of negated X/Z on bit 0; *references* — `lst_pathctl_all.txt`, `aipath_data.py`; *hypotheses* — (a) bit 0 = board reversed vs travel; skater frame = natural stance, (b) per-recording convention differences; *prior attempts* — statistics only (no code read) |
| E-05 | Final review of the high-impact conclusion (RC-1 → R1+R2 plan) | yes (high-impact architecture) | **not performed** | recommended before R2 implementation starts; not run in this session. Brief: review `03`, `11`, `13` against `animation/host` interfaces; check that an intents+observations-driven second `SkaterAnimation` can reproduce retail behaviour without a physical body |
| E-06 | Stategraph transition extraction (U-01) | no (mechanical) | not escalated | scripted extraction with existing decoder; Sonnet/Haiku + script |

## Limitations to carry forward
No Opus review has been applied to any conclusion in this audit. High-impact conclusions are marked VERIFIED only where a directly read code path or data table supports them; the decision to build R2 rests on E-01 evidence and should still go through E-05.
