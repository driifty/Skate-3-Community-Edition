"""Create an external Cargo harness; the Rust reference is a read-only dependency.
Usage: python stage.py RUST_ROOT NEW_STAGE ; then
cargo build --release --offline --manifest-path STAGE/Cargo.toml --target-dir STAGE/target
STAGE/target/release/rust-playback-reference ASSET_ROOT SCENARIO.txt [--sampling decoded|vbr]
Stage and outputs belong in ignored research/private/ (decoded game data)."""
import json, shutil, sys
from pathlib import Path
root, stage = (Path(p).resolve() for p in sys.argv[1:3])
if stage.exists(): raise SystemExit('Refusing existing stage')
(stage / 'src').mkdir(parents=True)
shutil.copyfile(Path(__file__).with_name('main.rs'), stage / 'src/main.rs')
deps = {name: (root / 'crates' / name).as_posix() for name in ('skate-data', 'skate-core')}
manifest = '[package]\nname="rust-playback-reference"\nversion="0.1.0"\nedition="2024"\n[workspace]\n[dependencies]\n'
manifest += ''.join(f'{name}={{path={json.dumps(path)}}}\n' for name, path in deps.items())
(stage / 'Cargo.toml').write_text(manifest)
print('Staged playback reference harness')
