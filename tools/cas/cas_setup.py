#!/usr/bin/env python3
"""Prepare Create-A-Skater for the deck viewer: the CAC catalogue, its menu tree and the default skater's profile.

Read-only on the game data. Uses the old recomp project's customiser (tools/asset_pipeline/customisation_catalog.py,
customisation_native.py, customisation_worker.py menu_index / default_profile). Writes (private, game-derived):
  private/customisation/{catalog.json, native.json, source/...}   the worker's cache (cas_build.py reads it)
  private/menu/cas_menu.json                                      the menu tree the CreateSkaterScreen shows
  private/cas/profile.json                                        the player's selections (kept when it exists)
Run with the old project's venv: "skate 3 recomp/target/package-venv/Scripts/python.exe" -B tools/cas/cas_setup.py
"""
import argparse, json, sys
from pathlib import Path


def main():
    repo = Path(__file__).resolve().parents[2]
    ap = argparse.ArgumentParser()
    ap.add_argument('--setup-source', type=Path, default=repo.parent / 'skate 3 recomp/target/release-packages/20261024-200354-6868/setup-source')
    ap.add_argument('--game-root', type=Path, default=repo.parent / 'skate 3 data/game')
    a = ap.parse_args()
    sys.path.insert(0, str(a.setup_source))
    from tools.asset_pipeline import customisation_catalog, customisation_worker
    report = customisation_catalog.prepare(a.game_root, repo / 'private/customisation')
    catalog = json.loads((repo / 'private/customisation/catalog.json').read_text())
    native = json.loads((repo / 'private/customisation/native.json').read_text())
    menu = customisation_worker.menu_index(catalog, native)
    (repo / 'private/menu').mkdir(parents=True, exist_ok=True)
    (repo / 'private/menu/cas_menu.json').write_text(json.dumps(menu), encoding='utf-8')
    profile = repo / 'private/cas/profile.json'
    profile.parent.mkdir(parents=True, exist_ok=True)
    if not profile.exists():
        profile.write_text(json.dumps(customisation_worker.default_profile(), indent=1), encoding='utf-8')
    flat = repo / 'private/cas/profile.txt'  # the deck viewer edits this one (cas_build.py reads either form)
    if not flat.exists():
        data = json.loads(profile.read_text())
        rows = [f"select	{k}	{v['asset_id']}	{v['material_id']}" for k, v in data['selections'].items() if v]
        rows += [f'scalar	morphs.{k}	{v}' for k, v in data.get('morphs', {}).items()]
        rows += [f"scalar	{k}	{data[k]}" for k in ('truck', 'wheel') if k in data]
        rows += [f"posture	{data.get('posture', 0)}"] + [f'{k}	{data[k]}' for k in ('skin', 'beard') if k in data]
        flat.write_text('\n'.join(rows) + '\n', encoding='utf-8')
    # The same tree flattened for the C++ screen: page <id> <parent> <label> <kind> [args], kinds: menu | select <slot> <asset>
    # <material> | none <slot> | skin <value> | beard <value> | posture <index> | scalar <key> <min> <max> <initial> <step> | note <text>.
    lines, counter = [], [0]

    def walk(page, parent):
        counter[0] += 1
        me = counter[0]
        kind = ['menu']
        if 'note' in page:
            kind = ['note', page['note']]
        elif 'scalar' in page:
            kind = ['scalar', page['scalar'], str(page['minimum']), str(page['maximum']), str(page['initial']), str(page['step'])]
        elif 'patch' in page:
            patch = page['patch']
            if 'selections' in patch:
                slot, value = next(iter(patch['selections'].items()))
                kind = ['none', slot] if value is None else ['select', slot, value['asset_id'], value['material_id']]
            elif 'skin' in patch:
                kind = ['skin', str(patch['skin'])]
            elif 'beard' in patch:
                kind = ['beard', str(patch['beard'])]
            elif 'posture' in patch:
                kind = ['posture', str(patch['posture'])]
        lines.append('\t'.join(['page', str(me), str(parent), page['label']] + kind))
        for child in page['children']:
            walk(child, me)
    walk(menu, 0)
    (repo / 'private/menu/cas_menu.txt').write_text('\n'.join(lines) + '\n', encoding='utf-8')
    print('catalog', report['component_slots'], 'slots', report['model_variants'], 'models;', 'menu pages', len(lines))


if __name__ == '__main__':
    main()
