#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Read-only inventory of supplied IDA databases; proprietary output stays private."""
import argparse
import collections
import ctypes
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

sys.dont_write_bytecode = True


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, ensure_ascii=True, indent=2) + '\n', encoding='utf-8')


def entries(reader, node, tag):
    prefix = reader.makekey(node, tag)
    cursor = reader.btree.find('ge', prefix)
    while cursor and not cursor.eof() and cursor.getkey().startswith(prefix):
        yield reader.decodekey(cursor.getkey()), cursor.getval()
        cursor.next()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--input-dir', type=Path, required=True)
    parser.add_argument('--reader-dir', type=Path, required=True)
    parser.add_argument('--python-idb-dir', type=Path, required=True)
    parser.add_argument('--mapped-image', type=Path, required=True)
    parser.add_argument('--out', type=Path, default=Path('private/symbol-research'))
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[2]
    out = args.out.resolve()
    assert out.is_relative_to(repo / 'private')
    sys.path[:0] = [str(args.reader_dir.resolve()), str(args.python_idb_dir.resolve())]
    import idblib
    import idb.analysis
    import idb.fileformat
    import idb.netnode
    import types
    image = args.mapped_image.read_bytes()
    base = 0x82000000
    undname = ctypes.WinDLL('dbghelp.dll').UnDecorateSymbolName
    undname.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_uint32, ctypes.c_uint32]
    undname.restype = ctypes.c_uint32
    def demangle(name):
        if not name or not name.startswith('?'):
            return name
        result = ctypes.create_string_buffer(32768)
        return result.value.decode(errors='replace') if undname(name.encode(), result, len(result), 0) else name
    summaries, inventories = [], {}
    for name in ['sk83_tu3_base', 'sk83_tu3']:
        path = args.input_dir / (name + '.i64')
        print('Reading', name, flush=True)
        with path.open('rb') as fh:
            container = idblib.IDBFile(fh)
            reader = container.getsection(idblib.ID0File)
            nam = container.getsection(idblib.NAMFile)
            id1 = container.getsection(idblib.ID1File)
            cache = out / (name + '-resolved-names.json')
            source_hash = hashlib.sha256(path.read_bytes()).hexdigest()
            if cache.exists() and json.loads(cache.read_text())['source_sha256'] == source_hash:
                names = json.loads(cache.read_text())['names']
            else:
                names = [{'va': f'{ea:08X}', 'name': reader.name(ea)} for ea in nam.allnames()]
                for row in names:
                    row['demangled'] = demangle(row['name'])
                write(cache, {'source_sha256': source_hash, 'names': names})
            by_address = {int(row['va'], 16): row for row in names}
            functions, failures = [], []
            node = reader.nodeByName('$ funcs')
            for key, raw in entries(reader, node, 'S'):
                try:
                    function = idb.analysis.func_t(raw, 8)
                    start, end = function.startEA, function.endEA
                    assert start == key[3] and start < end
                    row = {'va': f'{start:08X}', 'end': f'{end:08X}', 'flags': function.flags, 'is_tail': bool(function.flags & 0x8000), 'name': by_address.get(start, {}).get('name'), 'demangled': by_address.get(start, {}).get('demangled'), 'record_raw': raw.hex()}
                    functions.append(row)
                except Exception as exc:
                    failures.append({'key': repr(key), 'error': str(exc), 'raw': raw.hex()})
            write(out / (name + '-functions.json'), functions)
            # Check saved byte values only where IDA marks a value present (FF_IVL).
            byte_checks = []
            for seg in id1.seglist:
                lo, hi = max(base, seg.startea), min(base + len(image), seg.endea)
                if lo >= hi:
                    continue
                id1.fh.seek(seg.offset + 4 * (lo - seg.startea))
                flags = id1.fh.read(4 * (hi - lo))
                assert len(flags) == 4 * (hi - lo)
                values, present = flags[0::4], flags[1::4]
                expected = image[lo-base:hi-base]
                differences = [i for i, (a,b,v) in enumerate(zip(values, expected, present)) if v & 1 and a != b]
                byte_checks.append({'start':f'{lo:08X}', 'end':f'{hi:08X}', 'defined_bytes':sum(bool(v & 1) for v in present), 'different_bytes':len(differences), 'examples':[{'va':f'{lo+i:08X}', 'idb':values[i], 'mapped':expected[i]} for i in differences[:40]]})
            write(out / (name + '-byte-validation.json'), byte_checks)
            topics = {'hud_tricks':r'TrickDisplay|HUDComponents|@HUD@|@Score@|Scoring|TrickDatabase', 'frontend_menus':r'FrontEndState|CmdTranslator|ScreenManager|Cross[Bb]ar|@FE@', 'missions':r'@Challenge@|ChallengeRuntime|ModuleChallenge|ModuleProgression|MapListing|@Progression@', 'physics_reference_only':r'@Physics@|@Skeleton@|Reckoning'}
            selected = []
            for row in functions:
                tags = [topic for topic, pattern in topics.items() if row['name'] and re.search(pattern, row['name'])]
                if not tags:
                    continue
                item = dict(row, topics=tags)
                ea = int(row['va'],16)
                for key, index in [('prototype_raw',0x3000),('argument_names_raw',0x3001),('comment',0),('repeatable_comment',1)]:
                    raw = reader.bytes(ea,'S',index)
                    if raw:
                        item[key] = raw.hex() if key.endswith('_raw') else raw.rstrip(b'\0').decode('utf-8',errors='replace')
                item['incoming_code_refs'] = [{'va':f'{k[3]:08X}', 'kind_raw':v.hex()} for k,v in entries(reader,ea,'X')]
                selected.append(item)
            write(out / (name + '-selected-functions.json'), selected)
            summary = {'database':name,'source_sha256':source_hash,'container_version':container.fileversion,'stored_ida_version':reader.idaverstr,'stored_version_number':reader.idaver,'input_sha256':reader.originsha256.hex(),'input_md5':reader.originmd5.hex(),'named_addresses':len(names),'mangled_names':sum(bool(r['name']) and r['name'].startswith('?') for r in names),'function_records':len(functions),'function_parse_errors':failures,'selected_functions':len(selected),'selected_topics':dict(collections.Counter(t for r in selected for t in r['topics'])),'defined_bytes_checked':sum(r['defined_bytes'] for r in byte_checks),'different_bytes':sum(r['different_bytes'] for r in byte_checks)}
            summaries.append(summary)
            inventories[name] = {'names':names,'functions':functions,'selected':selected}
            print(json.dumps(summary),flush=True)
    old = {r['va']:r['name'] for r in inventories['sk83_tu3_base']['names']}
    changed = [dict(row, before=old.get(row['va'])) for row in inventories['sk83_tu3']['names'] if old.get(row['va']) != row['name']]
    write(out / 'changed-names.json', changed)
    named = inventories['sk83_tu3']['names']
    callback_names = collections.defaultdict(list)
    for row in named:
        m = re.match(r'\?sMethod_([^@]+)@', row['name'] or '')
        if m:
            callback_names[m[1]].append(row)
    calls_path = repo / 'private/hud-data/action-call-sites.json'
    links = []
    if calls_path.exists():
        for call in json.loads(calls_path.read_text(encoding='utf-8')):
            candidates = callback_names.get(call['name'], [])
            if candidates:
                links.append({'call':call,'symbol_candidates':candidates,'evidence':'Exact literal name match only; receiver/registration/arguments still require code tracing.'})
    write(out / 'hud-callback-candidates.json', links)
    summary = {'databases':summaries,'changed_or_added_names':len(changed),'new_named_addresses':sum(r['before'] is None for r in changed),'renamed_addresses':sum(r['before'] is not None for r in changed),'hud_call_sites_with_symbol_candidates':len(links),'unique_hud_callback_names':len({r['call']['name'] for r in links}),'evidence_note':'Supplied IDA annotations; original compiler/PDB provenance is not established. Byte identity does not validate each assigned name.'}
    write(out / 'inventory-summary.json',summary)
    print(json.dumps({k:v for k,v in summary.items() if k!='databases'}),flush=True)


if __name__ == '__main__':
    main()
