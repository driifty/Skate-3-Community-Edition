# Native-body comparison probes

These are isolated translations from the supplied, post-loader TU3 candidate
image. They are **not a complete DynamicUpdate implementation**. The unresolved
base/patch signature warning still applies. The runtime has no dependency on
IDA, ReXGlue, Skate 1 code, or Rust.

## Recovered scopes

- Prefix: TU3 candidate `82AE6598..82AE6660`, with observation at `82AE6664`.
  Reads the simulation timestep at `A0`; computes two successive FMAs for each
  linear/angular displacement lane, adds reaction displacement, and updates
  position XYZ only. Position W stays untouched. Exposes native v8, v7 and v13
  at the observation point. This is not a velocity/position Euler substitute.
- Sleep tail: `82AE6958..82AE69A4`, observation at `82AE69A8`.
  Accepts the *cap-selected squared speeds* already in f12 (angular) and f13
  (linear), computes the energy and updates energy/cooldown fields only.
  Do not recompute these inputs from rounded velocity vectors. Unsigned
  cooldown increment wraps; comparisons preserve PPC unordered branch behavior.
- Orientation, tensor/basis construction, speed capping, clearing reaction
  buffers, and the final force reset are not implemented by these probes.

`Binary32Ops` is explicitly injected. The only current backend is
`host_ieee_candidate`: single-precision add/multiply and `std::fma`. It is NOT
Xenon instruction emulation. VSCR/FPSCR modes, NaN payloads, denormals, estimates,
and hardware captures still need validation. A passing synthetic test only
checks the recovered structure and stated host arithmetic contract.

## Decoder cross-check

IDA 9.5 with `PPC_ISA_SUPPORT=0x0103` still displays some extended source
registers incorrectly. For example, at `82AE65FC` it displays source v91,
where the existing ReXGlue binutils-derived VMX128 decoder displays v59, matching
the preceding load. `82AE6600` has the same source-register discrepancy.
IDA also uses a different display ordering for VMADDFP operands. ReXGlue's
decoder prints the conventional multiply/multiply/addend order.

Both decoders were run over the same bounded image bytes. ReXGlue's existing
decoder was built separately for research; its GPL binutils sources/library are
not copied into or linked with this project's core or lab executable. Private
disassembly and decoder provenance live in `research/private/tu3`.

Decoder source: `github.com/mchughalex/rexglue-skate3`, commit
`7eb0faf7787f5e01333c228b8e3f03c32f7295ea`.
`thirdparty/disasm/ppc-dis.c` SHA-256:
`352a4f17cdfe95fe284653c4ba343308557d4fb16b96bed3b136d6df54c16b58`.
The source tree is an external research dependency, not vendored runtime code.

## Capture file v1

One `.s3physics` file is exactly **744 bytes**. It contains one isolated probe,
not a full frame. No float-text conversion, epsilon tolerance, pointer fixing,
NaN sanitization, or normalization is performed by the reader/comparator.

Header (56 bytes):

| Offset | Encoding | Meaning |
| --- | --- | --- |
| 0 | 8 bytes | ASCII `SK3PHY01` |
| 8 | u32 little-endian | Version 1 |
| 12 | u32 little-endian | Kernel: 1 prefix, 2 sleep tail |
| 16 | u32 little-endian | Origin: 0 synthetic, 1 external/unverified |
| 20 | u32 little-endian | Reserved, must be zero |
| 24 | 32 raw bytes | SHA-256 of mapped source image; required for external |

All following words are **big-endian raw 32-bit guest words**, in order:

1. Body prefix, 44 words / 176 bytes. Preserve metadata/pointers; do not relocate.
2. Body reaction buffer (pointer stored at body `1C`), 16 words / 64 bytes.
3. Simulation prefix (pointer at body `4C`), 44 words / 176 bytes.
4. Inertia record (pointer at body `5C`), 10 words / 40 bytes.
5. Angular cap-selected squared speed, then linear cap-selected squared speed.
6. Expected output body, 44 words.
7. Expected v8 linear displacement, v7 angular displacement, then v13 rotation
   displacement, four words each. For the sleep-tail probe these must be zero.

For prefix captures, record inputs before `82AE6598` and expected outputs at
`82AE6664`, before subsequent quaternion instructions alter these registers.
For sleep captures, record body/inertia/simulation and f12/f13 inputs at
`82AE6958`, outputs at `82AE69A8`. Serialized scalar inputs are their binary32
values; their source FMULS/LFS paths produce single-precision values.

The input pointer words are metadata only: this harness never dereferences guest
addresses. The supplied pointed-to buffers must be from the same observation.
For an external capture, record console/emulator, game build, TU identity, Easy
selection, capture points, and floating-point control registers in a separate
sidecar. Merely providing a hash does not verify the capture: origin remains
external/unverified, including after a match. Current tests contain **no actual
Xbox numerical captures**.

Replay:

```powershell
build/Release/skate3_lab.exe --replay-physics capture.s3physics
```

Mismatch indices 0..43 identify body words, 44..47 linear, 48..51 angular,
52..55 orientation displacement. Exit 0 means exact word match; 4 means a
comparison mismatch; 1 means a parse/runtime error. No tolerance hides drift.

Generate a clearly labelled synthetic demonstration (refuses existing output):

```powershell
build/Release/skate3_physics_tests.exe --export-synthetic private/synthetic-prefix.s3physics
build/Release/skate3_lab.exe --replay-physics private/synthetic-prefix.s3physics
```
