# TU3 trace / replay mod (ReXGlue recomp)

A mod DLL for the ReXGlue recompilation of Skate 3 TU3 (`Skate3Recomp-Windows`, `skate3.exe` + `rexruntime.dll`) that
records what the real game code does each skater tick, in the same TSV columns as the port's `--pad-record`, and can
replay a pad script into the game. Purpose: ground truth for physics questions (first one: the Nate pop) without guessing
from listings. Host tooling only; it reads guest memory and swaps function pointers, it ships no game data.

## How it hooks

- The recomp's `XInput1_4.dll` is a proxy modloader: at startup it `LoadLibrary`s every DLL under `Mods\` (recursively)
  and forwards the XInput exports to System32.
- Guest memory: `rex::Runtime::instance()` and `Runtime::virtual_membase()` are exported by `rexruntime.dll`; host
  address = membase + guest address; guest data is big-endian.
- Function table: `Memory::InitializeFunctionTable` (rexruntime `0x18036C840`) puts it at guest image base + image size
  = `0x831B0000`, size code size x 2 + 0x20000; one 8-byte host pointer per 4-byte guest instruction from the code base
  `0x82380000`. Every recompiled indirect call (vtable / `bctrl`) loads `[base + 0x831B0000 + (target - 0x82380000) * 2]`
  and calls it (checked in `skate3.exe` at `0x14013217D..0x14013218F`). Swapping an entry therefore hooks every
  indirect call of that guest function; direct `bl` calls are not affected.
- Host functions are `void(PPCContext& ctx, uint8_t* base)`; `PPCContext.r3` is at offset 0 (the recompiled
  `82D33160 li r3,202; blr` is `mov qword ptr [rcx],0CAh; ret`). On start the mod calls that function through the table
  with a zeroed context and requires 202 at offset 0 (self test); nothing is hooked if it fails. Other slots, read from
  the code of 82D33168 / 82D33178 (host `0x143767960..`): r1 +0x10, r4 +0x20, r5 +0x28, r11 +0x58, r12 +0x60, LR +0x100.
  Do not call guest functions with non-zero junk in the context: a probe that filled every slot (r1 and LR included)
  crashed the game at startup (2026-10-30).
- Guest addresses >= `0xE0000000` live at host base + address + 0x1000 (skate3.exe's loads / stores:
  `cmp edx,0E0000000h; setae r9b; shl r9d,0Ch`).
- The per-tick recording runs inside `__try` (built with `/EHa`); after 3 faults it stops instead of crashing the game.
- Pad: the proxy's `XInputGetState` keeps the System32 function in a function-local static and ends in `jmp rax`
  (`+0x33 mov rax,[rip+disp32]`); the mod checks those bytes and swaps the slot. Recording logs the state returned for
  user 0; replay substitutes the scripted state.

## Files (in the mod folder, e.g. `Skate3Recomp-Windows\Mods\TU3Trace\`)

- `tu3_trace.dll` - built from this folder (`cmake -S tools/recomp_trace_mod -B build-recomp-mod -A x64`,
  `cmake --build build-recomp-mod --config Release`).
- `tu3_trace.ini` - tick hook(s), the deck body and physics state chains, extra watches, the replay script (a commented
  default is written on first run).
- `tu3_trace.log` - startup checks, installed hooks, and every 10 s the hook-call / pad-read counts.
- `recordings\tu3-<time>.trace.tsv` / `.script.txt` - one row per tick hook call: the port's columns (`tick buttons lt rt
  lx ly rx ry phys phase trick_active state tree action trick x y z vx vy vz speed pitch_deg roll_deg yaw_deg`; columns
  the mod cannot fill are `-`), then `this` (r3), `pad_reads`, `replay_tick` and the watches. The script holds `TICK pad
  ...` lines the port's `--script-input` reads.

## Keys (only while the game window has focus)

- F8: load the replay script and play it from the next tick (pad 0 is overridden until it ends).
- F7: marker comment in the script. F6: start a new recording pair.

## Chains

`this` (r3 of the tick hook) or a guest hex address, then `+HEX` (add) and `*` (read a u32 guest pointer), separated by
spaces. Example: `deck=this +1A4 * +18 * +4C *` (illustrative only).
