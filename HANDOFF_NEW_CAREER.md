# Handoff: Skate 3 new-career and profile setup (trimmed 2026-11-29)

Content is as of 2026-11-01 (Codex). Trimmed 2026-11-29: the dated checkpoints are one-line footnotes at the end; read them with
`git show 8c13399c:HANDOFF_NEW_CAREER.md | sed -n '<from>,<to>p'`. The traced facts live in `research/NEW_CAREER_PROFILE_SETUP.md`.
Later work is not tracked here: the startup sequence is the game's `startup_sequence` setting (off by default since 2026-11-27, HANDOFF
entry ONLINE FIXES), career work is in `research/CAREER_STORY.md` and the HANDOFF footnotes.

Updated: 2026-11-01
Owner: Codex
Status: active; the separate startup presentation viewer runs Welcome when no settings component exists, then follows the verified intro movie -> Coach Frank -> team name/logo -> first-member path. Hidden end-to-end coverage now traverses the Play Skate 3 selection, profile-name keyboard adapter, skippable Coach Frank intro and launches the existing Deck/Skater playtest, with zero Vulkan validation messages. The startup window closes on skip instead of holding the movie's last frame. The Play Skate 3 playtest uses `private/board-v4.s3deck` and `private/University.skate`; this is the C++ physics playtest, not full retail gameplay. Customize/Presets still await the skater editor owned by the user's friend. Difficulty/camera, profile name, team name and logo persist in host-only component sidecars. The user wants ordinary PC keyboard text entry (not the Xbox 360 keyboard). Integration into a retail game startup, full profile/career save and board-sales/progression persistence remain incomplete.

## User objective

Implement the retail Skate 3 first-time startup flow after the intro/press-start screen. The player should choose difficulty and camera height, enter a skater/profile name, choose a team name and original team logo, then play with that identity. Persist the name, board sales and career progress across restarts. Retail game assets, data and native behavior are the source of truth. Keep a durable handoff/checkpoint as work proceeds because the user expects usage may run out.

## Next steps

1. Confirm numeric FE-state-to-APT mappings (`0x18`, `0x0A`, `0x3F`, `0x43`) and connect the recovered welcome → team-name → logo → player-setup chain to memcard/profile creation and first gameplay. Trace `SetData` consumer semantics, settings defaults, and the remaining save boundaries.
2. Finish actual logo IDs/assets and the first-run order from intro/press-start through profile/storage, welcome, team name/logo, CAS and first gameplay.
3. Trace actual career save/progression and board-sales source of truth, including initialization and rewards. Keep host state separated from incompatible retail container format until verified.
4. Integrate the original authored flow into actual game startup after the intro. Add an explicit platform keyboard/text-entry adapter for PC; preserve native input validation and byte semantics where supported. Implement atomic, versioned host persistence only after full state boundaries are known; preserve unknown data and reject corrupt replacements.
5. Wire the actual profile/team/logo/settings to frontend callbacks and gameplay, then board sales/progression to real mission mutations. Add focused hidden tests, then run a fresh build and launch only if the user asks and their visible game is not disturbed.
6. Update this handoff after each substantive milestone. Do not mark full retail parity until restart/load, actual progression, settings and board sales have all been verified.

## Last known test status

- Welcome controller: fresh Release compile and `welcome_setup_authored_ui` CTest PASS 1/1; no game executable/startup integration verification.
- Previous Free Play + latest main: build PASS; focused CTest 6/6; hidden picker/pro board renders PASS; detailed logs in original HANDOFF.md.
- Latest setup edits are local only. No commit or upload.

FOOTNOTES: OLDER CHECKPOINTS, FULL TEXT IN GIT
Format: title (date) - commit and line range of HANDOFF_NEW_CAREER.md at that commit; doc. Example:
`git show 8c13399c:HANDOFF_NEW_CAREER.md | sed -n '59,72p'` prints the verified retail welcome and team flow.
- Current continuation checkpoint: logo input, name popup, Play Skate 3 launches the playtest, Coach Frank No branch, namefix build (2026-11-01) - 8c13399c L7-16
- Guardrails (old G:\ workspace, NPC task cleared, host-save labelling) (2026-11-01) - 8c13399c L22-31
- Project and current implementation: startup viewer, sidecars (2026-11-01) - 8c13399c L33-37
- Current continuation checkpoint: FE state 0x43, welcome setup controller and tests (2026-11-01) - 8c13399c L39-57; research/NEW_CAREER_PROFILE_SETUP.md
- Verified retail welcome and team flow (2026-11-01) - 8c13399c L59-72; research/NEW_CAREER_PROFILE_SETUP.md
- Native first-run continuation recovered (2026-11-01) - 8c13399c L74-82; research/NEW_CAREER_PROFILE_SETUP.md
- Verified profile-name behavior (2026-11-01) - 8c13399c L83-89
- New native save-format evidence and component codec (ProfileData v5, Settings v13) (2026-11-01) - 8c13399c L91-114; research/SAVE_FORMAT.md
- Current continuation checkpoint: Settings v13 codec, profile keyboard buffer (2026-10-31) - 8c13399c L116-120
- Repository state and prior verified Free Play integration (2026-10-31) - 8c13399c L121-123
- Private research and tools (2026-11-01) - 8c13399c L125-134; research/NEW_CAREER_PROFILE_SETUP.md
- Continued startup and text-entry checkpoint (2026-10-31) - 8c13399c L150-160
- Board-sales and career-save checkpoint (2026-10-31) - 8c13399c L162-166; research/PARTIAL_DEBUG_SYMBOLS.md
- Progression runtime boundary (2026-10-31) - 8c13399c L167-169
- Exact team-name keyboard handoff (2026-10-31) - 8c13399c L170-172
- Logo state token, logo mode correction, logo callback contract, FE state 0x3F trace, 0x8F route (2026-10-31) - 8c13399c L173-189
- Integration checkpoint log: welcome order, handoff snapshot, S3TI team sidecar, PC text fields, headless verification (2026-11-01..02) - 8c13399c L191-241; research/NEW_CAREER_PROFILE_SETUP.md
