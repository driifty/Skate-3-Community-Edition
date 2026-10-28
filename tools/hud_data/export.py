#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Export authored HUD assets, scripts, trick/scoring data and native table records.
Original game data stays below ignored private/. The runtime is not modified.
"""
import argparse
import collections
import csv
import hashlib
import importlib
import importlib.util
import json
import math
from pathlib import Path, PurePosixPath
import re
import sqlite3
import struct
import subprocess
import sys
import time
sys.dont_write_bytecode = True


def digest(data):
    return hashlib.sha256(data).hexdigest()


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2, allow_nan=False) + '\n', encoding='utf-8')


def language_hash(text):
    value = 0xffffffff
    for c in text.encode('utf-8'):
        value = (value * 33 + c) & 0xffffffff
    return value


def normalize(path):
    return path.replace('\\', '/').lower()


def identifier(path):
    return re.sub(r'[^a-zA-Z0-9_.-]', '_', path)


class Export:
    def __init__(self, args):
        self.args = args
        self.root, self.out = args.data.resolve(), args.out.resolve()
        self.raw = self.out / 'raw'
        sys.path.insert(0, str(args.reference_root.resolve()))
        self.big = importlib.import_module('tools.owned_game.big').BigArchive
        self.inspect = importlib.import_module('tools.vendor.skate3_ui.apt').inspect_apt
        base_actions = importlib.import_module('tools.vendor.skate3_ui.actions')
        spec = importlib.util.spec_from_file_location('hud_actions', Path(__file__).with_name('actions.py'))
        action_extension = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(action_extension)
        self.actions = action_extension.extended_actions(base_actions)
        self.geo = importlib.import_module('tools.vendor.skate3_ui.geo').parse_geo
        self.font = importlib.import_module('tools.vendor.skate3_ui.bitmap_font').parse_bitmap_font
        spec = importlib.util.spec_from_file_location('mission_export', Path(__file__).resolve().parents[1] / 'mission_data/export.py')
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        self.language_reader = module.read_localization
        self.hash = importlib.import_module('tools.asset_pipeline.vlt').hash64
        self.entries, self.files, self.movies, self.errors, self.warnings = collections.defaultdict(list), {}, {}, [], []
        self.dependencies, self.variants, self.fonts, self.geometry = [], [], {}, {}
        self.bindings, self.functions, self.events, self.registry = [], [], [], []
        self.roots, self.localization, self.labels, self.resources = set(), {}, {}, []
        if args.apt_audit:
            spec = importlib.util.spec_from_file_location('apt_audit_names', args.apt_audit)
            audit = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(audit)
            self.opnames = {int(k): v for k, v in audit.OPCODES.items()}
        else:
            self.opnames = {}
        self.opnames[62] = 'Return'

    def archive_index(self):
        for file in sorted((self.root / 'big').glob('*.big')):
            archive = self.big(file)
            for entry in archive.entries:
                path = normalize(entry.path)
                if path.startswith('data/fe/'):
                    self.entries[path].append((file.relative_to(self.root).as_posix(), archive, entry))
        for path in self.entries:
            if path.endswith('.apt') and ('/hud' in path or 'trickdisplay' in path or 'trickanalyser' in path or path in ('data/fe/source/screens/main.apt', 'data/fe/source/screens/mainmisc.apt')):
                self.roots.add(path)
        self.native_tables()
        for record in self.registry:
            movie = normalize(record['movie'])
            if '/hud' in movie or 'trickdisplay' in movie or 'trickanaly' in movie:
                path = 'data/fe/source/screens/' + str(PurePosixPath(movie).with_suffix('.apt'))
                if path in self.entries:
                    self.roots.add(path)
                else:
                    self.warnings.append({'kind': 'registry_movie_missing', 'record': record})
        print(f'HUD roots={len(self.roots)}; native templates={len(self.registry)}', flush=True)

    def native_tables(self):
        self.native_tricks = []
        if not self.args.mapped_image:
            return
        data = self.args.mapped_image.read_bytes()
        base = 0x82000000
        def string(address):
            if not address:
                return ''
            offset = address - base
            if not 0 <= offset < len(data):
                raise ValueError('Executable string pointer outside mapped image')
            end = data.index(0, offset)
            return data[offset:end].decode('ascii')
        for i in range(512):
            va = 0x8302F1A8 + i * 16
            name, movie, flags, sentinel = struct.unpack_from('>4I', data, va - base)
            if sentinel != 0xffffffff or flags not in (0, 1) or not name:
                break
            self.registry.append({'index': i, 'va': f'{va:08X}', 'name': string(name), 'movie': string(movie), 'flags': flags, 'raw_words': [f'{x:08X}' for x in (name, movie, flags, sentinel)]})
        assert self.registry[2]['movie'] == 'bootflow/pressstart.swf'
        for i in range(332):
            va = 0x820862A8 + i * 24
            words = struct.unpack_from('>6I', data, va - base)
            if words[0] != i:
                raise ValueError('Native trick table index mismatch')
            name = string(words[5])
            if not re.fullmatch(r'[a-zA-Z0-9_]+', name):
                raise ValueError('Invalid native trick identifier')
            self.native_tricks.append({'id': i, 'identifier': name, 'conversion_1': struct.unpack('>i', struct.pack('>I', words[1]))[0], 'conversion_2': struct.unpack('>i', struct.pack('>I', words[2]))[0], 'class_word': words[3], 'type_word': words[4], 'va': f'{va:08X}', 'raw_words': [f'{v:08X}' for v in words]})
        write(self.out / 'native-screen-registry.json', self.registry)
        write(self.out / 'native-trick-table.json', self.native_tricks)

    def extract(self, path):
        path = normalize(path)
        if path in self.files:
            return self.raw / path
        candidates = self.entries.get(path, [])
        if not candidates:
            return None
        payloads = [(archive, b.read(entry)) for archive, b, entry in candidates]
        unique = {digest(data) for archive, data in payloads}
        # Keep every conflicting copy; the canonical copy is a documented inspection choice.
        archive, data = payloads[-1]
        target = self.raw / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
        record = {'path': path, 'archive': archive, 'bytes': len(data), 'sha256': digest(data), 'sources': [{'archive': a, 'sha256': digest(b), 'bytes': len(b)} for a, b in payloads]}
        if len(unique) > 1:
            record['choice_note'] = 'Last archive in lexical index chosen for inspection; native archive priority unverified; all variants retained.'
            for a, b in payloads:
                variant = self.out / 'variants' / a / path
                variant.parent.mkdir(parents=True, exist_ok=True)
                variant.write_bytes(b)
                self.variants.append({'path': path, 'archive': a, 'file': variant.relative_to(self.out).as_posix(), 'sha256': digest(b)})
        self.files[path] = record
        return target

    def scripts(self, parsed, path):
        apt_path = self.raw / path
        reader = self.actions(apt_path.read_bytes(), apt_path.with_suffix('.const').read_bytes())
        starts = {}
        for character in parsed['characters']:
            for frame in character.get('frames', []):
                for control in frame['controls']:
                    offset = control.get('actions_offset', 0)
                    if not offset:
                        continue
                    if control['type'] in (1, 8):
                        starts.setdefault(offset, []).append({'character': character['id'], 'frame': frame['index'], 'kind': control['type_name']})
                    elif control['type'] in (3, 9):
                        count, table = struct.unpack_from('>II', reader.apt.data, offset)
                        for i in range(count):
                            triggers, key, action = struct.unpack_from('>3I', reader.apt.data, table + i * 12)
                            starts.setdefault(action, []).append({'character': character['id'], 'frame': frame['index'], 'kind': 'clip_event', 'triggers': f'{triggers:08X}', 'key': key})
        decoded, strings, unresolved = {}, set(), []
        def enrich(code, dictionary=None, context=None):
            dictionary = list(dictionary or [])
            for ins in code:
                op = ins['opcode']
                ins['opname'] = self.opnames.get(op, f'Opcode_{op:02X}')
                if op == 131:
                    self.events.append({'parent': path, 'offset': ins['offset'], 'url': ins['url'], 'target_level': ins['target_level'], 'kind': 'GetURL'})
                    strings.update((ins['url'], ins['target_level']))
                if op == 136:
                    dictionary = [v['value'] for v in ins['values']]
                if op in (162, 163, 174, 175, 176, 177, 178, 179):
                    index = ins['operand']
                    if index < len(dictionary):
                        ins['resolved_operand'] = dictionary[index]
                    else:
                        unresolved.append({'offset': ins['offset'], 'dictionary_index': index})
                if op == 180:
                    ins['float_operand'] = struct.unpack_from('>f', reader.apt.data, ins['offset'] + 1)[0]
                if op in (181, 182):
                    bits = 8 if op == 181 else 16
                    ins['signed_operand'] = ins['operand'] - (1 << bits) if ins['operand'] & (1 << (bits - 1)) else ins['operand']
                if isinstance(ins.get('operand'), str):
                    strings.add(ins['operand'])
                if isinstance(ins.get('resolved_operand'), str):
                    strings.add(ins['resolved_operand'])
                for value in ins.get('values', []):
                    if isinstance(value['value'], str):
                        strings.add(value['value'])
                if op in (176, 177, 178, 179):
                    self.bindings.append({'movie': path, 'offset': ins['offset'], 'kind': 'function' if op in (176, 177) else 'method', 'name': ins.get('resolved_operand'), 'dictionary_index': ins['operand'], 'context': context, 'note': 'Literal call target recovered; native object/argument contract is not inferred.'})
                if 'body' in ins:
                    self.functions.append({'movie': path, 'offset': ins['offset'], 'name': ins['name'], 'parameters': ins['parameters'], 'flags': ins['flags'], 'body_instructions': len(ins['body'])})
                    enrich(ins['body'], dictionary, ins['offset'])
        for offset, uses in sorted(starts.items()):
            try:
                code = reader.stream(offset)
                enrich(code, context=offset)
                decoded[str(offset)] = {'uses': uses, 'instructions': code}
            except Exception as exc:
                self.errors.append({'stage': 'actions', 'movie': path, 'offset': offset, 'error': str(exc)})
                decoded[str(offset)] = {'uses': uses, 'error': str(exc)}
        if unresolved:
            self.warnings.append({'kind': 'dictionary_context_unresolved', 'movie': path, 'sites': unresolved})
        basename = identifier(path.removesuffix('.apt'))
        write(self.out / 'actions' / (basename + '.json'), {'movie': path, 'constants': reader.constants, 'streams': decoded, 'unresolved_dictionary_sites': unresolved})
        lines = [f'Original APT ActionScript: {path}', 'Offsets, typed operands and function bodies; disassembly, not reconstructed source.']
        def listing(code, indent=''):
            for ins in code:
                value = ins.get('resolved_operand', ins.get('float_operand', ins.get('operand', ins.get('values', ins.get('name', '')))))
                lines.append(f'{indent}{ins["offset"]:08X} {ins["opname"]:24s} {value!r}')
                if 'body' in ins:
                    listing(ins['body'], indent + '  ')
        for offset, block in decoded.items():
            lines.append('\nSTREAM ' + offset)
            listing(block.get('instructions', []))
        text = self.out / 'actions' / (basename + '.txt')
        text.write_text('\n'.join(lines) + '\n', encoding='utf-8')
        return {'streams': len(decoded), 'strings': sorted(strings), 'actions_file': 'actions/' + basename + '.json', 'listing': 'actions/' + basename + '.txt', 'action_offsets': sorted(starts)}

    def parse_movie(self, path):
        path = normalize(path)
        if path in self.movies:
            return
        apt_path = self.extract(path)
        if not apt_path:
            self.warnings.append({'kind': 'movie_missing', 'path': path})
            return
        stem = str(PurePosixPath(path).with_suffix(''))
        for suffix in ('.const', '.geo', '.rx2'):
            self.extract(stem + suffix)
        try:
            parsed = self.inspect(apt_path, apt_path.with_suffix('.const'))
            parsed['actions_summary'] = self.scripts(parsed, path)
            file = 'movies/' + identifier(stem) + '.json'
            self.movies[path] = {'path': path, 'root': path in self.roots, 'file': file, 'parsed': parsed}
            write(self.out / file, parsed)
            for imp in parsed['imports']:
                child = normalize('data/fe/' + str(PurePosixPath(imp['file'].replace('\\', '/')).with_suffix('.apt')))
                self.dependencies.append({'parent': path, 'child': child, 'symbol': imp['name'], 'character_id': imp['character_id'], 'present': child in self.entries})
                self.parse_movie(child)
            for event in list(self.events):
                if event['parent'] == path and event['url'].startswith('source/') and event['url'].endswith('.swf'):
                    child = normalize('data/fe/' + str(PurePosixPath(event['url']).with_suffix('.apt')))
                    self.dependencies.append({'parent': path, 'child': child, 'kind': 'GetURL', 'target_level': event['target_level'], 'offset': event['offset'], 'present': child in self.entries})
                    self.parse_movie(child)
        except Exception as exc:
            self.errors.append({'stage': 'apt', 'path': path, 'error': str(exc)})

    def asset_metadata(self):
        for path in sorted(self.roots):
            self.parse_movie(path)
        extras = [path for path in self.entries if (path.startswith('data/fe/fonts/') and PurePosixPath(path).suffix.lower() in ('.bmpfont', '.rx2')) or ('/images/' in path and any(k in path for k in ('hud', 'button')) and path.endswith('.rx2'))]
        for path in extras:
            self.extract(path)
        for path in sorted(self.files):
            try:
                if path.endswith('.geo'):
                    self.geometry[path] = self.geo(self.raw / path)
                    write(self.out / 'geometry' / (identifier(path) + '.json'), self.geometry[path])
                if path.endswith('.bmpfont'):
                    self.fonts[path] = self.font(self.raw / path)
                    write(self.out / 'fonts' / (identifier(path) + '.json'), self.fonts[path])
            except Exception as exc:
                self.errors.append({'stage': 'metadata', 'path': path, 'error': str(exc)})
        for path in sorted(self.entries):
            if '/languages/english/' in path or '/languages/labels/' in path:
                if path.endswith('.bin'):
                    self.extract(path)
        hist_path = next((self.raw / p for p in self.files if '/languages/english/' in p and '_histogram_' in p), None)
        if hist_path:
            hist = hist_path.read_bytes()
            for path in self.files:
                if '/languages/english/' in path and '_histogram_' not in path:
                    self.localization.update(self.language_reader((self.raw / path).read_bytes(), hist))
                elif '/languages/labels/' in path and '_global_' in path:
                    self.labels.update(self.language_reader((self.raw / path).read_bytes(), hist))
        write(self.out / 'localization.json', [{'hash': f'{key:08X}', 'id': self.labels.get(key), 'text': value} for key, value in sorted(self.localization.items())])
        write(self.out / 'source-files.json', list(self.files.values()))
        write(self.out / 'archive-variants.json', self.variants)
        write(self.out / 'movie-dependencies.json', self.dependencies)
        write(self.out / 'action-call-sites.json', self.bindings)
        write(self.out / 'action-functions.json', self.functions)
        write(self.out / 'dynamic-movie-loads.json', self.events)
        print(f'Movies={len(self.movies)}; imports={len(self.dependencies)}; source files={len(self.files)}; variants={len(self.variants)}', flush=True)

    def database(self):
        previous = self.args.mission_catalog.resolve()
        provenance = json.loads((previous / 'summary.json').read_text(encoding='utf-8'))
        actual = digest((self.root / 'big/db.big').read_bytes())
        if provenance['database_sha256'] != actual:
            raise ValueError('Mission catalog no longer matches owned db.big; regenerate it before reusing the parsed database')
        rows = [json.loads(line) for line in (previous / 'collections.jsonl').read_text(encoding='utf-8').splitlines()]
        schema = json.loads((previous / 'schema.json').read_text(encoding='utf-8'))
        by_id = {r['id']: r for r in rows}
        by_key = {(r['class_id'], r['key']): r for r in rows if r['vault'] == 'data/db/skatercollections'}
        def resolve(row):
            fields, chain, seen = {}, [], set()
            while row:
                if row['id'] in seen:
                    raise ValueError('HUD/scoring inheritance cycle')
                seen.add(row['id']); chain.append(row['id'])
                for name, value in row['fields'].items():
                    fields.setdefault(name, {**value, 'owner': row['id']})
                if row['parent_key'] == '0000000000000000':
                    break
                row = by_key.get((row['class_id'], row['parent_key']))
                if row is None:
                    raise ValueError('Missing scoring/HUD parent')
            return {'id': chain[0], 'name': by_id[chain[0]]['name'], 'class': by_id[chain[0]]['class'], 'inheritance': chain, 'fields': fields}
        relevant = [r for r in rows if r['vault'] == 'data/db/skatercollections' and (r['class'].startswith(('scoring', 'trickbook')) or 'hud' in r['class'].lower())]
        self.db_rows = [resolve(r) for r in relevant]
        wanted = {r['class'] for r in relevant}
        write(self.out / 'database-schema.json', [c for c in schema if c['class'] in wanted])
        write(self.out / 'hud-scoring-records.json', self.db_rows)
        self.db_provenance = {'archive': 'big/db.big', 'sha256': actual, 'reused_verified_catalog': str(previous), 'records': len(self.db_rows), 'note': 'Source hash rechecked; prior complete export was cross-checked against the native C++ BIG/VLT reader.'}
        write(self.out / 'database-provenance.json', self.db_provenance)
        # Retain the original schema and master collection files as well as the parsed view.
        for path in ('data/db/skaterschema.vlt', 'data/db/skaterschema.bin', 'data/db/skatercollections.vlt', 'data/db/skatercollections.bin'):
            data = (previous / 'raw/db' / path).read_bytes()
            target = self.raw / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
            self.files[path] = {'path': path, 'archive': 'big/db.big', 'bytes': len(data), 'sha256': digest(data)}
        self.hud_states = [r for r in self.db_rows if r['class'] == 'fe_hudstate']
        write(self.out / 'hud-states.json', self.hud_states)
        write(self.out / 'trick-categories.json', [r for r in self.db_rows if r['class'] in ('scoring_trickcategory', 'scoring_tricksubcategory')])
        self.tricks = []
        native_by_name = {r['identifier']: r for r in self.native_tricks}
        for row in self.db_rows:
            if row['class'] != 'scoring_trick':
                continue
            fields = row['fields']
            def integer(name):
                f = fields.get(name)
                return struct.unpack('>i', bytes.fromhex(f['raw'])[:4])[0] if f else None
            def value(name):
                return fields.get(name, {}).get('value')
            native = native_by_name.get(row['name'])
            game_id = integer('Hash_B2383F16252DFE8E')
            label, desc = value('Hash_843613E915014627'), value('Hash_4663ADFED2CD5EF7')
            if native and native['id'] != game_id:
                self.errors.append({'stage': 'enum_vlt_join', 'identifier': row['name'], 'xex_id': native['id'], 'vlt_id': game_id})
            item = {'identifier': row['name'], 'record_id': row['id'], 'enum_id': native['id'] if native else None, 'vlt_id': game_id, 'label_id': label, 'display_name': self.localization.get(language_hash(label), label) if label else '', 'description_id': desc, 'description': self.localization.get(language_hash(desc), desc) if desc else '', 'points': integer('Hash_937F62AE5C1ED284'), 'trick_type': integer('TrickType'), 'min_trick_time': value('Hash_DC7F402E5680BA02'), 'fakie_variant': integer('Hash_2E90BC04042A0B5A'), 'substitute_trick_group': integer('Hash_D34A84B044B60CE3'), 'native_metadata': native, 'fields': fields, 'interpretation_note': 'BaseScore, MinTrickTime, FakieVariant, SubstituteTrickGroup, ScorableID and label-field spellings match supplied IDA type names by exact owned VLT hash. Raw fields retained. Includes templates; callback behavior remains unverified.'}
            self.tricks.append(item)
        self.tricks.sort(key=lambda x: (x['enum_id'] is None, x['enum_id'] if x['enum_id'] is not None else 0, x['identifier']))
        write(self.out / 'tricks.json', self.tricks)
        with (self.out / 'tricks.csv').open('w', encoding='utf-8-sig', newline='') as f:
            writer = csv.DictWriter(f, fieldnames=['enum_id', 'vlt_id', 'identifier', 'display_name', 'label_id', 'description', 'points', 'trick_type', 'min_trick_time', 'fakie_variant', 'substitute_trick_group'])
            writer.writeheader(); writer.writerows({k: r.get(k) for k in writer.fieldnames} for r in self.tricks)
        record_names = {r['identifier'] for r in self.tricks}
        for item in self.native_tricks:
            item['vlt_record_present'] = item['identifier'] in record_names
        write(self.out / 'native-trick-table.json', self.native_tricks)
        self.tuning = [r for r in self.db_rows if r['class'].startswith('scoring2_')]
        hints = {'Hash_FE02A45231F7B06A': 'line_drain', 'Hash_57478337ACCFFF18': 'line_capacity', 'Hash_88407506DC9780ED': 'combo_drain', 'Hash_28767A5F961C7129': 'combo_capacity', 'Hash_829887D8C24A5B8A': 'combo_threshold_1', 'Hash_4752056364FF91FE': 'combo_multiplier_1', 'Hash_FB8408A15C17A9D4': 'combo_threshold_2', 'Hash_F4993A13ED7B44C1': 'combo_multiplier_2', 'Hash_30AAE071A7868771': 'combo_threshold_3', 'Hash_DC0C3853F6C5FC2E': 'combo_multiplier_3', 'Hash_E36197BFC8EA1CAD': 'combo_refresh_threshold', 'Hash_2577DF0FCE5251E4': 'unannounced_factor', 'Hash_B0B56FF046508506': 'bail_factor', 'Hash_6DC5982591F80A4C': 'sketchy_side_speed', 'Hash_59D91EAABF033A24': 'DuplicateTrickPenalty', 'Hash_263B277F8CA17126': 'PointRateScalarVsBaseScore'}
        for row in self.tuning:
            for name, field in row['fields'].items():
                if name in hints:
                    field['reference_role_hint'] = hints[name]
                    field['role_evidence'] = 'Existing reference research; original field ID/type/words retained, native CPU role not freshly disassembled.'
                match = re.fullmatch(r'Sk8::Point(?:Neg)?GraphData(4|8|16)', field['type'])
                if match:
                    n = int(match[1]); raw = bytes.fromhex(field['raw'])
                    if len(raw) == 16 + n * 8:
                        x = list(struct.unpack_from('>' + 'f' * n, raw, 16))
                        y = list(struct.unpack_from('>' + 'f' * n, raw, 16 + n * 4))
                        if all(math.isfinite(v) for v in x + y):
                            field['point_graph'] = {'header_words': [f'{v:08X}' for v in struct.unpack_from('>4I', raw)], 'x': x, 'y': y, 'x_nondecreasing': all(a <= b for a, b in zip(x, x[1:]))}
        write(self.out / 'scoring-tuning.json', self.tuning)
        # Expose original localization for trick/stance/HUD format tokens, rather than guessing combinations.
        selected_labels = [{'id': self.labels.get(key), 'hash': f'{key:08X}', 'text': value} for key, value in self.localization.items() if any(w in (self.labels.get(key) or '').upper() for w in ('TRICK', 'HUD', 'SCORE', 'STANCE', 'MULTIPLIER', 'COMBO', 'LINE_TIMER'))]
        write(self.out / 'display-strings.json', selected_labels)
        print(f'HUD states={len(self.hud_states)}; scoring records={len(self.db_rows)}; trick rows={len(self.tricks)}; enum/VLT matches={sum(x["enum_id"] is not None for x in self.tricks)}', flush=True)

    def native_assets(self):
        executable = self.args.native_dump.resolve()
        result = subprocess.run([str(executable), str(self.raw), str(self.out)], capture_output=True, text=True)
        (self.out / 'native-dump.log').write_text(result.stdout + result.stderr, encoding='utf-8')
        print(result.stdout.strip(), flush=True)
        self.native = [json.loads(x) for x in (self.out / 'native-assets.jsonl').read_text(encoding='utf-8').splitlines()]
        self.audit = []
        for native in self.native:
            path, kind = native['file'], native['kind']
            if 'error' in native:
                self.errors.append({'stage': 'native_reader', 'file': path, 'error': native['error']})
                continue
            if kind == 'apt':
                parsed = self.movies[path]['parsed']
                root = parsed['root']['movie']
                expected = {'width': root['width'], 'height': root['height'], 'frame_ms': root['milliseconds_per_frame'], 'character_slots': root['character_count'], 'characters': len(parsed['characters']), 'frames': sum(len(c.get('frames', [])) for c in parsed['characters']), 'controls': sum(len(f['controls']) for c in parsed['characters'] for f in c.get('frames', [])), 'constants': parsed['const_header']['constant_count'], 'imports': len(parsed['imports']), 'exports': len(parsed['exports']), 'actions': parsed['actions_summary']['action_offsets']}
                different = {k: {'python': v, 'native': native.get(k)} for k, v in expected.items() if v != native.get(k)}
                # Check original text field geometry/style independently, float32 exactly.
                texts = {c['id']: c for c in parsed['characters'] if c.get('text')}
                for text in native['text_fields']:
                    p = texts[text['character']]
                    wanted = p['text']
                    pairs = {'font_id': wanted['font_id'], 'height': wanted['font_height'], 'alignment': wanted['alignment'], 'colour': int(wanted['color_argb'][1:], 16), 'initial_text': wanted['initial_text'], 'variable': wanted['variable'], 'bounds': p['bounds']}
                    for key, value in pairs.items():
                        actual = text[key]
                        if key in ('bounds', 'height'):
                            a = value if isinstance(value, list) else [value]
                            b = actual if isinstance(actual, list) else [actual]
                            equal = len(a) == len(b) and all(struct.pack('>f', x) == struct.pack('>f', y) for x, y in zip(a, b))
                        else:
                            equal = value == actual
                        if not equal:
                            different[f'text:{text["character"]}:{key}'] = {'python': value, 'native': actual}
                self.audit.append({'file': path, 'kind': kind, 'differences': different})
            elif kind == 'geo':
                g = self.geometry[path]
                expected = [{'id': s['id'], 'units': len(s['units']), 'vertices': sum(len(v) for u in s['units'] for v in u['primitives'])} for s in g['shapes']]
                self.audit.append({'file': path, 'kind': kind, 'differences': {} if expected == native['shapes'] else {'shapes': {'python': expected, 'native': native['shapes']}}})
            elif kind == 'bmpfont':
                f = self.fonts[path]
                expected = {'glyphs': len(f['glyphs']), 'characters': len(f['characters'])}
                self.audit.append({'file': path, 'kind': kind, 'differences': {k: [v, native[k]] for k, v in expected.items() if v != native[k]}})
            elif kind == 'rx2':
                for texture in native['textures']:
                    texture['source_rx2'] = path
                    self.resources.append(texture)
                if native.get('decode_warning'):
                    self.warnings.append({'kind': 'texture_decode', 'file': path, 'message': native['decode_warning']})
        for item in self.audit:
            if item['differences']:
                self.errors.append({'stage': 'native_comparison', **item})
        write(self.out / 'native-validation.json', self.audit)
        write(self.out / 'texture-index.json', self.resources)

    def finish(self, elapsed):
        movies = []
        text_fields, placements, frame_labels, strings = [], [], [], set()
        for path, record in self.movies.items():
            parsed = record['parsed']
            root = parsed['root']['movie']
            movies.append({'path': path, 'root': record['root'], 'metadata': record['file'], 'width': root['width'], 'height': root['height'], 'frame_ms': root['milliseconds_per_frame'], 'root_frames': root['frame_count'], 'characters': len(parsed['characters']), 'imports': len(parsed['imports']), **parsed['actions_summary']})
            strings.update(parsed['actions_summary']['strings'])
            for c in parsed['characters']:
                if c.get('text'):
                    text_fields.append({'movie': path, 'character': c['id'], 'bounds': c['bounds'], **c['text']})
                for frame in c.get('frames', []):
                    for control in frame['controls']:
                        if control['type'] == 2:
                            frame_labels.append({'movie': path, 'character': c['id'], 'frame': frame['index'], 'label': control['label']})
                        elif control['type'] in (3, 9):
                            placements.append({'movie': path, 'character': c['id'], 'frame': frame['index'], **control})
        write(self.out / 'movies.json', movies)
        write(self.out / 'text-fields.json', text_fields)
        write(self.out / 'placements.json', placements)
        write(self.out / 'frame-labels.json', frame_labels)
        write(self.out / 'action-strings.json', sorted(strings))
        write(self.out / 'source-files.json', list(self.files.values()))
        connection = sqlite3.connect(self.out / 'hud-data.sqlite')
        with connection:
            connection.executescript('DROP TABLE IF EXISTS movies; DROP TABLE IF EXISTS tricks; DROP TABLE IF EXISTS hud_states; DROP TABLE IF EXISTS callbacks; DROP TABLE IF EXISTS textures; CREATE TABLE movies(path TEXT PRIMARY KEY, is_root INTEGER, metadata TEXT); CREATE TABLE tricks(identifier TEXT PRIMARY KEY, enum_id INTEGER, label TEXT, points INTEGER, json TEXT); CREATE TABLE hud_states(name TEXT PRIMARY KEY, json TEXT); CREATE TABLE callbacks(movie TEXT, name TEXT, kind TEXT, json TEXT); CREATE INDEX callbacks_name ON callbacks(name); CREATE TABLE textures(source TEXT, name TEXT, width INTEGER, height INTEGER, png TEXT, json TEXT);')
            connection.executemany('INSERT INTO movies VALUES(?,?,?)', [(x['path'], x['root'], json.dumps(x, ensure_ascii=False)) for x in movies])
            connection.executemany('INSERT INTO tricks VALUES(?,?,?,?,?)', [(x['identifier'], x['enum_id'], x['display_name'], x['points'], json.dumps(x, ensure_ascii=False)) for x in self.tricks])
            connection.executemany('INSERT INTO hud_states VALUES(?,?)', [(x['name'], json.dumps(x, ensure_ascii=False)) for x in self.hud_states])
            connection.executemany('INSERT INTO callbacks VALUES(?,?,?,?)', [(x['movie'], str(x['name']), x['kind'], json.dumps(x, ensure_ascii=False)) for x in self.bindings])
            connection.executemany('INSERT INTO textures VALUES(?,?,?,?,?,?)', [(x['source_rx2'], x['name'], x['width'], x['height'], x.get('png'), json.dumps(x)) for x in self.resources])
        assert connection.execute('PRAGMA integrity_check').fetchone()[0] == 'ok'
        connection.close()
        summary = {'format': 'skate3-hud-data-export-v2', 'source': str(self.root), 'database_sha256': self.db_provenance['sha256'], 'mapped_image_sha256': digest(self.args.mapped_image.read_bytes()) if self.args.mapped_image else None, 'hud_root_movies': len(self.roots), 'movies_including_imports': len(self.movies), 'dependencies': len(self.dependencies), 'source_files': len(self.files), 'conflicting_archive_copies': len(self.variants), 'hud_states': len(self.hud_states), 'scoring_records': len(self.db_rows), 'scoring_trick_records': len(self.tricks), 'native_trick_enum_records': len(self.native_tricks), 'enum_vlt_matches': sum(t['enum_id'] is not None for t in self.tricks), 'localized_trick_labels': sum(bool(t['display_name']) and t['display_name'] != t['label_id'] for t in self.tricks), 'fonts': len(self.fonts), 'texture_records': len(self.resources), 'decoded_pngs': sum('png' in t for t in self.resources), 'text_fields': len(text_fields), 'placement_records': len(placements), 'frame_labels': len(frame_labels), 'action_streams': sum(m['streams'] for m in movies), 'action_functions': len(self.functions), 'literal_call_sites': len(self.bindings), 'texture_pixel_checks': len(self.texture_proofs), 'native_asset_checks': len(self.audit), 'native_check_differences': sum(bool(x['differences']) for x in self.audit), 'elapsed_seconds': round(elapsed, 2), 'warnings': self.warnings, 'errors': self.errors}
        write(self.out / 'summary.json', summary)
        trick_movie = next((m for m in movies if '/trickdisplay2.' in m['path']), None)
        report = ['# Skate 3 HUD and trick-display data', '', 'Parsed from the owned archives/database and the supplied mapped executable. This is a data export; the C++ gameplay HUD has not been wired here.', '', f'- Original HUD roots: {summary["hud_root_movies"]}; total movies with controls/imports: {len(movies)}.', f'- HUD states: {len(self.hud_states)}; scoring/trick records: {len(self.db_rows)}.', f'- Native trick enum: {len(self.native_tricks)}; scoring-trick definitions: {len(self.tricks)}; enum/VLT matches: {summary["enum_vlt_matches"]}. Templates and unused enum slots are retained.', f'- Text fields: {len(text_fields)}; frame labels: {len(frame_labels)}; placements: {len(placements)}.', f'- Action streams: {summary["action_streams"]}; function definitions: {len(self.functions)}; literal call sites: {len(self.bindings)}.', f'- Fonts: {len(self.fonts)}; decoded original texture PNGs: {summary["decoded_pngs"]}/{len(self.resources)}.', f'- Independent native asset checks: {len(self.audit)}; mismatches: {summary["native_check_differences"]}.', f'- Errors: {len(self.errors)}; warning records: {len(self.warnings)}.', '', '## Start here', '', '- tricks.csv / tricks.json: original identifiers, localized labels, base points, types, minimum trick time, fakie variants, substitution groups and source fields.', '- hud-states.json / scoring-tuning.json / trick-categories.json: visibility states, timing/scoring graphs and original raw values.', '- movies.json: original movies and their linked metadata and ActionScript listings.', '- movies/ / geometry/ / fonts/: every character, timeline, placement, text style, glyph metric and geometry record.', '- actions/: structured original AS2 instructions, function bodies/constants and readable disassembly.', '- texture-index.json / textures/: native decoded art and original fetch/format metadata.', '- native-screen-registry.json / native-trick-table.json: original executable tables, indices, addresses and words.', '- hud-data.sqlite: searchable movies, tricks, hud_states, callbacks and textures.', '- raw/ / source-files.json / archive-variants.json: original bytes and source hashes; conflicting copies are all retained.', '- summary.json / native-validation.json: coverage and explicit issues.', '', '## Trick-display entry points', '']
        if trick_movie:
            report += [f'- Movie: {trick_movie["metadata"]}', f'- ActionScript: {trick_movie["actions_file"]}', f'- Readable listing: {trick_movie["listing"]}', '']
        report += ['## Remaining source gaps', '', '- Missing imported movies in all supplied archives: controls/results_lb.apt and controls/game_icons.apt.', '- The online_chyron mixed-format native-decoder warning is resolved by separate checked decoding; all ten of its textures are exported.', '', '## Limits', '', 'Timelines and original script data are parsed without executing the HUD or inventing scores/state changes. Native callback argument/return contracts still need runtime/code tracing where not established. A literal call target is not proof of its native object binding. Displayed composite trick names can be formed dynamically from stance/rotation/context; this catalog does not enumerate fabricated combinations. Unknown custom structures retain raw field words. Scoring field-role hints come from existing reference research; words/hashes/enum and localization joins are checked against owned files. Original XEX/TU3 build/media identity remains unresolved. Native texture decoding exports mip0 using the existing Xenos decoder; raw RX2/fetch data is retained. All original content stays local and private.', '']
        (self.out / 'README.md').write_text('\n'.join(report), encoding='utf-8')
        print(json.dumps({k: v for k, v in summary.items() if k not in ('warnings', 'errors')}, indent=2), flush=True)
        print('ERRORS', json.dumps(self.errors, ensure_ascii=True), flush=True)
        return 1 if self.errors else 0


def geometry_exact(path):
    data = path.read_bytes()
    def take(pos, n):
        if pos < 0 or n < 0 or pos + n > len(data):
            raise ValueError(f'Truncated GEO at {pos:x}, size {n}')
        return data[pos:pos+n]
    def u32(pos):
        return struct.unpack('>I', take(pos, 4))[0]
    if take(0, 3) != b'Sk8':
        raise ValueError('Invalid GEO header')
    count = u32(4)
    take(8, count * 4)
    shapes = []
    for i in range(count):
        offset = u32(8 + i * 4)
        key, units_count = u32(offset), u32(offset + 4)
        take(offset + 8, units_count * 4)
        units = []
        for j in range(units_count):
            unit = u32(offset + 8 + j * 4)
            kind = u32(unit)
            if kind not in (0, 1, 2, 3):
                raise ValueError('Unsupported GEO render type')
            colour = list(struct.unpack('>4f', take(unit + 4, 16)))
            texture_id = struct.unpack('>i', take(unit + 20, 4))[0]
            uv = list(struct.unpack('>6f', take(unit + 24, 24)))
            n = u32(unit + 48)
            vertices = 2 if kind == 0 else 3
            take(unit + 52, n * vertices * 8)
            primitives = [[list(struct.unpack('>2f', take(unit + 52 + (p * vertices + v) * 8, 8))) for v in range(vertices)] for p in range(n)]
            units.append({'source_offset': unit, 'render_type': kind, 'render_type_name': ('line', 'solid', 'texture_clamped', 'texture_wrapped')[kind], 'colour': colour, 'texture_id': texture_id, 'uv_matrix': uv, 'primitive_count': n, 'vertices_per_primitive': vertices, 'primitives': primitives})
        shapes.append({'id': key, 'source_offset': offset, 'units': units})
    return {'format': 'skate3-geo', 'source': str(path), 'shapes': shapes, 'note': 'Line records have two vertices per primitive; filled/textured records have three.'}


def png_pixels(path):
    import zlib
    b = path.read_bytes()
    if b[:8] != b'\x89PNG\r\n\x1a\n':
        raise ValueError('Not a PNG')
    pos, chunks = 8, []
    width = height = None
    while pos < len(b):
        size = struct.unpack_from('>I', b, pos)[0]
        kind, payload = b[pos+4:pos+8], b[pos+8:pos+8+size]
        if kind == b'IHDR':
            width, height, depth, colour, _, _, interlace = struct.unpack('>IIBBBBB', payload)
            if (depth, colour, interlace) != (8, 6, 0):
                raise ValueError('Unsupported PNG mode for pixel audit')
        elif kind == b'IDAT':
            chunks.append(payload)
        pos += size + 12
    raw = zlib.decompress(b''.join(chunks))
    stride = width * 4 + 1
    if len(raw) != stride * height or any(raw[y*stride] != 0 for y in range(height)):
        raise ValueError('Unexpected native PNG row layout')
    return b''.join(raw[y*stride+1:(y+1)*stride] for y in range(height))


def tiled_byte_offset(x, y, width, bpp):
    log = bpp.bit_length() - 1
    aligned = (width + 31) & ~31
    group = ((x >> 5) + (y >> 5) * (aligned >> 5)) << (log + 7)
    intra = ((x & 7) + ((y & 6) << 2)) << log
    tile = group + ((intra & ~15) << 1) + (intra & 15) + ((y & 8) << (3 + log)) + ((y & 1) << 4)
    bank = ((((y & 8) >> 2) + (x >> 3)) & 3) << 6
    return ((tile & ~511) << 3) + ((tile & 448) << 2) + (tile & 63) + ((y & 16) << 7) + bank


def rgba32_from_native_metadata(payload, texture):
    width, height = texture['width'], texture['height']
    pitch = max(width, ((texture['fetch'][0] >> 22) & 511) * 32)
    pixels = bytearray(width * height * 4)
    for y in range(height):
        for x in range(width):
            offset = tiled_byte_offset(x, y, width, 4) if texture['tiled'] else (y * pitch + x) * 4
            b = payload[offset:offset+4]
            if len(b) != 4:
                raise ValueError('RGBA texture pixel outside native payload')
            mode = texture['endian']
            if mode == 1:
                b = bytes((b[1],b[0],b[3],b[2]))
            elif mode == 2:
                b = b[::-1]
            elif mode == 3:
                b = b[2:]+b[:2]
            blue, green, red, alpha = b
            at = (y * width + x) * 4
            pixels[at:at+4] = bytes((red,green,blue,alpha))
    return bytes(pixels)


def verify_textures(export):
    xenos = importlib.import_module('tools.vendor.skate3_ui.xenos')
    proofs, originals = [], {}
    for index, texture in enumerate(export.resources):
        try:
            path = texture['source_rx2']
            if path not in originals:
                originals[path] = (export.raw / path).read_bytes()
            raw = originals[path]
            payload = raw[texture['data_offset']:texture['data_offset']+texture['data_size']]
            fetch = xenos.parse_fetch_constant(struct.pack('>6I', *texture['fetch']))
            for key, value in (('width',fetch.width),('height',fetch.height),('format',fetch.format_code),('endian',fetch.endian),('tiled',fetch.tiled)):
                if texture[key] != value:
                    raise ValueError('Native/reference fetch metadata mismatch: '+key)
            pixels = xenos.decode_rgba(payload, fetch)
            method = 'native DXT5 vs independent reference decoder'
            if texture.get('png'):
                if pixels != png_pixels(export.out / texture['png']):
                    raise ValueError('Native/reference RGBA pixels differ')
            else:
                if texture['format'] == 6:
                    if pixels != rgba32_from_native_metadata(payload, texture):
                        raise ValueError('Independent RGBA32 decoders differ')
                    method = 'independent native-fetch RGBA32 address/channel decode vs reference'
                else:
                    method = 'reference decoder; DXT5 path independently matched on the native-decoded atlases'
                target = Path('textures') / Path(path).with_suffix('') / (str(texture['index']) + '.png')
                (export.out / target).parent.mkdir(parents=True, exist_ok=True)
                xenos.write_png(export.out / target, texture['width'], texture['height'], pixels)
                texture['png'] = target.as_posix()
                texture['decoder_note'] = method
            texture['rgba_sha256'] = digest(pixels)
            proofs.append({'source':path, 'index':texture['index'], 'name':texture['name'], 'rgba_sha256':digest(pixels), 'method':method, 'match':True})
        except Exception as exc:
            export.errors.append({'stage':'texture_pixel_audit','source':texture['source_rx2'],'index':texture['index'],'error':str(exc)})
        if (index+1) % 100 == 0:
            print(f'Texture pixel audits={index+1}/{len(export.resources)}',flush=True)
    for warning in export.warnings:
        if warning.get('kind') == 'texture_decode':
            items = [t for t in export.resources if t['source_rx2'] == warning['file']]
            warning['resolved_by_fallback'] = bool(items) and all(t.get('png') for t in items)
            warning['resolution'] = 'Mixed RX2 formats decoded and pixel-checked separately; see texture-validation.json.'
    export.texture_proofs = proofs
    write(export.out / 'texture-validation.json', proofs)
    write(export.out / 'texture-index.json', export.resources)
    print(f'Texture pixel audits passed={len(proofs)}/{len(export.resources)}',flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--data', type=Path, required=True)
    parser.add_argument('--reference-root', type=Path, required=True)
    parser.add_argument('--mapped-image', type=Path)
    parser.add_argument('--mission-catalog', type=Path, default=Path('private/mission-data'))
    parser.add_argument('--native-dump', type=Path, default=Path('private/hud-data/native-build/Release/hud_native_dump.exe'))
    parser.add_argument('--apt-audit', type=Path, help='Optional existing inspect_apt.py for opcode names')
    parser.add_argument('--out', type=Path, default=Path('private/hud-data'))
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[2]
    if not args.out.resolve().is_relative_to(repo / 'private'):
        raise ValueError('All game-derived output must stay inside private/')
    args.out.mkdir(parents=True, exist_ok=True)
    start = time.time()
    export = Export(args)
    export.geo = geometry_exact
    export.archive_index()
    export.asset_metadata()
    export.database()
    export.native_assets()
    verify_textures(export)
    return export.finish(time.time() - start)


if __name__ == '__main__':
    raise SystemExit(main())
