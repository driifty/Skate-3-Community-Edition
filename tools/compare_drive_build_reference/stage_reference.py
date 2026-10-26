"""Stage the unchanged Rust drive row builder for the 82AE1AE8 differential.

Usage: python stage_reference.py RUST_PROJECT_ROOT NEW_STAGE_DIR
Copies the builder, its arithmetic and the native row packing (solver/packing.rs)
byte for byte (hash-checked). Harness shims are data-only: drive_frames.rs
(the two frame record types; the real module pulls in board/mass/authoring code
the builder never calls) and a solver module holding the packed record type,
the contact-record type packing.rs names, and an unreachable solve stub that
drive_solver.rs references but the builder never calls.
"""
import hashlib, json, shutil, sys
from pathlib import Path
FILES = ['math.rs', 'physics/drive_solver.rs', 'physics/drive_solver/builder.rs', 'physics/drive_parameters.rs',
         'physics/constraint_frames.rs', 'physics/native_arithmetic.rs', 'physics/rigid_body.rs',
         'physics/rigid_body/dynamic_update.rs', 'physics/point_force.rs', 'physics/reciprocal_sqrt.rs',
         'physics/solver/packing.rs']
def sha(b): return hashlib.sha256(b).hexdigest()
root, stage = Path(sys.argv[1]), Path(sys.argv[2])
if stage.exists(): raise SystemExit(f'Refusing existing stage directory: {stage}')
src = root / 'crates/skate-core/src'
here = Path(__file__).parent
for d in ('physics/drive_solver', 'physics/rigid_body', 'physics/solver'): (stage / d).mkdir(parents=True)
shutil.copyfile(here / 'main.rs', stage / 'main.rs')
shutil.copyfile(here / 'physics_mod.rs', stage / 'physics/mod.rs')
shutil.copyfile(here / 'drive_frames_shim.rs', stage / 'physics/drive_frames.rs')
shutil.copyfile(here / 'solver_shim.rs', stage / 'physics/solver/mod.rs')
hashes = []
for rel in FILES:
    data = (src / rel).read_bytes(); out = stage / rel
    out.write_bytes(data)
    if sha(out.read_bytes()) != sha(data): raise SystemExit(f'hash mismatch {rel}')
    hashes.append(dict(source=f'crates/skate-core/src/{rel}', sha256=sha(data)))
(stage / 'source-hashes.json').write_text(json.dumps(hashes, indent=2) + '\n')
print(f'Staged {len(hashes)} byte-identical reference sources in {stage}')
