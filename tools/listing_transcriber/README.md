# Listing transcriber

`transcribe.py` turns a ReXGlue-decoded TU3 listing into C++ with one statement
per guest instruction, in native order, over `src/listing_machine.hpp`. It exists
for long straight-line VMX functions with many spills and branches, where a hand
rewrite would be error-prone. It is used for the joint row builder `82AE3BC8`, and
is meant to be reused for the drive row builder `82AE1AE8`.

```
python tools/listing_transcriber/transcribe.py tools/listing_transcriber/joint_build_82AE3BC8.json src/generated/joint_build_82AE3BC8.inc
```

The output is generated game code. It stays in the ignored `src/generated/`, and
CMake builds the joint builder only when the file exists. The config refers to the
private listing and image under `research/private/tu3`.

## Generator behaviour

- **Arithmetic:** all vector arithmetic goes through the injected backend
  (`JointBuildOps`).
- **Bit operations:** permutes, merges, selects and integer ops are exact bit
  operations. ReXGlue's lowering is the reference for every one, including guest
  lane order for `vpermwi128`/`vrlimi128` and fused operands as `op1*op2 + op3`.
- **Pointers:** guest pointers are resolved at generation time to (region, byte
  offset). Runtime integers (mode words, CR6, CTR) stay runtime, and branches
  become labelled `goto`s.
- **Constants:** these are read from `.rdata` in the image. Writable globals must
  be listed in the config with their provenance. `830BDE50` and `830BDE60` are
  CRT-initializer splats from the table at `82FA5A00`.
- **Calls:** register save/restore helpers are skipped (with any GPRs they
  clobber). Leaf callees can be inlined; each inlined `blr` jumps to a
  per-call return label, so multi-exit callees work. `host_calls` maps a
  callee to a reviewed C++ helper (`graph` = PointGraph `82481E10`).
- **FPU singles:** `fadds`, `fsubs`, `fmuls`, `fdivs`, `fmadds`, `fsel`, `fneg`,
  `fabs`, `fcmpu` and `lfsx` are supported. The `ble`/`bge` branches use
  PowerPC CR semantics, so unordered takes `ble`.
- **Caller saves:** stores of a caller's undefined GPR or VMX register to the
  stack, and their reloads, are recorded as saves, not data. An outer `blr`
  returns, and `mtlr` is ignored.
- **Host helpers:** `host_calls` kind `graph` maps PointGraph `82481E10`, and
  kind `part_basis` maps `82AE0A40` to `Machine::part_basis`. That routine
  selects its rows through runtime-chosen pointers, so it is hand-ported and
  reviewed instead. Both helpers need static pointers in r3/r4. The VMX
  registers v0..v63 count as clobbered after the call.
- **Non-null assumptions:** a `cmplwi cr6,rX,0` on a loaded pointer is refused
  unless its region is listed in `assume_nonnull`, with a reason. The listed
  compare is emitted as a non-null runtime result, marked `ASSUMED`. Both paths
  are still transcribed. This is used for `82BD4318`'s part, body and inertia
  pointers.
- **Dot4:** `vmsum4fp128` calls `Machine::dot4`. That needs an explicit
  `dot4_policy`; it is never defaulted.
- **Other:** `stb` stores a byte, and absolute `lfs`/`lvlx` constants come from
  `.rdata` or from configured CRT globals.

## Refusals

The generator stops rather than guess when it meets any of these:
- an unknown mnemonic;
- a read of an undefined register;
- an unaligned vector access;
- a pointer of unknown provenance;
- an access outside a configured region;
- dead code, or a branch target outside the listing.
