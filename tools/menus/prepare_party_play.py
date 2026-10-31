#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Copy the Party Play front end from the extracted skate 3 DLC (its data folder) into the ignored work/retail-ui tree.

Party Play's movies and strings are not in the base game: TU3 registers the screens (PartyPlay -> partyplay/partyplay.swf,
PartyPlayPress_Start -> partyplay/partyplay_start.swf) and the FEPartyPlay natives, the DLC ships the art and text.
Copies (read-only on the source):
  data/fe/source/screens/partyplay/*                       -> work/retail-ui/authored/source/screens/partyplay/
  data/fe/languages/english/LANGUAGE_English_play_*.BIN     -> work/retail-ui/english-dlc_play.bin
  data/fe/languages/english/LANGUAGE_English_HISTOGRAM_*.BIN -> work/retail-ui/english-dlc_play-histogram.bin
The deck viewer looks keys up in the base strings first, then in these (their own histogram).
Usage: python tools/menus/prepare_party_play.py [DLC_DATA]
"""
import argparse
import shutil
from pathlib import Path


def main():
    repo = Path(__file__).resolve().parents[2]
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('dlc_data', type=Path, nargs='?', default=repo.parent / 'skate 3 map file/work/skate3_dlc_agpark/raw/data')
    a = ap.parse_args()
    out = repo / 'work/retail-ui'
    screens = a.dlc_data / 'fe/source/screens/partyplay'
    if not screens.is_dir():
        raise SystemExit(f'no Party Play movies in {screens}')
    target = out / 'authored/source/screens/partyplay'
    target.mkdir(parents=True, exist_ok=True)
    copied = 0
    for path in sorted(screens.iterdir()):
        if path.suffix.lower() in ('.apt', '.const', '.geo', '.rx2'):
            shutil.copyfile(path, target / path.name)
            copied += 1
    english = a.dlc_data / 'fe/languages/english'
    for path in sorted(english.glob('*.BIN')):
        name = 'english-dlc_play-histogram.bin' if '_HISTOGRAM_' in path.name.upper() else 'english-dlc_play.bin'
        shutil.copyfile(path, out / name)
        copied += 1
    print('PARTY_PLAY_ASSETS', copied, 'files ->', out)


if __name__ == '__main__':
    main()
