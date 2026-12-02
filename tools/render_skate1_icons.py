"""Renders the Edit Skater pictures of the Skate 1 clothing into assets/art/skate1_cas_icons (the exe packs them as
resources S1_<name>, tools/deck_viewer/CMakeLists.txt). Skate 1's disc has no pictures for its clothes, so the game's own
cosmetic picture tool takes them: --cosmetic-thumbnail OUT with --cosmetic-thumbnail-retail <picture names>, a hidden muted
run with Graphics Overhaul off. The tool writes 256 px pictures; they are kept as 128 px PNGs (Lanczos, the Edit Skater grid
draws them at that size or smaller).

A picture name is the tail of the part's thumbnail path: <model>_<material variant>, lower case (the names of the PNGs
already in the folder). By default the tool renders those again; --names picks others (a comma list or a file of names,
one per line or a JSON list). Belts, wrist items, trucks and wheels keep the texture picture the game makes for them.

Needs Pillow (on this machine: the recomp's package-venv python), a built deck viewer, and your own game files: SKATE3_FILES
and SKATE1_DATA (the Skate 1 ISO or its extracted folder) in the environment or through --skate3-files / --skate1-data.

    python tools/render_skate1_icons.py --config "<a config.ini>"            # render every picture in the folder again
    python tools/render_skate1_icons.py --names cachat_beanie_bk01_material  # one picture
    python tools/render_skate1_icons.py --from-renders <folder of 256 px PNGs> # only scale existing renders into the folder

==== marquee items ==== --set marquee renders the pictures of Skate 3's marquee characters' clothes and props into
assets/art/marquee_cas_icons (resources MQ_<name>; Skate 3 has no pictures for them). Their names: the asset tests write them
(SKATE3_MARQUEE_PICTURES=<prefix> skate3_foreign_cosmetics_tests <game data>: <prefix>_worn.txt, _alone.txt, _boards.txt). The
small items (props, rings, wrist items, the pendant, glasses) are pictured alone: --only-slots Equipment,Accessory,Jewellery,
WristItem,Glasses (SKATE3_CAS_ONLY_SLOTS: the skater is built of those slots only).

    python tools/render_skate1_icons.py --set marquee --names <prefix>_worn.txt
    python tools/render_skate1_icons.py --set marquee --names <prefix>_alone.txt --only-slots Equipment,Accessory,Jewellery,WristItem,Glasses
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_OUT = os.path.join(ROOT, 'assets', 'art', 'skate1_cas_icons')
MARQUEE_OUT = os.path.join(ROOT, 'assets', 'art', 'marquee_cas_icons')
DEFAULT_EXE = os.path.join(ROOT, 'build', 'game', 'tools', 'deck_viewer', 'Release', 'skate3_deck_viewer.exe')
NAME = re.compile(r'^[a-z0-9_]+$')  # resource names (S1_<name>) and file names stay plain


def read_names(arg, out):
    if not arg:
        return sorted(f[:-4] for f in os.listdir(out) if f.endswith('.png')) if os.path.isdir(out) else []
    if os.path.isfile(arg):
        text = open(arg, encoding='utf-8').read()
        names = json.loads(text) if text.lstrip().startswith('[') else text.split()
    else:
        names = arg.split(',')
    names = [n.strip().lower() for n in names if n.strip()]
    bad = [n for n in names if not NAME.match(n)]
    if bad:
        sys.exit(f'not a picture name: {bad[:5]}')
    return names


def save_icon(src, dst, size):
    with Image.open(src) as image:
        image = image.convert('RGBA')
        if image.size != (size, size):
            image = image.resize((size, size), Image.LANCZOS)
        image.save(dst, optimize=True, compress_level=9)


def write_config(source, path):
    text = open(source, encoding='utf-8').read() if source else ''
    # Graphics Overhaul off (the pictures show the game's own look) and no frame cap: a hidden window is never in front,
    # so background_fps would hold the run at 30 frames a second.
    for key, value in (('graphics_overhaul', 'off'), ('max_fps', '0'), ('vsync', 'off'), ('background_fps', '0')):
        line = f'{key} = {value}'
        text, n = re.subn(rf'(?m)^{key}\s*=.*$', line, text)
        if n == 0:
            text += ('' if text.endswith('\n') or not text else '\n') + line + '\n'
    open(path, 'w', encoding='utf-8').write(text)


def render(args, names):
    work = args.work or tempfile.mkdtemp(prefix='skate1_icons_')
    os.makedirs(work, exist_ok=True)
    config = os.path.join(work, 'config.ini')
    write_config(args.config, config)
    env = dict(os.environ)
    if args.skate3_files:
        env['SKATE3_FILES'] = args.skate3_files
    if args.skate1_data:
        env['SKATE1_DATA'] = args.skate1_data
    if args.skate2_data:
        env['SKATE2_DATA'] = args.skate2_data
    if args.only_slots:
        env['SKATE3_CAS_ONLY_SLOTS'] = args.only_slots
    else:
        env.pop('SKATE3_CAS_ONLY_SLOTS', None)
    if 'SKATE1_DATA' not in env and args.set == 'skate1':
        print('note: SKATE1_DATA is not set; the run uses the skate1_data of the config', flush=True)
    batches = [names[i:i + args.batch] for i in range(0, len(names), args.batch)]
    made_total = 0
    for b, batch in enumerate(batches):
        # --prime: the batch's first item twice, the first picture thrown away. A woman's item on the man the run starts as switches the
        # gender: the set reloads and that first picture showed the man (render the women's items as their own run with this).
        shown = ([batch[0]] + batch) if args.prime else batch
        for attempt in range(3):  # the Vulkan device is sometimes lost at start-up: a fresh run
            run = os.path.join(work, f'batch{b:02d}')
            shutil.rmtree(run, ignore_errors=True)
            os.makedirs(os.path.join(run, 'profile'))
            os.makedirs(os.path.join(run, 'out'))
            command = [args.exe, 'retail', 'private/cas/CreateSkater.skate', '--physical-skater', '--hidden', '--mute-audio',
                       '--no-controller', '--window-size', '1920,1080', '--config', config,
                       '--profile-dir', os.path.join(run, 'profile'), '--career-progress-save', os.path.join(run, 'profile'),
                       '--cosmetic-thumbnail-retail', ','.join(shown), '--cosmetic-thumbnail', os.path.join(run, 'out')]
            began = time.time()
            with open(os.path.join(run, 'log.txt'), 'w') as log:
                subprocess.run(command, cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=4 * 3600)
            made = 0
            for i, name in enumerate(batch):  # the tool numbers its pictures in the order of the names
                src = os.path.join(run, 'out', f'item{i + (1 if args.prime else 0)}_thumb.png')
                if os.path.isfile(src):
                    save_icon(src, os.path.join(args.out, name + '.png'), args.size)
                    made += 1
            print(f'batch {b + 1} of {len(batches)}: {made} of {len(batch)} pictures in {time.time() - began:.0f} s', flush=True)
            if made:
                made_total += made
                break
            print(f'batch {b + 1}: no pictures (attempt {attempt + 1}), running it again; log {run}\\log.txt', flush=True)
    if not args.work:
        shutil.rmtree(work, ignore_errors=True)
    return made_total


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--set', choices=('skate1', 'marquee'), default='skate1', help='which pictures (default skate1)')
    parser.add_argument('--out', help='the icon folder (default assets/art/skate1_cas_icons, or marquee_cas_icons with --set marquee)')
    parser.add_argument('--only-slots', help='build the skater of these slots only (SKATE3_CAS_ONLY_SLOTS): small items pictured alone')
    parser.add_argument('--names', help='picture names: a comma list or a file (default: the PNGs already in --out)')
    parser.add_argument('--size', type=int, default=128, help='picture size in pixels (default 128)')
    parser.add_argument('--from-renders', help='scale the 256 px renders in this folder (<name>.png) into --out; no run')
    parser.add_argument('--exe', default=DEFAULT_EXE, help='the deck viewer (default build/game/.../skate3_deck_viewer.exe)')
    parser.add_argument('--config', help='a config.ini to start from (a scratch copy is changed, never this file)')
    parser.add_argument('--skate3-files', help='SKATE3_FILES for the run')
    parser.add_argument('--skate1-data', help='SKATE1_DATA for the run: the Skate 1 ISO or its extracted folder')
    parser.add_argument('--skate2-data', help='SKATE2_DATA for the run')
    parser.add_argument('--batch', type=int, default=250, help='pictures per run (the command line holds the names)')
    parser.add_argument('--work', help='keep the runs in this folder (default: a temporary folder, removed after)')
    parser.add_argument('--prime', action='store_true',
                        help="each batch's first item pictured twice, the first thrown away (the women's items: the run starts as a man)")
    args = parser.parse_args()
    if not args.out:
        args.out = MARQUEE_OUT if args.set == 'marquee' else DEFAULT_OUT
    os.makedirs(args.out, exist_ok=True)
    if args.from_renders:
        names = read_names(args.names, args.from_renders) if args.names else sorted(
            f[:-4] for f in os.listdir(args.from_renders) if f.endswith('.png') and NAME.match(f[:-4]))
        for name in names:
            save_icon(os.path.join(args.from_renders, name + '.png'), os.path.join(args.out, name + '.png'), args.size)
        print(f'{len(names)} pictures scaled into {args.out}')
        return
    names = read_names(args.names, args.out)
    if not names:
        sys.exit('no picture names: pass --names, or keep the PNGs in --out to render them again')
    if not os.path.isfile(args.exe):
        sys.exit(f'no deck viewer at {args.exe}: build it first (cmake --build --preset game --target skate3_deck_viewer)')
    made = render(args, names)
    print(f'{made} of {len(names)} pictures in {args.out}')
    sys.exit(0 if made == len(names) else 1)


if __name__ == '__main__':
    main()
