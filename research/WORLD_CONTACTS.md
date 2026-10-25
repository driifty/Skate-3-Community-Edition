# Native world dispatch and contact retention candidate

Target: supplied TU3 candidate image, Xbox/Easy workstream. Nothing here is
hardware-verified. The unresolved base-XEX/TU signature warning in
PARITY_STATUS.md still applies. All constructor settings and tuning remain
explicit inputs; the test values are synthetic, not recovered Easy defaults.

## Implemented

`include/skate3/world_contacts.hpp` / `src/world_contacts.cpp` add:

| Native address | Candidate |
| --- | --- |
| 8277BC58 | Triangle-major dispatch, skip/type/state/eligibility gates, wrapping bit-table exclusions, packed surface category, unpadded triangle/query-box overlap, ordered material combines, existing separation-limit and pair queries |
| 8277BFAC..8277C21C | Complete 64-word UncompiledContact producer: B-minus-A point velocity, native tangent construction and projection fallback, one rsqrt estimate, independent queue-body/reaction IDs, packed tags and ten copied body workspace vectors |
| 82779C18 | Last-contact duplicate predicate, including strict distance tests and double normal-dot threshold; caller owns count decrement |
| 82779D60 | Allocation, wrapping total count, physical 50-record limit, native full/drop behavior and optional flush |
| 82779E40 | Deferred reduction and ordered publication callback; no implicit dispatch-end flush |
| 82779EB0 / 8277A208 | Body-pair/coplanar grouping; smaller plane-offset predicate; compaction in original order |
| 827798F8 | Deepest/farthest/area-based manifold selection, including speculative/unwritten output slots |
| 8277A300 | Field-wise contact compaction: floating sNaNs quiet, IDs/tag copied as integers, discarded tail unchanged |

GP creation is an explicit provider boundary: moving GPs must already be
transformed, and query boxes must be supplied. This does not port the native
broadphase or identify the board's actual primitives. Only the recovered
sphere/triangle query path is supported; other live GP kernels still throw.
No Rust water-category guesses, wheel spheres, gameplay clamps or tuning
fallbacks were imported. Exclusion-table +4 stride, +12 words, settings +20
column and primitive group remain independently supplied.

Accepted records feed the existing builder, contact iteration and body-update
candidate in tests. A complete simulation scheduler, interleaved joint/drive
passes, skater state and contact feedback remain separate work.

## Decoder evidence

Fresh headless IDA Professional 9.5 database:
`research/private/tu3/tu3-world-contacts-crosscheck.i64`. All 1,155 target words
decode. Independent ReXGlue/vmx_audit listings and comparison JSON are private.
There are 1,001 exact textual matches, 99 instances of the known IDA VA +32
register misdecode (every delta is +32 on the first source only), 23 FMA
operand-printing permutations, and 32 aliases. No branch/other disagreements.
ReXGlue encoding/dataflow remains the translation reference; IDA is a check.

## Verification, Windows/MSVC 19.44

`/W4 /WX /fp:strict`; Release and Debug both pass all 14 integrated ctest suites.
The standard non-Vulkan build includes the new ninth physics test and
TEST_PHYSICS.cmd runs it. Analytic checks cover strict thresholds, identity and
normal exclusion, full/drop/flush/wrap behavior, coplanarity, point selection,
sNaN compaction, tangents, native filter gates, material unordered behavior,
triangle-major order and the producer -> builder -> solver -> body chain.

University smoke run: synthetic radius-0.5 sphere placements on 65,536 original
triangles, explicit fixture settings and GPs. 65,536 queried; 65,331 accepted and
published; deferred retention flushes 64,209 records. All 65,331 generated rows
reach builder, solver and body update with finite checked reactions,
positions and velocities. This is an isolated-contact smoke test, not a
time-evolving skater or Xbox trajectory comparison. Debug/Release input hashes
are identical.

Seven Rust producer/retention/arithmetic files are staged byte-for-byte,
SHA-256 checked, with harness-only value types. Rust sources are never edited.
Every output word, including metadata, discarded tail, publication order and
signed zeros, is compared. No policy was changed to force agreement.

| Corpus | Cases / words | Explicit Rust policy | Default candidate vs Rust |
| --- | --- | --- | --- |
| Synthetic | 512 / 3,347,968 | All exact; zero zero-sign/numeric/state differences | 40 zero signs, 7,742 other words; 0 state words |
| University-derived (private inputs) | 1,024 / 6,695,936 | All exact; zero zero-sign/numeric/state differences | 657 zero signs, 17,215 other words; 0 state words |

Default nonzero numerical differences are tangent outputs and their copies
(rsqrt-estimate policy); remaining non-tangent differences are signed zeros.
The state comparison covers duplicate result, allocation index, counts, flags
and number flushed. There is no new world-query accept comparison here: pair
query parity and its known case-4169 accept flip are documented in WORLD_QUERY.md.

Input SHA-256: synthetic `c714fffd7854733b6794523c78433085885498e01589c36b326514c9a7cb223b`;
University `46c17ab2e179e7af97de4cafead3a1c5182a64677df3bf1f8b640f954109aace`.
Exact Rust-policy output SHA-256: synthetic
`68a14cec6fe77cbca3741b3c9f0424a94469449235647208575c02fad801b0bd`;
University `3be564abc3db79cb29c7dad12d8b5c3457a6995d105f8e058aa3db6579937d3e`.
Full output hashes/counts are in `research/world-contacts-*.json`; geometry and
word dumps remain private. See tools/compare_world_contacts_reference/README.md.

Linux checks are still pending: WSL is not installed on this machine. The
previous feature-corpus libm issue is unchanged. Remaining priorities are the
actual board primitive bindings, capsule/box kernels, native broadphase/GP
providers and unresolved live query/Easy settings.
