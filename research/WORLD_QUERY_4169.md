# University case 4169: arithmetic-caused acceptance split

Input is zero-based case 4169 of the existing University SK3WQR01 corpus,
`private/wq-msvc-2026-10-25-uni-input.bin` (input identity in WORLD_QUERY.md).
The sphere placement/settings are synthetic, not captured gameplay.

Both policies pass the separation gate and produce one prism pair. The first
observed top-level branch difference is direction refinement in
`8277B8D0..8277B998`, not the initial gate or an empty prism.

The default candidate's chosen refinement separation is below its initial
separation, so the existing >= gate rejects the new direction. Under the Rust
policy those values are equal, so refinement passes. The former retains a face
normal and accepts; the latter classifies edge0 and rejects at the one-sided
convex-edge cosine/epsilon gate.

The GP normal differs by a few ULPs. World-space projection subtraction magnifies
the effect enough to change the refinement comparison. Exact case-derived words
and geometry details are retained only in the ignored private evidence file
`research/private/tu3/WORLD_QUERY_4169.md`; corpus data/screenshots stay private.

One-factor diagnostic substitutions establish the cause without changing the
default backend:

- Replace only the reciprocal-square-root estimate with Rust's exact `1/sqrt`:
  initial separation becomes equal to the chosen refinement, and the case rejects
  in edge0 fixup, matching the full Rust policy.
- Apply that estimate substitution ONLY during GP triangle construction, keeping
  all later query arithmetic at the default: same rejection and separation words.
  Apply it ONLY during the later query, keeping GP construction at default:
  the original accept/face path remains. This narrows the trigger to the GP
  construction estimate/normal rounding rather than query refinement's estimate.
- Replace only Dot3, VNMSUB or vector add/multiply/FMA with the Rust version:
  initial separation remains above the chosen refinement, refinement is not applied, face accepts.

This isolates the current estimate/normal rounding path as sufficient to flip
this case. It is not proof that either estimate is Xbox-correct. No epsilon,
gate threshold, clamp or acceptance override was added to make it agree.

The read-only renderer helper reproduces both traces and computes the displayed
refinement projections through the existing GP callbacks. The headless
`query_debug_replay` test retains the original accept split and exact gate words
when the private corpus is present (without committing raw case words). The one-factor diagnostic is separate from
displayed/default results and is not used by the physics runtime.

The base-XEX/TU3 signature warning and unknown Easy tuning/query values remain
unchanged. No result here is hardware-verified Xbox parity.
