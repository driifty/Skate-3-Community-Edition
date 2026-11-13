# Public school exit conditional auto-signup

**Evidence label: RECOVERED (static, current retail-derived mission export).** This finding corrects a false negative in the 13-row output of `tools/mission_data/autosignup_chain.py`.

## Authored handler and branch targets

`private/mission-data/progression.json` maps bytecode hash `032f8d8b2c37fce720aa7c250e2b1d34cecc946938d18fc5415ebc5ce46a832d` to progression handler `data/db/progressionbanks/main::B0764F22F87D1B47/C17557B8E0698825`, named `progression_stategraph/public_school_stategraph/prompt_school_exit/hudyes`.

The bytecode's constants and branch sequence select one of these mission names from completion flags:

| Completion flag checked | Target challenge | Retail title in `missions.json` |
|---|---|---|
| `CompletedFirstThrasher` | `photo_univ_05` | First Thrasher Photo |
| `CompletedMeatTrain` | `hom_univ_04_sp` | Meat in Training |
| `CompletedClockHoM` | `hom_univ_02_sp` | Clock-Knocker |
| `CompletedChanOTL` | `otl_univ_01` | Chan Center |

Bytecode PCs 37–40 load global `SignUp`, look up the `SetAutoSignUp` method, fetch the branch-selected target from a register, and call the method. The handler later calls `ChangeState("complete")`.

## Parser gap and reproduction

The current generated table row for this handler says `Auto sign-up: -`. The scanner only collects preceding literal `LOADK` strings for a global call named `SignUp`; this handler uses a method lookup and passes the dynamically selected register. Its blank row is therefore a scanner limitation, not evidence that the authored handler lacks auto-signup.

From the repository root, run `python tools/mission_data/autosignup_chain.py` to reproduce the 13-row table. Inspect `private/mission-data/logic/bytecode/032f8d8b2c37fce720aa7c250e2b1d34cecc946938d18fc5415ebc5ce46a832d.txt` around PCs 0–50 and join it through the named progression record above. Resolve titles through `private/mission-data/missions.json`.

SHA-256 inputs:

- Bytecode: `7FB4022B9872E113BF493EFA414220F3ECCCAE442B9D44740FEE917BD03BE357`
- `progression.json`: `DAA5D429406A5E587D51AC08B5E2B28966E0BCCF34F97A73EBBFDDFF91FBF056`
- `missions.json`: `6D7D1741B562B1BBEF89211EED12D5CC566AA0E3C6AEE82F5B5F4BF7C534F7A9`
- `autosignup_chain.py`: `3D7A052BA98E0C85603F967CAC9585BF8E6F69533C6E4BD24B627C2591BF4C85`

## Limits

This is static decoded-bytecode evidence. It does not establish which flag is set in a particular save, whether the prompt handler runs during a particular playthrough, or whether the viewer opens the intended poster after signup. The evidence uses the current private retail-derived export; the candidate base-XEX/TU3 identity/signature caveat and clean ISO/default.xex + TU3 regeneration requirement remain open. No scanner, runtime, build, or save behavior was changed or tested in this pass.