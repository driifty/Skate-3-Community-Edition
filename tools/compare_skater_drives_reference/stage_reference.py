"""Create an external Cargo harness; the Rust reference is a read-only dependency.
Usage: python stage_reference.py RUST_ROOT NEW_PRIVATE_STAGE
Build with cargo build --release --offline --manifest-path STAGE/Cargo.toml
--target-dir STAGE/target. Neither workspace lockfiles nor source are edited.
"""
import hashlib,json,shutil,sys
from pathlib import Path
root,stage=map(lambda p:Path(p).resolve(),sys.argv[1:])
if stage.exists():raise SystemExit('Refusing existing stage')
stage.mkdir(parents=True);(stage/'src').mkdir()
shutil.copyfile(Path(__file__).with_name('skater_drives_reference.rs'),stage/'src/main.rs')
core=root/'crates/skate-core'
manifest='[package]\nname="skate3-skater-drives-reference"\nversion="0.1.0"\nedition="2024"\n[workspace]\n[dependencies]\nskate-core={path='+json.dumps(core.as_posix())+'}\n'
(stage/'Cargo.toml').write_text(manifest)
paths=sorted(core.rglob('*.rs'))+[core/'Cargo.toml',root/'Cargo.toml']
hashes=[{'source':p.relative_to(root).as_posix(),'sha256':hashlib.sha256(p.read_bytes()).hexdigest()} for p in paths]
(stage/'source-hashes.json').write_text(json.dumps(hashes,indent=2)+'\n')
print(f'Staged harness; recorded {len(hashes)} unchanged source fingerprints')
