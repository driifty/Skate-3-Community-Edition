"""Stage byte-identical Rust reference sources for the world-query differential.

Usage: python stage_reference.py RUST_PROJECT_ROOT STAGE_DIR
Copies the complete physics/world_contact and physics/collision module trees
plus their two arithmetic dependencies unchanged, keeping the reference's own
directory layout so its #[path] and child-module lookups resolve as they do in
skate-core, and extracts decode_native_edges verbatim from skate_world.rs (as
compare_feature_reference does). Verifies every copy's SHA-256 and writes
source-hashes.json. The reference tree is only read.
"""
import hashlib, json, re, shutil, sys
from pathlib import Path

SINGLE = ['native_arithmetic.rs', 'reciprocal_sqrt.rs']
TREES = ['collision', 'world_contact']  # every .rs file, recursively

def sha(data): return hashlib.sha256(data).hexdigest()

def main():
    root, stage = Path(sys.argv[1]), Path(sys.argv[2])
    physics = root / 'crates/skate-core/src/physics'
    if stage.exists():
        raise SystemExit(f'Refusing existing stage directory: {stage}')
    stage.mkdir(parents=True)
    shutil.copyfile(Path(__file__).with_name('world_query_reference.rs'), stage / 'main.rs')
    sources = [physics / name for name in SINGLE]
    for tree in TREES:
        sources += sorted((physics / tree).rglob('*.rs'))
    hashes = []
    for source in sources:
        relative = source.relative_to(physics)
        data = source.read_bytes()
        out = stage / 'physics' / relative
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(data)
        if sha(out.read_bytes()) != sha(data):
            raise SystemExit(f'Staging hash mismatch: {relative}')
        hashes.append(dict(source=f'crates/skate-core/src/physics/{relative.as_posix()}', sha256=sha(data)))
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
