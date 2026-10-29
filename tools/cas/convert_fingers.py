#!/usr/bin/env python3
"""Rebuild pro skater bundles WITH finger joints (private/npcs/pros_f/<recipe>.s3skater).

Read-only on the game data. The old recomp project's character_glb.convert maps RX2 bones onto the 36 OnBoard rig bones and folds every
finger influence onto the hand. Here its bone-name table and animation source are replaced by an extended rig: the 36 body bones followed
by the 33 finger bones of the 148-bone CAC hierarchy (cac_viewer_male.abin bones 32..65; my index = CAC index + 4), whose bind pose
(CAC_MALE) supplies the finger rest transforms. Output joint names are the RX2 bone names, so a finger joint can be driven by name.
"""
import argparse, subprocess, sys, tempfile
from pathlib import Path

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--setup-source', required=True, type=Path)
    ap.add_argument('--game-root', required=True, type=Path)
    ap.add_argument('--repo', type=Path, default=Path(__file__).resolve().parents[2])
    ap.add_argument('--only', default='eric_koston')
    ap.add_argument('--debug', action='store_true')
    a = ap.parse_args()
    args_debug = a.debug
    S = a.setup_source
    sys.path.insert(0, str(S)); sys.path.insert(0, str(S / 'tools/vendor/skate3_anim'))
    import abin_importer as ab
    from tools.owned_game.big import BigArchive
    from tools.asset_pipeline import character_glb as cg, native_roster as nr
    from tools.asset_pipeline.character_glb import AnimSource
    big = BigArchive(a.game_root / 'data/big/miscload.big')
    cac_entry = next(e for e in big.entries if e.path.endswith('data/anim/cac_viewer_male.abin'))
    cac_data = big.read(cac_entry)
    cac = ab.AbinFile(cac_data)
    bind = {}
    pose = next(p for p in cac.poses if p.header.name.upper().startswith('CAC_'))
    for part in pose.parts:
        ab._place_part_sqts(bind, ab._raw_extract_frame(cac_data, part, 0), part, cac.hierarchy)
    onboard = AnimSource(a.repo / 'private/stock/data/anim/OnBoard.abin')
    # The old pipeline's own bone-name table (cg.ABIN.BONE_NAMES, 131 names) already follows the game's index space: 0..31 body + board,
    # 32..65 the finger bones in the CAC hierarchy order (thumb, index, middle, ring (InHand+3), pinky (InHand+3) per hand), 66..69 the
    # *_REPARENTED helpers that OnBoard.abin keeps at 32..35. Parents / bind therefore come from the CAC hierarchy for 32..65.
    names = list(cg.ABIN.BONE_NAMES)
    parents = list(onboard.parents[:32]) + [cac.hierarchy.parents[i] for i in range(32, 66)] + list(onboard.parents[32:36])
    ref = {i: onboard.ref_pose[i] for i in range(32)}
    for i in range(32, 66):
        ref[i] = bind[i]
    for k in range(4):
        ref[66 + k] = onboard.ref_pose[32 + k]
    class Extended:
        pass
    ext = Extended(); ext.parents = parents; ext.ref_pose = ref
    # character_glb.convert hard-codes the four REPARENTED helpers at 32..35 (the OnBoard space); here they live at 66..69.
    source = Path(cg.__file__).read_text(encoding='utf-8')
    old = "{32:'RIGHTTOEBASE_REPARENTED',33:'LEFTTOEBASE_REPARENTED',34:'LEFTHAND_REPARENTED',35:'RIGHTHAND_REPARENTED'}"
    assert old in source
    namespace = dict(vars(cg))
    exec(compile(source.replace(old, "{66:'RIGHTTOEBASE_REPARENTED',67:'LEFTTOEBASE_REPARENTED',68:'LEFTHAND_REPARENTED',69:'RIGHTHAND_REPARENTED'}"), cg.__file__, 'exec'), namespace)
    namespace['AnimSource'] = lambda path, _e=ext: _e  # after exec: the module source re-runs its imports and would reset it
    cg.convert = namespace['convert']
    cg.AnimSource = lambda path, _e=ext: _e
    import tools.asset_pipeline.native_roster as nr_mod
    nr_mod.convert = cg.convert
    if args_debug:
        nr_mod.CONTENT_ERRORS = ()  # let the traceback through
    keys = a.only.split(',')
    nr.roster = lambda rows: [{'key': k, 'recipe': k, 'name': k.replace('_', ' ').title(), 'category': 'Pro', 'animation_style': 'Aggressive'} for k in keys]
    out = a.repo / 'private/npcs/pros_f'
    lib = out / 'library'; lib.mkdir(parents=True, exist_ok=True)
    report = nr.prepare(a.game_root, a.repo, lib, a.repo / 'private/npcs/skater-collections.json', out / 'work', only=set(keys), report_path=out / 'report.json')
    for row in report:
        if row['status'] != 'ready':
            print('SKIP', row['key'], row.get('error')); continue
        glb = lib / 'entries' / row['id'] / 'character.glb'
        target = out / f"{row['key']}.s3skater"
        subprocess.run([sys.executable, '-B', str(a.repo / 'tools/glb_to_skater.py'), str(glb), str(target), '--skinned-character', '--native-frames',
                        '--rx2-model-root', str(out / 'work' / row['key'] / 'models'), '--rx2-parser-dir', str(S / 'tools/vendor/skate3_anim')], check=True)

if __name__ == '__main__':
    main()
