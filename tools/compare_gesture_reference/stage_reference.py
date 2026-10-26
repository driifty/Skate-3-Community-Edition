"""Stage the unchanged Rust gesture recognizer and PAT parser for the differential.

Usage: python stage_reference.py RUST_PROJECT_ROOT NEW_STAGE_DIR
Copies skate-core/src/input/gesture.rs and skate-data/src/gesture_patterns.rs
byte for byte (hash-checked). The harness builds a minimal `skate_core` library
(lib.rs only declares `input::gesture`) so the parser's `skate_core::` paths
resolve unchanged, then a main binary that includes the parser module.
"""
import hashlib, json, shutil, sys
from pathlib import Path
FILES = [('crates/skate-core/src/input/gesture.rs', 'core/input/gesture.rs'),
         ('crates/skate-data/src/gesture_patterns.rs', 'main/gesture_patterns.rs')]
def sha(b): return hashlib.sha256(b).hexdigest()
root, stage = Path(sys.argv[1]), Path(sys.argv[2])
if stage.exists(): raise SystemExit(f'Refusing existing stage directory: {stage}')
here = Path(__file__).parent
(stage / 'core/input').mkdir(parents=True); (stage / 'main').mkdir(parents=True)
(stage / 'core/lib.rs').write_text('// Harness-only crate root.\npub mod input { pub mod gesture; }\n')
shutil.copyfile(here / 'main.rs', stage / 'main/main.rs')
hashes = []
for src, dst in FILES:
    data = (root / src).read_bytes(); (stage / dst).write_bytes(data)
    if sha((stage / dst).read_bytes()) != sha(data): raise SystemExit(f'hash mismatch {src}')
    hashes.append(dict(source=src, sha256=sha(data)))
(stage / 'source-hashes.json').write_text(json.dumps(hashes, indent=2) + '\n')
print(f'Staged {len(hashes)} byte-identical reference sources in {stage}')
