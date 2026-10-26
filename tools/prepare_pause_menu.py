#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Prepare ignored pause-menu files from owned BIGs using the existing reader.

Usage: python -B prepare_pause_menu.py RUST_ROOT GAME_DATA NEW_OUTPUT
GAME_DATA contains big/. Output must be a new directory below work/ or private/.
This never modifies game files or the Rust reference.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import sys


def digest(data):
    return hashlib.sha256(data).hexdigest()


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('rust_root',type=Path)
    parser.add_argument('game_data',type=Path)
    parser.add_argument('output',type=Path)
    args=parser.parse_args()
    output=args.output.resolve()
    if output.exists() or not {'work','private'}.intersection(output.parts):
        parser.error('output must be a NEW ignored work/private directory')
    sys.path.insert(0,str(args.rust_root.resolve()))
    from tools.owned_game.big import BigArchive
    records={}
    fonts={'futuraheavy','futurashadow','futuraoverprint','futuraglow'}
    output.mkdir(parents=True)
    for name in ('fedata.big','fedynamic.big','miscboot.big'):
        archive=BigArchive(args.game_data/'big'/name)
        for entry in archive.entries:
            path=entry.path.replace('\\','/')
            lower=path.lower()
            target=None
            if lower.startswith('data/fe/source/') and Path(lower).suffix in {'.apt','.const','.geo','.rx2'}:
                target=Path('authored')/archive.safe_relative(path[len('data/fe/'):])
            elif lower.startswith('data/fe/fonts/') and Path(lower).stem in fonts and Path(lower).suffix in {'.bmpfont','.rx2'}:
                target=Path(path).name
            elif '/languages/english/' in lower and lower.endswith('.bin'):
                if '_histogram_' in lower: target='english-histogram.bin'
                elif '_global_' in lower: target='english-global.bin'
            if target is None: continue
            raw=archive.read(entry)
            target=Path(target)
            destination=output/target
            destination.parent.mkdir(parents=True,exist_ok=True)
            destination.write_bytes(raw)
            records[target.as_posix()]={'archive':name,'entry':path,'bytes':len(raw),'sha256':digest(raw)}
    for suffix in ('.apt','.const','.geo','.rx2'):
        source=output/'authored/source/screens/main'/('core_menu'+suffix)
        shutil.copyfile(source,output/('core_menu'+suffix))
    shutil.copyfile(output/'authored/source/images/buttons/xbox360/buttons.rx2',output/'buttons.rx2')
    for required in ('english-global.bin','english-histogram.bin','futuraheavy.bmpFont',
                     'authored/source/screens/map/challengemap.apt','authored/source/images/map/map1024.rx2'):
        if not (output/required).is_file():raise ValueError('Missing required FE input: '+required)
    (output/'provenance.json').write_text(json.dumps({'schema':1,'files':records},indent=2)+'\n')
    print(f'PAUSE_MENU_ASSETS {len(records)} original files; {sum(r["bytes"] for r in records.values())//1048576} MiB; {output}')


if __name__=='__main__':
    main()
