#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Read-only mission/database export from owned Skate 3 data.

Uses the existing reference BIG/VLT/arena readers without modifying their tree.
All game-derived outputs must remain below this checkout's ignored private/.
Unknown structures keep original relocated words and original vault files.
"""
import argparse
import collections
import csv
import functools
import hashlib
import importlib
import json
import math
from pathlib import Path
import re
import sqlite3
import struct
import sys
import time
import xml.etree.ElementTree as ET
sys.dont_write_bytecode = True


def sha(data):
    return hashlib.sha256(data).hexdigest()


def dump(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2, allow_nan=False) + '\n', encoding='utf-8')


def hx(value):
    return f'{value:016X}'


def ascii_strings(data):
    return {m[:-1].decode('ascii') for m in re.findall(rb'[A-Za-z_][A-Za-z0-9_:./ \\-]{1,180}\x00', bytes(data))}


class Catalog:
    def __init__(self, root, output, reference, image):
        self.root, self.output, self.reference = root, output, reference
        sys.path.insert(0, str(reference))
        self.big_module = importlib.import_module('tools.owned_game.big')
        self.vlt = importlib.import_module('tools.asset_pipeline.vlt')
        self.hash = functools.lru_cache(maxsize=None)(self.vlt.hash64)
        self.lookup, self.classes, self.rows, self.errors = {}, {}, [], []
        self.vaults, self.payloads, self.script_index, self.archive_index = [], [], [], []
        self._heaps = {}
        self.unsupported_archives = []
        self.shape_warnings = []
        self.db = self.big_module.BigArchive(root / 'big/db.big')
        self.raw_root = output / 'raw/db'
        for entry in self.db.entries:
            raw = self.db.read(entry)
            destination = self.raw_root / entry.path
            destination.parent.mkdir(parents=True, exist_ok=True)
            destination.write_bytes(raw)
            self.payloads.append({'archive': 'big/db.big', 'path': entry.path, 'size': len(raw), 'sha256': sha(raw)})
        self.dbroot = self.raw_root / 'data/db'
        candidates = set()
        for report in self.dbroot.rglob('*summaryreport.txt'):
            text = report.read_text(encoding='utf-8')
            for cls, key in re.findall(r'/([^/\r\n]+)\.class/([^\r\n]+)\.xml', text):
                candidates.update((cls, key))
        for binary in self.dbroot.rglob('*.bin'):
            candidates.update(ascii_strings(binary.read_bytes()))
        if image and image.is_file():
            candidates.update(ascii_strings(image.read_bytes()))
        for s in sorted(candidates):
            if s and s.isascii():
                self.lookup.setdefault(self.hash(s), s)
        sv, sb, exports = self.vlt.vault(self.dbroot / 'skaterschema')
        for _, kind, size, at in exports:
            if kind != 0x2A7895AC4A876152:
                continue
            key, reserve, count, defs, static_size, static, layout = self.vlt.unpack('QIIIIII', sv, at)
            fields = {}
            for i in range(count):
                fk, typ, offset, size, maximum, flags, alignment = self.vlt.unpack('QQHHHBB', sb, defs + i * 24)
                fields[fk] = {'key': fk, 'type': typ, 'offset': offset, 'size': size, 'maximum': maximum, 'flags': flags, 'alignment_log2': alignment}
            self.classes[key] = {'key': key, 'reserve': reserve, 'fields': fields, 'static_size': static_size, 'static_offset': static, 'layout': layout}
        print(f'Database files={len(self.payloads)}; schema classes={len(self.classes)}; candidate names={len(self.lookup)}', flush=True)

    def name(self, value):
        return self.lookup.get(value, 'Hash_' + hx(value)) if value else ''

    @staticmethod
    def string(heap, pointer):
        if not pointer:
            return ''
        if not 0 <= pointer < len(heap):
            raise ValueError(f'string pointer {pointer:x} outside {len(heap):x} bytes')
        end = heap.find(b'\0', pointer)
        if end < 0:
            raise ValueError(f'unterminated string at {pointer:x}')
        return bytes(heap[pointer:end]).decode('utf-8', errors='replace')

    def parse_vaults(self):
        for file in sorted(self.dbroot.rglob('*.vlt')):
            if file.stem == 'skaterschema':
                continue
            vault = file.relative_to(self.raw_root).with_suffix('').as_posix()
            try:
                cv, cb, exports = self.vlt.vault(file.with_suffix(''))
                self._heaps[vault] = cb
                count_before = len(self.rows)
                pending = []
                for export_id, kind, export_size, at in exports:
                    if kind != 0xAD303B8F42B3307E:
                        continue
                    key, cls, parent, reserve, pad, count, ntypes, typeslen, layout, pad2 = self.vlt.unpack('QQQIIIHHII', cv, at)
                    if export_size < 48 + typeslen * 8 + count * 16:
                        raise ValueError('collection export shorter than entry table')
                    schema = self.classes[cls]['fields']
                    fields = {}
                    def value(fkey, data, pos, inline=False):
                        definition = schema[fkey]
                        is_array = bool(definition['flags'] & 1)
                        storage_size = 8 if is_array else (4 if inline else definition['size'])
                        raw = self.vlt.take(data, pos, storage_size)
                        field = {'key': fkey, 'type': definition['type'], 'raw': raw.hex().upper(), 'size': definition['size'], 'offset': pos, 'storage': 'inline' if inline else ('layout' if data is cb and layout and pos == layout + definition['offset'] else 'pointer')}
                        if is_array:
                            field['array'] = self.vlt.array_items(data, pos, definition['size'], definition['alignment_log2'])
                        if self.name(definition['type']) == 'EA::Reflection::Text':
                            raws = field['array']['items'] if is_array else [field['raw']]
                            for item in raws:
                                text = self.string(cb, int(item[:8], 16))
                                if text and text.isascii():
                                    self.lookup.setdefault(self.hash(text), text)
                        fields[fkey] = field
                    if layout:
                        for fk, definition in schema.items():
                            if definition['flags'] & 2:
                                value(fk, cb, layout + definition['offset'])
                    entries = at + 48 + typeslen * 8
                    for i in range(count):
                        pos = entries + i * 16
                        fk, pointer, ti, node_flags, entry_flags = self.vlt.unpack('QIHBB', cv, pos)
                        definition = schema[fk]
                        inline = definition['size'] <= 4 and not definition['flags'] & 1
                        value(fk, cv if inline else cb, pos + 8 if inline else pointer, inline)
                        fields[fk].update(type_index=ti, node_flags=node_flags, entry_flags=entry_flags)
                    pending.append({'vault': vault, 'key': key, 'class_key': cls, 'parent_key': parent, 'export_offset': at, 'export_id': hx(export_id), 'fields': fields})
                self.rows.extend(pending)
                self.vaults.append({'vault': vault, 'collections': len(pending), 'vlt_sha256': sha(file.read_bytes()), 'bin_sha256': sha(file.with_suffix('.bin').read_bytes())})
            except Exception as exc:
                self.errors.append({'stage': 'vault', 'source': vault, 'error': str(exc)})
        print(f'Parsed vaults={len(self.vaults)}; collections={len(self.rows)}; errors={len(self.errors)}', flush=True)

    def value(self, typ, raw, heap):
        t = self.name(typ)
        b = bytes.fromhex(raw)
        if t == 'EA::Reflection::Text':
            return self.string(heap, int(raw[:8], 16))
        if t == 'Sk8::Challenge::tLocationID' and len(b) >= 4:
            return {'locator': self.string(heap, struct.unpack_from('>I', b)[0]), 'pointer': struct.unpack_from('>I', b)[0]}
        if t in ('LuaState::tCompiledLua', 'Sk8::Challenge::tObjectiveDefinition') and len(b) >= 12:
            pointer = struct.unpack_from('>I', b)[0]
            result = {'raw_hex': raw, 'source_pointer': pointer, 'source': self.string(heap, pointer) if pointer else ''}
            if t == 'Sk8::Challenge::tObjectiveDefinition' and len(b) >= 20:
                result['strings_at_offsets'] = {str(i): self.string(heap, struct.unpack_from('>I', b, i)[0]) for i in (12, 16)}
                result['string_roles'] = 'Pointers decoded; exact native role of the two text slots is not verified.'
            return result
        scalar = t.removeprefix('EA::Reflection::')
        if scalar == 'Bool':
            return bool(b[0])
        formats = {'Float': 'f', 'Double': 'd', 'Int8': 'b', 'UInt8': 'B', 'Int16': 'h', 'UInt16': 'H', 'Int32': 'i', 'UInt32': 'I', 'Int64': 'q', 'UInt64': 'Q'}
        if scalar in formats:
            f = formats[scalar]
            n = struct.calcsize('>' + f)
            x = struct.unpack('>' + f, b[:n])[0]
            return x if not isinstance(x, float) or math.isfinite(x) else {'nonfinite': str(x), 'bits': raw[:n * 2]}
        if t in ('Attrib::RefSpec', 'AttribSysUtils::tVaultedRefSpec') and len(b) >= 24:
            cls, key, extra = struct.unpack('>QQQ', b[:24])
            result = {'class_id': hx(cls), 'class': self.name(cls), 'key': hx(key), 'name': self.name(key), 'extra': hx(extra)}
            if t == 'AttribSysUtils::tVaultedRefSpec' and len(b) >= 32:
                result['vault'] = self.string(heap, struct.unpack_from('>I', b, 24)[0])
                result['trailing_word'] = struct.unpack_from('>I', b, 28)[0]
            return result
        if t.startswith('Attrib::Gen::ClassRefSpec_'):
            cls = t.removeprefix('Attrib::Gen::ClassRefSpec_')
            return {'class': cls, 'class_id': hx(self.hash(cls)), 'key': hx(struct.unpack_from('>Q', b)[0]), 'name': self.name(struct.unpack_from('>Q', b)[0]), 'u64_words': [hx(struct.unpack_from('>Q', b, i)[0]) for i in range(0, len(b) - 7, 8)]}
        dims = {'Vector2': 2, 'Vector3': 3, 'Vector4': 4, 'FloatColour': 4, 'Matrix': 16}
        tail = t.split('::')[-1]
        if tail in dims and len(b) >= dims[tail] * 4:
            v = list(struct.unpack('>' + 'f' * dims[tail], b[:dims[tail] * 4]))
            if all(math.isfinite(x) for x in v):
                return v
        result = {'raw_hex': raw}
        if len(b) % 4 == 0:
            result['u32_words'] = list(struct.unpack('>' + 'I' * (len(b) // 4), b))
        if len(b) % 8 == 0:
            result['u64_words'] = [hx(struct.unpack_from('>Q', b, i)[0]) for i in range(0, len(b), 8)]
        if t == 'Sk8::Challenge::tVisualEditorData' and len(b) == 80 and result['u32_words'][0] == 0:
            # TU3 AddVisualIndicator 82D4F7C4 passes +0x18 as the location record.
            result['locator'] = self.string(heap, result['u32_words'][6])
        return result

    def finalize(self):
        for row in self.rows:
            row.update(class_id=hx(row.pop('class_key')), key=hx(row['key']), parent_key=hx(row['parent_key']))
            row['class'] = self.name(int(row['class_id'], 16))
            row['name'] = self.name(int(row['key'], 16))
            row['parent_name'] = self.name(int(row['parent_key'], 16))
            row['id'] = row['vault'] + '::' + row['class_id'] + '/' + row['key']
            fields = {}
            heap = self._heaps[row['vault']]
            for key, field in row['fields'].items():
                typ = field['type']
                field.update(field_id=hx(key), type_id=hx(typ), type=self.name(typ))
                field.pop('key')
                if 'array' in field:
                    field['value'] = [self.value(typ, raw, heap) for raw in field['array']['items']]
                    field['array']['count'] = len(field['array']['items'])
                else:
                    field['value'] = self.value(typ, field['raw'], heap)
                fields[self.name(key)] = field
            row['fields'] = fields
        dump(self.output / 'schema.json', [{'class': self.name(key), 'class_id': hx(key), 'static_size': c['static_size'], 'fields': [{'name': self.name(fk), **{k: (hx(v) if k in ('key', 'type') else v) for k, v in f.items()}, 'type_name': self.name(f['type'])} for fk, f in c['fields'].items()]} for key, c in self.classes.items()])
        dump(self.output / 'vaults.json', self.vaults)
        with (self.output / 'collections.jsonl').open('w', encoding='utf-8') as f:
            for row in self.rows:
                f.write(json.dumps(row, ensure_ascii=False, allow_nan=False) + '\n')
        print('Decoded collection values and preserved raw words', flush=True)

    def scan_assets(self):
        self.language_payloads = []
        extensions = {'.lua', '.stategraph', '.xml', '.txt', '.abin', '.bin', '.vlt'}
        for file in sorted(self.root.rglob('*.big')):
            relative = file.relative_to(self.root).as_posix()
            try:
                archive = self.big_module.BigArchive(file)
                self.archive_index.append({'archive': relative, 'size': archive.file_size, 'index_sha256': sha(archive.metadata), 'entries': [{'path': e.path, 'stored_size': e.stored_size, 'decoded_size': e.unpacked_size, 'compression': e.compression} for e in archive.entries]})
                if relative == 'big/db.big':
                    continue
                for entry in archive.entries:
                    path = entry.path.lower()
                    language = '/languages/english/' in path or '/languages/labels/' in path
                    script = any(s in path for s in ('/script/', '/stream/', '/challenge', '/progression', '/mission')) and Path(path).suffix in extensions
                    if not (script or language):
                        continue
                    data = archive.read(entry)
                    destination = self.output / 'raw/assets' / relative / entry.path
                    destination.parent.mkdir(parents=True, exist_ok=True)
                    destination.write_bytes(data)
                    item = {'archive': relative, 'path': entry.path, 'file': destination.relative_to(self.output).as_posix(), 'size': len(data), 'sha256': sha(data)}
                    if language:
                        self.language_payloads.append((path, data))
                    else:
                        item['format'] = 'lua51-bytecode' if data.startswith(b'\x1bLua') else 'text' if b'\0' not in data else 'binary'
                        if item['format'] == 'text':
                            text = data.decode('utf-8', errors='replace')
                            item['identifiers'] = sorted(set(re.findall(r'\b(?:[A-Za-z_][\w]*\.)+[A-Za-z_]\w*', text)))
                        else:
                            item['strings'] = sorted(ascii_strings(data))
                        self.script_index.append(item)
            except Exception as exc:
                if str(exc) == 'not an EB BIG archive':
                    self.unsupported_archives.append({'archive': relative, 'size': file.stat().st_size, 'reason': str(exc), 'note': 'This file was inventoried, not interpreted as EB v3; no mission data is claimed from it.'})
                else:
                    self.errors.append({'stage': 'archive', 'source': relative, 'error': str(exc)})
        dump(self.output / 'archive-index.json', self.archive_index)
        dump(self.output / 'script-index.json', self.script_index)
        self.localization = {}
        hist = next((data for name, data in self.language_payloads if '/english/' in name and '_histogram_' in name), None)
        if hist:
            for name, data in self.language_payloads:
                if '/english/' in name and '_histogram_' not in name and data[:4] == b'\0\x90\x03\0':
                    self.localization.update(read_localization(data, hist))
        dump(self.output / 'localization-english.json', {f'{k:08X}': v for k, v in self.localization.items()})
        print(f'Archive indexes={len(self.archive_index)}; scripts/configs={len(self.script_index)}; English strings={len(self.localization)}', flush=True)

    def export_logic(self):
        scripts = []
        for row in self.rows:
            heap = self._heaps[row['vault']]
            for field_name, field in row['fields'].items():
                values = field['array']['items'] if 'array' in field else [field['raw']]
                for index, raw in enumerate(values):
                    b = bytes.fromhex(raw)
                    candidates = []
                    if field['type'] in ('LuaState::tCompiledLua', 'Sk8::Challenge::tObjectiveDefinition') and len(b) >= 12:
                        pointer = struct.unpack_from('>I', b)[0]
                        if pointer:
                            text = self.string(heap, pointer)
                            if text:
                                candidates.append(('source', text.encode('utf-8'), pointer))
                    if field['type'] == 'Attrib::Blob' and len(b) == 8:
                        size, pointer = struct.unpack('>II', b)
                        payload = self.vlt.take(heap, pointer, size) if size else b''
                        if payload.startswith(b'\x1bLua'):
                            candidates.append(('bytecode', bytes(payload), pointer))
                    field_scripts = []
                    for kind, data, pointer in candidates:
                        digest = sha(data)
                        stem = self.output / 'logic' / kind / digest
                        stem.parent.mkdir(parents=True, exist_ok=True)
                        path = stem.with_suffix('.lua' if kind == 'source' else '.luac')
                        path.write_bytes(data)
                        result = {'collection': row['id'], 'field': field_name, 'array_index': index if 'array' in field else None, 'source_offset': pointer, 'kind': kind, 'file': path.relative_to(self.output).as_posix(), 'sha256': digest, 'size': len(data)}
                        if kind == 'bytecode':
                            try:
                                parser = Lua51(data)
                                parsed = parser.parse()
                                dump(stem.with_suffix('.json'), parsed)
                                stem.with_suffix('.txt').write_text(lua_listing(parsed), encoding='utf-8')
                                result['decoded'] = True
                            except Exception as exc:
                                result['decoded'] = False
                                self.errors.append({'stage': 'lua', 'source': row['id'] + ':' + field_name, 'error': str(exc)})
                        else:
                            result['identifiers'] = sorted(set(re.findall(rb'\b(?:[A-Za-z_]\w*\.)+[A-Za-z_]\w*', data)))
                            result['identifiers'] = [x.decode('ascii') for x in result['identifiers']]
                        scripts.append(result)
                        field_scripts.append(result['file'])
                    if field_scripts:
                        field.setdefault('logic', []).extend(field_scripts)
        self.logic = scripts
        dump(self.output / 'logic-index.json', scripts)
        print(f'Logic references={len(scripts)}; unique payloads={len({s["sha256"] for s in scripts})}', flush=True)

    def spatial_data(self):
        sys.path.insert(0, str(self.reference / 'tools/world-stream-inspect'))
        arenas = importlib.import_module('arenas')
        volumes = importlib.import_module('tools.asset_pipeline.map_volumes')
        self.triggers, self.locators = [], []
        mission_locators = []
        mission_splines = []
        counts = collections.Counter()
        self.arena_inventory = []
        archives = [self.root / 'content/missions.big'] + sorted((self.root / 'content').glob('world*.big'))
        for archive in archives:
            if not archive.is_file():
                continue
            try:
                for group, stream, asset_id, data in arenas.big_arenas(archive):
                    entries = arenas.entries(data)
                    kinds = collections.Counter(f'{entry[5]:08X}' for entry in entries)
                    counts.update(kinds)
                    self.arena_inventory.append({'archive': archive.relative_to(self.root).as_posix(), 'group': group, 'stream': stream, 'asset_id': hx(asset_id), 'sha256': sha(data), 'size': len(data), 'types': dict(kinds)})
                    for volume in mission_volumes(data, volumes, self.shape_warnings):
                        volume.update(archive=archive.relative_to(self.root).as_posix(), group=group, stream=stream, arena=hx(asset_id))
                        self.triggers.append(volume)
                    if archive.name == 'missions.big':
                        if '00EB0009' in kinds:  # challenge StartLocation / spawn slots (not only FTL)
                            try:
                                for locator in location_records(data):
                                    locator.update(archive=archive.relative_to(self.root).as_posix(), group=group,
                                                   stream=stream, arena=hx(asset_id))
                                    mission_locators.append(locator)
                            except ValueError as exc:
                                self.errors.append({'stage': 'mission_locators', 'source': group, 'error': str(exc)})
                        # Spline-only mission arenas are valid and can own VisualIndicators.
                        try:
                            for spline in spline_records(data):
                                spline.update(group=group,stream=stream,arena=hx(asset_id))
                                mission_splines.append(spline)
                        except ValueError as exc:
                            self.errors.append({'stage': 'mission_splines', 'source': group, 'error': str(exc)})
            except Exception as exc:
                self.errors.append({'stage': 'spatial', 'source': str(archive), 'error': str(exc)})
        for file in sorted((self.root / 'content/global_locators').rglob('*.rx2')):
            data = file.read_bytes()
            try:
                for locator in location_records(data):
                    locator.update(source=file.relative_to(self.root).as_posix(), district=file.parent.name, source_sha256=sha(data))
                    self.locators.append(locator)
            except Exception as exc:
                self.errors.append({'stage': 'locators', 'source': str(file), 'error': str(exc)})
        dump(self.output / 'triggers.json', self.triggers)
        dump(self.output / 'locators.json', self.locators)
        dump(self.output / 'mission-locators.json', mission_locators)
        dump(self.output / 'mission-splines.json', mission_splines)
        dump(self.output / 'simulation-arenas.json', self.arena_inventory)
        print(f'Simulation arenas={len(self.arena_inventory)}; trigger volumes={len(self.triggers)}; location records={len(self.locators)}', flush=True)


def mission_volumes(data, reader, warnings):
    sections = reader._sections(data)
    for base, _, size, _, _, kind in sections:
        if kind != 0x00EB0019:
            continue
        if base + size > len(data) or size < 20:
            raise ValueError('Truncated mission volume set')
        magic, count, count2, items, strings = struct.unpack_from('>5I', data, base)
        if magic != 0x46DB86E5 or count != count2 or items + count * 240 > size:
            raise ValueError('Invalid mission volume set header')
        for index in range(count):
            at = base + items + index * 240
            matrix = list(struct.unpack_from('>16f', data, at))
            lo = list(struct.unpack_from('>3f', data, at + 64))
            hi = list(struct.unpack_from('>3f', data, at + 80))
            link_guid, instance_id = struct.unpack_from('>QQ', data, at + 176)
            group, link, name_offset = struct.unpack_from('>III', data, at + 216)
            name = reader._cstring(data, base + name_offset, base + size)
            item = {'id': f'{instance_id:016x}', 'instance_id': f'{instance_id:016x}', 'link_guid': f'{link_guid:016x}', 'name': reader.short_name(name), 'full_name': name, 'group_kind': reader.group_of(group), 'group_word': group, 'aabb': {'min': lo, 'max': hi}, 'matrix': [matrix[k:k+4] for k in range(0,16,4)], 'source_offset': at, 'raw_item_hex': data[at:at+240].hex()}
            try:
                if not 0 <= link < len(sections) or sections[link][5] != 0x00EB000A:
                    raise ValueError('Item link is not a volume link record')
                box = struct.unpack_from('>I', data, sections[link][0])[0]
                item['shape'] = reader._box(data, sections, box, ([matrix[0:3], matrix[4:7], matrix[8:11]], matrix[12:15]))
                item['shape_matches_aabb'] = reader._matches_aabb(item['shape'], lo, hi)
                if not item['shape_matches_aabb']:
                    warnings.append({'name': name, 'id': item['id'], 'reason': 'Reference composed box does not match authored AABB within its 0.25m tolerance; original records retained.'})
            except ValueError as exc:
                item['shape_decode_warning'] = str(exc)
                warnings.append({'name': name, 'id': item['id'], 'reason': str(exc)})
            yield item


class Lua51:
    OPS = ('MOVE LOADK LOADBOOL LOADNIL GETUPVAL GETGLOBAL GETTABLE SETGLOBAL SETUPVAL SETTABLE NEWTABLE SELF ADD SUB MUL DIV MOD POW UNM NOT LEN CONCAT JMP EQ LT LE TEST TESTSET CALL TAILCALL RETURN FORLOOP FORPREP TFORLOOP SETLIST CLOSE CLOSURE VARARG').split()

    def __init__(self, data):
        self.data, self.pos = data, 0

    def take(self, n):
        if n < 0 or self.pos + n > len(self.data):
            raise ValueError(f'Lua truncated at {self.pos:x}, read {n}')
        result = self.data[self.pos:self.pos + n]
        self.pos += n
        return result

    def integer(self, n=None, signed=False):
        return int.from_bytes(self.take(n or self.int_size), self.endian, signed=signed)

    def string(self):
        n = self.integer(self.size_t)
        if not n:
            return None
        raw = self.take(n)
        if raw[-1] != 0:
            raise ValueError('Lua string missing NUL')
        return raw[:-1].decode('utf-8', errors='replace')

    def count(self):
        n = self.integer()
        if n > 1_000_000:
            raise ValueError('Unreasonable Lua table count')
        return n

    def prototype(self, depth=0):
        if depth > 100:
            raise ValueError('Lua prototype depth limit')
        p = {'source': self.string(), 'line_defined': self.integer(), 'last_line_defined': self.integer()}
        p.update(zip(('upvalues', 'parameters', 'vararg', 'max_stack'), self.take(4)))
        instructions = []
        for pc in range(self.count()):
            word = self.integer(self.instruction_size)
            op = word & 63
            instructions.append({'pc': pc, 'word': f'{word:08X}', 'op': self.OPS[op] if op < len(self.OPS) else 'UNKNOWN', 'A': (word >> 6) & 255, 'B': word >> 23, 'C': (word >> 14) & 511, 'Bx': word >> 14, 'sBx': (word >> 14) - 131071})
        constants = []
        for _ in range(self.count()):
            kind = self.take(1)[0]
            if kind == 0:
                value = None
            elif kind == 1:
                value = bool(self.take(1)[0])
            elif kind == 3:
                raw = self.take(self.number_size)
                if self.integral:
                    value = int.from_bytes(raw, self.endian, signed=True)
                else:
                    value = struct.unpack(('<' if self.endian == 'little' else '>') + ('f' if self.number_size == 4 else 'd'), raw)[0]
                    if not math.isfinite(value):
                        value = {'nonfinite': str(value), 'bits': raw.hex()}
            elif kind == 4:
                value = self.string()
            else:
                raise ValueError(f'Unknown Lua constant kind {kind}')
            constants.append(value)
        children = [self.prototype(depth + 1) for _ in range(self.count())]
        line_info = [self.integer() for _ in range(self.count())]
        local_vars = [{'name': self.string(), 'start_pc': self.integer(), 'end_pc': self.integer()} for _ in range(self.count())]
        upvalue_names = [self.string() for _ in range(self.count())]
        p.update(instructions=instructions, constants=constants, prototypes=children, line_info=line_info, local_vars=local_vars, upvalue_names=upvalue_names)
        return p

    def parse(self):
        header = self.take(12)
        if header[:6] != b'\x1bLua\x51\x00':
            raise ValueError('Not standard Lua 5.1 bytecode')
        self.endian = 'little' if header[6] else 'big'
        self.int_size, self.size_t, self.instruction_size, self.number_size, self.integral = header[7:12]
        if self.int_size not in (4, 8) or self.size_t not in (4, 8) or self.instruction_size != 4 or self.number_size not in (4, 8):
            raise ValueError('Unsupported Lua word sizes')
        prototype = self.prototype()
        if self.pos != len(self.data):
            raise ValueError(f'Lua trailing bytes: {len(self.data) - self.pos}')
        return {'format': 'Lua 5.1', 'endianness': self.endian, 'number_bytes': self.number_size, 'bytes_consumed': self.pos, 'prototype': prototype}


def lua_listing(parsed):
    lines = ['Lua 5.1 bytecode disassembly; original instructions, not reconstructed Lua source.']
    def walk(p, depth=0):
        indent = '  ' * depth
        lines.append(f'\n{indent}PROTOTYPE {p["source"]} params={p["parameters"]} stack={p["max_stack"]}')
        for i, value in enumerate(p['constants']):
            lines.append(f'{indent}  K[{i}] = {value!r}')
        for ins in p['instructions']:
            extra = ''
            if ins['op'] in ('LOADK', 'GETGLOBAL', 'SETGLOBAL') and ins['Bx'] < len(p['constants']):
                extra = ' ; ' + repr(p['constants'][ins['Bx']])
            lines.append(f'{indent}  {ins["pc"]:05d} {ins["op"]:12s} A={ins["A"]} B={ins["B"]} C={ins["C"]} Bx={ins["Bx"]} sBx={ins["sBx"]}{extra}')
        for child in p['prototypes']:
            walk(child, depth + 1)
    walk(parsed['prototype'])
    return '\n'.join(lines) + '\n'


def read_localization(category, histogram):
    c, h = category[8:], histogram[8:]
    if int.from_bytes(category[:4], 'little') != 0x39000 or int.from_bytes(histogram[:4], 'little') != 0x39001:
        raise ValueError('Invalid language chunk IDs')
    count, records, strings = struct.unpack_from('<3I', c)
    hc = struct.unpack_from('<I', h)[0]
    table = struct.unpack_from('<' + 'H' * hc, h, 4)
    result = {}
    for i in range(count):
        key, offset = struct.unpack_from('<2I', c, records + i * 8)
        pos, out = strings + offset, []
        while pos < len(c):
            value = c[pos]
            pos += 1
            if not value:
                break
            if value >= 128:
                original = value
                value = table[value]
                if value < 128:
                    if not value:
                        value = original
                    else:
                        second = c[pos]
                        pos += 1
                        value = 0 if second < 128 else table[128 * value + second - 128]
            if value:
                out.append(value)
            elif out:
                break
        result[key] = b''.join(x.to_bytes(2, 'little') for x in out).decode('utf-16-le', errors='replace')
    return result


def spline_records(data):
    """EB0021 spline records in an RW4 arena: [{'guid','flags','segments':[[a],[b],[c],[d]]...}] (same layout as the
    visual_indicators_sk82 arrow; the viewer's indicator_spline.hpp). Challenge arenas hold the grind highlights that
    objective VisualIndicators kind 1 reference (e.g. film_univ_05 2C701707002600AB)."""
    word=lambda o:struct.unpack_from('>I',data,o)[0]
    out=[];directory=word(0x30);records=word(0x20)
    for i in range(records):
        r=directory+i*24
        if word(r+20)!=0x00EB0021:continue
        base=word(r);size=word(r+8);headers=word(base+8);count=word(base)
        for j in range(count):
            h=base+headers+j*64
            guid=(word(h+8)<<32)|word(h+12);flags=word(h+48);segments=min(word(h+52),64);payload=word(h+56)
            if payload+segments*64>size:raise ValueError('spline coefficient table out of range')
            segs=[[list(struct.unpack_from('>4f',data,base+payload+k*64+c*16)) for c in range(4)] for k in range(segments)]
            out.append({'guid':f'{guid:016X}','flags':flags,'segments':segs})
    return out


def location_records(data):
    if data[:7] != b'\x89RW4xb2':
        raise ValueError('Locator file is not an Xbox RW4 arena')
    count, table = struct.unpack_from('>I', data, 32)[0], struct.unpack_from('>I', data, 48)[0]
    if table + count * 24 > len(data):
        raise ValueError('Truncated locator arena dictionary')
    for i in range(count):
        base, _, size, _, _, kind = struct.unpack_from('>6I', data, table + i * 24)
        if kind != 0xEB0009:
            continue
        n, _, _, start, end = struct.unpack_from('>5I', data, base)
        if start != 32 or end != start + n * 128 or end > size or base + size > len(data):
            raise ValueError('Invalid EB0009 locator table')
        for j in range(n):
            at = base + start + j * 128
            pointer = struct.unpack_from('>I', data, at + 104)[0]
            if not end <= pointer < size:
                raise ValueError('Locator name pointer outside string pool')
            p = base + pointer
            terminator = data.index(0, p, base + size)
            mat = list(struct.unpack_from('>16f', data, at))
            slot_count, slot_pointer = struct.unpack_from('>2I', data, at + 0x60)
            if slot_count > 64:
                raise ValueError('Locator spawn slot count exceeds the retail limit')
            spawn_matrices = []
            if slot_count:
                if slot_pointer + slot_count * 112 > size:
                    raise ValueError('Locator spawn slots outside arena')
                for slot in range(slot_count):
                    values = list(struct.unpack_from('>16f', data, base + slot_pointer + slot * 112))
                    spawn_matrices.append([values[k:k + 4] for k in range(0, 16, 4)])
            yield {'locator': data[p:terminator].decode('utf-8'), 'matrix': [mat[k:k + 4] for k in range(0, 16, 4)],
                   'spawn_matrices': spawn_matrices, 'position': mat[12:15], 'source_offset': at}


def text_hash(text):
    value = 0xffffffff
    for byte in text.encode('utf-8'):
        value = (value * 33 + byte) & 0xffffffff
    return value


def derive(c):
    by_id = {r['id']: r for r in c.rows}
    index = collections.defaultdict(list)
    for r in c.rows:
        index[(r['class_id'], r['key'])].append(r)
    ambiguities, missing_parents = [], []

    def target(cls, key, context, vault=None):
        if key == '0000000000000000':
            return None, []
        candidates = index.get((cls, key), [])
        if not candidates:
            return None, []
        if vault:
            normalized = 'data/db/' + vault.replace('\\', '/').removesuffix('.vlt')
            exact = [r for r in candidates if r['vault'].casefold() == normalized.casefold()]
            if exact:
                return exact[0], []
        local = [r for r in candidates if r['vault'] == context['vault']]
        if local:
            return local[0], []
        priority = ('data/db/challengebanks/main', 'data/db/progressionbanks/main', 'data/db/skatercollections')
        ordered = sorted(candidates, key=lambda r: (priority.index(r['vault']) if r['vault'] in priority else 3, r['vault']))
        return ordered[0], [r['id'] for r in ordered[1:]]

    @functools.lru_cache(maxsize=None)
    def resolved(row_id):
        row = by_id[row_id]
        chain, fields, seen = [], {}, set()
        while row and row['id'] not in seen:
            seen.add(row['id'])
            chain.append(row['id'])
            for name, value in row['fields'].items():
                fields.setdefault(name, (value, row['id']))
            if row['parent_key'] == '0000000000000000':
                break
            parent, alternate = target(row['class_id'], row['parent_key'], row)
            if alternate:
                ambiguities.append({'record': row['id'], 'chosen_parent': parent['id'], 'alternatives': alternate, 'policy': 'same vault first, then main challenge/progression/base database; native bank load order not proved'})
            if not parent:
                missing_parents.append({'record': row['id'], 'class_id': row['class_id'], 'parent_key': row['parent_key']})
            row = parent
        if row and row['id'] in seen and chain[-1] != row['id']:
            raise ValueError('Inheritance cycle: ' + row_id)
        return chain, fields

    references = []
    for row in c.rows:
        for name, field in row['fields'].items():
            values = field['array']['items'] if 'array' in field else [field['raw']]
            for array_index, raw in enumerate(values):
                value = field['value'][array_index] if 'array' in field else field['value']
                refs = []
                if isinstance(value, dict) and 'class_id' in value and 'key' in value:
                    refs.append((0, value['class_id'], value['key'], value.get('vault'), 'typed'))
                else:
                    b = bytes.fromhex(raw)
                    for offset in range(0, len(b) - 15, 4):
                        cls, key = struct.unpack_from('>QQ', b, offset)
                        if cls in c.classes and key:
                            refs.append((offset, hx(cls), hx(key), None, 'embedded class/key pair; semantic role unverified'))
                for offset, cls, key, vault, evidence in refs:
                    if key == '0000000000000000':
                        continue
                    row_target, alternatives = target(cls, key, row, vault)
                    references.append({'source': row['id'], 'field': name, 'array_index': array_index if 'array' in field else None, 'byte_offset': offset, 'class_id': cls, 'class': c.name(int(cls, 16)), 'key': key, 'name': c.name(int(key, 16)), 'vault': vault, 'target': row_target['id'] if row_target else None, 'alternative_targets': alternatives, 'evidence': evidence})
    outgoing = collections.defaultdict(list)
    for ref in references:
        outgoing[ref['source']].append(ref)
    with (c.output / 'references.jsonl').open('w', encoding='utf-8') as out:
        for r in references:
            out.write(json.dumps(r, ensure_ascii=False) + '\n')

    def localize(value):
        return c.localization.get(text_hash(value), value) if isinstance(value, str) and value else value

    def compact_fields(row):
        chain, fields = resolved(row['id'])
        return {'id': row['id'], 'class': row['class'], 'name': row['name'], 'inheritance_chain': chain, 'fields': {name: {'value': f['value'], 'source': owner, **({'logic': f['logic']} if 'logic' in f else {}), **({'localized': localize(f['value'])} if isinstance(f['value'], str) and f['value'].startswith('ID_') else {})} for name, (f, owner) in fields.items()}}

    locators = collections.defaultdict(list)
    for loc in c.locators:
        locators[loc['locator']].append(loc)
    triggers = collections.defaultdict(list)
    for volume in c.triggers:
        triggers[volume['group'].casefold()].append(volume)
    missions = []
    for row in c.rows:
        if row['class'] != 'challenges':
            continue
        chain, fields = resolved(row['id'])
        global_field = fields.get('GlobalData')
        global_row = None
        if global_field and isinstance(global_field[0]['value'], dict):
            ref = global_field[0]['value']
            global_row, _ = target(ref['class_id'], ref['key'], row)
        gfields = resolved(global_row['id'])[1] if global_row else {}
        def val(name, default=None):
            return gfields[name][0]['value'] if name in gfields else default
        title, description = val('Title', ''), val('Description', '')
        location = val('Location', {})
        locator_name = location.get('locator', '') if isinstance(location, dict) else ''
        world_ref = val('World', {})
        world_row = target(world_ref['class_id'], world_ref['key'], global_row)[0] if isinstance(world_ref, dict) and 'key' in world_ref else None
        world_name = world_row['name'] if world_row else ''
        world_fields = resolved(world_row['id'])[1] if world_row else {}
        world_stream = world_fields.get('WorldStream', ({'value': ''}, ''))[0]['value']
        loc_matches = locators.get(locator_name, [])
        if not world_stream:
            # Some retail World collections retain this field only as a hash.
            # A unique district on the mission's retail locator match provides
            # the same provenance without guessing from the collection name.
            matched_districts = {x['district'] for x in loc_matches if x.get('district')}
            if len(matched_districts) == 1:
                world_stream = next(iter(matched_districts))
        if world_stream:
            scoped = [x for x in loc_matches if x['district'].casefold() == world_stream.casefold()]
            if scoped:
                loc_matches = scoped
        # Preserve actual bank references and stategraph targets instead of guessing from naming.
        local_refs = [v[0]['value'] for v in fields.values() if isinstance(v[0]['value'], dict) and v[0]['value'].get('class') == 'challenge_local_data']
        state_refs = [v[0]['value'] for v in fields.values() if isinstance(v[0]['value'], dict) and v[0]['value'].get('class') == 'challenge_stategraph']
        local_rows = [target(ref['class_id'], ref['key'], row, ref.get('vault'))[0] for ref in local_refs]
        local_rows = [x for x in local_rows if x]
        relevant = []
        seen = set()
        queue = [global_row] if global_row else []
        while queue:
            node = queue.pop(0)
            if node['id'] in seen:
                continue
            seen.add(node['id'])
            for owner in resolved(node['id'])[0]:
                for ref in outgoing[owner]:
                    dest = by_id.get(ref['target'])
                    if dest and dest['class'] in ('challenge_objective', 'challenge_objectives_group', 'challenge_failure_objective') and dest['id'] not in seen:
                        relevant.append(dest)
                        queue.append(dest)
        unique_objectives = {r['id']: r for r in relevant}
        item = {'id': row['name'], 'record_id': row['id'], 'key': row['key'], 'title_id': title, 'title': localize(title), 'description_id': description, 'description': localize(description), 'template': row['parent_name'], 'world': world_name, 'world_stream': world_stream, 'locator': locator_name, 'location_matches': loc_matches, 'time_limit': val('TimeLimit'), 'objective_records': list(unique_objectives), 'objective_count': len(unique_objectives), 'local_data': local_refs, 'stategraphs': state_refs, 'trigger_count': len(triggers[row['name'].casefold()]), 'is_playable': None, 'classification_note': 'Includes retail templates/debug/online records; playability not inferred from a name.'}
        detail_name = re.sub(r'[^A-Za-z0-9_.-]', '_', row['name'])[:120] + '-' + row['key'] + '.json'
        item['detail'] = 'missions/' + detail_name
        detail = {'mission': item, 'definition': compact_fields(row), 'global_data': compact_fields(global_row) if global_row else None, 'local_data': [compact_fields(x) for x in local_rows], 'objectives': [compact_fields(x) for x in unique_objectives.values()], 'triggers': triggers[row['name'].casefold()]}
        dump(c.output / item['detail'], detail)
        missions.append(item)
    missions.sort(key=lambda r: (r['world'], r['template'], r['id']))
    dump(c.output / 'missions.json', missions)
    with (c.output / 'missions.csv').open('w', encoding='utf-8-sig', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=['id', 'title', 'description', 'template', 'world', 'world_stream', 'locator', 'time_limit', 'objective_count', 'trigger_count', 'detail'])
        writer.writeheader()
        writer.writerows({k: r.get(k) for k in writer.fieldnames} for r in missions)
    objective_rows = [r for r in c.rows if r['class'] in ('challenge_objective', 'challenge_objectives_group', 'challenge_failure_objective')]
    progression = [r for r in c.rows if r['class'].startswith('progression_')]
    dump(c.output / 'objectives.json', [compact_fields(r) for r in objective_rows])
    dump(c.output / 'progression.json', [compact_fields(r) for r in progression])
    dump(c.output / 'stategraphs.json', [compact_fields(r) for r in c.rows if r['class'] in ('challenge_stategraph', 'challenge_states', 'challenge_messagehandlers')])
    dump(c.output / 'map-listings.json', [compact_fields(r) for r in c.rows if r['class'] in ('map_listing', 'map_category', 'map_filter', 'map_commands')])
    inheritance = [{'record': r['id'], 'chain': resolved(r['id'])[0]} for r in c.rows]
    dump(c.output / 'inheritance.json', {'chains': inheritance, 'ambiguous_cross_bank_parents': ambiguities, 'missing_parents': missing_parents, 'policy_note': 'Native bank load order is unverified. Every own field and original vault is retained independently.'})
    dbpath = c.output / 'mission-data.sqlite'
    connection = sqlite3.connect(dbpath)
    with connection:
        connection.executescript('DROP TABLE IF EXISTS collections; DROP TABLE IF EXISTS missions; DROP TABLE IF EXISTS refs; DROP TABLE IF EXISTS logic; DROP TABLE IF EXISTS locators; CREATE TABLE collections(id TEXT PRIMARY KEY, class TEXT, name TEXT, vault TEXT, parent_key TEXT, json TEXT); CREATE INDEX collections_name ON collections(name); CREATE INDEX collections_class ON collections(class); CREATE TABLE missions(id TEXT, title TEXT, category TEXT, world TEXT, locator TEXT, json TEXT); CREATE TABLE refs(source TEXT, field TEXT, target TEXT, target_class TEXT, target_name TEXT, json TEXT); CREATE INDEX refs_source ON refs(source); CREATE INDEX refs_target ON refs(target); CREATE TABLE logic(collection_id TEXT, field TEXT, kind TEXT, file TEXT, sha256 TEXT, json TEXT); CREATE TABLE locators(name TEXT, district TEXT, json TEXT);')
        connection.executemany('INSERT INTO collections VALUES(?,?,?,?,?,?)', [(r['id'], r['class'], r['name'], r['vault'], r['parent_key'], json.dumps(r, ensure_ascii=False)) for r in c.rows])
        connection.executemany('INSERT INTO missions VALUES(?,?,?,?,?,?)', [(r['id'], r['title'], r['template'], r['world'], r['locator'], json.dumps(r, ensure_ascii=False)) for r in missions])
        connection.executemany('INSERT INTO refs VALUES(?,?,?,?,?,?)', [(r['source'], r['field'], r['target'], r['class'], r['name'], json.dumps(r)) for r in references])
        connection.executemany('INSERT INTO logic VALUES(?,?,?,?,?,?)', [(r['collection'], r['field'], r['kind'], r['file'], r['sha256'], json.dumps(r)) for r in c.logic])
        connection.executemany('INSERT INTO locators VALUES(?,?,?)', [(r['locator'], r['district'], json.dumps(r)) for r in c.locators])
    integrity = connection.execute('PRAGMA integrity_check').fetchone()[0]
    connection.close()
    if integrity != 'ok':
        raise ValueError('SQLite integrity check failed: ' + integrity)
    return {'mission_definitions': len(missions), 'objective_records': len(objective_rows), 'progression_records': len(progression), 'references': len(references), 'unresolved_references': sum(r['target'] is None for r in references), 'ambiguous_parent_resolutions': len(ambiguities), 'missing_parents': len(missing_parents), 'localized_titles': sum(bool(r['title']) and r['title'] != r['title_id'] for r in missions), 'definitions_with_locations': sum(bool(r['location_matches']) for r in missions), 'classes': dict(collections.Counter(r['class'] for r in c.rows)), 'sqlite_integrity': integrity}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--data', type=Path, required=True, help='Owned data folder containing big/db.big')
    parser.add_argument('--reference-root', type=Path, required=True, help='Read-only Rust reference containing tools/owned_game and tools/asset_pipeline')
    parser.add_argument('--mapped-image', type=Path, help='Optional owned/decrypted XEX image for exact-hash field name recovery')
    parser.add_argument('--out', type=Path, default=Path('private/mission-data'))
    args = parser.parse_args()
    output = args.out.resolve()
    repository = Path(__file__).resolve().parents[2]
    if not output.is_relative_to(repository / 'private'):
        raise ValueError('Game-derived exports must stay under the checkout private/ directory')
    output.mkdir(parents=True, exist_ok=True)
    start = time.time()
    c = Catalog(args.data.resolve(), output, args.reference_root.resolve(), args.mapped_image)
    c.parse_vaults()
    c.finalize()
    c.scan_assets()
    for row in c.rows:
        for field in row['fields'].values():
            values = field['value'] if isinstance(field['value'], list) else [field['value']]
            for value in values:
                if isinstance(value, dict) and 'strings_at_offsets' in value:
                    value['localized_strings_at_offsets'] = {offset: c.localization.get(text_hash(text), text) if text else '' for offset, text in value['strings_at_offsets'].items()}
    c.export_logic()
    c.spatial_data()
    summary = derive(c)
    with (output / 'collections.jsonl').open('w', encoding='utf-8') as f:
        for row in c.rows:
            f.write(json.dumps(row, ensure_ascii=False, allow_nan=False) + '\n')
    summary.update(format='skate3-mission-data-export-v1', database_sha256=sha((c.root / 'big/db.big').read_bytes()), source=str(c.root), schema_classes=len(c.classes), vaults=len(c.vaults), collections=len(c.rows), archives=len(c.archive_index), script_configs=len(c.script_index), logic_references=len(c.logic), logic_payloads=len({s['sha256'] for s in c.logic}), decoded_lua_chunks=sum(s.get('decoded', False) for s in c.logic), trigger_volumes=len(c.triggers), locators=len(c.locators), simulation_arenas=len(c.arena_inventory), shape_validation_warnings=len(c.shape_warnings), unsupported_archives=c.unsupported_archives, unique_decoded_lua_payloads=len({s['sha256'] for s in c.logic if s.get('decoded')}), elapsed_seconds=round(time.time() - start, 3), errors=c.errors)
    dump(output / 'summary.json', summary)
    dump(output / 'source-payloads.json', c.payloads)
    dump(output / 'spatial-validation-warnings.json', c.shape_warnings)
    report = ['# Skate 3 mission data export', '', 'Read directly from the owned data; this catalog includes templates, debug and online definitions as well as career missions. A definition count is not a count of playable career missions.', '', f'- Database collections: {len(c.rows)} from {len(c.vaults)} banks; schema classes: {len(c.classes)}.', f'- Mission definitions: {summary["mission_definitions"]}; objective/group/failure records: {summary["objective_records"]}; progression records: {summary["progression_records"]}.', f'- Lua references: {summary["logic_references"]}; unique source/bytecode payloads: {summary["logic_payloads"]}; parsed Lua chunks: {summary["decoded_lua_chunks"]}.', f'- Trigger volumes: {len(c.triggers)}; authored locators: {len(c.locators)}.', f'- Localized mission titles: {summary["localized_titles"]}; definitions with a matched start locator: {summary["definitions_with_locations"]}.', f'- Unresolved references: {summary["unresolved_references"]}; ambiguous cross-bank inheritance choices: {summary["ambiguous_parent_resolutions"]}; missing parents: {summary["missing_parents"]}.', f'- Parse errors: {len(c.errors)}; SQLite integrity: {summary["sqlite_integrity"]}.', '', '## Files', '', '- missions.csv / missions.json: mission index, original IDs, localized names, categories, worlds, locations and links to details.', '- missions/: each original definition, resolved global/local values, objective records, Lua file links and trigger boxes.', '- collections.jsonl / schema.json / vaults.json: every collection and field, storage offsets, types, array elements and exact raw words.', '- objectives.json / progression.json / stategraphs.json / map-listings.json: resolved objective, progression, challenge state-machine and map systems.', '- references.jsonl / inheritance.json: explicit links and any ambiguous inheritance choices.', '- logic/: original source strings, original Lua bytecode, parsed prototypes/constants/instructions and readable disassemblies. Disassembly is not reconstructed source.', '- triggers.json / locators.json / simulation-arenas.json: original spatial records and provenance.', '- mission-data.sqlite: indexed tables collections, missions, refs, logic and locators.', '- archive-index.json / script-index.json / raw/: archive inventory and original decompressed database/script payloads.', '- summary.json / source-payloads.json / spatial-validation-warnings.json: coverage, hashes, unsupported archives, shape checks, errors and source provenance.', '', '## Limits', '', 'One non-EB audio/music overlay archive is inventoried but not parsed as a mission database. Shape/AABB consistency failures are reported per volume and retain original raw items and bounds; no volume is dropped for that reason. Unknown custom field structures retain raw words; no values are invented. Raw words in the original BIN files can contain pointers; relocation and field offsets are retained. Cross-bank inheritance priority is a tool policy where multiple banks define the same key; native load order is unverified. Missing links can be optional, external/DLC or unresolved, so they are reported without claiming a cause. The exporter does not execute missions or save/progression logic. Spatial layouts reuse existing reference readers and validate the actual owned records; original game/XEX build identity remains a candidate. All derived game data stays private.', '', '## Example queries', '', '```sql', "SELECT id, title, category, world FROM missions WHERE title LIKE '%film%' OR id LIKE 'film_%';", "SELECT class, name, vault FROM collections WHERE class LIKE 'progression_%';", "SELECT field, target_class, target_name FROM refs WHERE source LIKE '%film_indu_01%';", '```', '']
    (output / 'README.md').write_text('\n'.join(report), encoding='utf-8')
    print(json.dumps({k: v for k, v in summary.items() if k != 'classes'}, indent=2), flush=True)
    return 1 if c.errors else 0


if __name__ == '__main__':
    raise SystemExit(main())
