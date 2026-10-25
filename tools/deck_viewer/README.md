# Deck viewer (physics-owned, diagnostic)

A live window onto the free-deck lab (`src/deck_lab.cpp`). Each fixed tick runs
the recovered candidates on the original collision: world dispatch `8277BC58`,
pair queries, TempContactBuffer, contact builder, contact iteration and body
update. The deck is drawn from its own world-space GP volumes (sphere, capsule,
rounded box, triangles), together with the contacts the pipeline generated on
the last tick.

**Not gameplay.** There is no skater, pushing, steering, truck/wheel joints or
Easy tuning. The deck profile (`private/deck.s3deck`) comes from the unchanged
Rust constructor with stock collections, not a native capture (see
`private/deck-profile-provenance.json` and `research/WORLD_KERNELS.md`).

## Build

```powershell
cmake -S . -B build-viewer -G "Visual Studio 17 2022" -A x64 -DSKATE3_BUILD_VIEWER=ON -DSKATE3_BUILD_DECK_VIEWER=ON
cmake --build build-viewer --config Release --target skate3_deck_viewer
```

## Run

```powershell
build-viewer\tools\deck_viewer\Release\skate3_deck_viewer.exe private\deck.s3deck <path>\University.skate
```

| Input | Action |
| --- | --- |
| Space | pause / resume |
| N | single tick while paused |
| T | drop the deck again (spawn + 1 m) |
| Arrow keys | add 1 m/s of linear velocity: an explicit host TEST input, not recovered pushing |
| Mouse | the DebugViewer camera (follows the deck; wheel = distance) |

Colours: orange deck volumes, yellow contact point A to B, green contact
normal. The title bar shows tick, contact count, height and vertical velocity.
At rest, vy reads about −g·dt because body update applies gravity after the
contact reaction.

`--no-vsync` uncaps the render rate. The physics stays on the profile's fixed
timestep (at most 8 ticks per frame), so it runs at the same speed either way.

`--frames N --screenshot private\x.png` runs automated and captures the last
frame. Keep captures in `private/`.
