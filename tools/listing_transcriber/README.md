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
- **Calls:** register save/restore helpers are skipped, and the RQD helper
  `82AE0DB0` is inlined.

## Refusals

The generator stops rather than guess when it meets any of these:
- an unknown mnemonic;
- a read of an undefined register;
- an unaligned vector access;
- a pointer of unknown provenance;
- an access outside a configured region;
- dead code, or a branch target outside the listing.
