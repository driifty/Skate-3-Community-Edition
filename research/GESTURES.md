# Flick-it gesture recognition (TU3)

Status: **RECOVERED** recognizer and manager logic (TU3 listings, ReXGlue
decoder). The values in the arithmetic agree exactly with the unchanged Skate 3
Rust port. **Not hardware verified.** The base-XEX/TU3 identity warning in
PARITY_STATUS.md still applies. This covers recognizing a flick only. Nothing
here makes the board pop: the ollie impulse path (hook/player coupling) is not
recovered.

## Native path

| Address | Role |
| --- | --- |
| `82695A68` | Constructor. Binds pattern files in this order: stick 1 `skater.pat`, `skater90.pat`, `skaterN90.pat`, `skater_air.pat`, `skater_fingerflip.pat`; stick 0 `skaterls.pat`, `skaterstep.pat` (strings read from the image). |
| `82696B18` | PAT loader. Recognizes `global_tolerance_dist` (squared), `pattern`, `tolerance_dist` (squared) and `coord`. The time, speed and anticipation directives are parsed but not stored. |
| `82699738` | Pushes each point to the front of a ring, so ring[0] is the last authored point. |
| `82696030` | Per-tick driver. Handles stick 1 first, then stick 0, and negates Y. Calling stick 1 the right stick is **INFERRED** from the file bindings (`skaterls` is stick 0). |
| `826962D8` | Per-stick manager. See "Per-stick manager" below. |
| `82697168` | Per-sample entry. A refractory tick resets the nodes after a hit, and the entry needs more than one history sample. |
| `826974A8` | Node tick. See "Node tick" below. |
| `826972B8` | Selection and strength. See "Selection and strength" below. |

### Per-stick manager `826962D8`

- **Deadzone:** applies a component deadzone: `deadzone > |v|` gives 0, and NaN is kept. The deadzone is the CRT global `830B8DD0`, written by `82F75F60` (table `82FA2F10`) from `.rdata 820641A8` = 0.1.
- **History:** pushes the sample into the history ring.
- **Held check:** `(x²+y²) − tol > 0` releases a held pattern.
- **Recognizers:** runs each recognizer in turn.

### Node tick `826974A8`

- **Node word:** active (bit 0) and complete (bit 1) flags, a 4-bit cursor (bits 2–5), 10-bit elapsed (bits 6–15), 6-bit misses (bits 16–21) and a 4-bit point count (bits 22–25).
- **Activation:** the first authored point activates the node; a NaN distance also activates, from the `fcmpu`/`bgt` polarity.
- **Matching:** each matched point adds its distance (`fadds`) and steps the cursor down the ring.
- **Holding still:** staying on the first point doesn't age the node.
- **Culling:** misses greater than config byte +33 reset the node.

### Selection and strength `826972B8`

- **Score:** n⁴ / (mean · elapsed), where mean = min(max(dist, 0.15) / n, 0.15) via `fsel`.
- **Best node:** a strict `>` decides between nodes; an unordered comparison selects.
- **Strength:** ratio = elapsed / n gives 1.0 at or below `low`, 0.0 at or above `high`, and a fused ramp between.
- **Thresholds:** difficulty 2 uses `822249B4`/`82063B08` = 1.5/3.0; any other difficulty uses `821E63E8`/`821E63EC` = 1.75/4.4.

### Data

- Recognizer config byte +33 is the Attribulator `recognizer` layout byte +0x21. In the retail db.big, `left_stick` and `right_stick` are both **10**. It was dumped with the extended `tools/physics_attrib_dump` (an optional third argument selects the collection).
- The stock `skater.pat` Ollie pattern has tolerance 0.55 and points (−0.245714, 0.942857) → (0.371429, −0.908571). After the Y negation, that's the right stick pulled down and then flicked up.

## C++ implementation

`include/skate3/gesture.hpp` and `src/gesture.cpp` mirror the native node
fields and polarities. Distances use VMX lanes (FTZ in the reference
policy); scoring uses FPU singles.

The deck viewer now samples both XInput sticks once per fixed tick and shows
the last recognition in the window title (and `GESTURE …` on the console). It
uses the raw normalized stick, because the game's cInputMap stage between the
pad and `82696030` is **not recovered** (PROVISIONAL). Gesture difficulty is an
explicit `--gesture-difficulty` input (default 0); the value TU3 passes for
Easy is not recovered.

## Validation

- **`skate3_gesture_tests`:** 284 checks under both policies, including synthetic hold/refractory, reverse-path, culling, the strength ramp, difficulty 2, deadzone and stick order.
- **`--stock DIR`** (ctest `gesture_stock_patterns`, only when the owned PAT files exist):
  - the stock down-then-up right-stick flick is recognized as `Ollie` at strength 1;
  - all 78 `skater.pat` patterns, traced exactly, select themselves.

The unchanged-Rust differential (`tools/compare_gesture_reference`) stages
`gesture.rs` and `gesture_patterns.rs` byte-identically. Reports are in
`research/gesture-{synthetic,stock}-{rust-policy,native}-msvc.json`.

| Corpus | Sequences × ticks | Recognitions | Mismatched words (both policies) |
| --- | --- | --- | --- |
| Synthetic (360Flip/Ollie/Kickflip), input `08158501…` | 512 × 96 | 5,612 | 0 |
| Stock `skater.pat`, input `874d1ffd…` | 512 × 96 | 7,485 | 0 |

The Rust port differs from native only on NaN inputs, which pad samples never
produce: PowerPC `ble` branches when GT is clear, so it is taken on unordered.
Natively a NaN distance therefore activates (`bgt` not taken), matches (`ble`
taken) and holds the first point. The best-score `ble` keeps the earlier node on
an unordered score, as Rust does. The graph evaluator's `ble` on width returns
`y[upper]` for NaN, where Rust divides. (Corrected 2026-10-25: an earlier draft
of the C++ port had the match, hold and selection polarities reversed for NaN.)

## Next (the real ollie pop)

A recognized `Ollie` reaches the animation graph as a `Trick`, `Ollie` and
`GestureSpeed` intent. The board pop comes from the skater animation and player
physics acting through the hook drive, so the next steps are:

1. trace `82B938D8` (gesture message dispatch) and the listener `8259B878` /
   `8259B9D0`, then the gesture-to-trick mapping (Rust
   `gesture_mapping_data.rs`);
2. recover the ollie pop: the player jump/pop force owner (Skate 2
   `physical_player_ground_jump_runtime.rs` is the lead) and the hook drive
   `82C0D330`, verified against TU3.
