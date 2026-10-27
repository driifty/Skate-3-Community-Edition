"""Stage an external Cargo harness printing the Rust graph-bridge reference
summary; the Rust reference stays a read-only dependency.

skate-game's graph_runtime.rs (the bridge) is copied with exactly three
mechanical edits so it builds without bevy: the `Resource` import and derive
are removed and its test module is dropped. Each edit must match once.

Usage (stage under research/private, never in tracked paths):
  python stage.py RUST_ROOT NEW_STAGE
  cargo build --release --offline --manifest-path NEW_STAGE/Cargo.toml --target-dir NEW_STAGE/target
  NEW_STAGE/target/release/rust-bridge-export ASSET_ROOT 1200 > research/private/anim-graph-bridge/rust-summary.txt
"""
import json, shutil, sys
from pathlib import Path

root, stage = (Path(p).resolve() for p in sys.argv[1:3])
if stage.exists():
    raise SystemExit('Refusing existing stage')
bridge = (root / 'crates/skate-game/src/graph_runtime.rs').read_text(encoding='utf-8')
edits = [
    ('use bevy::prelude::Resource;\n', ''),
    ('#[derive(Resource, Clone, Debug)]', '#[derive(Clone, Debug)]'),
    ('#[cfg(test)]\n#[path = "tests/graph_runtime.rs"]\nmod tests;\n', ''),
]
for old, new in edits:
    if bridge.count(old) != 1:
        raise SystemExit(f'graph_runtime.rs no longer matches staging edit: {old!r}')
    bridge = bridge.replace(old, new)
(stage / 'src').mkdir(parents=True)
shutil.copyfile(Path(__file__).with_name('main.rs'), stage / 'src/main.rs')
header = '// Staged copy of skate-game/src/graph_runtime.rs (bevy derive removed). Do not edit.\n#![allow(dead_code)]\n'
(stage / 'src/graph_runtime.rs').write_text(header + bridge, encoding='utf-8', newline='\n')
deps = {name: (root / 'crates' / name).as_posix() for name in ('skate-data', 'skate-core')}
manifest = '[package]\nname="rust-bridge-export"\nversion="0.1.0"\nedition="2024"\n[workspace]\n[dependencies]\n'
manifest += ''.join(f'{name}={{path={json.dumps(path)}}}\n' for name, path in deps.items())
(stage / 'Cargo.toml').write_text(manifest)
print('Staged Rust graph bridge export harness')
