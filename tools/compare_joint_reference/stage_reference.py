"""Stage the unchanged Rust joint kernel for the joint-pass differential.

Usage: python stage_reference.py RUST_PROJECT_ROOT NEW_STAGE_DIR
Copies physics/solver/joint.rs and joint_data.rs byte for byte (hash-checked)
into the same relative layout, adds the harness files, writes source-hashes.json.
"""
import hashlib, json, shutil, sys
from pathlib import Path
FILES = ['solver/joint.rs', 'solver/joint_data.rs', 'solver/drive.rs']
def sha(b): return hashlib.sha256(b).hexdigest()
root, stage = Path(sys.argv[1]), Path(sys.argv[2])
if stage.exists(): raise SystemExit(f'Refusing existing stage directory: {stage}')
physics = root / 'crates/skate-core/src/physics'
(stage / 'physics/solver').mkdir(parents=True)
here = Path(__file__).parent
shutil.copyfile(here / 'joint_reference.rs', stage / 'main.rs')
shutil.copyfile(here / 'solver_mod.rs', stage / 'physics/solver/mod.rs')
hashes = []
for rel in FILES:
    data = (physics / rel).read_bytes(); out = stage / 'physics' / rel
    out.write_bytes(data)
    if sha(out.read_bytes()) != sha(data): raise SystemExit(f'hash mismatch {rel}')
    hashes.append(dict(source=f'crates/skate-core/src/physics/{rel}', sha256=sha(data)))
(stage / 'source-hashes.json').write_text(json.dumps(hashes, indent=2) + '\n')
print(f'Staged {len(hashes)} byte-identical reference sources in {stage}')
