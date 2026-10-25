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

## How the volumes reach the world query

The game does not query the deck aggregate as a whole. It flattens it.

1. **Producer `82DC3A68`** (`82DC-entry-writer-rex.asm`) fills each body's
   6,032-byte collision record with up to **26** 224-byte volume entries; a
   27th is dropped (`cmplwi r25,26; bge`). It walks the body's parts in order
   and reads each part's Volume pointer at part +64:
   - **Non-aggregate volume:** one entry.
   - **Type 6 with aggregate class `0x00080002`:** one entry per child, in the
     aggregate's inline child-array order (96-byte Volumes at `[agg+48]`, count
     `[agg+40]`).
     - A child that is itself class `0x00080002` is flattened one more level;
       deeper aggregates are ignored.
     - A child of class `0x00080006` stays a single type-6 entry.
   - **Top-level type 6 with class `0x00080006`:** one type-6 entry.

   Every entry records:

   | Entry offset | Contents |
   | --- | --- |
   | +0 (u16) | the **parent part index**, so children share the part's per-volume words at `record[(index+1480)*4]` |
   | +4 | the volume type |
   | +16 | a 128-byte copy of the Volume, including its own local transform |
   | +144 | the **part's** world transform (`82585CB0`) |
   | +208 (byte) | the Volume enable bit `flags(+92) & 1` |

   It also accumulates the body's bounding box (`vminfp`/`vmaxfp`).
2. **Job split `827771E8`** divides the body records into 960-byte job
   descriptors and submits **worker `8277C5D8`**. The worker skips
   **type-6 entries** (`8277C7EC`), computes each entry's bounding box
   (`82777E70`), gathers world triangles (`8277CAA0` → `8277CC48`) and calls
   dispatch `8277BC58`.
3. **Dispatch `8277BC58`**, per entry:
   - skips the entry when its part collision object has +140 == 1;
   - builds the GP through the **Volume vtable slot 5** (CreateGPInstance) from
     the entry's Volume copy and part transform (`8277BE58..BE74`);
   - requires the enable byte (entry +208) to be set, unless the query's +16
     flag is 1 (`8277BE78..BE90`).

   These are the `skip` and `eligible` inputs of the C++
   `dispatch_world_triangles_candidate`.

For the stock deck, the static call order in `82C09290` is: box (`82C09610`),
capsules (`82C09764`), spheres (`82C09840`), then the triangle loop
(`82C09D7C`). If child-array order equals creation order (not proven here),
this is Rust's child order, which the deck lab uses.

## Capsule CreateGPInstance `82AD9B68`

`capsule_gp_instance` in `world_query.cpp` translates it:

- centre = `((c.x·r0 + t) + c.y·r1) + c.z·r2` and axis =
  `(a.x·r0 + a.y·r1) + a.z·r2` via `vmulfp`/`vmaddfp`;
- GP +0 centre, +64 axis, +128 radius, +132 Volume pointer, +136 = 0,
  +140/+141 bytes 0/1, +144 type 2, +148 flags;
- the +112 vector is **read-modify-written**: only lane 0 receives the
  half-length (Volume +68), and lanes 1–3 keep the GP slot's previous contents.

Tested: transform chain, static path and the partial writes (169-check suite).

## Still unresolved

- Whether the aggregate child array order equals creation order. The array is
  filled by the aggregate builder, which was not traced.
- What the per-part words at `record[(index+1480)*4]` are (material or
  group), and where the query's +16 flag comes from.
- Live (Easy) tuning values. Stock values come only from the Rust-converted
  collections.
