"""Create an external Cargo harness; the Rust reference is a read-only dependency.
Usage: python stage.py RUST_ROOT NEW_STAGE ; then
cargo build --release --offline --manifest-path STAGE/Cargo.toml --target-dir STAGE/target"""
import json, shutil, sys
from pathlib import Path
root, stage = (Path(p).resolve() for p in sys.argv[1:3])
if stage.exists(): raise SystemExit('Refusing existing stage')
(stage / 'src').mkdir(parents=True)
shutil.copyfile(Path(__file__).with_name('main.rs'), stage / 'src/main.rs')
data = (root / 'crates/skate-data').as_posix()
(stage / 'Cargo.toml').write_text('[package]\nname="ollie-clip-export"\nversion="0.1.0"\nedition="2024"\n[workspace]\n[dependencies]\nskate-data={path=' + json.dumps(data) + '}\n')
print('Staged ollie clip export harness')
