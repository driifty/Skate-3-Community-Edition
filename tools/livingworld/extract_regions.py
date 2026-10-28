#!/usr/bin/env python3
"""Dump a district's living-world region layers (npc / vehicle census, guard areas, ...) from its cSim streams.

Read-only. Needs the old recomp project's setup-source tree (BigArchive, stream reader, region_layers) passed as
--setup-source, and the game data root (G:/Skate 3 recomp/data). Output: JSON {layer: [{box, nodes, keys}]} (keys are
16-hex-digit vault keys; resolve them against db.big skatercollections). See HANDOFF.md 'LIVING WORLD PLACEMENT FOUND'.
"""
import argparse, json, sys, tempfile
from pathlib import Path

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--setup-source', required=True, type=Path)
    ap.add_argument('--game-root', required=True, type=Path)
    ap.add_argument('--district', default='University')
    ap.add_argument('--out', required=True, type=Path)
    a = ap.parse_args()
    sys.path.insert(0, str(a.setup_source))
    sys.path.insert(0, str(a.setup_source / 'tools/vendor/university/tools/vanilla_map_extraction/tools'))
    from skate3_streams import read_atoc, read_sfil
    from tools.owned_game.big import BigArchive
    from tools.asset_pipeline.audio_formats import REGION_PROCESSOR, region_layers
    big = BigArchive(a.game_root / f'content/worldDIST_{a.district}.big')
    index = next(e for e in big.entries if e.path.endswith('_Sim.xst'))
    layers, seen = {}, set()
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        (tmp / 'index.xst').write_bytes(big.read(index))
        records = read_atoc(tmp / 'index.xst')
        by_id = {r.asset_id: r for r in records}
        for entry in big.entries:
            name = Path(entry.path).name
            if not (name.startswith('cSim_') and name.endswith('.xsf')):
                continue
            (tmp / name).write_bytes(big.read(entry))
            for asset in read_sfil(tmp / name, records, require_all_records=False, record_index=by_id):
                if asset.record.processor_id != REGION_PROCESSOR or asset.record.asset_id in seen:
                    continue
                seen.add(asset.record.asset_id)
                for layer in region_layers(asset.data):
                    layers.setdefault(layer['layer'], []).append(
                        {'box': layer['box'], 'nodes': layer['nodes'], 'keys': [f'{k:016X}' for k in layer['keys']]})
            (tmp / name).unlink()
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_text(json.dumps(layers))
    for name, tiles in layers.items():
        print(name, len(tiles), 'tiles', sorted({k for t in tiles for k in t['keys']})[:4])

if __name__ == '__main__':
    main()
