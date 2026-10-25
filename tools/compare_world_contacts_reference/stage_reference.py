"""Stage seven byte-identical Rust files; the reference project is read-only."""
import hashlib, json, shutil, sys
from pathlib import Path
root, stage = map(Path, sys.argv[1:])
if stage.exists():
    raise SystemExit('Refusing existing stage')
stage.mkdir(parents=True)
shutil.copyfile(Path(__file__).with_name('reference.rs'), stage / 'main.rs')
files = ['contact.rs', 'contact_layout.rs', 'native_arithmetic.rs', 'reciprocal_sqrt.rs',
         'world_contact/arithmetic.rs', 'world_contact/buffer.rs', 'world_contact/reduction.rs']
hashes = []
for name in files:
    data = (root / 'crates/skate-core/src/physics' / name).read_bytes()
    target = stage / 'physics' / name
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(data)
    assert target.read_bytes() == data
    hashes.append(dict(source='crates/skate-core/src/physics/'+name, sha256=hashlib.sha256(data).hexdigest()))
(stage / 'physics/world_contact/mod.rs').write_text('mod arithmetic; mod buffer; mod reduction; pub use buffer::ContactBuffer; pub type ContactRecord = [u32;64];\n')
(stage / 'source-hashes.json').write_text(json.dumps(hashes, indent=2)+'\n')
print(f'Staged {len(hashes)} byte-identical reference sources')
