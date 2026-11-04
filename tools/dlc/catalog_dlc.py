#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Read-only catalogue of every file in the nine Skate 3 DLC packages (title 454108E6, content type 00000002).

For each package it
  1. reads the STFS package in `skate 3 data/dlc/<hash>` with a Python port of the arithmetic in
     assets/src/stfs_package.cpp (first hash table, block_offset, next_block, file table at the 0x379 descriptor), lists its
     files and checks each one byte for byte (SHA-256) against the Xenia-extracted copy;
  2. lists every entry of the package's EB BIG (the reference tools/owned_game/big.py reader, read only; nested BIGs too) with
     path, size, SHA-256, format id (magic) and the decoder in this repository (or the reference readers it imports) that
     handles it, and runs that decoder where it is a Python one;
  3. decodes what has an evident structure and no decoder yet (unlock lists, STOC tables, cas_db .unlocks, CMAP/CSPA/MMAP
     stream maps, the XDBF spa.bin); everything else is recorded with its magic and left raw (no semantics invented).
Outputs (game-derived, ignored): private/dlc/<package>/{catalog.json, stfs.json, decoded/...}, private/dlc/summary.json,
private/dlc/cas-inventory.{json,tsv} (every CAS part the DLC part databases add, the pack that ships its assets, its gate).

