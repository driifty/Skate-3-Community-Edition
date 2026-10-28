#!/usr/bin/env python3
"""List the character recipes in the game's marquee.big (pro skaters, specials, AI skaters) for the spawnskater screen.

Read-only. Output: JSON {"skaters": [{"recipe": "eric_koston", "name": "Eric Koston"}], "ai_skaters": [...]}.
INFERRED: which recipes are offered, and in which order, by the native SkaterSpawner is not recovered (the shipped db.big has no
pro_skaters records); this lists every named person recipe (no _prop, z_*, ai_skater_*, tutorial/coach/security/model helpers).
"""
import argparse, json, sys
from pathlib import Path

# INFERRED from the user's retail capture of the Free Play picker (header 'Pro Skaters:' lists Andrew Reynolds ... Coach Frank ... Darren Navarrette
# alphabetically; Alex Chalmers and the specials are not in it).
SKIP = ('z_', 'ai_skater', 'tutorial', 'security', 'big_black', 'cuz', 'deerman', 'lizard', 'sammy', 'mike_prop', 'dem_bones', 'giovanni_reda', 'seb', 'shingo', 'skate_ambassador', 'alex_chalmers')
# Retail spellings seen in the capture (title-casing the recipe name is wrong for these).
SPELLING = {'attiba_jefferson': 'Atiba Jefferson', 'brayden_szafranski': 'Braydon Szafranski', 'colin_mckay': 'Colin McKay', 'darren_navarette': 'Darren Navarrette', 'pj_ladd': 'PJ Ladd'}

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--setup-source', required=True, type=Path)
    ap.add_argument('--game-root', required=True, type=Path)
    ap.add_argument('--out', required=True, type=Path)
    a = ap.parse_args()
    sys.path.insert(0, str(a.setup_source))
    from tools.owned_game.big import BigArchive
    big = BigArchive(a.game_root / 'content/marquee.big')
    names = sorted({e.path.split('/')[-1].rsplit('.', 1)[0] for e in big.entries if '/recipe/marquee/' in e.path and e.path.endswith('.recipe')})
    skaters = [{'recipe': n, 'name': SPELLING.get(n, n.replace('_', ' ').title())} for n in names if not n.endswith('_prop') and not n.startswith(SKIP)]
    ai = [{'recipe': n, 'name': n.replace('_', ' ').title()} for n in names if n.startswith('ai_skater')]
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_text(json.dumps({'skaters': skaters, 'ai_skaters': ai}, indent=1))
    a.out.with_suffix('.txt').write_text(''.join(f"{s['recipe']}|{s['name']}\n" for s in skaters), encoding='utf-8')  # one 'recipe|Name' per line for the C++ host
    print(len(skaters), 'skaters', len(ai), 'ai skaters')

if __name__ == '__main__':
    main()
