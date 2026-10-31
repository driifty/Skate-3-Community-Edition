#!/usr/bin/env python3
"""Bake a whole waiting loop (all frames, body + finger tracks) from a viewer .abin for the Free Play skater picker.

Read-only on the game data. Clips used by the retail screens:
  cac_viewer_male.abin / cac_viewer_female.abin  CAS_STAND      (create-a-skater waiting loop, 501 frames @ 30 fps)
  marquee_viewer.abin                            MARQUEE_STAND  (marquee / pro waiting loop, 501 frames @ 30 fps)
All three use the 148-bone hierarchy; bones 0..65 (body, board, fingers) are baked. Frames hold DELTAS over the file's bind pose.
Binary layout (little endian): 'CASC', u32 version=2, u32 bones=66, u32 frames, f32 fps;
per-bone i32 parent, u16 name length, UTF-8 name; then bind[66][10] and frames[frames][66][10].
Per SQT: tx ty tz qx qy qz qw sx sy sz. Hierarchy, bind and samples travel together.
"""
import argparse, struct, sys, hashlib, json
from abin_decode import configure, require_modern_cas
from pathlib import Path

BONES = 66

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--setup-source', required=True, type=Path)
    ap.add_argument('--game-root', required=True, type=Path)
    ap.add_argument('--clip-file', required=True)
    ap.add_argument('--clip', required=True)
    ap.add_argument('--bind-prefix', required=True)
    ap.add_argument('--out', required=True, type=Path)
    ap.add_argument('--bank-path', type=Path, help='Owned extracted bank (e.g. cac_edit_male from the base CAS manager)')
    a = ap.parse_args()
    sys.path.insert(0, str(a.setup_source)); sys.path.insert(0, str(a.setup_source / 'tools/vendor/skate3_anim'))
    import abin_importer as ab
    configure(ab)
    from tools.asset_pipeline.character_glb import ABIN
    from tools.owned_game.big import BigArchive
    if a.bank_path:
        data = a.bank_path.read_bytes()
    else:
        big = BigArchive(a.game_root / 'data/big/miscload.big')
        entry = next(e for e in big.entries if e.path.endswith(f'data/anim/{a.clip_file}.abin'))
        data = big.read(entry)
    abin = ab.AbinFile(data)
    clip = next(c for c in abin.clips if c.header.name.upper() == a.clip.upper())
    require_modern_cas(abin, clip)
    bind = {}
    pose = next(p for p in abin.poses if p.header.name.upper().startswith(a.bind_prefix))
    for part in pose.parts:
        ab._place_part_sqts(bind, ab._raw_extract_frame(data, part, 0), part, abin.hierarchy)
    def pack(s):
        return struct.pack('<10f', *s.trans, *s.quat, *s.scale)
    identity = struct.pack('<10f', 0, 0, 0, 0, 0, 0, 1, 1, 1, 1)
    out = bytearray(b'CASC' + struct.pack('<IIIf', 2, BONES, clip.num_frames, clip.fps))
    for b in range(BONES):
        name = ABIN.BONE_NAMES[b].upper().encode('utf-8')
        out += struct.pack('<iH', abin.hierarchy.parents[b], len(name)) + name
    for b in range(BONES):
        out += pack(bind[b])
    decoders = {}
    for f in range(clip.num_frames):
        frame = ab.decode_clip_frame(data, clip, decoders, f, abin.hierarchy)
        for b in range(BONES):
            s = frame.get(b)
            out += identity if s is None or b == 0 else pack(s)  # the host places the skater: no trajectory motion
        if f % 100 == 0:
            print('frame', f, 'decoded bones', len(frame), flush=True)
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_bytes(bytes(out))
    a.out.with_suffix(a.out.suffix + '.json').write_text(json.dumps(dict(
        bank=a.clip_file, clip=clip.header.name, source_sha256=hashlib.sha256(data).hexdigest(),
        output_sha256=hashlib.sha256(out).hexdigest(), frames=clip.num_frames, fps=clip.fps,
        duration_seconds=(clip.num_frames - 1) / clip.fps, bones=BONES,
        fingers='direct authored tracks; no gameplay pose override'), indent=2))
    print('WROTE', a.out, len(out), 'bytes', clip.num_frames, 'frames')

if __name__ == '__main__':
    main()
