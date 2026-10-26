"""Stage the unchanged Rust joint row builder for the 82AE3BC8 differential.

Usage: python stage_reference.py RUST_PROJECT_ROOT NEW_STAGE_DIR
Copies the builder and everything it computes with byte for byte (hash-checked)
into the same relative layout. Only two data-only modules are harness shims
(joint_records.rs / joint_solver.rs pull in board, drive and solver code the
builder never calls); they re-declare the plain word-array types with the
same names and layout and contain no arithmetic. Writes source-hashes.json.
"""
import hashlib, json, shutil, sys
from pathlib import Path
FILES = ['math.rs', 'physics/joint_builder.rs', 'physics/joint_builder/arithmetic.rs',
         'physics/constraint_frames.rs', 'physics/native_arithmetic.rs', 'physics/rigid_body.rs',
         'physics/rigid_body/dynamic_update.rs', 'physics/point_force.rs', 'physics/reciprocal_sqrt.rs']
def sha(b): return hashlib.sha256(b).hexdigest()
root, stage = Path(sys.argv[1]), Path(sys.argv[2])
if stage.exists(): raise SystemExit(f'Refusing existing stage directory: {stage}')
src = root / 'crates/skate-core/src'
here = Path(__file__).parent
(stage / 'physics/joint_builder').mkdir(parents=True)
(stage / 'physics/rigid_body').mkdir(parents=True)
shutil.copyfile(here / 'main.rs', stage / 'main.rs')
shutil.copyfile(here / 'physics_mod.rs', stage / 'physics/mod.rs')
shutil.copyfile(here / 'record_shims.rs', stage / 'physics/record_shims.rs')
hashes = []
for rel in FILES:
    data = (src / rel).read_bytes(); out = stage / rel
    out.write_bytes(data)
    if sha(out.read_bytes()) != sha(data): raise SystemExit(f'hash mismatch {rel}')
    hashes.append(dict(source=f'crates/skate-core/src/{rel}', sha256=sha(data)))
(stage / 'source-hashes.json').write_text(json.dumps(hashes, indent=2) + '\n')
print(f'Staged {len(hashes)} byte-identical reference sources in {stage}')
