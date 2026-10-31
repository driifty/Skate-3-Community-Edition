#!/usr/bin/env python3
"""Bake the game's hand pose library (data/anim/SkaterRightHand.abin / SkaterLeftHand.abin, clip POSES: 62 frames @ 60 fps).

Each frame is one hand pose on the 17-bone hand rig (parents -1,0,1 / -1,3,4 / -1,6,7 / -1,9,10,11 / -1,13,14,15 = thumb, index, middle,
ring (InHand + 3), pinky (InHand + 3), the CAC finger bone order 32..48 left / 49..65 right). Output: one line per frame 'frame b0.. deltas'.
File format (private/cas/<side>_hand_poses.sqt): lines 'frame N' then 17 lines 'bone tx ty tz qx qy qz qw sx sy sz' (delta over RIG_TPOSE).
"""
import argparse, sys
from abin_decode import configure
from pathlib import Path

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--setup-source', required=True, type=Path)
    ap.add_argument('--game-root', required=True, type=Path)
    ap.add_argument('--side', choices=('Left', 'Right'), default='Right')
    ap.add_argument('--out', required=True, type=Path)
    a = ap.parse_args()
    sys.path.insert(0, str(a.setup_source)); sys.path.insert(0, str(a.setup_source / 'tools/vendor/skate3_anim'))
    import abin_importer as ab
    configure(ab)
    from tools.owned_game.big import BigArchive
    big = BigArchive(a.game_root / 'data/big/miscload.big')
    entry = next(e for e in big.entries if e.path.endswith(f'data/anim/Skater{a.side}Hand.abin'))
    data = big.read(entry)
    abin = ab.AbinFile(data)
    clip = next(c for c in abin.clips if c.header.name.upper() == 'POSES')
    lines = []
    dec = {}
    for f in range(clip.num_frames):
        frame = ab.decode_clip_frame(data, clip, dec, f, abin.hierarchy)
        lines.append(f'frame {f}')
        for b in range(17):
            s = frame.get(b)
            if s is None:
                t, q, sc = (0.0, 0.0, 0.0), (0.0, 0.0, 0.0, 1.0), (1.0, 1.0, 1.0)
            else:
                t, q, sc = s.trans, s.quat, s.scale
            lines.append(' '.join(str(x) for x in (b, *t, *q, *sc)))
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_text('\n'.join(lines) + '\n')
    print('frames', clip.num_frames, 'bind bones', len(abin.hierarchy.parents))

if __name__ == '__main__':
    main()
