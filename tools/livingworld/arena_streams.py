#!/usr/bin/env python3
"""Shared reader for the district `cSim_*.xsf` streams (read-only).

A district big (`content/worldDIST_<District>.big`) holds one ATOC index (`DIST_<District>_Sim.xst`) and one SFIL
file per 100 m cell (`cSim_<x>_<z>_high.xsf`, plus `cSim_Global.xsf`). Every asset in the Sim stream has ATOC processor
0xAB329A6A and is an RW4 *arena* (big-endian) holding several typed records. Arena header (RECOVERED from the old
recomp project's `audio_formats.region_layers`, which reads the same layout): u32 record count at 0x20, u32 directory
offset at 0x30, directory entries are 24 bytes `>6I` = (offset, ?, size, ?, ?, type id).

Record type ids (0x00EBxxxx) are registered by TU3 `pegasus::RegisterArenaTypes` (82961660); their names come from the
Unfix/Fixup function symbols and from `cProcessArenaAsset::Process*` (82C990A8 registers the id -> handler pairs).
See research/LIVING_WORLD.md "Arena record types".

Needs the old recomp project's python tools (`--setup-source`), exactly like tools/livingworld/extract_regions.py.
"""
import re
import struct
import sys
import tempfile
from pathlib import Path

REGION_PROCESSOR = 0xAB329A6A

# type id -> (pegasus type / handler name, evidence)  (names RECOVERED from TU3 symbols, see research/LIVING_WORLD.md)
RECORD_TYPES = {
    0x00EB0001: 'tRModelData', 0x00EB0004: 'unnamed (handlers 82C9B108/82C9B170; Unfix 82963E10)', 0x00EB0008: 'arena header record (16 B; handlers shared with 0xC/0x18; INFERRED)',
    0x00EB0009: 'tLocationData', 0x00EB000A: 'tCModelData', 0x00EB000B: 'tTableOfContents',
    0x00EB000D: 'tInstanceData', 0x00EB000F: 'tWorldPainterLayerData', 0x00EB0010: 'tWorldPainterQuadTreeData',
    0x00EB0011: 'tWorldPainterKeyTable', 0x00EB0012: 'tNavMeshData', 0x00EB0013: 'tRAINData',
    0x00EB0014: 'tAIPathData', 0x00EB0019: 'tTriggerInstanceData', 0x00EB001A: 'tWayPointData',
    0x00EB001B: 'tEmbeddedData', 0x00EB001C: 'tEmitterWayPointData', 0x00EB001D: 'tDMOData',
    0x00EB0020: 'tSpatialMap', 0x00EB0022: 'tNavMesh2Data', 0x00EB0027: 'unnamed (handler 82C9B250; Unfix 82965498)',
    0x00080001: 'RenderWare resource (unnamed)', 0x00080004: 'RenderWare resource (unnamed)', 0x00080006: 'RenderWare resource (unnamed)',
}


def setup_imports(setup_source):
    """Make the old project's BigArchive and stream reader importable."""
    setup_source = Path(setup_source)
    for p in (setup_source, setup_source / 'tools/vendor/university/tools/vanilla_map_extraction/tools'):
        if str(p) not in sys.path:
            sys.path.insert(0, str(p))


def load_sim_assets(setup_source, big_path, with_pres=False, stream=None):
    """{asset_id: (cell_file_name, arena_bytes)} for every Sim asset of a district big (first copy wins).

    `stream` (e.g. "DIST_AGPark") limits the read to that world's folder `data/content/world/stream/<stream>/`: a DLC package
    big holds mission streams with the same cell names (cSim_Global.xsf) and, in the San Van Party / Skate.Create packs, two worlds
    whose cell names collide. Without it the big must hold one world (the base `worldDIST_<District>.big`)."""
    setup_imports(setup_source)
    from skate3_streams import read_atoc, read_sfil
    from tools.owned_game.big import BigArchive
    big = BigArchive(Path(big_path))
    folder = f'data/content/world/stream/{stream}/'.lower() if stream else None
    def in_world(entry):
        return folder is None or (entry.path.lower().startswith(folder) and '/' not in entry.path[len(folder):])
    index = next(e for e in big.entries if e.path.endswith('_Sim.xst') and in_world(e))
    assets = {}
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        (tmp / 'index.xst').write_bytes(big.read(index))
        records = read_atoc(tmp / 'index.xst')
        by_id = {r.asset_id: r for r in records}
        for entry in big.entries:
            name = Path(entry.path).name
            if not (name.startswith('cSim_') and name.endswith('.xsf')) or not in_world(entry):
                continue
            (tmp / name).write_bytes(big.read(entry))
            for asset in read_sfil(tmp / name, records, require_all_records=False, record_index=by_id):
                assets.setdefault(asset.record.asset_id, (name, asset.data))
            (tmp / name).unlink()
    return assets


def arena_directory(arena):
    """[(offset, size, type_id)] of one arena, in directory order."""
    count, directory = struct.unpack_from('>I', arena, 0x20)[0], struct.unpack_from('>I', arena, 0x30)[0]
    out = []
    for i in range(count):
        e = struct.unpack_from('>6I', arena, directory + 24 * i)
        out.append((e[0], e[2], e[5]))
    return out


def iter_records(assets, type_id):
    """Yield (asset_id, cell_file_name, record_bytes) for every record of `type_id`."""
    for asset_id, (cell, arena) in sorted(assets.items()):
        for offset, size, tid in arena_directory(arena):
            if tid == type_id:
                yield asset_id, cell, arena[offset:offset + size]


def cell_xz(cell_file_name):
    """(x, z) centre of a `cSim_<x>_<z>_high.xsf` cell (100 m grid), or None for cSim_Global."""
    m = re.match(r'cSim_(-?\d+)_(-?\d+)_high\.xsf$', cell_file_name)
    return (int(m.group(1)), int(m.group(2))) if m else None


def record_histogram(assets):
    """{type_id: (record count, total bytes)} over every arena."""
    hist = {}
    for _, (_, arena) in assets.items():
        for _, size, tid in arena_directory(arena):
            c, b = hist.get(tid, (0, 0))
            hist[tid] = (c + 1, b + size)
    return hist
