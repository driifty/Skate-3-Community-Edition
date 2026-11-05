# Skate 3 Rust Engine / Skate 2 Rust Port: attribution

Parts of this C++ port are translations of, or were checked bit for bit against, the Skate 3 Rust Engine
(https://github.com/SK8-ENGINE/skate-3-rust-engine, "dumbad and the Skate 3 Rust Engine contributors"), read locally as
`..\skate 3 recomp` (revision 2e16697), and the Skate 3 physics fixes of the Skate 2 Rust Port 0.3.0 (Copyright (C) 2026
skate6743 and contributors), read locally as `..\skate 2 rust rewrite` (commit 54a89fa). Both are licensed GPL-3.0-only.

The branch `skate3-phys` (research/SKATE3_PHYS_REPORT.md) ported these items from the Skate 2 port's Skate 3 code, each checked
against the TU3 code where an address was available: the riding listener's NoInput / ExitGrind / AutoPump intents, the
PlayerInputData pad round trip, the foot-IK toe-normal support test, the one-tick trajectory predictor latency, per-body world
group culling, the shove channel attributes and the off-board marker-return standing start.

This repository carries no license file of its own; choosing one that is compatible with these sources is the owner's decision.
No game code, data or assets from either project are included.
