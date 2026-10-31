#!/usr/bin/env python3
"""Bake one frame of the retail CAS_STAND clip (data/anim/cac_viewer_male.abin in big/miscload.big) for the Free Play skater picker.

Read-only on the game data. Uses the old recomp project's abin_importer (--setup-source). The clip is authored on the standard
148-bone hierarchy; bones 0..31 are the skater rig the viewer already uses (OnBoard.abin order: TRAJECTORY, HIPS ... SKATEBOARD_ROOT = 25, trucks and wheels), 32..65 the finger bones (names from the old pipeline's ABIN.BONE_NAMES).
Bones the clip does not drive take the OnBoard.abin reference pose. The trajectory bone is reset (the host places the skater).
Output (private/cas/cas_stand.sqt): a 'parents' line, then one line per bone 'index  delta: tx ty tz qx qy qz qw sx sy sz  bind: tx ty tz qx qy qz qw sx sy sz' (quaternion xyzw).
"""
import argparse, sys
from abin_decode import configure, require_modern_cas
from pathlib import Path

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--setup-source', required=True, type=Path)
    ap.add_argument('--game-root', required=True, type=Path)
    ap.add_argument('--clip-file', default='cac_viewer_male')
    ap.add_argument('--clip', default='CAS_STAND')
    ap.add_argument('--frame', type=int, default=0)
    ap.add_argument('--bind-prefix', default='CAC_', help="name prefix of the bind pose block (CAC_ for cac_viewer_*, SK83_ for sk83_marquee_viewer, RIG_ for marquee_viewer)")
    ap.add_argument('--right-hand-frame', type=int, default=-1, help='replace the right-hand finger tracks (bones 49..65) with frame N of SkaterRightHand.abin POSES')
    ap.add_argument('--left-hand-frame', type=int, default=-1, help='same for the left hand (bones 32..48) from SkaterLeftHand.abin')
    ap.add_argument('--out', required=True, type=Path)
    a = ap.parse_args()
    sys.path.insert(0, str(a.setup_source)); sys.path.insert(0, str(a.setup_source / 'tools/vendor/skate3_anim'))
    import abin_importer as ab
    configure(ab)
    from tools.owned_game.big import BigArchive
    big = BigArchive(a.game_root / 'data/big/miscload.big')
    entry = next(e for e in big.entries if e.path.endswith(f'data/anim/{a.clip_file}.abin'))
    data = big.read(entry)
    abin = ab.AbinFile(data)
    clip = next(c for c in abin.clips if c.header.name.upper() == a.clip.upper())
    require_modern_cas(abin, clip)
    frame = ab.decode_clip_frame(data, clip, {}, a.frame, abin.hierarchy)
    # The clip stores per-bone DELTAS (near-identity rotations, zero translations) over the rig's bind pose (the file's CAC_MALE / CAC_FEMALE
    # pose block, raw 'RD' codec, identical to OnBoard.abin's reference pose). The host adds them with the game's ACS AddSQT (anim::add).
    bind = {}
    pose = next(p for p in abin.poses if p.header.name.upper().startswith(a.bind_prefix))
    for part in pose.parts:
        ab._place_part_sqts(bind, ab._raw_extract_frame(data, part, 0), part, abin.hierarchy)
    from tools.asset_pipeline.character_glb import ABIN
    for side, first, option in (('Right', 49, a.right_hand_frame), ('Left', 32, a.left_hand_frame)):
        if option < 0:
            continue
        hand_entry = next(e for e in big.entries if e.path.endswith(f'data/anim/Skater{side}Hand.abin'))
        hand_data = big.read(hand_entry)
        hand = ab.AbinFile(hand_data)
        hand_clip = next(c for c in hand.clips if c.header.name.upper() == 'POSES')
        hand_frame = ab.decode_clip_frame(hand_data, hand_clip, {}, option, hand.hierarchy)
        for k in range(17):
            if k in hand_frame:
                frame[first + k] = hand_frame[k]
    lines = ['parents ' + ' '.join(str(abin.hierarchy.parents[b]) for b in range(66)), 'names ' + ' '.join(ABIN.BONE_NAMES[b] for b in range(66))]  # the CAC hierarchy's parents (SKATEBOARD_ROOT hangs off the hips here)
    for b in range(66):
        d = frame.get(b)
        r = bind[b]
        if d is None:
            d = type(r)(scale=(1.0, 1.0, 1.0), quat=(0.0, 0.0, 0.0, 1.0), trans=(0.0, 0.0, 0.0))
        t, q, sc = d.trans, d.quat, d.scale
        if b == 0:  # the host places the skater: no trajectory motion
            t, q = (0.0, 0.0, 0.0), (0.0, 0.0, 0.0, 1.0)
        lines.append(' '.join(str(x) for x in (b, *t, *q, *sc, *r.trans, *r.quat, *r.scale)))
        print('BONE', b, 'clip' if b in frame else 'bind', [round(x, 3) for x in t], [round(x, 3) for x in q], '| bind', [round(x, 3) for x in r.trans])
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_text('\n'.join(lines) + '\n')

if __name__ == '__main__':
    main()
