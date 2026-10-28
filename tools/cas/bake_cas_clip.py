#!/usr/bin/env python3
"""Bake a whole waiting loop (all frames, body + finger tracks) from a viewer .abin for the Free Play skater picker.

Read-only on the game data. Clips used by the retail screens:
  cac_viewer_male.abin / cac_viewer_female.abin  CAS_STAND      (create-a-skater waiting loop, 501 frames @ 30 fps)
  marquee_viewer.abin                            MARQUEE_STAND  (marquee / pro waiting loop, 501 frames @ 30 fps)
All three use the 148-bone hierarchy; bones 0..65 (body, board, fingers) are baked. Frames hold DELTAS over the file's bind pose.
Binary layout (little endian): 'CASC', u32 version=1, u32 bones=66, u32 frames, f32 fps, f32 bind[66][10], f32 frames[frames][66][10];
per bone: tx ty tz qx qy qz qw sx sy sz. Parents / names stay in the text file written by bake_cas_pose.py (same bone order).
"""
import argparse, struct, sys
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
    a = ap.parse_args()
    sys.path.insert(0, str(a.setup_source)); sys.path.insert(0, str(a.setup_source / 'tools/vendor/skate3_anim'))
    import abin_importer as ab
    from tools.owned_game.big import BigArchive
    big = BigArchive(a.game_root / 'data/big/miscload.big')
    entry = next(e for e in big.entries if e.path.endswith(f'data/anim/{a.clip_file}.abin'))
    data = big.read(entry)
    abin = ab.AbinFile(data)
    clip = next(c for c in abin.clips if c.header.name.upper() == a.clip.upper())
    bind = {}
    pose = next(p for p in abin.poses if p.header.name.upper().startswith(a.bind_prefix))
    for part in pose.parts:
        ab._place_part_sqts(bind, ab._raw_extract_frame(data, part, 0), part, abin.hierarchy)
    def pack(s):
        return struct.pack('<10f', *s.trans, *s.quat, *s.scale)
    identity = struct.pack('<10f', 0, 0, 0, 0, 0, 0, 1, 1, 1, 1)
    out = bytearray(b'CASC' + struct.pack('<IIIf', 1, BONES, clip.num_frames, clip.fps))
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
    print('WROTE', a.out, len(out), 'bytes', clip.num_frames, 'frames')

if __name__ == '__main__':
    main()
