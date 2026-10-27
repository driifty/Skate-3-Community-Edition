"""Stage the external Cargo harness for the animation/input differential.

The Rust reference stays read-only: skate-core and skate-data are path
dependencies, and the four skate-game input/gesture_*.rs files (skate-game
itself needs bevy) are copied byte-identically; their SHA-256 values are
written to STAGE/staged-sources.txt and checked against the originals.

Usage: python stage.py RUST_ROOT NEW_STAGE
then:  cargo build --release --offline --manifest-path STAGE/Cargo.toml --target-dir STAGE/target
       STAGE/target/release/input-reference probe ASSET_ROOT
       STAGE/target/release/input-reference run ASSET_ROOT SCENARIOS > rust-trace.txt
"""
import hashlib, json, shutil, sys
from pathlib import Path

root, stage = (Path(p).resolve() for p in sys.argv[1:3])
if stage.exists():
    raise SystemExit('Refusing existing stage')
(stage / 'src' / 'input').mkdir(parents=True)
shutil.copyfile(Path(__file__).with_name('main.rs'), stage / 'src' / 'main.rs')
lines = []
for name in ('gesture_catalog.rs', 'gesture_mapping.rs', 'gesture_mapping_data.rs', 'gesture_input.rs'):
    source = root / 'crates' / 'skate-game' / 'src' / 'input' / name
    target = stage / 'src' / 'input' / name
    shutil.copyfile(source, target)
    a, b = (hashlib.sha256(p.read_bytes()).hexdigest() for p in (source, target))
    if a != b:
        raise SystemExit(f'Staged copy differs: {name}')
    lines.append(f'{a}  crates/skate-game/src/input/{name}')
(stage / 'staged-sources.txt').write_text('\n'.join(lines) + '\n')
# Pin dependency versions to the reference workspace lock (offline build).
shutil.copyfile(root / 'Cargo.lock', stage / 'Cargo.lock')
deps = {name: (root / 'crates' / name).as_posix() for name in ('skate-core', 'skate-data')}
manifest = ('[package]\nname="input-reference"\nversion="0.1.0"\nedition="2024"\n'
            '[workspace]\n[profile.release]\ndebug=false\n[dependencies]\n')
manifest += ''.join(f'{name}={{path={json.dumps(path)}}}\n' for name, path in deps.items())
(stage / 'Cargo.toml').write_text(manifest)
print('Staged input reference harness at', stage)
