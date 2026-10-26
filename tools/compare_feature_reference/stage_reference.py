"""Stage byte-identical Rust reference sources for the feature differential.

Usage: python stage_reference.py RUST_PROJECT_ROOT STAGE_DIR
Copies files unchanged, verifies their hashes, extracts decode_native_edges
verbatim from skate_world.rs, and writes source-hashes.json. The original
reference tree is only read.
"""
import hashlib, json, re, shutil, sys
from pathlib import Path

FILES = {  # reference path (under crates/skate-core/src/physics) -> staged path
    'native_arithmetic.rs': 'physics/native_arithmetic.rs',
    'reciprocal_sqrt.rs': 'physics/reciprocal_sqrt.rs',
    'collision/mod.rs': 'physics/collision/mod.rs',
    'collision/arithmetic.rs': 'physics/collision/arithmetic.rs',
    'collision/edge.rs': 'physics/collision/edge.rs',
    'collision/fixup.rs': 'physics/collision/fixup.rs',
    'collision/sphere_triangle.rs': 'physics/collision/sphere_triangle.rs',
    'collision/world_contact.rs': 'physics/collision/world_contact.rs',
    'world_contact/arithmetic.rs': 'physics/world_contact/arithmetic.rs',
    'world_contact/prism_math.rs': 'physics/world_contact/prism_math.rs',
    'world_contact/primitive_geometry.rs': 'physics/world_contact/primitive_query/geometry.rs',
}
def sha(data): return hashlib.sha256(data).hexdigest()

def main():
    root, stage = Path(sys.argv[1]), Path(sys.argv[2])
    physics = root / 'crates/skate-core/src/physics'
    stage.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(Path(__file__).with_name('feature_reference.rs'), stage / 'main.rs')
    hashes = []
    for source, target in FILES.items():
        data = (physics / source).read_bytes()
        out = stage / target
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(data)
        if sha(out.read_bytes()) != sha(data):
            raise SystemExit(f'Staging hash mismatch: {source}')
        hashes.append(dict(source=f'crates/skate-core/src/physics/{source}', sha256=sha(data)))
    world = root / 'crates/skate-game/src/skate_world.rs'
    text = world.read_bytes()
    start = text.index(b'fn decode_native_edges(')
    end = re.compile(rb'\r?\n}\r?\n').search(text, start).end()  # first top-level closing brace
    excerpt = text[start:end]
    (stage / 'decode_native_edges.rs').write_bytes(excerpt)  # include!() path is relative to main.rs
    hashes.append(dict(source='crates/skate-game/src/skate_world.rs', sha256=sha(text),
                       excerpt='decode_native_edges', excerpt_sha256=sha(excerpt)))
    (stage / 'source-hashes.json').write_text(json.dumps(hashes, indent=2) + '\n')
    print(f'Staged {len(hashes)} byte-identical reference sources in {stage}')

if __name__ == '__main__':
    main()