The .park templates (data/skatepark/*.park) are only listed: their format belongs to research/PARK_TEMPLATES.md.

Run with the reference venv (Pillow / numpy for the optional PNG decode):
  "skate 3 recomp/target/package-venv/Scripts/python.exe" -B tools/dlc/catalog_dlc.py [--png fe|all|none]
"""
import argparse
import collections
import contextlib
import hashlib
import importlib.util
import io
import json
import mmap
import re
import struct
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path
sys.dont_write_bytecode = True

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
NATIVE = REPO.parent
DEFAULT_XENIA = NATIVE.parent / 'xbox modding/Skate_3_DLC_(Xenia)/0000000000000000/454108E6/00000002'
DEFAULT_STFS = NATIVE / 'skate 3 data/dlc'
DEFAULT_DATA = NATIVE / 'skate 3 data/game/data'
DEFAULT_REFERENCE = NATIVE / 'skate 3 recomp'
DEFAULT_RECIPE_HANDLER = NATIVE / 'S3RecipeHandler'


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


export = load('mission_export', REPO / 'tools/mission_data/export.py')
export_dlc = load('mission_export_dlc', REPO / 'tools/mission_data/export_dlc.py')
cas_export = load('cas_export', REPO / 'tools/cas/cas_export.py')


def sha(data):
    return hashlib.sha256(data).hexdigest()


def be32(b, at):
    return struct.unpack_from('>I', b, at)[0]


def le24(b, at):
    return b[at] | b[at + 1] << 8 | b[at + 2] << 16


def be24(b, at):
    return b[at] << 16 | b[at + 1] << 8 | b[at + 2]


def ascii_magic(data):
    return ''.join(chr(c) if 32 <= c < 127 else '.' for c in data[:8])


# ============================================================================ STFS (port of assets/src/stfs_package.cpp)
class Stfs:
    PER_TABLE, PER_LEVEL1 = 0xAA, 0x70E4

    def __init__(self, path):
        self.path = Path(path)
        self._file = self.path.open('rb')
        self.b = mmap.mmap(self._file.fileno(), 0, access=mmap.ACCESS_READ)
        b = self.b
        self.magic = bytes(b[:4])
        if self.magic not in (b'CON ', b'LIVE', b'PIRS'):
            raise ValueError('STFS: not a CON / LIVE / PIRS package')
        header_size = be32(b, 0x340)
        self.content_type = be32(b, 0x344)
        self.first_table = (header_size + 0xFFF) & ~0xFFF
        if b[0x379] != 0x24:
            raise ValueError('STFS: not an STFS volume (descriptor size)')
        separation = b[0x37B]
        self.shift = self.descriptor_shift = (~separation) & 1
        # The CON package 8B9253EB... (Time is Money) has the separation bit set (one table block) but stores two copies of
        # each hash table: the first table's block-0 hash repeats one block later (0xA000 / 0xB000) and its file table is at
        # block 2 (0xC000). Detect the second copy from the data and use two-block tables then (the C++ reader keeps the
        # descriptor rule; RECOVERED from this file only).
        a0, a1 = self.first_table, self.first_table + 0x1000
        self.duplicate_tables = a1 + 20 <= len(b) and any(b[a0:a0 + 20]) and b[a0:a0 + 20] == b[a1:a1 + 20]
        if self.duplicate_tables:
            self.shift = 1
        table_blocks = b[0x37C] | b[0x37D] << 8
        table_block = le24(b, 0x37E)
        self.files = []
        for t in range(table_blocks):
            at = self.block_offset(table_block)
            for e in range(0x40):
                entry = at + e * 0x40
                flags = b[entry + 0x28]
                length = flags & 0x3F
                if not length:
                    continue
                self.files.append({'name': bytes(b[entry:entry + length]).decode('ascii', 'replace'), 'folder': bool(flags & 0x80),
                                   'contiguous': bool(flags & 0x40), 'blocks': le24(b, entry + 0x29), 'first_block': le24(b, entry + 0x2F),
                                   'parent': struct.unpack_from('>h', b, entry + 0x32)[0], 'size': be32(b, entry + 0x34)})
            if t + 1 < table_blocks:
                table_block = self.next_block(table_block)

    def block_offset(self, block):
        backing = (((block + self.PER_TABLE) // self.PER_TABLE) << self.shift) + block
        if block >= self.PER_TABLE:
            backing += ((block + self.PER_LEVEL1) // self.PER_LEVEL1) << self.shift
            if block >= self.PER_LEVEL1:
                backing += 1 << self.shift
        return self.first_table + (backing << 12)

    def next_block(self, block):
        b = self.b
        step = 0xAC if self.shift else 0xAB
        table = 0
        if block >= self.PER_TABLE:
            table = (block // self.PER_TABLE) * step + ((block // self.PER_LEVEL1 + 1) << self.shift)
            if block >= self.PER_LEVEL1:
                table += 1 << self.shift
        at = self.first_table + (table << 12) + (block % self.PER_TABLE) * 0x18
        allocated = be32(b, 0x395)
        if allocated <= self.PER_TABLE:
            at += (b[0x37B] & 2) << 0xB
        else:
            level1 = self.first_table + (step << 12) + ((b[0x37B] & 2) << 0xB)
            status = b[level1 + (block // self.PER_TABLE) * 0x18 + 0x14]
            at += (status & 0x40) << 6
        return be24(b, at + 0x15)

    def chunks(self, f):
        """The file's 4 KiB blocks in order (StfsPackage::read)."""
        block, left, n = f['first_block'], f['size'], 0
        while left > 0:
            if n > f['blocks'] + 1:
                raise ValueError('STFS: ' + f['name'] + ' runs past its block count')
            at = self.block_offset(block)
            take = min(0x1000, left)
            if at + take > len(self.b):
                raise ValueError('STFS: ' + f['name'] + ' block outside the package')
            yield self.b[at:at + take]
            left -= take
            n += 1
            block = block + 1 if f['contiguous'] else self.next_block(block)

    def read(self, f):
        return b''.join(self.chunks(f))

    def digest(self, f):
        h = hashlib.sha256()
        for c in self.chunks(f):
            h.update(c)
        return h.hexdigest()

    def header(self):
        """Public STFS header fields (offsets per the public STFS description; text checked readable, PNG magic checked)."""
        b = self.b

        def utf16(at, n=0x80):
            raw = bytes(b[at:at + n])
            return raw.decode('utf-16-be', 'replace').split('\0', 1)[0]
        thumb_size, title_thumb_size = be32(b, 0x1712), be32(b, 0x1716)
        thumb = bytes(b[0x171A:0x171A + thumb_size]) if thumb_size else b''
        return {'magic': self.magic.decode(), 'content_type': f'{self.content_type:08X}', 'title_id': f'{be32(b, 0x360):08X}',
                'display_name': utf16(0x411), 'description': utf16(0xD11), 'publisher': utf16(0x1611), 'title_name': utf16(0x1691),
                'thumbnail_size': thumb_size, 'thumbnail_is_png': thumb[:8] == b'\x89PNG\r\n\x1a\n', 'title_thumbnail_size': title_thumb_size,
                'header_size': be32(b, 0x340), 'allocated_blocks': be32(b, 0x395), 'block_separation': b[0x37B],
                'table_shift_from_descriptor': self.descriptor_shift, 'table_shift_used': self.shift, 'duplicate_hash_tables_found': self.duplicate_tables}, thumb

    def close(self):
        self.b.close()
        self._file.close()


def file_sha(path):
    h = hashlib.sha256()
    with Path(path).open('rb') as f:
        for chunk in iter(lambda: f.read(1 << 22), b''):
            h.update(chunk)
    return h.hexdigest()


# ============================================================================ small decoders (structure evident from the data)
def decode_unlock_list(data):
    """data/unlocks/*.unlock: text lines CATEGORY,name (CR/LF), no header."""
    text = data.decode('ascii')
    rows = []
    for n, line in enumerate(text.splitlines(), 1):
        line = line.strip()
        if not line:
            continue
        category, sep, name = line.partition(',')
        if not sep or not re.fullmatch(r'[A-Z_]+', category) or not name:
            raise ValueError(f'unlock line {n} is not CATEGORY,name: {line!r}')
        rows.append({'line': n, 'category': category, 'name': name})
    return rows


def decode_ver(data):
    m = re.fullmatch(rb'(\d+):(\w+)\s*', data)
    if not m:
        raise ValueError('not <build>:<user>')
    return {'build': int(m.group(1)), 'user': m.group(2).decode()}


def decode_stoc(data):
    """recipe .toc: 'STOC', u32 version 1, u32 count, u32 0, then count x {u64 asset id, u32 main-memory size, u32 graphics size}
    (RECOVERED: every record equals the 'XBOX2 Asset ID ... MainMem N GFXMem M' lines of the .txt build log beside it)."""
    magic, version, count, zero = struct.unpack_from('>4sIII', data, 0)
    if magic != b'STOC' or 16 + count * 16 != len(data):
        raise ValueError('STOC size mismatch')
    return {'version': version, 'reserved': zero, 'assets': [{'asset_id': f'{a:016x}', 'main_memory': m, 'graphics_memory': g}
                                                             for a, m, g in struct.iter_unpack('>QII', data[16:])]}


def stoc_log(text):
    """The .txt build log beside a .toc: 'XBOX2 Asset ID 0x...' ... 'MainMem N GFXMem M'."""
    return [(int(a, 16), int(m), int(g)) for a, m, g in re.findall(r'XBOX2 Asset ID 0x([0-9a-fA-F]+).*?MainMem (\d+) GFXMem (\d+)', text, re.S)]


def decode_unlocks_bin(data, names, hash64):
    """recipe .unlocks: u32 version 1, u32 file size, u32 name offset, u32 count, u32 records offset (20), count x {u64 hash64 of
    an unlock name, u32 value}, u32 1, the recipe name (NUL terminated) at the name offset. A file with count 0xFFFFFFFF words
    (20 bytes) holds no records."""
    version, size, name_at, count, records = struct.unpack_from('>5I', data, 0)
    if (size, name_at, count, records) == (0xFFFFFFFF,) * 4 and len(data) == 20:
        return {'version': version, 'records': [], 'empty': True}
    if size != len(data) or records != 20 or records + count * 12 + 4 != name_at:
        raise ValueError('.unlocks header does not match its size')
    lookup = {hash64(s): s for s in names}
    out = []
    for i in range(count):
        h, value = struct.unpack_from('>QI', data, records + i * 12)
        out.append({'hash': f'{h:016X}', 'unlock': lookup.get(h), 'value': value, 'value_hi16': value >> 16, 'value_lo16': value & 0xFFFF})
    tail = be32(data, name_at - 4)
    name = data[name_at:].split(b'\0', 1)[0].decode('ascii')
    return {'version': version, 'records': out, 'name_count_word': tail, 'name': name, 'resolved': sum(r['unlock'] is not None for r in out)}


def decode_stream_map(data):
    """World / mission stream maps beside the ATOC (.xst) and SFIL (.xsf): header {magic, u32 version 3, u32 0, u32 stream hash
    (the same in the stream's .xst/.xsm/.xss/.xmm), u32 count, u32}. CMAP (.xsm): 8 more header bytes (0xDEADC0DE, 0) then
    count x 104-byte records {u64 cell id, u64 id2, u32 a, u32 b, u32 c, char name[64], u32 d, u32 e, u32 f}; CSPA (.xss): count
    x 80-byte records {u64 cell id, u64 u, f32[4] x4}; MMAP (.xmm): header only in every DLC file (count 0). Field roles beyond
    the cell id / name are not verified (names only)."""
    magic, version, zero, stream_hash, count, extra = struct.unpack_from('>4sIIIII', data, 0)
    out = {'magic': magic.decode(), 'version': version, 'stream_hash': f'{stream_hash:08X}', 'count': count, 'header_word5': extra}
    if magic == b'CMAP':
        if 32 + count * 104 != len(data):
            raise ValueError('CMAP size mismatch')
        out['header_tail'] = data[24:32].hex()
        cells = []
        for i in range(count):
            at = 32 + i * 104
            cid, id2, a, b, c = struct.unpack_from('>QQIII', data, at)
            name = data[at + 28:at + 92].split(b'\0', 1)[0].decode('ascii', 'replace')
            d, e, f = struct.unpack_from('>III', data, at + 92)
            cells.append({'cell_id': f'{cid:016X}', 'id2': f'{id2:016X}', 'words': [a, b, c, d, e, f], 'name': name})
        out['cells'] = cells
    elif magic == b'CSPA':
        if 24 + count * 80 != len(data):
            raise ValueError('CSPA size mismatch')
        out['records'] = [{'cell_id': f'{struct.unpack_from(">Q", data, 24 + i * 80)[0]:016X}', 'u64': data[32 + i * 80:40 + i * 80].hex(),
                           'vec4': [list(struct.unpack_from('>4f', data, 40 + i * 80 + k * 16)) for k in range(4)]} for i in range(count)]
    elif magic == b'MMAP':
        if len(data) != 24:
            out['tail_hex'] = data[24:].hex()
    return out


def decode_scen(data):
    """data/scene/scene_NNN.bin: 'scen', u32 version 1, u32 scene count n1, u32 resource count n2, then n1 x 104-byte scene records
    {u32 a, u32 b, f32 x7, u16 c, u16 d, char name[64]} and n2 x 180-byte resource records {char actor[32], char kind[16],
    char path[132]} (e.g. current_player / marquee / scene/anim/00_JumpTheShark1.abin). The file is exactly 16 + 104 n1 + 180 n2
    bytes in all five packs and the base scene_000.bin. Field roles beyond the strings are not verified."""
    magic, version, n1, n2 = struct.unpack_from('>4sIII', data, 0)
    if magic != b'scen' or 16 + n1 * 104 + n2 * 180 != len(data):
        raise ValueError('scen size mismatch')

    def text(b):
        return b.split(b'\0', 1)[0].decode('ascii', 'replace')
    scenes = []
    for i in range(n1):
        at = 16 + i * 104
        a, b = struct.unpack_from('>II', data, at)
        floats = list(struct.unpack_from('>7f', data, at + 8))
        c, d = struct.unpack_from('>HH', data, at + 36)
        scenes.append({'name': text(data[at + 40:at + 104]), 'word0': f'{a:08X}', 'word1': f'{b:08X}', 'floats': floats, 'u16': [c, d]})
    base = 16 + n1 * 104
    resources = [[text(data[at:at + 32]), text(data[at + 32:at + 48]), text(data[at + 48:at + 180])] for at in range(base, base + n2 * 180, 180)]
    return {'version': version, 'scenes': scenes, 'resources': resources}


def decode_atoc(data):
    """.xst: the reference skate3_streams.read_atoc layout (ATOC v3, 24-byte header, 64-byte records)."""
    if data[:4] != b'ATOC' or be32(data, 4) != 3:
        raise ValueError('not ATOC v3')
    count = be32(data, 16)
    if 24 + count * 64 != len(data):
        raise ValueError('ATOC size mismatch')
    recs = []
    for i in range(count):
        at = 24 + i * 64
        aid, proc, total, head, align = struct.unpack_from('>QIIII', data, at)
        gpu, kind = struct.unpack_from('>II', data, at + 32)
        recs.append({'asset_id': f'{aid:016X}', 'processor': f'{proc:08X}', 'total_size': total, 'header_size': head, 'alignment': align, 'gpu_size': gpu, 'asset_type': f'{kind:08X}'})
    return {'stream_hash': f'{be32(data, 12):08X}', 'records': recs}


def sfil_assets(data):
    """.xsf: SFIL asset records as the reference arenas.big_arenas walks them (first record at u32 +16; {u64 asset id, u32 stored
    size, u32 header size, u32 stride}; stride 0 ends)."""
    if data[:4] != b'SFIL':
        raise ValueError('not SFIL')
    cur, out = be32(data, 16), []
    while cur + 208 <= len(data):
        aid = struct.unpack_from('>Q', data, cur)[0]
        if aid == 0:
            break
        stored, head, stride = struct.unpack_from('>III', data, cur + 8)
        out.append(f'{aid:016X}')
        if stride == 0:
            break
        cur += stride
    return out


def rw4_sections(data):
    """RW4 arena dictionary (count at 0x20, table at 0x30, 24-byte entries, type id last): what export.location_records and the
    reference arenas.entries read."""
    if data[:7] != b'\x89RW4xb2':
        raise ValueError('not an Xbox RW4 arena')
    count, table = be32(data, 0x20), be32(data, 0x30)
    if table + count * 24 > len(data):
        raise ValueError('RW4 dictionary outside the file')
    return [struct.unpack_from('>6I', data, table + 24 * i)[5] for i in range(count)], be32(data, 0x58)


RW4_TYPES = {0x000200E8: 'texture', 0x000200E9: 'vertex descriptor', 0x000200EA: 'vertex buffer', 0x000200EB: 'index buffer',
             0x00EB0001: 'model data (bones)', 0x00EB0004: 'spline data', 0x00EB0005: 'material table', 0x00EB0008: 'model header',
             0x00EB0009: 'locators', 0x00EB000A: 'volume link', 0x00EB000B: 'external references', 0x00EB000D: 'instance info',
             0x00EB000E: 'morph descriptor', 0x00EB0019: 'mission volume set', 0x00EB0023: 'mesh skin descriptor', 0x00010031: 'raw buffer',
             0x00020081: 'vertex declaration summary'}  # names as the reference readers (rx2_parser, rx2_skeleton, map_volumes) give them


def decode_xdbf(data):
    """spa.bin XDBF (public Xbox dashboard-file layout, checked against the data): 'XDBF', u32 version, u32 entry table length,
    u32 entry count, u32 free table length, u32 free count; entries {u16 namespace, u64 id, u32 offset, u32 length}; data after
    the entry and free tables. Sections XSTR (strings), XACH (achievements) and XTHD (title) decoded; images are PNG."""
    magic, version, table_len, count, free_len, free_count = struct.unpack_from('>4sIIIII', data, 0)
    if magic != b'XDBF':
        raise ValueError('not XDBF')
    base = 24 + table_len * 18 + free_len * 8
    entries = []
    for i in range(count):
        ns, eid, off, length = struct.unpack_from('>HQII', data, 24 + i * 18)
        blob = data[base + off:base + off + length]
        if base + off + length > len(data):
            raise ValueError('XDBF entry outside the file')
        entries.append({'namespace': ns, 'id': eid, 'offset': base + off, 'length': length, 'magic': ascii_magic(blob[:4]), 'blob': blob})
    strings, achievements, title, images, sections = {}, [], None, {}, []
    for e in entries:
        blob = e['blob']
        tag = blob[:4]
        sections.append({k: v for k, v in e.items() if k != 'blob'} | ({'id_tag': struct.pack('>Q', e['id']).lstrip(b'\0').decode('ascii', 'replace')} if e['namespace'] == 1 else {}))
        if blob[:8] == b'\x89PNG\r\n\x1a\n':
            images[e['id']] = blob
        elif tag == b'XSTR':
            n = struct.unpack_from('>H', blob, 12)[0]
            at, table = 14, {}
            for _ in range(n):
                sid, ln = struct.unpack_from('>HH', blob, at)
                table[sid] = blob[at + 4:at + 4 + ln].decode('utf-8', 'replace')
                at += 4 + ln
            strings[e['id']] = table
        elif tag == b'XACH':
            n = struct.unpack_from('>H', blob, 12)[0]
            for k in range(n):
                aid, label, desc, unach, image, score, unk, flags = struct.unpack_from('>HHHHIHHI', blob, 14 + k * 0x24)
                achievements.append({'id': aid, 'label_id': label, 'description_id': desc, 'unachieved_id': unach, 'image_id': image,
                                     'gamerscore': score, 'word_14': unk, 'flags': f'{flags:08X}'})
        elif tag == b'XTHD':
            title = {'raw_hex': blob[12:].hex(), 'title_id': f'{be32(blob, 12):08X}'}
    english = strings.get(1) or (next(iter(strings.values())) if strings else {})
    for a in achievements:
        a.update(label=english.get(a['label_id']), description=english.get(a['description_id']), unachieved=english.get(a['unachieved_id']),
                 image_present=a['image_id'] in images)
    return {'version': f'{version:08X}', 'entry_table': table_len, 'entries': count, 'free_table': free_len, 'free_entries': free_count,
            'sections': sections, 'title': title, 'achievements': achievements, 'string_tables': {str(k): v for k, v in strings.items()},
            'image_ids': sorted(images)}, images


# ============================================================================ reference / repo decoders wrapped
class References:
    def __init__(self, reference, recipe_handler):
        sys.path.insert(0, str(reference))
        sys.path.insert(0, str(reference / 'tools/vendor/utt'))
        sys.path.insert(0, str(reference / 'tools/vendor/skate3_anim'))
        from tools.owned_game.big import BigArchive
        from tools.asset_pipeline import audio_formats, vlt
        self.BigArchive, self.audio, self.hash64 = BigArchive, audio_formats, vlt.hash64
        try:
            import rx2_parser
            self.rx2 = rx2_parser
        except Exception as exc:  # numpy-free parse still works through rw4_sections
            self.rx2, self.rx2_error = None, str(exc)
        try:
            with contextlib.redirect_stdout(io.StringIO()):
                import abin_importer
            self.abin = abin_importer
        except Exception:
            self.abin = None
        self.recipe = None
        if (recipe_handler / 'S3RecipeHandler/Recipe.py').is_file():
            sys.path.insert(0, str(recipe_handler))
            from S3RecipeHandler.Recipe import Recipe
            self.recipe = Recipe


def texture_info(refs, data):
    """Width / height / format of each texture in an RX2 (rx2_parser's header fields, no pixel decode)."""
    if not refs.rx2:
        return []
    f = refs.rx2.RX2File(data).parse()
    out = []
    for entry in f.entries:
        if not entry.is_texture or entry.info_offset is None or entry.info_offset + 40 > len(data):
            continue
        hdr = data[entry.info_offset:entry.info_offset + 40]
        size = int.from_bytes(hdr[36:40], 'big')
        out.append({'format': refs.rx2.FMT_NAMES.get(hdr[35], f'0x{hdr[35]:02X}'), 'width': (size & 0x1FFF) + 1, 'height': ((size >> 13) & 0x1FFF) + 1})
    return out


def decode_pngs(refs, data, stem):
    f = refs.rx2.RX2File(data).parse()
    written = []
    with contextlib.redirect_stdout(io.StringIO()):
        textures = f.decode_textures()
    for i, tex in enumerate(textures):
        path = stem.with_name(stem.name + ('' if i == 0 else f'_{i}') + '.png')
        path.parent.mkdir(parents=True, exist_ok=True)
        tex.save_png(path)
        written.append(path)
    return written, f.warnings


def recipe_v7(refs, data):
    """Character recipes (version 7: marquee/*.recipe) through S3RecipeHandler (the user's parser; credit S4M, C# reversing by
    Wispp). Checked by re-serialising: identical bytes => decoded."""
    if not refs.recipe:
        return None
    with contextlib.redirect_stdout(io.StringIO()):
        r = refs.recipe(recipe_bytes=data)
        rebuilt = bytes(r.get_bytes())
        body = r.to_json()
    return {'roundtrip_identical': rebuilt == data, 'json': body}


def snr_header(words):
    """EA SNR header word pair (reference audio_formats layout): u32 version|codec|channels-1|rate, u32 type|loop|samples."""
    h, f = words[0], words[1]
    return {'version': h >> 28, 'codec': (h >> 24) & 0xF, 'channels': ((h >> 18) & 0x3F) + 1, 'sample_rate': h & 0x3FFFF,
            'stream_type': f >> 30, 'looped': bool((f >> 29) & 1), 'samples': f & 0x1FFFFFFF}


def sns_blocks(data):
    """SNS body: blocks {u8 flag 0x00 / 0x80 last, u24 size incl. the 8-byte header, u32 samples}."""
    at, samples, blocks = 0, 0, 0
    while at + 8 <= len(data):
        flag, size = data[at], be32(data, at) & 0xFFFFFF
        if flag not in (0, 0x80) or size <= 8 or at + size > len(data):
            raise ValueError(f'SNS block chain broken at {at:#x}')
        samples += be32(data, at + 4)
        blocks += 1
        at += size
        if flag == 0x80:
            break
    return {'blocks': blocks, 'samples': samples, 'bytes_used': at, 'trailing': len(data) - at}


def abk_streams(refs, data):
    """ABKC bank: S10A sample bank at u32 +0x20, slot offsets after its capacity (+8); the streams are found by
    audio_formats.scan_snr (reference bank_layout_check.py checks the two agree)."""
    sfx = be32(data, 0x20)
    if data[sfx:sfx + 4] != b'S10A':
        raise ValueError('no S10A sample bank')
    cap = be32(data, sfx + 8)
    slots = []
    for i in range(cap):
        off = be32(data, sfx + 12 + 4 * i)
        if off == 0xFFFFFFFF:
            break
        slots.append(sfx + off)
    streams = refs.audio.scan_snr(data, sfx)
    return {'resident_size': be32(data, 0x18), 'slots': len(slots), 'slots_match_scan': [s.offset for s in streams] == slots,
            'streams': [{'offset': s.offset, 'codec': s.codec, 'channels': s.channels, 'sample_rate': s.sample_rate, 'samples': s.samples,
                         'seconds': round(s.seconds, 3), 'loop_start': s.loop_start} for s in streams]}


# ============================================================================ classification
def kind_of(path):
    p = path.lower()
    rules = [('data/content/world/stream/', 'world stream'), ('data/content/missions/', 'mission stream'), ('data/content/global_locators/', 'global locators'),
             ('data/db/', 'database vault'), ('data/content/recipe/createacharacter/', 'CAS part database'), ('data/content/createacharacter/', 'CAS part asset'),
             ('data/fe/cas/', 'CAS thumbnail'), ('data/content/recipe/marquee/', 'marquee character recipe'), ('data/content/marquee/', 'marquee character asset'),
             ('data/content/recipe/static/', 'park object recipe database'), ('data/content/recipe/dynamic/', 'park object recipe database'),
             ('data/content/static/', 'park object asset'), ('data/content/dynamic/', 'park object asset (dynamic)'), ('data/content/textures/', 'world texture'),
             ('data/content/world/models/', 'skybox / world model'), ('data/content/aipaths/', 'AI paths'), ('data/unlocks/', 'unlock list'),
             ('data/audio/', 'audio'), ('data/fe/languages/', 'localized text'), ('data/fe/source/images/', 'front-end image'),
             ('data/fe/source/screens/', 'front-end movie'), ('data/fe/subtitles/', 'subtitles'), ('data/scene/', 'scene / ICE data'),
             ('data/skatepark/', 'skate.Park template'), ('data/boundary/', 'challenge boundary'), ('data/stream/', 'stream tile list'),
             ('data/anim/', 'animation'), ('data/ropa2/', 'ROPA2 data')]
    for prefix, kind in rules:
        if p.startswith(prefix):
            return kind
    if p.endswith('.ver'):
        return 'build version'
    if p.endswith('dummy.txt'):
        return 'placeholder'
    return 'other'


class Cataloguer:
    def __init__(self, args, refs, package, out):
        self.a, self.refs, self.package, self.out = args, refs, package, out
        self.decoded = out / 'decoded'
        self.entries, self.unlocks, self.languages, self.cas_dbs = [], [], {}, []
        self.audio, self.rw4, self.recipes, self.streams, self.xml, self.anim, self.locators = {}, {}, {}, {}, {}, {}, []
        self.snr_headers = {}

    _base_scene = None

    def base_scene(self):
        """The base game's scene table (big/miscboot.big data/scene/scene_000.bin) the DLC scene_00N files replace."""
        if Cataloguer._base_scene is None:
            Cataloguer._base_scene = {}
            path = self.a.data / 'big/miscboot.big'
            if path.is_file():
                big = self.refs.BigArchive(path)
                entry = next((e for e in big.entries if e.path.lower() == 'data/scene/scene_000.bin'), None)
                if entry:
                    Cataloguer._base_scene = decode_scen(big.read(entry))
        return Cataloguer._base_scene

    def write(self, rel, value):
        export.dump(self.decoded / rel, value)
        return 'decoded/' + rel

    def entry(self, path, data, big_entry=None, container=None):
        e = {'path': path, 'size': len(data), 'sha256': sha(data), 'magic': data[:4].hex().upper(), 'magic_ascii': ascii_magic(data[:4]), 'kind': kind_of(path)}
        if big_entry is not None:
            e.update(stored_size=big_entry.stored_size, compression=big_entry.compression)
        if container:
            e['container'] = container
        try:
            fmt, decoder, status, extra = self.decode(path, data)
        except Exception as exc:
            fmt, decoder, status, extra = 'unknown', '', 'error', {'error': f'{type(exc).__name__}: {exc}'}
        e.update(format=fmt, decoder=decoder, status=status, **extra)
        self.entries.append(e)
        return e

    # Every branch names the format, the decoder (repo path or reference module) and the status:
    #   decoded  = parsed completely by a decoder run here (outputs listed), or by a repo/reference tool already run (output named)
    #   parsed   = container/header parsed and validated here; the payload itself is handled by the named native/reference decoder
    #   raw      = magic recorded, no decoder
    #   listed   = owned by another work stream (skate.Park templates and park objects: research/PARK_TEMPLATES.md); size/hash only
    PARK_OBJECTS = ('data/content/recipe/static/', 'data/content/recipe/dynamic/', 'data/content/static/', 'data/content/dynamic/')

    def decode(self, path, data):
        p, ext, name = path.lower(), Path(path).suffix.lower(), Path(path).name
        pkg = self.package
        if p.startswith(self.PARK_OBJECTS):
            # the skate.Park object databases (base twins static_db_xbfdba595_000 / dynamic_db_x946ad45d_000 in content/parkassets.big)
            # and their RW4 models / textures; not decoded here (scope of research/PARK_TEMPLATES.md)
            return f'park object {ext[1:]} ({ascii_magic(data[:4])})', 'research/PARK_TEMPLATES.md (park agent; not decoded here)', 'listed', {}
        if ext == '.ver':
            return 'build version text', 'tools/dlc/catalog_dlc.py decode_ver', 'decoded', {'value': decode_ver(data)}
        if name.lower() == 'dummy.txt':
            return 'empty placeholder', '', 'decoded', {'value': 'empty file' if not data else data[:64].hex()}
        if ext == '.unlock':
            rows = decode_unlock_list(data)
            self.unlocks.append({'file': path, 'rows': rows})
            return 'unlock list (CATEGORY,name text)', 'tools/dlc/catalog_dlc.py decode_unlock_list', 'decoded', {'rows': len(rows)}
        if p.startswith('data/db/'):
            mission = REPO / 'private/mission-data/dlc' / pkg
            if ext == '.vlt' or ext == '.bin' and data[:4] == b'StrE':
                return ('attrib vault (VLT)' if ext == '.vlt' else 'attrib vault heap (BIN, StrE)'), 'tools/mission_data/export_dlc.py -> export.Catalog (reference asset_pipeline/vlt.py)', \
                    'decoded', {'output': f'private/mission-data/dlc/{pkg}/collections.jsonl', 'output_present': (mission / 'collections.jsonl').is_file()}
            if ext == '.opt' and data[:4] == b'EndC':
                return 'EndC end-chunk marker', 'tools/dlc/catalog_dlc.py', 'decoded', {'value': {'tag': 'EndC', 'size': be32(data, 4), 'words': list(struct.unpack_from('>2I', data, 8))}}
            if ext == '.txt':
                return 'attrib summary report (text)', 'text', 'decoded', {'lines': data.count(b'\n')}
            if ext == '.xml':
                root = ET.fromstring(data)
                return 'vault list XML', 'xml', 'decoded', {'value': [v.text for v in root]}
        if ext == '.big' and data[:4] == b'EB\x00\x03':
            return 'EB BIG v3 (nested)', 'reference tools/owned_game/big.py', 'decoded', {'nested': True}
        if p.startswith('data/fe/languages/') and data[:4] in (b'\0\x90\x03\0', b'\x01\x90\x03\0'):
            return ('language strings (chunk 0x39000)' if data[0] == 0 else 'language histogram (chunk 0x39001)'), \
                'tools/mission_data/export.py read_localization', 'decoded', {'output': 'decoded/languages/<language>.json'}
        if ext in ('.xst',) and data[:4] == b'ATOC':
            atoc = decode_atoc(data)
            self.streams.setdefault(str(Path(path).parent.as_posix()), {})[name] = {'atoc_records': len(atoc['records']), 'stream_hash': atoc['stream_hash']}
            return 'stream asset table (ATOC v3)', 'reference skate3_streams.read_atoc layout; assets/src/rx2_world.cpp', 'decoded', {'records': len(atoc['records'])}
        if ext == '.xsf' and data[:4] == b'SFIL':
            assets = sfil_assets(data)
            self.streams.setdefault(str(Path(path).parent.as_posix()), {})[name] = {'sfil_assets': len(assets)}
            if p.startswith('data/content/world/stream/'):
                # the seven DLC worlds were converted by the reference convert_map (HANDOFF "All Skate 3 worlds + DLC")
                stream = path.split('/')[4]
                skate = REPO / 'private/maps' / (re.sub(r'(?i)^dist_', '', stream) + '.skate')
                return 'stream cell file (SFIL)', 'reference asset_pipeline install.convert_map / assets/src/rx2_world.cpp', 'decoded' if skate.is_file() else 'parsed', \
                    {'assets': len(assets), **({'output': skate.relative_to(REPO).as_posix()} if skate.is_file() else {'note': 'no converted map for this stream'})}
            triggers = REPO / 'private/mission-data/dlc' / pkg / 'triggers.json'
            if name.startswith('cSim_') and triggers.is_file():
                return 'stream cell file (SFIL)', 'reference world-stream-inspect/arenas.big_arenas + export.mission_volumes (tools/dlc/export_dlc_missions.py)', 'decoded', \
                    {'assets': len(assets), 'output': triggers.relative_to(REPO).as_posix()}
            return 'stream cell file (SFIL)', 'mission presentation / texture cells: RW4 models and textures (assets/src/rx2_world.cpp reads the same cells)', 'parsed', {'assets': len(assets)}
        if ext in ('.xsm', '.xss', '.xmm') and data[:4] in (b'CMAP', b'CSPA', b'MMAP'):
            value = decode_stream_map(data)
            rel = self.write('streams/' + path.removeprefix('data/content/') + '.json', value)
            return f'stream map ({data[:4].decode()})', 'tools/dlc/catalog_dlc.py decode_stream_map', 'decoded', {'output': rel, 'count': value['count']}
        if ext == '.loc' and data[:9] == b'<Location':
            recs = [{'locator': n, 'matrix': m} for n, m in export_dlc.loc_records(data.decode('utf-8', 'replace'))]
            self.locators.append({'source': path, 'locators': recs})
            return 'locator table XML', 'tools/mission_data/export_dlc.py loc_records', 'decoded', {'locators': len(recs)}
        if ext == '.rx2' and data[:7] == b'\x89RW4xb2':
            return self.rx2(path, data)
        if ext == '.xml':
            return self.xml_file(path, data)
        if ext == '.toc' and data[:4] == b'STOC':
            value = decode_stoc(data)
            rel = self.write('recipes/' + name + '.json', value)
            self.recipes.setdefault(str(Path(path).with_suffix('')), {})['toc'] = {'assets': len(value['assets'])}
            return 'recipe asset table (STOC)', 'tools/dlc/catalog_dlc.py decode_stoc', 'decoded', {'output': rel, 'assets': len(value['assets'])}
        if ext == '.txt' and data[:12] == b'XBOX2 Asset ':
            recs = stoc_log(data.decode('ascii', 'replace'))
            self.recipes.setdefault(str(Path(path).with_suffix('')), {})['log'] = recs
            return 'recipe build log (text)', 'text (tools/dlc/catalog_dlc.py stoc_log)', 'decoded', {'assets': len(recs)}
        if ext == '.unlocks':
            self.recipes.setdefault(str(Path(path).with_suffix('')), {})['unlocks'] = data
            return 'recipe unlock table (.unlocks)', 'tools/dlc/catalog_dlc.py decode_unlocks_bin', 'decoded', {'output': 'decoded/recipes/<name>.unlocks.json'}
        if ext == '.recipe':
            version = be32(data, 0)
            if '/recipe/marquee/' in p and version == 7:
                r = recipe_v7(self.refs, data)
                if r:
                    rel = self.write('recipes/' + name + '.json', r)
                    # S3RecipeHandler reads the asset lists (slot -> asset -> model arena, material, textures); with the
                    # only-model-textures flag of these files it stops there, so get_bytes() does not rebuild the tail.
                    return 'character recipe v7', 'S3RecipeHandler (user code) Recipe (asset lists)', 'decoded' if r['roundtrip_identical'] else 'parsed', \
                        {'output': rel, 'roundtrip_identical': r['roundtrip_identical'], 'only_load_model_textures': r['json'].get('only_load_model_textures')}
            if '/recipe/createacharacter/' in p:
                return f'compiled CAS part recipe v{version}', 'XML twin decoded by tools/cas/cas_export.py parsing (binary not parsed)', 'raw', {'note': 'the .xml beside it is the authored source of the same database'}
            return f'compiled world-object recipe v{version}', 'XML twin decoded (binary not parsed)', 'raw', {'note': 'the .xml beside it is the authored source'}
        if ext == '.ems':
            emitters = self.refs.audio.ems_emitters(data)
            rel = self.write('audio/' + name + '.json', emitters)
            self.audio[path] = {'emitters': len(emitters)}
            return 'world audio emitters (.ems)', 'reference asset_pipeline/audio_formats.ems_emitters', 'decoded', {'output': rel, 'emitters': len(emitters)}
        if ext == '.snr':
            words = struct.unpack_from('>' + 'I' * (len(data) // 4), data)
            info = snr_header(words) | {'words': [f'{w:08X}' for w in words]}
            self.snr_headers[Path(path).stem.lower()] = info
            return 'EA SNR stream header', 'reference audio_formats layout', 'decoded', {'value': info}
        if ext == '.sns':
            info = sns_blocks(data)
            self.audio[path] = info
            return 'EA SNS stream body (XMA blocks)', 'reference audio_formats block layout; PCM needs vgmstream (not run)', 'parsed', {'value': info}
        if ext == '.abk' and data[:4] == b'ABKC':
            info = abk_streams(self.refs, data)
            rel = self.write('audio/' + name + '.json', info)
            return 'EA ABKC audio bank', 'reference audio_formats.scan_snr + bank_layout_check layout; PCM needs vgmstream (not run)', 'parsed', {'output': rel, 'streams': len(info['streams'])}
        if ext in ('.apt', '.const') and data[:4] == b'Apt ':
            head = data[:24].split(b'\x1a', 1)[0].decode('ascii', 'replace')
            return f'APT movie ({head})' if ext == '.apt' else f'APT constants ({head})', 'assets/src/apt.cpp parse_apt (native, movie + .const) / tools/hud_data/export.py', 'parsed', {'header': head}
        if ext == '.sub':
            return 'subtitle record (.sub)', '', 'raw', {'hex': data[:64].hex(), 'ascii': ascii_magic(data[:32]) if len(data) <= 32 else ''}
        if ext == '.geo' and data[:3] == b'Sk8':
            return 'APT geometry (Sk8)', 'assets/src/apt.cpp parse_apt_geo', 'parsed', {}
        if ext == '.park':
            return 'skate.Park template', 'research/PARK_TEMPLATES.md (format owned by the park agent; not decoded here)', 'listed', {}
        if ext == '.abin' and self.refs.abin:
            with contextlib.redirect_stdout(io.StringIO()):
                f = self.refs.abin.AbinFile(data)
            info = {'bones': f.hierarchy.num_bones if f.hierarchy else None, 'clips': [{'name': c.header.name, 'frames': c.num_frames, 'fps': c.fps} for c in f.clips],
                    'poses': [p_.header.name for p_ in f.poses]}
            self.anim[path] = info
            return 'EA ANT animation database (.abin)', 'reference vendor/skate3_anim/abin_importer.AbinFile (+ tools/cas/abin_decode.py)', 'parsed', {'value': info}
        if ext == '.r2b' and data[:4] == b'ROPA':
            version = data[:16].split(b'\0', 1)[0].decode('ascii', 'replace')
            names = sorted(set(re.findall(rb'[A-Za-z_][A-Za-z0-9_]{3,40}', data[:4096])))[:20]
            return f'ROPA2 file ({version})', '', 'raw', {'header': version, 'names_in_first_4k': [n.decode() for n in names]}
        if p.startswith('data/scene/'):
            if data[:4] == b'scen':
                value = decode_scen(data)
                base = self.base_scene()
                if base:
                    known = {s['name'] for s in base['scenes']}
                    value['new_scenes_vs_base_scene_000'] = [s['name'] for s in value['scenes'] if s['name'] not in known]
                    value['base_scenes_missing'] = sorted(known - {s['name'] for s in value['scenes']})
                    known_res = {tuple(r) for r in base['resources']}
                    value['resources_added_vs_base'] = [r for r in value['resources'] if tuple(r) not in known_res]
                    value['base_resources_missing'] = len(known_res - {tuple(r) for r in value['resources']})
                rel = self.write('scene/' + name + '.json', value)
                return 'scene table (scen v1)', 'tools/dlc/catalog_dlc.py decode_scen (layout from the data; field roles not verified)', 'decoded', \
                    {'output': rel, 'scenes': len(value['scenes']), 'resources': len(value['resources']), 'new_scenes': len(value.get('new_scenes_vs_base_scene_000', []))}
            return 'ICE data', '', 'raw', {'header_words_le': list(struct.unpack_from('<4I', data, 0)), 'note': 'base twin: big/scene.big data/scene/ice_000.bin'}
        return 'unknown', '', 'raw', {}

    def rx2(self, path, data):
        types, header_type = rw4_sections(data)
        names = collections.Counter(RW4_TYPES.get(t, f'0x{t:08X}') for t in types)
        extra = {'rw4_type': f'{header_type:08X}', 'sections': dict(names)}
        p = path.lower()
        if 0x00EB0009 in types:
            recs = list(export.location_records(data))
            self.locators.append({'source': path, 'locators': [{'locator': r['locator'], 'matrix': r['matrix']} for r in recs]})
            return 'RW4 locator arena', 'tools/mission_data/export.py location_records', 'decoded', extra | {'locators': len(recs)}
        textures = texture_info(self.refs, data) if 0x000200E8 in types else []
        if textures:
            extra['textures'] = textures
            want = self.a.png == 'all' or (self.a.png == 'fe' and p.startswith('data/fe/'))
            if want and self.refs.rx2:
                stem = self.out / 'png' / Path(path).with_suffix('')
                written, warnings = decode_pngs(self.refs, data, stem)
                extra['png'] = [w.relative_to(self.out).as_posix() for w in written]
                if warnings:
                    extra['png_warnings'] = warnings
                status = 'decoded' if len(written) == len(textures) else 'parsed'
            else:
                status = 'parsed'
            return 'RW4 texture', 'reference vendor/utt/rx2_parser (Xenos untile + DXT); native assets/include/skate3/assets/rx2_ui_textures.hpp (UI)', status, extra
        if p.startswith('data/content/aipaths/'):
            return 'RW4 AI path arena', 'tools/livingworld/aipath_data.py (base worlds; DLC needs stream scoping, maps-pipeline.md 3)', 'parsed', extra
        if 0x00EB0001 in types or 0x000200E9 in types:
            if 'createacharacter' in p or '/marquee/' in p:
                dec = 'CAS / character model: tools/cas/cas_build.py, assets/src/cas_part_geometry.cpp (reference retail_character.py)'
            else:
                dec = 'world model: reference vendor/utt/mdl_parser (tools/park/convert_park_objects.py route) / assets/src/rx2_world.cpp'
            return 'RW4 model', dec, 'parsed', extra
        return 'RW4 arena', 'assets/tools/rx2_inspect.cpp (native inspector)', 'parsed', extra

    def xml_file(self, path, data):
        root = ET.fromstring(data)
        p = path.lower()
        if root.tag == 'Boundary':
            pts = [[float(x) for x in pt.text.split(',')] for pt in root.findall('Point')]
            rel = self.write('boundary/' + Path(path).name + '.json', pts)
            return 'challenge boundary polygon XML', 'xml (tools/dlc/catalog_dlc.py)', 'decoded', {'output': rel, 'points': len(pts)}
        if root.tag == 'StreamTiles':
            tiles = [{'center': [float(x) for x in t.findtext('Center').split(',')], 'tiles': [[float(x) for x in u.text.split(',')] for u in t.findall('Tile')]} for t in root.findall('StreamTile')]
            rel = self.write('stream_tiles/' + Path(path).name + '.json', tiles)
            return 'stream tile list XML', 'xml (tools/dlc/catalog_dlc.py)', 'decoded', {'output': rel, 'tiles': len(tiles)}
        if root.tag == 'compositeasset':
            kind = root.get('type')
            mods = root.findall('.//mod')
            info = {'asset': root.get('n'), 'type': kind, 'schema': root.get('schemaversion'), 'datetime': root.get('datetime'), 'components': len(root.findall('comp')), 'models': len(mods), 'materials': len(root.findall('mat'))}
            if '/recipe/createacharacter/' in p:
                self.cas_dbs.append((path, data))
                return 'CAS part database XML (compositeasset CreateACharacter)', 'tools/cas/cas_export.py parsing (tools/dlc/catalog_dlc.py cas inventory)', 'decoded', info
            if kind == 'Marquee':
                info['slots'] = [c.get('n') for c in root.findall('comp')]
            else:
                info['model_names'] = sorted({m.get('n') for m in mods})
            rel = self.write('recipes/' + Path(path).name + '.json', info)
            return f'recipe XML (compositeasset {kind})', 'xml (export_pro_materials.py / cas_export.py read the same schema)', 'decoded', {'output': rel, **{k: info[k] for k in ('type', 'models')}}
        return f'XML <{root.tag}>', 'xml', 'decoded', {'root': root.tag, 'children': len(root)}


# ============================================================================ CAS inventory (cross-pack)
def cas_parts(xml):
    """cas_export.py's part walk (comp -> mod -> lod 0 matvar, mat flags override model flags) plus each part's lod 0 arena id
    and its material's texture ids (<sp id chn>)."""
    mats, mat_tex = {}, {}
    for m in re.finditer(r'<mat id="0x([0-9a-fA-F]+)"[^>]*>(.*?)</mat>', xml, re.S):
        mats[m.group(1).lower()] = cas_export.ud(m.group(2))
        mat_tex[m.group(1).lower()] = re.findall(r'<sp id="0x([0-9a-fA-F]+)" chn="(\w+)"', m.group(2))
    out = {}
    for comp in re.finditer(r'<comp n="(\w+)">(.*?)</comp>', xml, re.S):
        slot = comp.group(1)
        for mod in re.finditer(r'<mod id="0x([0-9a-fA-F]+)" n="([^"]+)">(.*?)</mod>', comp.group(2), re.S):
            model_flags = cas_export.ud(mod.group(3).split('<lod', 1)[0])
            lod0 = re.search(r'<lod idx="0"[^>]*arenaid="0x([0-9a-fA-F]+)".*?</lod>', mod.group(3), re.S)
            if not lod0:
                continue
            for var in re.finditer(r'<matvar id="0x([0-9a-fA-F]+)" n="([^"]+)"', lod0.group(0)):
                mid = var.group(1).lower()
                f = {**model_flags, **{k: v for k, v in mats.get(mid, {}).items() if v}}
                f['ModelName'] = f.get('ModelName') or mod.group(2)
                f['MaterialVariantName'] = var.group(2)
                gender = f.get('Gender', '')
                prefix = '*/' if slot == 'Feet' else (gender + '/' if gender in ('male', 'female') else '')
                out[(mod.group(1).lower(), mid)] = {'slot': slot, 'model_id': mod.group(1).lower(), 'material_id': mid, 'arena': lod0.group(1).lower(),
                                                   'textures': [{'id': t.lower(), 'channel': c} for t, c in mat_tex.get(mid, [])],
                                                   'thumbnail': (prefix + slot + '/' + mod.group(2) + '_' + var.group(2)).lower(), 'fields': f}
    return out


def collection_strings(rows):
    """Every text value in a collections.jsonl row set: {string: [(record id, field)]}."""
    index = collections.defaultdict(list)

    def walk(v, rid, field):
        if isinstance(v, str):
            if v:
                index[v].append((rid, field))
        elif isinstance(v, dict):
            for k in ('source', 'name', 'locator'):
                if isinstance(v.get(k), str) and v[k]:
                    index[v[k]].append((rid, field))
            for k, x in v.items():
                if k not in ('source', 'name', 'locator') and isinstance(x, (dict, list)):
                    walk(x, rid, field)
        elif isinstance(v, list):
            for x in v:
                walk(x, rid, field)
    for r in rows:
        index[r['name']].append((r['id'], '<record name>'))
        for fname, f in r['fields'].items():
            walk(f.get('value'), r['id'], fname)
    return index


def read_rows(path):
    if not path.is_file():
        return []
    with path.open(encoding='utf-8') as f:
        return [json.loads(line) for line in f]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--xenia', type=Path, default=DEFAULT_XENIA, help='Xenia-extracted packages (<hash>/*.big, spa.bin)')
    ap.add_argument('--stfs', type=Path, default=DEFAULT_STFS, help='the STFS package files (skate 3 data/dlc/<hash>)')
    ap.add_argument('--data', type=Path, default=DEFAULT_DATA, help='base game data folder (content/createacharacter.big, content/marquee.big)')
    ap.add_argument('--reference-root', type=Path, default=DEFAULT_REFERENCE)
    ap.add_argument('--recipe-handler', type=Path, default=DEFAULT_RECIPE_HANDLER)
    ap.add_argument('--out', type=Path, default=REPO / 'private/dlc')
    ap.add_argument('--png', choices=('none', 'fe', 'all'), default='fe', help='decode RX2 textures to PNG: front-end images only (default), all, or none')
    ap.add_argument('--only', default='', help='comma separated package folder names')
    ap.add_argument('--skip-stfs', action='store_true', help='skip the STFS byte-for-byte check (it reads ~1.2 GB)')
    a = ap.parse_args()
    out = a.out.resolve()
    if not out.is_relative_to(REPO / 'private'):
        raise ValueError('Game-derived outputs must stay under the checkout private/ directory')
    refs = References(a.reference_root.resolve(), a.recipe_handler.resolve())
    packages = sorted(p for p in a.xenia.iterdir() if p.is_dir())
    if a.only:
        packages = [p for p in packages if p.name in a.only.split(',')]
    summary, all_unlocks, cas_dbs, catalogues = [], {}, {}, {}
    for folder in packages:
        pkg = folder.name
        dest = out / pkg
        cat = Cataloguer(a, refs, pkg, dest)
        info = {'package': pkg}
        # ---- STFS package: header, file table, byte-for-byte check against the Xenia extraction
        stfs_path = a.stfs / pkg
        if stfs_path.is_file():
            s = Stfs(stfs_path)
            header, thumb = s.header()
            files = []
            for f in s.files:
                row = dict(f)
                if not f['folder'] and not a.skip_stfs:
                    row['sha256'] = s.digest(f)
                    twin = folder / f['name']
                    row['xenia_file'] = twin.is_file()
                    if twin.is_file():
                        row['xenia_size'] = twin.stat().st_size
                        row['xenia_sha256'] = file_sha(twin)
                        row['identical'] = row['xenia_sha256'] == row['sha256'] and row['xenia_size'] == f['size']
                    if f['name'].lower() == 'spa.bin':
                        spa, images = decode_xdbf(s.read(f))
                        export.dump(dest / 'decoded/spa.json', spa)
                        for iid, png in images.items():
                            (dest / 'png/spa').mkdir(parents=True, exist_ok=True)
                            (dest / f'png/spa/{iid:016X}.png').write_bytes(png)
                        row['decoded'] = {'output': 'decoded/spa.json', 'achievements': len(spa['achievements']), 'images': len(images), 'sections': len(spa['sections'])}
                files.append(row)
            if thumb:
                (dest / 'png').mkdir(parents=True, exist_ok=True)
                (dest / 'png/stfs_thumbnail.png').write_bytes(thumb)
            stfs_info = {'file': str(stfs_path), 'size': stfs_path.stat().st_size, 'header': header, 'files': files}
            export.dump(dest / 'stfs.json', stfs_info)
            info.update(display_name=header['display_name'], stfs_magic=header['magic'], stfs_files=[f['name'] for f in files],
                        stfs_identical=all(f.get('identical', False) for f in files if not f['folder']) if not a.skip_stfs else None)
            s.close()
        # ---- the package's BIG(s) (and spa.bin from the Xenia folder when the STFS step was skipped)
        for big in sorted(folder.glob('*.big')):
            archive = refs.BigArchive(big)
            info.update(archive=big.name, archive_size=big.stat().st_size, entries=len(archive.entries))
            for be in archive.entries:
                data = archive.read(be)
                e = cat.entry(be.path, data, be)
                if e['format'].startswith('EB BIG'):
                    with tempfile.TemporaryDirectory() as tmp:
                        nested_path = Path(tmp) / 'nested.big'
                        nested_path.write_bytes(data)
                        nested = refs.BigArchive(nested_path)
                        e['nested_entries'] = len(nested.entries)
                        for ne in nested.entries:  # nested entries carry a full path (subtitles) or a bare name (speech headers)
                            inner = ne.path if '/' in ne.path else Path(be.path).parent.as_posix() + '/' + ne.path
                            cat.entry(inner, nested.read(ne), ne, container=be.path)
        # ---- per-package second pass: languages, recipe tables, locators, stream summaries, audio pairing
        lang = collections.defaultdict(dict)
        for big in sorted(folder.glob('*.big')):
            archive = refs.BigArchive(big)
            chunks = collections.defaultdict(dict)
            for be in archive.entries:
                m = re.match(r'data/fe/languages/([^/]+)/LANGUAGE_\w+?_(HISTOGRAM_)?', be.path)
                if m:
                    chunks[m.group(1)]['histogram' if m.group(2) else 'strings'] = archive.read(be)
            for language, c in chunks.items():
                if 'strings' in c and 'histogram' in c:
                    lang[language] = {f'{k:08X}': v for k, v in export.read_localization(c['strings'], c['histogram']).items()}
                    export.dump(dest / f'decoded/languages/{language}.json', lang[language])
        info['languages'] = {k: len(v) for k, v in lang.items()}
        spa = folder / 'spa.bin'
        if spa.is_file():  # the package's XDBF title data, catalogued as an STFS-level file
            data = spa.read_bytes()
            value, images = decode_xdbf(data)
            if not (dest / 'decoded/spa.json').is_file():
                export.dump(dest / 'decoded/spa.json', value)
                for iid, png in images.items():
                    (dest / 'png/spa').mkdir(parents=True, exist_ok=True)
                    (dest / f'png/spa/{iid:016X}.png').write_bytes(png)
            cat.entries.append({'path': 'spa.bin', 'container': 'STFS package (beside the BIG)', 'size': len(data), 'sha256': sha(data), 'magic': data[:4].hex().upper(),
                                'magic_ascii': ascii_magic(data[:4]), 'kind': 'title data (XDBF)', 'format': 'XDBF', 'decoder': 'tools/dlc/catalog_dlc.py decode_xdbf',
                                'status': 'decoded', 'output': 'decoded/spa.json', 'achievements': len(value['achievements']), 'images': len(images)})
        for stem, parts in cat.recipes.items():
            if 'unlocks' in parts:
                value = decode_unlocks_bin(parts['unlocks'], recipe_unlock_names(cat, stem), refs.hash64)
                export.dump(dest / f'decoded/recipes/{Path(stem).name}.unlocks.json', value)
                parts['unlocks'] = {'records': len(value['records']), 'resolved': value.get('resolved', 0)}
            if 'toc' in parts and 'log' in parts:
                toc = json.loads((dest / f'decoded/recipes/{Path(stem).name}.toc.json').read_text(encoding='utf-8'))
                parts['toc_matches_log'] = [(int(x['asset_id'], 16), x['main_memory'], x['graphics_memory']) for x in toc['assets']] == parts['log']
                parts['log'] = len(parts['log'])
        export.dump(dest / 'decoded/recipes/summary.json', cat.recipes)
        export.dump(dest / 'decoded/locators.json', cat.locators)
        export.dump(dest / 'decoded/streams.json', cat.streams)
        export.dump(dest / 'decoded/animation.json', cat.anim)
        for e in cat.entries:  # pair each .sns body with its .snr header (same stem, same folder or a nested header bank)
            if e['path'].lower().endswith('.sns'):
                h = cat.snr_headers.get(Path(e['path']).stem.lower())
                if h:
                    e['snr_header'] = h
                    e['samples_match_header'] = h['samples'] == e['value']['samples']
        cat.unlocks and export.dump(dest / 'decoded/unlocks.json', cat.unlocks)
        all_unlocks[pkg] = cat.unlocks
        cas_dbs[pkg] = cat.cas_dbs
        counts = collections.Counter(e['status'] for e in cat.entries)
        kinds = collections.defaultdict(collections.Counter)
        for e in cat.entries:
            kinds[e['kind']][e['status']] += 1
        info.update(status=dict(counts), kinds={k: dict(v) for k, v in sorted(kinds.items())})
        export.dump(dest / 'catalog.json', {'package': info, 'entries': cat.entries})
        catalogues[pkg] = cat
        summary.append(info)
        print(json.dumps({k: info.get(k) for k in ('package', 'display_name', 'archive', 'entries', 'status', 'stfs_identical')}), flush=True)
    export.dump(out / 'summary.json', summary)
    if not a.only:
        cas_inventory(a, refs, out, cas_dbs, all_unlocks, catalogues)
    return 0


def recipe_unlock_names(cat, stem):
    """Unlock / SponsorUnlock / DlcID / CostumeID / ManufacturerID strings of the recipe's own XML twin (the .unlocks hashes are
    hash64 of these names)."""
    names = set()
    for path, data in cat.cas_dbs:
        if str(Path(path).with_suffix('')) == stem:
            names.update(re.findall(r'<cas\.(?:Unlock|SponsorUnlock|DlcID|CostumeID|ManufacturerID) value="([^"]+)"', data.decode('utf-8')))
    return names


def cas_inventory(a, refs, out, cas_dbs, all_unlocks, catalogues):
    """Every part the DLC cas_db files add over the base content/createacharacter.big database, where its assets ship, and what
    gates it (part Unlock / SponsorUnlock / DlcID; unlock lists that name the gate; db records that name it)."""
    base_big = refs.BigArchive(a.data / 'content/createacharacter.big')
    base_entry = next(e for e in base_big.entries if re.search(r'recipe/createacharacter/cas_db_.*\.xml$', e.path))
    base = cas_parts(base_big.read(base_entry).decode('utf-8'))
    archives = {'base:content/createacharacter.big': {e.path.lower() for e in base_big.entries}}
    fedyn = refs.BigArchive(a.data / 'big/fedynamic.big')
    archives['base:big/fedynamic.big'] = {e.path.lower().replace('\\', '/') for e in fedyn.entries}
    for pkg, cat in catalogues.items():
        archives[pkg] = {e['path'].lower() for e in cat.entries}
    names = {}
    for pkg in catalogues:
        stfs = out / pkg / 'stfs.json'
        names[pkg] = json.loads(stfs.read_text(encoding='utf-8'))['header']['display_name'] if stfs.is_file() else pkg

    def owners(rel):
        return sorted(k for k, paths in archives.items() if rel.lower() in paths)
    dbs = {}
    for pkg, items in cas_dbs.items():
        for path, data in items:
            dbs[(pkg, path)] = cas_parts(data.decode('utf-8'))
    union = {}
    for (pkg, path), parts in sorted(dbs.items(), key=lambda kv: kv[0][1]):
        for key, part in parts.items():
            if key in base:
                continue
            row = union.setdefault(key, dict(part, listed_in=[]))
            row['listed_in'].append(f'{Path(path).stem} ({names.get(pkg, pkg)})')
    # db records naming a gate (progression rewards etc.), across the base export and every DLC export
    rows = read_rows(REPO / 'private/mission-data/collections.jsonl')
    for row in rows:
        row['package'] = 'base'
    for pkg in catalogues:
        for row in read_rows(REPO / 'private/mission-data/dlc' / pkg / 'collections.jsonl'):
            row['package'] = pkg
            rows.append(row)
    strings = collection_strings(rows)
    by_id = {r['id']: r for r in rows}
    unlock_refs = collections.defaultdict(list)
    for pkg, lists in all_unlocks.items():
        for lst in lists:
            for r in lst['rows']:
                unlock_refs[r['name']].append({'package': pkg, 'pack': names.get(pkg, pkg), 'file': lst['file'], 'category': r['category']})
    inventory = []
    for key, part in sorted(union.items(), key=lambda kv: (kv[1]['fields'].get('DlcID', ''), kv[1]['slot'], kv[1]['fields']['ModelName'], kv[1]['fields']['MaterialVariantName'])):
        f = part['fields']
        model_rel = f"data/content/createacharacter/model/cas_db/{part['slot']}/0x{part['arena']}.rx2"
        tex = [{'id': t['id'], 'channel': t['channel'], 'in': owners(f"data/content/createacharacter/texture/0x{t['id']}.rx2")} for t in part['textures']]
        thumb = part['thumbnail']
        probes = [thumb.replace('*/', g + '/') for g in ('male', 'female')] if thumb.startswith('*/') else [thumb]
        thumb_in = sorted({o for pr in probes for o in owners('data/fe/cas/' + pr + '.rx2')})
        gates = [g for g in (f.get('Unlock'), f.get('SponsorUnlock')) if g]
        granted = []
        for g in gates:
            granted += unlock_refs.get(g, [])
        db_refs = []
        for g in gates:
            for rid, field in strings.get(g, [])[:12]:
                r = by_id.get(rid)
                db_refs.append({'gate': g, 'record': rid, 'class': r['class'] if r else '', 'name': r['name'] if r else '', 'field': field, 'package': r['package'] if r else ''})
        inventory.append({'slot': part['slot'], 'model': f['ModelName'], 'material': f['MaterialVariantName'], 'model_id': part['model_id'], 'material_id': part['material_id'],
                          'gender': f.get('Gender', ''), 'dlc_id': f.get('DlcID', ''), 'unlock': f.get('Unlock', ''), 'sponsor_unlock': f.get('SponsorUnlock', ''),
                          'manufacturer': f.get('ManufacturerID', ''), 'cost': f.get('Cost', ''), 'is_used_in_game': f.get('IsUsedInGame', ''), 'description_id': f.get('DescriptionID', ''),
                          'listed_in': part['listed_in'], 'model_arena': '0x' + part['arena'], 'model_in': owners(model_rel), 'textures': tex,
                          'textures_missing': sum(not t['in'] for t in tex), 'thumbnail': 'data/fe/cas/' + thumb + '.rx2', 'thumbnail_in': thumb_in,
                          'granted_by_unlock_lists': granted, 'gate_named_in_db': db_refs, 'fields': f})
    export.dump(out / 'cas-inventory.json', inventory)
    cols = ['slot', 'gender', 'dlc_id', 'model', 'material', 'unlock', 'sponsor_unlock', 'manufacturer', 'model_arena', 'model_in', 'textures_missing', 'thumbnail_in', 'granted', 'listed_in']
    with (out / 'cas-inventory.tsv').open('w', encoding='utf-8', newline='\n') as fh:
        fh.write('\t'.join(cols) + '\n')
        for r in inventory:
            vals = dict(r, model_in='|'.join(r['model_in']) or '-', thumbnail_in='|'.join(r['thumbnail_in']) or '-', listed_in='|'.join(r['listed_in']),
                        granted='|'.join(sorted({g['category'] + ':' + g['pack'] for g in r['granted_by_unlock_lists']})) or '-')
            fh.write('\t'.join(str(vals[c]) if vals[c] != '' else '-' for c in cols) + '\n')
    # cumulative check of the three DLC part databases (each later one a superset of the earlier ones)
    sets = {Path(path).stem: set(k for k in parts if k not in base) for (pkg, path), parts in dbs.items()}
    chain = sorted(sets, key=lambda s: int(s.rsplit('_', 1)[1]))
    report = {'base_parts': len(base), 'databases': {s: {'parts_total': len(next(p for (k, pp), p in dbs.items() if Path(pp).stem == s)), 'new_over_base': len(sets[s])} for s in chain},
              'cumulative': {f'{x} subset of {y}': sets[x] <= sets[y] for x, y in zip(chain, chain[1:])}, 'changed_base_parts': sum(1 for parts in dbs.values() for k in parts if k in base and parts[k]['fields'] != base[k]['fields']),
              'new_parts_union': len(inventory), 'by_dlc_id': dict(collections.Counter(r['dlc_id'] for r in inventory)),
              'by_gate': dict(collections.Counter(r['unlock'] or r['sponsor_unlock'] or '(none)' for r in inventory)),
              'model_owner': dict(collections.Counter('|'.join(r['model_in']) or 'MISSING' for r in inventory)),
              'with_missing_textures': sum(1 for r in inventory if r['textures_missing']), 'thumbnail_owner': dict(collections.Counter('|'.join(r['thumbnail_in']) or 'MISSING' for r in inventory))}
    export.dump(out / 'cas-inventory-summary.json', report)
    print(json.dumps(report, indent=1), flush=True)


if __name__ == '__main__':
    raise SystemExit(main())
