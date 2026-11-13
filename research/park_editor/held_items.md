# skate.Park editor: held items (collision while held, the grab / carry / place cost) (2026-11-09)

Playtest bug (user): in the skate.Park editor (LB + B in a skate.Park) "when holding them their collision is extremely buggy and drops
frames when grabbing it". Game/build: Skate 3 Xbox 360 TU3, the user's retail data; the base-XEX/TU3 identity warning of
`PROJECT_MEMORY.md` applies. Labels: **R** RECOVERED (read in TU3 code / data, cited from the existing specs), **I** INFERRED,
**P** PROVISIONAL / HOST. No new IDA work: every TU3 fact below is from `collision_bake.md`, `operations.md`, `entry_exit.md`,
`godhand.md` and `remaining.md`, which already cite the code.

## 1. What TU3 does with a held item

| Step | TU3 | Label |
|---|---|---|
| pick-up (terrain) | provider vt+48 `0x8287BF78`: AddPiece(ghost 1) of a held copy, THEN `0x82866838` removes the committed piece; a committed piece's removal rebuilds the view (`0x828671C0`: Clear + Add every non-ghost piece in hash order) | R (collision_bake.md 2.4) |
| pick-up (DMO) | `0x82882988`: `828839A0` removes the DMO (its locator / body), the held copy is re-spawned in an `Editor::SelectableObject` | R (entry_exit.md, provider table) |
| the held copy's collision | ghosts are never Added to SkateParkView, so the held copy is not in the fused GroundPool mesh; the editor's picks run through each committed piece's own model collision, which held pieces are not in | R (collision_bake.md 2.4, remaining.md 3) |
| when collision changes | every view Add / Clear marks SkateParkView dirty; the fuse `0x827765C0` is queued as the "fuserJob" (`0x827762D0` sets its name and callback `0x82659880` -> vt[3]) and replaces the previous fused volume when done; DMO collision is per object (DmoBody), never fused | R (setup, callback, dirty flag: operations.md 8); I (the job runs off the game thread: who ticks it is NOT FOUND) |
| while held | the GodHand tick `0x8288BAF0` moves the held frame, TestPlacement `0x82889940` runs the provider's vt+56 test, the item state picks the presentation technique (`0x82869008`); the held item is its own presentation entity, drawn at its matrix. Nothing is rebuilt | R (godhand.md, remaining.md 6.2) |
| the editor camera | `0x82886500`: AcquireLineBatch(3 lines, flags 1) = the GroundPool only (static world + fused park) | R (entry_exit.md 5.14) |
| place (terrain) | `0x8287BE50`: AddPiece(held matrix, held tint, ghost 0), Added at the end of the view (dirty -> fuserJob), then `0x82866838` of the ghost (no rebuild) | R (collision_bake.md 2.4) |
| place (DMO) | `0x82882918`: the held copy's locator removed, `82883828` SpawnDynamicObject at the held matrix | R (entry_exit.md) |

So in TU3 the picked piece leaves the collision (once its fuse job is done), the held copy never collides, carrying it changes only
its entity matrix, and the expensive bake never runs on the game thread.

## 2. What the port did (main df7608b) and why it misbehaved

Measured in hidden StartPark runs (`dist_startpark_full`, 257 pieces with the start marker, Easy, `--park-edit-timing`; section 4):

