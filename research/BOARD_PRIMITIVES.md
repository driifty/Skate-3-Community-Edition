# Board collision primitives (TU3 evidence)

This note answers "which board primitives exist, and of what native type?"
from the TU3 candidate image. The listings are ReXGlue-decoded, private, in
`research/private/tu3/evidence/*-board-rex.asm`. This is static analysis, not
a hardware capture, and the base-XEX/TU3 signature warning in PARITY_STATUS.md
applies.

## How volume types are identified

Every Volume constructor follows the same pattern: store a vtable read from
the runtime table `82072118[4·type]` at Volume+64, write an identity transform,
fatness or radius at +80, and flags at +92. The table is filled at run time:
`8266BBA0` and `8277AB70` store the type vtables below. Each vtable's slot 0 is
the type id and slot 5 is CreateGPInstance.

| Type | Volume vtable | CreateGPInstance | Constructor |
| --- | --- | --- | --- |
| 1 sphere | `82FD5820` | `82ADD860` (verified, WORLD_QUERY.md) | `82ADD6A8` |
| 2 capsule | `82FD57D0` | `82AD9B68` | `82AD9708` (+68 half-length) |
| 3 triangle | `82FD5848` | `82ADE468` (verified, TRIANGLE_FEATURES.md) | `82AC7770` |
| 4 box | slot +16 | (not listed here) | built inline by the deck builder |
| 6 aggregate | `82FD5780` | none (`8274CA90`) | `82AD7740` (+68 child pointer) |

## Board parts

- **Wheels: one sphere volume** (`82C0AA78` → `82ADD6A8`). Its radius comes
  from `physicswheels.WheelRadius` (`82C0AB80`). The four wheel definitions
  share it.
- **Trucks: one capsule volume** (`82C0A6F8` → `82AD9708`, radius f1 and
  half-length f2 at `82C0A870..A878`). Both trucks share it.
- **Deck: a type-6 aggregate** (`82C09290` → `82AD7740` at `82C0A05C`) whose
  children are:
  - one **box**, built inline at `82C09610..8690`: vtable slot +16, half
    extents `(f26−r, f28−r, f31−r)` at +68..+76 and radius
    `r = half_thickness × 0x3F666666` (0.9) at +80;
  - two **capsules** (`82C0A510` → `82E0B1E0` → capsule constructor);
  - two **spheres** (`82C0A3E0` → `82ADD6A8`), radius = **code constant
    0.035** (`3D0F5C29` at `820C2078`), not tuning data;
  - the end **triangle fans** (`82C0A2A0` → `82AC7770`, in a loop).

Every native type, constant and call above agrees with the unchanged Rust
reference (`construction/board_parts.rs`, `deck_geometry.rs`). That reference
reads 15 deck children for stock settings (1+2+2+2×5), which is the profile
the deck lab uses.

## Consequences for the world query

The board's world-query primitives are spheres, capsules, a box and
triangles. Every one has a recovered and natively reviewed path in the C++:

- sphere/triangle: WORLD_QUERY.md;
- capsule callbacks: CAPSULE_CALLBACKS.md;
- box/triangle SAT, box feature and the face prism paths: WORLD_KERNELS.md;
- triangle/triangle: generic SAT plus face/face.

Wheels **are** native sphere volumes, so modelling them as spheres matches the
game. That is established here from the constructors, not assumed.

## Still unresolved

- How the dispatch expands the type-6 aggregate into its children for world
  queries, including the order and the per-child enable bit (+92), and which
  query flags and groups apply. `8277CC48` → `8277BAC0` → `8277BC58` is the
  world-side gather; the moving-volume side was not traced.
- The capsule CreateGPInstance `82AD9B68` was not reviewed in this pass.
- Live (Easy) tuning values; stock values come only from the Rust-converted
  collections.
