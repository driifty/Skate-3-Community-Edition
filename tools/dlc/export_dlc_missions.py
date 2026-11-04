#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Export each Skate 3 DLC package's challenges in the base mission export's format (read only on game data).

Input per package (private/mission-data/dlc/<package>/, written by tools/mission_data/export_dlc.py): collections.jsonl, raw/db
(the package's vaults), localization-english.json, locators.json; plus the package BIG itself for the trigger volumes of its
mission streams (data/content/missions/<id>/cSim_*.xsf) and world streams.
Output per package (same folder): missions.json, missions.csv, missions/<id>-<key>.json, triggers.json, logic/ (+ logic-index.json),
map-listings.json, progression.json, objectives.json, stategraphs.json (the DLC-owned records only), validation.json.

The schema is the base one because the base functions build it: tools/mission_data/export.py derive() (mission index and detail
files), export_logic() (Lua source / bytecode files), mission_volumes() (trigger shapes) and the reference readers they use. Nothing
in the base export changes. How it is done:
  - rows = the base export's collections.jsonl + the package's rows, so a DLC challenge inherits its retail template and objectives
    from the base banks exactly as the base export resolves them (derive's same-vault-first, then main-bank policy);
  - DLC field names are normalised to the base export's names by field id (export_dlc.py has no XEX name image, so e.g.
    Hash_6B0BD2BAE508B742 there is Description here); key / parent names likewise;
  - export_logic runs on the package's rows (heaps = the package's raw vault .bin files) and writes logic/ into the package folder;
    logic files a DLC detail inherits from the base export are copied there too, so every `logic/source/*.lua` path in a detail
    file resolves against the package folder;
  - tObjectiveDefinition text slots get `localized_strings_at_offsets` from the package's English strings, then the base ones
    (export.main does the same for the base export);
  - derive() runs in a scratch folder over base + package rows and only the package's own `challenges` are kept.