1. **Collision while held.** `world.pick_up` hid the piece but never re-fused the park (only the commit did), and the park objects'
   own triangles stayed too: the picked-up item's collision stayed solid where it was picked up, invisible. The editor camera's sphere
   casts start at the held item (`GodHand::camera_collision`, 82886500's lines), so they hit the invisible copy at once: right after a
   pick-up the camera distance fell from its 5 m target to 2.53 m and then jumped 2.5 / 4.3 / 5 m while carrying (before log: frames
   381-490). The snap rays (mask -1) saw it as well.
2. **Carry frames.** Every frame the held rows changed, main.cpp called `park_editor::rebuild(false)` = `dropper_live::rebuild`: every
   park piece's vertices re-transformed and the whole dynamic props buffer re-uploaded twice (vertices, indices), each upload with
   `vkDeviceWaitIdle`, a new device-local buffer and a staging copy (`Impl::upload`). 2.5-9 ms of CPU per frame plus a full GPU drain.
3. **Grab frame.** `pick_up` called `rebuild(true)`: a collision upload (BVH, 24 ms) and, through `dropper_live::dirty`, the HOST world
   copies (off-board / respawn BoardWorld, grab registry, grind provider; 13.6 ms here, more on bigger worlds) for a collision that had
   not changed. Grab frame 84 ms (normal frames 34 ms in these hidden runs).
4. **Place frame.** `commit` ran `park_session::rebuild_collision()` synchronously: the fuse took **1.85 s** for 257 pieces, then the
   collision upload and the copies.
5. **Why the fuse was that slow.** The weld (0x82AC10E8 as ported) hashes vertices into cells the size of the cube root of the park's
   bounding volume (tens of metres), then compares every vertex with every earlier vertex of its cell: O(n^2) per cell over ~100k
   vertices.

## 3. The fix (branch `dropper-held`)

- **Pick-up takes the item out of the collision** (`park_editor_host.hpp` `world.pick_up`, group pick-up): `park_session::request_collision()`
  rebuilds the objects' own-mesh part at once (a held DMO's triangles leave immediately; its body already left the pool through
  `physics_tick`) and queues the terrain fuse without the held piece. Release (cancel) puts it back the same way; place, delete, style,
  undo / redo and the editor entry (the start marker's Add) go through `request_collision` too.
- **The fuse runs as TU3's fuserJob** (`park_session.hpp`): a worker thread fuses its own copy of the meshes; `poll_collision()` (each
  editor frame) installs the result when the park still matches the job's input, else fuses the newer state. Until it lands the
  previous fused mesh stays in the world (TU3 keeps the old volume until its job completes). The fuse is a pure function of its input
  (meshes and rows in view order), so an input fused already (the current or the previous result: an undone pick-up, leaving the editor
  as it was entered) is installed without fusing. Loads and leaving the editor stay synchronous (`rebuild_collision`).
- **The weld is exact and fast** (`src/park_collision.cpp` `park_fuse_weld`): the builder's cells, passes, visiting order and updates
  are unchanged; each vertex's partners within the tolerance come from a 4 x tol grid instead of the whole cell. `park_collision_tests`
  compares it with the old loop (kept verbatim as `reference_weld`) on 24 random clouds: identical. The StartPark fuse went from
  1845 ms to 99 ms with the same statistics and the same fused-triangle hash (section 4).
- **Carrying rewrites only the held items' vertices** (`park_session::update_ghost_vertices`, `DebugViewer::update_dynamic_prop_vertices`,
  `VulkanRenderer::update_dynamic_prop_vertices`): the held items are the tail of the dynamic props; when only their rows changed
  (same ids, tints, techniques, hidden set) their vertices are re-transformed and copied into the existing buffer at the start of the
  next frame's command buffer (vkCmdUpdateBuffer between pipeline barriers: no host wait, no reallocation; `prop_top` kept exact). Any
  other change (a held state 2 <-> 5 technique switch, hover, a new item) re-uploads as before.
