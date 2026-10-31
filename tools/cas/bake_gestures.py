#!/usr/bin/env python3
"""Bake the Create-A-Skater gesture clips (private/menu/cas/gestures/cac_<gender>_<gesture>.abin, tools/cas/cas_export.py) into
the deck viewer's CASC clip format (tools/cas/bake_cas_clip.py: 'CASC', u32 version=1, u32 bones=66, u32 frames, f32 fps,
f32 bind[66][10], f32 frames[frames][66][10]; per bone tx ty tz qx qy qz qw sx sy sz; frames are deltas over the bind).

The gesture files use the CAC hierarchy (131 bones; bones 0..65 = body, board and fingers, the same parents as CAS_STAND's
148-bone file), bound to their own CAC_MALE / CAC_FEMALE pose. Writes <name>.clip next to each .abin.

Usage (old project's venv): python -B tools/cas/bake_gestures.py --setup-source <recomp setup-source>
"""
import argparse, struct, sys
from pathlib import Path

BONES = 66


def main():
    repo = Path(__file__).resolve().parents[2]
    ap = argparse.ArgumentParser()
    ap.add_argument('--setup-source', type=Path, default=repo.parent / 'skate 3 recomp/target/release-packages/20261024-200354-6868/setup-source')
    ap.add_argument('--folder', type=Path, default=repo / 'private/menu/cas/gestures')
    a = ap.parse_args()
    sys.path.insert(0, str(a.setup_source)); sys.path.insert(0, str(a.setup_source / 'tools/vendor/skate3_anim'))
    import abin_importer as ab
    pack = lambda s: struct.pack('<10f', *s.trans, *s.quat, *s.scale)
    identity = struct.pack('<10f', 0, 0, 0, 0, 0, 0, 1, 1, 1, 1)
    count = 0
    for path in sorted(a.folder.glob('cac_*.abin')):
        data = path.read_bytes()
        abin = ab.AbinFile(data)
        gender = 'CAC_FEMALE' if path.stem.startswith('cac_female_') else 'CAC_MALE'
        if not abin.clips:  # the shipped axe files carry only the bind / posture poses: nothing to play
            print('NO CLIP', path.name)
            continue
        clip = abin.clips[0]
        bind = {}
        pose = next(p for p in abin.poses if p.header.name.upper() == gender)
        for part in pose.parts:
            ab._place_part_sqts(bind, ab._raw_extract_frame(data, part, 0), part, abin.hierarchy)
        out = bytearray(b'CASC' + struct.pack('<IIIf', 1, BONES, clip.num_frames, clip.fps))
        for b in range(BONES):
            out += pack(bind[b])
        decoders = {}
        for f in range(clip.num_frames):
            frame = ab.decode_clip_frame(data, clip, decoders, f, abin.hierarchy)
            for b in range(BONES):
                s = frame.get(b)
                out += identity if s is None or b == 0 else pack(s)  # the host places the skater: no trajectory motion
        path.with_suffix('.clip').write_bytes(bytes(out))
        count += 1
    # Postures (cac_posture; sub_82539688 posts record posture 1 stiff, 2 slouch, 3 buff to the CAS skater): every gesture file
    # carries POSTURE_STIFF_POSE / POSTURE_SLOUCH_POSE / POSTURE_BUFF_POSE, small additive rotations. posture_<gender>.casp:
    # 'CASP', u32 version=1, u32 bones=66, u32 count=3, f32 [3][66][10] in record order (stiff, slouch, buff).
    for gender in ('male', 'female'):
        path = a.folder / f'cac_{gender}_wave.abin'
        data = path.read_bytes()
        abin = ab.AbinFile(data)
        out = bytearray(b'CASP' + struct.pack('<III', 1, BONES, 3))
        for name in ('POSTURE_STIFF_POSE', 'POSTURE_SLOUCH_POSE', 'POSTURE_BUFF_POSE'):
            pose = next(p for p in abin.poses if p.header.name.upper() == name)
            sqts = {}
            for part in pose.parts:
                ab._place_part_sqts(sqts, ab._raw_extract_frame(data, part, 0), part, abin.hierarchy)
            for b in range(BONES):
                out += identity if b == 0 or b not in sqts else pack(sqts[b])
        (a.folder / f'posture_{gender}.casp').write_bytes(bytes(out))
    print('BAKED', count, 'gesture clips and the posture poses in', a.folder)


if __name__ == '__main__':
    main()