"""
import argparse
import collections
import csv
import importlib
import importlib.util
import json
import re
import shutil
import struct
import sys
import tempfile
from pathlib import Path
sys.dont_write_bytecode = True

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
NATIVE = REPO.parent
spec = importlib.util.spec_from_file_location('mission_export', REPO / 'tools/mission_data/export.py')
export = importlib.util.module_from_spec(spec)
spec.loader.exec_module(export)


def read_rows(path):
    with path.open(encoding='utf-8') as f:
        return [json.loads(line) for line in f]


def is_hash(name):
    return not name or name.startswith('Hash_')


class Shim(export.Catalog):
    """An export.Catalog without its constructor (which re-extracts db.big): just the attributes derive / export_logic read."""

    def __init__(self, vlt, output):
        self.vlt, self.output = vlt, output
        self.lookup, self.classes, self.rows, self.errors, self.logic = {}, {}, [], [], []
        self.locators, self.triggers, self.localization, self._heaps = [], [], {}, {}
        self.shape_warnings = []


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--catalog', type=Path, default=REPO / 'private/mission-data', help='the base export (export.py output)')
    ap.add_argument('--dlc-root', type=Path, default=REPO / 'private/mission-data/dlc', help='export_dlc.py output (one folder per package)')
    ap.add_argument('--xenia', type=Path, default=NATIVE.parent / 'xbox modding/Skate_3_DLC_(Xenia)/0000000000000000/454108E6/00000002')
    ap.add_argument('--reference-root', type=Path, default=NATIVE / 'skate 3 recomp')
    ap.add_argument('--data', type=Path, default=NATIVE / 'skate 3 data/game/data', help='base game data (content/world*.big names)')
    ap.add_argument('--only', default='')
    a = ap.parse_args()
    dlc_root = a.dlc_root.resolve()
    if not dlc_root.is_relative_to(REPO / 'private'):
        raise ValueError('Game-derived exports must stay under the checkout private/ directory')
    reference = a.reference_root.resolve()
    sys.path.insert(0, str(reference))
    sys.path.insert(0, str(reference / 'tools/world-stream-inspect'))
    vlt = importlib.import_module('tools.asset_pipeline.vlt')
    volumes_reader = importlib.import_module('tools.asset_pipeline.map_volumes')
    arenas = importlib.import_module('arenas')

    base_rows = read_rows(a.catalog / 'collections.jsonl')
    base_ids = {r['id'] for r in base_rows}
    field_names, key_names, names = {}, {}, {}
    for r in base_rows:
        key_names.setdefault(r['key'], r['name'])
        for k, v in ((r['class_id'], r['class']), (r['key'], r['name']), (r['parent_key'], r['parent_name'])):
            if not is_hash(v):
                names.setdefault(int(k, 16), v)
        for fname, f in r['fields'].items():
            field_names.setdefault(f['field_id'], fname)
            if not is_hash(fname):
                names.setdefault(int(f['field_id'], 16), fname)
            if not is_hash(f.get('type', '')):
                names.setdefault(int(f['type_id'], 16), f['type'])
    classes = {int(c['class_id'], 16): None for c in json.loads((a.catalog / 'schema.json').read_text(encoding='utf-8'))}
    base_language = {int(k, 16): v for k, v in json.loads((a.catalog / 'localization-english.json').read_text(encoding='utf-8')).items()}
    base_locators = json.loads((a.catalog / 'locators.json').read_text(encoding='utf-8'))
    # world streams that exist: base content/world<Stream>.big and every DLC package's data/content/world/stream/<Stream>/
    shipped = {p.stem[len('world'):].lower() for p in (a.data / 'content').glob('worldDIST_*.big')}
    for package in dlc_root.glob('*/package.json'):
        shipped.update(w.lower() for w in json.loads(package.read_text(encoding='utf-8')).get('worlds', []))

    summary = []
    for bank in sorted(dlc_root.glob('*/collections.jsonl')):
        pkg_dir = bank.parent
        pkg = pkg_dir.name
        if a.only and pkg not in a.only.split(','):
            continue
        rows = read_rows(bank)
        renamed = 0
        for r in rows:
            if r['id'] in base_ids:
                raise ValueError('DLC record id collides with a base id: ' + r['id'])
            if is_hash(r['parent_name']) and r['parent_key'] in key_names:
                r['parent_name'] = key_names[r['parent_key']]
            if is_hash(r['name']) and r['key'] in key_names:
                r['name'] = key_names[r['key']]
            fields = {}
            for fname, f in r['fields'].items():
                name = field_names.get(f['field_id'], fname)
                renamed += name != fname
                fields[name] = f
            r['fields'] = fields
            for k, v in ((r['class_id'], r['class']), (r['key'], r['name']), (r['parent_key'], r['parent_name'])):
                if not is_hash(v):
                    names.setdefault(int(k, 16), v)
        language = {int(k, 16): v for k, v in json.loads((pkg_dir / 'localization-english.json').read_text(encoding='utf-8')).items()}
        merged_language = dict(base_language)
        merged_language.update(language)  # the package's own strings first (prepare_district: DLC setdefault after base; the keys do not overlap in the data)
        overlap = sorted(k for k in language if k in base_language and base_language[k] != language[k])

        # ---- logic (Lua) of the package's own rows, written into the package folder
        c = Shim(vlt, pkg_dir)
        c.lookup = names
        c.classes = classes
        for vault in sorted({r['vault'] for r in rows}):
            stem = pkg_dir / 'raw/db' / vault
            c._heaps[vault] = vlt.vault(stem)[1]
        c.rows = rows
        c.export_logic()
        dlc_logic = list(c.logic)
        for r in rows:  # export.main adds the localized text slots of tObjectiveDefinition values after scan_assets
            for f in r['fields'].values():
                for value in (f['value'] if isinstance(f['value'], list) else [f['value']]):
                    if isinstance(value, dict) and 'strings_at_offsets' in value:
                        value['localized_strings_at_offsets'] = {o: merged_language.get(export.text_hash(t), t) if t else '' for o, t in value['strings_at_offsets'].items()}

        # ---- trigger volumes of every stream in the package BIG (mission streams and world streams), as export.spatial_data
        bigs = sorted((a.xenia / pkg).glob('*.big'))
        triggers, warnings, arena_inventory = [], [], []
        for big in bigs:
            for group, stream, asset_id, data in arenas.big_arenas(big):
                arena_inventory.append({'archive': big.name, 'group': group, 'stream': stream, 'asset_id': export.hx(asset_id), 'sha256': export.sha(data), 'size': len(data)})
                for volume in export.mission_volumes(data, volumes_reader, warnings):
                    volume.update(archive=big.name, group=group, stream=stream, arena=export.hx(asset_id))
                    triggers.append(volume)
        export.dump(pkg_dir / 'triggers.json', triggers)
        export.dump(pkg_dir / 'simulation-arenas.json', arena_inventory)
        export.dump(pkg_dir / 'spatial-validation-warnings.json', warnings)

        # ---- derive over base + package rows in a scratch folder; keep the package's challenges
        locators = dedupe_locators(json.loads((pkg_dir / 'locators.json').read_text(encoding='utf-8')))
        with tempfile.TemporaryDirectory() as scratch:
            d = Shim(vlt, Path(scratch))
            d.lookup, d.classes, d.localization = names, classes, merged_language
            d.rows = base_rows + rows
            d.locators = base_locators + locators
            d.triggers = triggers
            d.logic = dlc_logic
            stats = export.derive(d)
            own = {r['id'] for r in rows}
            missions = [m for m in json.loads((Path(scratch) / 'missions.json').read_text(encoding='utf-8')) if m['record_id'] in own]
            out_missions = pkg_dir / 'missions'
            if out_missions.is_dir():
                shutil.rmtree(out_missions)
            out_missions.mkdir()
            for m in missions:
                shutil.copyfile(Path(scratch) / m['detail'], pkg_dir / m['detail'])
            for name in ('objectives.json', 'progression.json', 'stategraphs.json', 'map-listings.json'):
                records = json.loads((Path(scratch) / name).read_text(encoding='utf-8'))
                export.dump(pkg_dir / name, [x for x in records if x['id'] in own])
            references = [json.loads(line) for line in (Path(scratch) / 'references.jsonl').read_text(encoding='utf-8').splitlines()]
            with (pkg_dir / 'references.jsonl').open('w', encoding='utf-8') as f:
                for ref in references:
                    if ref['source'] in own:
                        f.write(json.dumps(ref, ensure_ascii=False) + '\n')
            inheritance = json.loads((Path(scratch) / 'inheritance.json').read_text(encoding='utf-8'))
            export.dump(pkg_dir / 'inheritance.json', {'chains': [x for x in inheritance['chains'] if x['record'] in own],
                                                       'ambiguous_cross_bank_parents': [x for x in inheritance['ambiguous_cross_bank_parents'] if x['record'] in own],
                                                       'missing_parents': [x for x in inheritance['missing_parents'] if x['record'] in own], 'policy_note': inheritance['policy_note']})
        export.dump(pkg_dir / 'missions.json', missions)
        with (pkg_dir / 'missions.csv').open('w', encoding='utf-8-sig', newline='') as f:
            writer = csv.DictWriter(f, fieldnames=['id', 'title', 'description', 'template', 'world', 'world_stream', 'locator', 'time_limit', 'objective_count', 'trigger_count', 'detail'])
            writer.writeheader()
            writer.writerows({k: r.get(k) for k in writer.fieldnames} for r in missions)

        # ---- logic files a detail references that came from the base export: copy them beside the package's own
        copied = 0
        for m in missions:
            detail = json.loads((pkg_dir / m['detail']).read_text(encoding='utf-8'))
            for section in [detail['definition'], detail['global_data']] + detail['local_data'] + detail['objectives']:
                for f in (section or {}).get('fields', {}).values():
                    for rel in f.get('logic', []):
                        target = pkg_dir / rel
                        if not target.is_file():
                            source = a.catalog / rel
                            if not source.is_file():
                                raise ValueError('logic file missing in both exports: ' + rel)
                            target.parent.mkdir(parents=True, exist_ok=True)
                            shutil.copyfile(source, target)
                            copied += 1
        report = validate(pkg_dir, missions, rows, base_rows, base_locators, locators, triggers, shipped)
        info = {'package': pkg, 'missions': len(missions), 'renamed_fields': renamed, 'dlc_logic_files': len(dlc_logic), 'base_logic_files_copied': copied,
                'trigger_volumes': len(triggers), 'shape_warnings': len(warnings), 'string_overlap_with_base': len(overlap), 'derive': {k: v for k, v in stats.items() if k != 'classes'},
                'validation': {k: v for k, v in report.items() if k != 'issues'}, 'errors': c.errors}
        export.dump(pkg_dir / 'validation.json', report)
        export.dump(pkg_dir / 'missions-summary.json', info)
        summary.append(info)
        print(json.dumps({k: info[k] for k in ('package', 'missions', 'trigger_volumes', 'dlc_logic_files', 'base_logic_files_copied', 'validation')}), flush=True)
    export.dump(dlc_root / 'missions-summary.json', summary)
    # Validation findings are data facts (validation.json); only decode errors fail the run.
    return 1 if any(s['errors'] for s in summary) else 0


def dedupe_locators(locators):
    """export_dlc.py keeps one copy of a locator found in the global .rx2, its .loc twin and the stream _Sim.loc when the matrices
    round to the same 4 decimals; the .loc text has 6 significant decimals, so a value on a rounding boundary splits (two Danny
    Way locators, otl_dwmc_01_gap_01_locator and otl_dwmc_02_locator: same position, 146.58255004882812 vs 146.58255). Keep the
    first (.rx2-first order of export_dlc.py) of copies whose matrices agree within 1e-4; really different transforms stay."""
    kept = []
    for v in locators:
        same = [k for k in kept if k['district'].lower() == v['district'].lower() and k['locator'].lower() == v['locator'].lower()
                and all(abs(x - y) <= 1e-4 for rx, ry in zip(k['matrix'], v['matrix']) for x, y in zip(rx, ry))]
        if not same:
            kept.append(v)
    return kept


def validate(pkg_dir, missions, rows, base_rows, base_locators, locators, triggers, shipped):
    """The checks tools/mission_data/prepare_district.py makes on each mission it packs, run against the package folder (the
    paths it would read if the package folder were its --catalog): signup extent, own_the_spots local data, a single start
    locator in the world stream, objective Lua sources equal to their logic/source files, teleport exits (local-data heap,
    exit world and locator, entry volume), and which volumes are point-query boxes. Also: is the mission's world stream shipped
    in any archive (base content/world*.big or a DLC package)?"""
    issues, stats = [], collections.Counter()
    world_rows = {}
    for r in base_rows + rows:
        if r['class'] == 'world':
            world_rows.setdefault(r['key'], r)

    def world_field(row, field_id):
        seen = set()
        while row and row['key'] not in seen:
            seen.add(row['key'])
            for f in row['fields'].values():
                if f.get('field_id') == field_id:
                    return f.get('value')
            row = world_rows.get(row.get('parent_key'))
        return None
    all_locators = base_locators + locators
    for m in missions:
        d = json.loads((pkg_dir / m['detail']).read_text(encoding='utf-8'))
        g = (d.get('global_data') or {}).get('fields', {})
        # prepare_district --all-worlds packs a mission with a world stream (or an own_the_spots / tutorial template); the rest are
        # bank templates / defaults and are reported as info only.
        selected = bool(m['world_stream']) or m['template'] in ('own_the_spots', 'tutorial')
        stats['selected_by_prepare_district' if selected else 'templates_not_selected'] += 1
        severity = 'error' if selected else 'info'
        if not d.get('global_data'):
            issues.append({'id': m['id'], 'severity': severity, 'issue': 'no global data'})
            continue
        signup = g.get('Hash_8022BA64CB8E431D', {}).get('value')
        if not isinstance(signup, (int, float)):
            issues.append({'id': m['id'], 'severity': severity, 'issue': 'missing authored signup extent (prepare_district raises)'})
        stats['challenge_type_' + str(g.get('ChallengeType', {}).get('value', {}).get('u32_words', ['none'])[0])] += 1
        if m['template'] == 'own_the_spots':
            local = (d['local_data'] or [{'fields': {}}])[0]['fields']
            vals = [local.get('PointRequirement', {}).get('value'), local.get('KilledItScore', {}).get('value')]
            if not all(isinstance(v, (int, float)) and v >= 0 for v in vals):
                issues.append({'id': m['id'], 'severity': severity, 'issue': 'own_the_spots requirements missing'})
        located = [v for v in m['location_matches'] if v['district'] == m['world_stream']]
        stats['start_locator_single' if len(located) == 1 else 'start_locator_none' if not located else 'start_locator_ambiguous'] += 1
        if m['world_stream'] and m['world_stream'].lower() not in shipped:
            stats['world_stream_not_shipped'] += 1
            issues.append({'id': m['id'], 'severity': severity, 'issue': f'world stream {m["world_stream"]} ({m["world"]}) is in no base or DLC archive: the challenge is unreachable; exclude it'})
        elif len(located) != 1 and m['world_stream']:
            issues.append({'id': m['id'], 'severity': 'warning', 'issue': f'{len(located)} start locators in {m["world_stream"]} for {m["locator"]!r} (packed without a start position)'})
        for obj in d['objectives']:
            if obj['class'] != 'challenge_objective':
                continue
            field = obj['fields'].get('Hash_E13D9C326E4D98D5', {})
            value = field.get('value', {})
            source = value.get('source', '') if isinstance(value, dict) else ''
            if source:
                paths = [pkg_dir / name for name in field.get('logic', []) if name.startswith('logic/source/')]
                if paths and any(p.is_file() and p.read_bytes() == source.encode('utf-8') for p in paths):
                    stats['verified_source_payloads'] += 1
                else:
                    issues.append({'id': m['id'], 'severity': severity, 'issue': 'objective source not in logic/source (prepare_district asserts)', 'objective': obj['id']})
        local_fields = (d.get('local_data') or [{'fields': {}}])[0]['fields']
        exits = local_fields.get('TeleportExitLocation', {}).get('value') or []
        volumes = list(d['triggers'])
        if exits:
            stats['teleports'] += 1
            try:
                heap = (pkg_dir / 'raw/db/data/db/challenge_local_data' / (m['id'] + '.bin')).read_bytes()
                _, key, _, pointer, _ = struct.unpack('>QQQII', bytes.fromhex(exits[0]['raw_hex']))
                locator = heap[pointer:heap.index(0, pointer)].decode('utf-8')
                target = world_rows.get(f'{key:016X}')
                stream = world_field(target, '2A655E8A29C1F642') if target else None
                found = [v for v in all_locators if stream and v['district'].lower() == stream.lower() and v['locator'].lower() == locator.lower()]
                trigger = bytes.fromhex(local_fields['TeleporterTrigger']['value']['raw_hex'])
                volume_id = trigger[8:16].hex()
                in_detail = any(v['id'] == volume_id for v in volumes)
                in_index = [v for v in triggers if v['id'] == volume_id]
                if not in_detail and len(in_index) == 1:
                    volumes.append(in_index[0])
                ok = bool(target and found and (in_detail or len(in_index) == 1))
                stats['teleports_resolved' if ok else 'teleports_unresolved'] += 1
                if not ok:
                    issues.append({'id': m['id'], 'severity': severity, 'issue': 'teleport exit unresolved', 'world': target['name'] if target else f'{key:016X}', 'stream': stream, 'locator': locator,
                                   'locator_found': bool(found), 'volume': volume_id, 'volume_in_detail': in_detail, 'volume_in_triggers_json': len(in_index)})
            except Exception as exc:
                issues.append({'id': m['id'], 'severity': severity, 'issue': f'teleport decode failed: {exc}'})
        for v in volumes:
            shape = v.get('shape', {})
            stats['point_query_boxes' if shape.get('kind') == 'box' and v.get('shape_matches_aabb') is True and shape.get('fatness', 0) == 0 else 'unsupported_volumes'] += 1
        stats['triggers'] += len(volumes)
    return {'missions': len(missions), 'counts': dict(stats), 'errors': sum(i['severity'] == 'error' for i in issues), 'warnings': sum(i['severity'] == 'warning' for i in issues), 'issues': issues}


if __name__ == '__main__':
    raise SystemExit(main())