- **The HOST world copies wait while the editor is open** (`main.cpp`, the `dropper_live::dirty` block): the skater is unspawned
  (825C79E0) so the off-board / respawn BoardWorld, grab registry and grind provider have no reader; leaving the editor uploads the
  collision and sets `dirty`, and they sync then. (The leave respawn's ray reads the live collision world, not a copy.)
- `--park-edit-timing` (HOST diagnostic): one `PARK_EDIT_FRAME` line per editor frame (wall time, mode, held count / state / position,
  hover, camera eye / distance, the fuse / upload / in-place move / collision upload / copy sync counts and times) and a hash of the
  fused and full park collision on every `PARK_COLLISION` line.

## 4. Measurements (hidden, StartPark `dist_startpark_full`, Easy, `--dropper-open-at 40`)

Input (`--menu-input`): `240:lstick=1/0,330:lstick=0/0` (hover aa_padStreet_lrg_University), `380:pad=a/1` (pick up), ...
Frame times are wall time between editor frames; these hidden runs sit at ~34 ms a frame on this machine (other sessions share the
GPU), so the costs are what matters. Logs, the run script and the summary script: `private/dropper-held/` (before*.log = main df7608b +
the instrumentation only, built in the detached worktree `skate3-dropper-held-before`; after*.log = this branch; `summarise.py` prints
the grab / place / carry / camera figures below).

Run 2 (`before2` / `after2`): pick up at 380, carry forward `420:lstick=0/1` .. 520 (the pad ends overlapping a neighbour: refused).
Run 3 (`before3` / `after3`): pick up at 380, place back at 410, pick up again at 450, carry back `480:lstick=0/-1` .. 520.

| | before (main df7608b) | after (this branch) |
|---|---|---|
| park load fuse (256 pieces) | 1845 ms | 99 ms, same stats, fused hash 26a7ba4a3120f24a in both |
| editor entry (start marker Add) | 1.85 s fuse on the frame | fuser job 72-75 ms on the worker; the frame it lands: 64-68 ms (collision upload 25 ms) |
| grab (pick-up) frame | 84.5 / 86.4 / 81.5 ms: 2 uploads 7-11 ms, collision upload 24-25 ms, copy sync 13.4-13.7 ms | 47.1 / 48.2 ms (2 uploads 9-10 ms); the job lands 3-4 frames later: 64.7 / 73.8 ms (collision upload 24-35 ms). A second pick-up of the same piece reuses the earlier fuse at once: 82.8 ms (2 uploads 12 ms + collision upload 34.5 ms) |
| place frame | 1852 ms (fuse 1773 ms, collision 24 ms, sync 13.6 ms) | 45.4 ms; the job (113 ms on the worker) lands 4 frames later: 72.1 ms (collision upload 30 ms) |
| carry frames (88 / 33 frames that moved the held item) | a full upload every frame: 3.2-3.4 ms mean, 9.3 ms max, plus 2 x vkDeviceWaitIdle | an in-place move every frame: 0.04 ms mean, 0.14 ms max, no device wait |
| camera distance with the held item in a valid spot (state 2; 54 / 74 frames) | below 2.6 m on 41 / 54 and 65 / 74 frames (the editor_camera target is 5 m): the casts hit the held piece's own stale collision | below 2.6 m on 3 / 54 and 4 / 74 frames: the frames before the fuser job lands |
| fused collision after the place-back | hash 6190cb5c0e8f2bc9 | 6190cb5c0e8f2bc9 (the entry state ec18487cd2ae81e3 also matches) |

A park DMO (`after6_dmo.log`: hover bg_DMO_Glbl_RailLongFlatMed at -97.8, 3.0, 19.5, `150:lstick=1/0,268:lstick=0/0,300:pad=a/1,
330:lstick=0/1,360:lstick=0/0,400:pad=a/1`): the pick-up frame (69 ms) uploads the collision without the rail's 66 own triangles
(57877 -> 57811 dynamic triangles; no fuse job, the terrain did not change), 30 carry frames are in-place moves (0.035 ms mean) with
the camera at 7.2-8.5 m, and the place spawns the rail falling (`DMO_PHYSICS spawn`) with its triangles back (57877).

With the held item pushed into a neighbour (state 5) the camera's casts start inside real geometry in both builds (both sit at
2.54 m once it rests there); that is the ported 82886500 behaviour against committed pieces, unchanged. `--validation` run
(`after4_validation.log`, run 3's input): 0 validation messages. Normal frames in these hidden runs are ~34 ms in both builds.

## 5. Open / not done

- The collision upload when a fuse lands (`CollisionWorld::set_dynamic`: copy + BVH over ~58k triangles) still takes 25-35 ms in one
  frame; TU3 builds its KD tree inside the job and only swaps the volume. Moving the BVH build to the worker needs a CollisionWorld
  that accepts a prebuilt dynamic tree (not done).
- A held-state technique change (valid 2 <-> refused 5) and hover changes still re-upload the whole dynamic props buffer with
  `vkDeviceWaitIdle` (a few times per carry, not every frame).
- The fuserJob's real scheduling (how many frames TU3's job takes) is NOT FOUND; the port's job takes ~75-110 ms on the worker for
  StartPark, i.e. the held piece's old collision stays for 3-4 frames after a pick-up (the camera is pulled in for those frames, as
  TU3's would be until its job lands).
- Not run: a large saved park (700+ pieces) and the open-world spawner (FE state 55, unchanged by this branch).
