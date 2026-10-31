#!/usr/bin/env python3
"""Decode the pedestrian waypoint data of a district's `cSim_*.xsf` streams (read-only).

Record types (arena directory type ids, see arena_streams.RECORD_TYPES; names from TU3 `pegasus::RegisterArenaTypes`
82961660):

  0x00EB001A  pegasus::tWayPointData   waypoint groups (pedestrian plugin anchors: vending machine, trash can, ...)
  0x00EB001D  pegasus::tDMOData        dynamic map objects (DMO): world transform + bounds + ids + instance name string
  0x00EB0009  pegasus::tLocationData   named world locators (spawn / teleport locations)

All data is big-endian. Every record is an "offset-form" blob: header pointer slots hold byte offsets from the record
start (TU3 `Fixup` functions add the record base address, `Unfix` subtracts it; these tell which words are pointers).
Layouts (RECOVERED = read from data and from the TU3 functions named in the comments, INFERRED = interpretation):

tWayPointData  (Unfix 82964680 / Fixup 82964790; consumer Sk8::LivingWorld::Manager::RegisterWaypointData 826BCF78,
                Sk8::WaypointGroup::SetData 82E1C880)
  header 0x20 bytes: u32 group_count, u32 waypoint_count, u32 string_count (INFERRED: equals the number of NUL separated
                     strings in the string table in every record), u32 groups_offset (always 0x20), u32 waypoints_offset,
                     u32 strings_offset, u32 0, u32 0.   (offsets 0x0C/0x10/0x14 are the three relocated pointers)
  groups    @ groups_offset,    group_count   x 96 bytes (tWayPointGroup, stride RECOVERED from 82964680):
      +0x00 vec4  position (x,y,z,0)  centre of the group; SetData copies it into the Waypoint group entity position
      +0x10 vec4  aabb_min (x,y,z,0)
      +0x20 vec4  aabb_max (x,y,z,0)   (RECOVERED from data: min/max = bounds of the group's waypoint positions -/+ 1.0 m
                                        on every axis, position = their centre; verified for all 37 groups)
      +0x30 u64   group_uid     unique per group; not hash64 of any string found (kept raw; not read by 826BCF78/82E1C880)
      +0x38 u64   dmo_guid      GUID of the owning DMO: equals the `guid` field of exactly one tDMOData entry (RECOVERED from
                                data, all 37 groups); 826BD1A0 sends it in a cMsgWaypointGroupAdded message
      +0x40 u64   class_hash    Attrib class `livingworld_props` (hash64, RECOVERED: equals hash64("livingworld_props"))
      +0x48 u64   kind_hash     Attrib collection key inside livingworld_props = waypoint kind, e.g. hash64
                                ("waypoint_vendingmachine"). 826BD03C loads it and uses it as the entity-factory key
                                (Sk8::LW::LWPropFactory::InitCallbackMap 82E1A8F8 registers the waypoint_* names ->
                                CreateWaypointGroup 82E1ACC0 -> Sk8::WaypointGroup ctor 82E1C620 -> SetData).
      +0x50 u32   waypoint_count    (SetData reads group+80)
      +0x54 ptr   waypoints         -> first tWayPoint of this group (SetData reads group+84; consecutive in the array)
      +0x58 ptr   name              -> C string
      +0x5C ptr   type_name         -> C string "waypointgroup"
  waypoints @ waypoints_offset, waypoint_count x 48 bytes (tWayPoint; stride and pointer slots RECOVERED from 82964680):
      +0x00 vec4  position (x,y,z,0)    world metres (SetData copies it to runtime Waypoint+16)
      +0x10 vec4  orientation (x,y,z,0) unit vector, "facing" (copied to runtime Waypoint+32; used by
                                        TurnToFaceWaypointOrientation 826A0DC8: target = pedestrian position +
                                        orientation * targetOffset)
      +0x20 u32   index                 position of this waypoint inside its group (0,1,2,..) (RECOVERED from data)
      +0x24 ptr   group                 -> owning tWayPointGroup
      +0x28 ptr   name                  -> C string
      +0x2C ptr   type_name             -> C string "waypoint"
  strings   @ strings_offset .. end: NUL separated, shared by reference (the group name is the string of its waypoint 0).
      name format (RECOVERED from data): `0x<dmo_guid hex>::<dmo instance>|<prefab/source name>|<group node>|<locator>`
  Runtime-only state (not stored in the data): lock owner at Waypoint+52 (IsLocked = +52 != 0, 82E1A5B0), index at +56,
  tWayPoint pointer at +60 (SetData).

tDMOData       (Unfix 82961078 / Fixup 829610E0; header counts RECOVERED, ids INFERRED)
  header 0x20 bytes: u32 0, u32 count, u32 count (duplicate), u32 entries_offset (0x20), u32 strings_offset
                     (= entries_offset + 128*count), u32 0, u32 0, u32 0.
  entries @ entries_offset, count x 128 bytes:
      +0x00 4 x vec4 rows of a 4x4 transform (rows 0..2 = unit axes with w=0, row 3 = world position with w=1)
      +0x40 vec4 aabb_min, +0x50 vec4 aabb_max   (world-space bounds, contain the position)
      +0x60 u64 id_a   (unique per entry, kept raw)
      +0x68 u64 guid   (matches tWayPointData.dmo_guid)
      +0x70 u64 model_id  (identical for every instance of one model; equals the last 0x... id of the name's first
                           list; INFERRED to be the model cAssetID)
      +0x78 u32 runtime slot (zeroed by Fixup 829610F0.., so never trust the file value)
      +0x7C ptr name  -> C string  `<instance>_<id>:<id>:..::[<id>][<id>]..._HighLOD`

tLocationData  (Unfix 829625C8 / Fixup 829626C0; header RECOVERED)
  header 0x20 bytes: u32 count_a, u32 count_b (0 in every record seen), u32 0, u32 entries_offset (0x20),
                     u32 entries_b_offset, u32 strings_offset, u32 0, u32 0.
  entries @ entries_offset, count_a x 128 bytes:
      +0x00 4 x vec4 transform rows (as above), +0x40 aabb_min, +0x50 aabb_max (position -/+ 1.0 m)
      +0x60 u32 0, +0x64 ptr (null), +0x68 ptr name, +0x6C ptr type ("world"), +0x70 u64 id (raw), +0x78 u64 0
  (count_b entries would be 112 bytes with pointers at +0x60/+0x64; none exist in University.)

Relations (RECOVERED from data unless marked):
  * tWayPointData.group.dmo_guid == tDMOData.entry.guid for all 37 University groups, the DMO is in the same cell and the
    node path of the group name starts with the DMO instance name. The waypoint positions / orientations are rigidly
    attached to the DMO transform: (position - dmo.position) projected on the DMO axes rows (row-vector convention,
    world = position + sum(local[i] * axis[i])) is identical to 1e-4 m for every instance of one model_id.
  * group.class_hash/kind_hash = Attrib RefSpec (class `livingworld_props`, collection `waypoint_*`). That collection's
    text field Hash_48BD5E5A1C5EE7A1 names the pedestrian plugin descriptor `livingworld/PluginDescriptor/<x>.xml` (backslashes in the vault)
    (miscload.big); the descriptor holds <BehaviourPlugin name=... file=state/livingworldentities/pedestrian/plugin/<x>.xml>
    plus the TransferExpression that lets a pedestrian take it. See load_plugin_info().
  * Other DMO kinds (benches, newspaper boxes, most trash cans) have no tWayPointData: TU3 builds their waypoint groups
    at runtime from the model hotpoints (Sk8::LivingWorld::LWDynamicObjectModel::InitializeHotpoints 82C4E128:
    hotpoint type 1 -> waypoint_usetrashbin, 2 -> waypoint_newspaperbox, other (not 0/8) -> waypoint_sit), using the same
    96/48 byte structures (96 byte group with the kind hash at +0x48, count at +0x50, array at +0x54).

Standalone parsing needs only this file. The CLI needs the old recomp project's python tools (--setup-source) exactly
like arena_streams.py.
"""
from __future__ import annotations

import argparse
import json
import math
import re
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

TYPE_WAYPOINT = 0x00EB001A
TYPE_DMO = 0x00EB001D
TYPE_LOCATION = 0x00EB0009

HEADER_SIZE = 0x20
GROUP_STRIDE = 96
WAYPOINT_STRIDE = 48
DMO_STRIDE = 128
LOCATION_STRIDE = 128
LOCATION_B_STRIDE = 112
CELL_HALF = 50.0  # cells are 100 m squares centred on (x, z) of the cSim_<x>_<z> name

MASK64 = (1 << 64) - 1


# ---------------------------------------------------------------------------------------------------------------------
# Attrib / vault 64-bit name hash (same function as the recomp project's tools/asset_pipeline/vlt.py hash64;
# verified here against the data: hash64("waypoint_vendingmachine") == the kind_hash of every vending machine group).
# ---------------------------------------------------------------------------------------------------------------------
def _mix(a, b, c):
    for who, shift in ((0, 43), (1, -9), (2, 8), (0, 38), (1, -23), (2, 5), (0, 35), (1, -49), (2, 11), (0, 12), (1, -18), (2, 22)):
        if who == 0:
            a = ((a - b - c) ^ (c >> shift)) & MASK64
        elif who == 1:
            b = ((b - c - a) ^ (a << -shift)) & MASK64
        else:
            c = ((c - a - b) ^ (b >> shift)) & MASK64
    return a, b, c


def hash64(text):
    if not text:
        return 0
    data = text.encode('ascii')
    a = b = 0xABCDEF0011223344
    c = 0x9E3779B97F4A7C13
    pos = 0
    while len(data) - pos >= 24:
        x, y, z = struct.unpack_from('<QQQ', data, pos)
        a, b, c = _mix((a + x) & MASK64, (b + y) & MASK64, (c + z) & MASK64)
        pos += 24
    tail = data[pos:]
    a = (a + int.from_bytes(tail[:8], 'little')) & MASK64
    b = (b + int.from_bytes(tail[8:16], 'little')) & MASK64
    c = (c + len(data) + (int.from_bytes(tail[16:], 'little') << 8)) & MASK64
    return _mix(a, b, c)[2]


# Waypoint kinds = collections of Attrib class `livingworld_props` (RECOVERED from the db.big vault: exactly these 10
# `waypoint_*` collections plus actortracker_spectator and two anonymous gathering-place collections exist).
PROPS_CLASS = 'livingworld_props'
WAYPOINT_KINDS = ('waypoint_spectator', 'waypoint_sit', 'waypoint_patrol', 'waypoint_waterfountain',
                  'waypoint_vendingmachine', 'waypoint_usetrashbin', 'waypoint_newspaperbox', 'waypoint_lookat',
                  'waypoint_conversation', 'waypoint_atm', 'actortracker_spectator')
CLASS_NAMES = {hash64(PROPS_CLASS): PROPS_CLASS}
KIND_NAMES = {hash64(n): n for n in WAYPOINT_KINDS}


def _hex64(v):
    return '0x%016X' % v


# ---------------------------------------------------------------------------------------------------------------------
# helpers
# ---------------------------------------------------------------------------------------------------------------------
def _r(values, nd=5):
    return [round(float(v), nd) + 0.0 for v in values]  # + 0.0 turns -0.0 into 0.0


def _cstr(blob, off):
    """NUL terminated latin-1 string at `off`, or None when the offset is out of range."""
    if off <= 0 or off >= len(blob):
        return None
    end = blob.find(b'\0', off)
    if end < 0:
        return None
    return blob[off:end].decode('latin-1')


def _string_table(blob, start):
    """[(offset, text)] for every NUL terminated string from `start` to the end of the record."""
    out, pos = [], start
    while pos < len(blob):
        end = blob.find(b'\0', pos)
        if end < 0:
            break
        out.append((pos, blob[pos:end].decode('latin-1')))
        pos = end + 1
    return out


def split_waypoint_name(text):
    """`0x<guid>::<node>|<node>|...` -> {'guid': '0x..', 'path': [...]} (path = the Maya-style node chain)."""
    if text is None:
        return None
    m = re.match(r'^0x([0-9a-fA-F]+)::(.*)$', text)
    if not m:
        return {'guid': None, 'path': text.split('|')}
    return {'guid': '0x' + m.group(1).upper(), 'path': m.group(2).split('|')}


def cell_bounds(cell_xz):
    """(xmin, xmax, zmin, zmax) of a 100 m cell centred on (x, z), or None."""
    if cell_xz is None:
        return None
    x, z = cell_xz
    return (x - CELL_HALF, x + CELL_HALF, z - CELL_HALF, z + CELL_HALF)


def _in_cell(pos, bounds, margin=0.0):
    if bounds is None:
        return None
    return bounds[0] - margin <= pos[0] <= bounds[1] + margin and bounds[2] - margin <= pos[2] <= bounds[3] + margin


# ---------------------------------------------------------------------------------------------------------------------
# tWayPointData
# ---------------------------------------------------------------------------------------------------------------------
def parse_waypoint_record(record, cell_xz=None):
    """Decode one 0x00EB001A record (bytes) into a dict. `cell_xz` (optional) enables the cell-bounds check.

    Unresolved / raw words are kept (`header.reserved`, `group_uid`, `index_word`). Structural problems are listed in
    `warnings`; the parse never invents data.
    """
    b = bytes(record)
    warnings = []
    if len(b) < HEADER_SIZE:
        raise ValueError('tWayPointData record shorter than its header')
    group_count, waypoint_count, string_count, groups_off, wps_off, strings_off, res0, res1 = struct.unpack_from('>8I', b, 0)
    bounds = cell_bounds(cell_xz)

    if groups_off != HEADER_SIZE:
        warnings.append('groups_offset != 0x20')
    if groups_off + GROUP_STRIDE * group_count != wps_off:
        warnings.append('waypoints_offset != groups_offset + 96*group_count')
    if wps_off + WAYPOINT_STRIDE * waypoint_count != strings_off:
        warnings.append('strings_offset != waypoints_offset + 48*waypoint_count')
    if strings_off > len(b) or wps_off + WAYPOINT_STRIDE * waypoint_count > len(b):
        raise ValueError('tWayPointData offsets exceed the record size')

    table = _string_table(b, strings_off)
    if len(table) != string_count:
        warnings.append('string_count %d != strings found %d' % (string_count, len(table)))

    groups = []
    next_wp = 0
    for gi in range(group_count):
        o = groups_off + GROUP_STRIDE * gi
        pos = struct.unpack_from('>4f', b, o)
        aabb_min = struct.unpack_from('>4f', b, o + 0x10)
        aabb_max = struct.unpack_from('>4f', b, o + 0x20)
        uid, dmo_guid, class_hash, kind_hash = struct.unpack_from('>4Q', b, o + 0x30)
        count, wp_ptr, name_ptr, type_ptr = struct.unpack_from('>4I', b, o + 0x50)
        name = _cstr(b, name_ptr)
        gtype = _cstr(b, type_ptr)
        if gtype != 'waypointgroup':
            warnings.append('group %d type string %r' % (gi, gtype))
        if wp_ptr != wps_off + WAYPOINT_STRIDE * next_wp:
            warnings.append('group %d waypoints pointer 0x%X is not contiguous' % (gi, wp_ptr))
        waypoints = []
        for wi in range(count):
            wo = wp_ptr + WAYPOINT_STRIDE * wi
            if wo + WAYPOINT_STRIDE > strings_off:
                warnings.append('group %d waypoint %d outside the waypoint array' % (gi, wi))
                break
            p = struct.unpack_from('>4f', b, wo)
            d = struct.unpack_from('>4f', b, wo + 0x10)
            idx, grp_ptr, wname_ptr, wtype_ptr = struct.unpack_from('>4I', b, wo + 0x20)
            wname = _cstr(b, wname_ptr)
            wtype = _cstr(b, wtype_ptr)
            length = math.sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2])
            if idx != wi:
                warnings.append('group %d waypoint %d index word %d' % (gi, wi, idx))
            if grp_ptr != o:
                warnings.append('group %d waypoint %d owner pointer 0x%X != 0x%X' % (gi, wi, grp_ptr, o))
            if wtype != 'waypoint':
                warnings.append('group %d waypoint %d type string %r' % (gi, wi, wtype))
            if abs(length - 1.0) > 1e-3:
                warnings.append('group %d waypoint %d orientation length %.4f' % (gi, wi, length))
            if p[3] != 0.0 or d[3] != 0.0:
                warnings.append('group %d waypoint %d nonzero w' % (gi, wi))
            waypoints.append({
                'index': wi,
                'position': _r(p[:3]),
                'orientation': _r(d[:3]),
                'orientation_length': round(length, 5),
                'index_word': idx,
                'group_offset': grp_ptr,
                'name_offset': wname_ptr,
                'name': wname,
                'name_path': (split_waypoint_name(wname) or {}).get('path'),
                'type_offset': wtype_ptr,
                'type': wtype,
                'in_cell': _in_cell(p, bounds),
            })
        next_wp += count

        # derived checks (RECOVERED relations, see module docstring)
        if waypoints:
            lo = [min(w['position'][a] for w in waypoints) for a in range(3)]
            hi = [max(w['position'][a] for w in waypoints) for a in range(3)]
            aabb_ok = all(abs(aabb_min[a] - (lo[a] - 1.0)) < 2e-3 and abs(aabb_max[a] - (hi[a] + 1.0)) < 2e-3 for a in range(3))
            centre_ok = all(abs(pos[a] - 0.5 * (aabb_min[a] + aabb_max[a])) < 2e-3 for a in range(3))
        else:
            aabb_ok = centre_ok = None
        if aabb_ok is False:
            warnings.append('group %d aabb is not waypoint bounds +/- 1 m' % gi)
        if centre_ok is False:
            warnings.append('group %d position is not the aabb centre' % gi)

        kind = KIND_NAMES.get(kind_hash)
        groups.append({
            'index': gi,
            'offset': o,
            'position': _r(pos[:3]),
            'aabb_min': _r(aabb_min[:3]),
            'aabb_max': _r(aabb_max[:3]),
            'group_uid': _hex64(uid),
            'dmo_guid': _hex64(dmo_guid),
            'class_hash': _hex64(class_hash),
            'class_name': CLASS_NAMES.get(class_hash),
            'kind_hash': _hex64(kind_hash),
            'kind': kind,
            'waypoint_count': count,
            'waypoints_offset': wp_ptr,
            'name_offset': name_ptr,
            'name': name,
            'name_parts': split_waypoint_name(name),
            'type_offset': type_ptr,
            'type': gtype,
            'aabb_is_waypoint_bounds_pm1': aabb_ok,
            'position_is_aabb_centre': centre_ok,
            'in_cell': _in_cell(pos, bounds),
            'waypoints': waypoints,
        })
        if kind is None:
            warnings.append('group %d unknown kind hash %s' % (gi, _hex64(kind_hash)))
        if CLASS_NAMES.get(class_hash) is None:
            warnings.append('group %d unknown class hash %s' % (gi, _hex64(class_hash)))
    if next_wp != waypoint_count:
        warnings.append('sum of group waypoint counts %d != header %d' % (next_wp, waypoint_count))

    return {
        'size': len(b),
        'header': {
            'group_count': group_count, 'waypoint_count': waypoint_count, 'string_count': string_count,
            'groups_offset': groups_off, 'waypoints_offset': wps_off, 'strings_offset': strings_off,
            'reserved': [res0, res1],
        },
        'groups': groups,
        'strings': [{'offset': o, 'text': t} for o, t in table],
        'warnings': warnings,
    }


# ---------------------------------------------------------------------------------------------------------------------
# tDMOData
# ---------------------------------------------------------------------------------------------------------------------
_DMO_NAME = re.compile(r'^(?P<instance>.*?)_(?P<ids>0x[0-9a-fA-F]{16}(?::0x[0-9a-fA-F]{16})*)::(?P<bracket>(?:\[0x[0-9a-fA-F]{16}\])*)(?P<tail>.*)$')


def split_dmo_name(text):
    """`<instance>_<id>:<id>:..::[<id>][<id>]..._HighLOD` -> parts, or {'instance': text} when it does not match."""
    if text is None:
        return None
    m = _DMO_NAME.match(text)
    if not m:
        return {'instance': text, 'ids': [], 'bracket_ids': [], 'tail': ''}
    return {
        'instance': m.group('instance'),
        'ids': [s.upper().replace('0X', '0x') for s in m.group('ids').split(':')],
        'bracket_ids': [s.upper().replace('0X', '0x') for s in re.findall(r'\[(0x[0-9a-fA-F]{16})\]', m.group('bracket'))],
        'tail': m.group('tail'),
    }


def _transform(b, o):
    rows = [struct.unpack_from('>4f', b, o + 16 * i) for i in range(4)]
    return rows


def parse_dmo_record(record, cell_xz=None):
    """Decode one 0x00EB001D record. Entry layout: see the module docstring."""
    b = bytes(record)
    warnings = []
    zero, count, count2, entries_off, strings_off, r5, r6, r7 = struct.unpack_from('>8I', b, 0)
    bounds = cell_bounds(cell_xz)
    if count != count2:
        warnings.append('count fields differ: %d vs %d' % (count, count2))
    if entries_off != HEADER_SIZE or strings_off != entries_off + DMO_STRIDE * count:
        warnings.append('unexpected entry/string offsets')
    entries = []
    for i in range(count):
        o = entries_off + DMO_STRIDE * i
        rows = _transform(b, o)
        aabb_min = struct.unpack_from('>4f', b, o + 0x40)
        aabb_max = struct.unpack_from('>4f', b, o + 0x50)
        id_a, guid, model_id = struct.unpack_from('>3Q', b, o + 0x60)
        runtime_slot, name_ptr = struct.unpack_from('>2I', b, o + 0x78)
        name = _cstr(b, name_ptr)
        pos = rows[3][:3]
        inside = all(aabb_min[a] - 1e-2 <= pos[a] <= aabb_max[a] + 1e-2 for a in range(3))
        entries.append({
            'index': i,
            'position': _r(pos),
            'axes': [_r(r[:3]) for r in rows[:3]],
            'row_w': [round(r[3], 5) for r in rows],
            'aabb_min': _r(aabb_min[:3]),
            'aabb_max': _r(aabb_max[:3]),
            'position_in_aabb': inside,
            'id_a': _hex64(id_a),
            'guid': _hex64(guid),
            'model_id': _hex64(model_id),
            'runtime_slot_raw': runtime_slot,
            'name_offset': name_ptr,
            'name': name,
            'name_parts': split_dmo_name(name),
            'in_cell': _in_cell(pos, bounds),
        })
    return {'size': len(b), 'header': {'count': count, 'entries_offset': entries_off, 'strings_offset': strings_off,
                                       'reserved': [zero, r5, r6, r7]},
            'entries': entries, 'warnings': warnings}


def dmo_base_name(instance):
    """'ar_DMO_UN_VendingMachine_1000' -> 'DMO_UN_VendingMachine' (drops the 2-letter sort prefix and the _NNNN suffix).
    The 2-letter prefix is INFERRED to be an exporter ordering tag; it never changes the kind."""
    m = re.match(r'^(?:[A-Za-z]{2}_)?(.*?)_(\d+)$', instance or '')
    return m.group(1) if m else instance


# ---------------------------------------------------------------------------------------------------------------------
# tLocationData
# ---------------------------------------------------------------------------------------------------------------------
def parse_location_record(record, cell_xz=None):
    """Decode one 0x00EB0009 record. Entry layout: see the module docstring."""
    b = bytes(record)
    warnings = []
    count_a, count_b, r2, entries_off, entries_b_off, strings_off, r6, r7 = struct.unpack_from('>8I', b, 0)
    bounds = cell_bounds(cell_xz)
    if count_b:
        warnings.append('count_b = %d: second (112 byte) array not decoded' % count_b)
    entries = []
    for i in range(count_a):
        o = entries_off + LOCATION_STRIDE * i
        rows = _transform(b, o)
        aabb_min = struct.unpack_from('>4f', b, o + 0x40)
        aabb_max = struct.unpack_from('>4f', b, o + 0x50)
        z0, null_ptr, name_ptr, type_ptr, loc_id, tail = struct.unpack_from('>4IQQ', b, o + 0x60)
        if z0 or null_ptr or tail:
            warnings.append('entry %d: nonzero padding words' % i)
        pos = rows[3][:3]
        entries.append({
            'index': i,
            'position': _r(pos),
            'axes': [_r(r[:3]) for r in rows[:3]],
            'aabb_min': _r(aabb_min[:3]),
            'aabb_max': _r(aabb_max[:3]),
            'id': _hex64(loc_id),
            'name_offset': name_ptr,
            'name': _cstr(b, name_ptr),
            'type_offset': type_ptr,
            'type': _cstr(b, type_ptr),
            'in_cell': _in_cell(pos, bounds),
        })
    return {'size': len(b), 'header': {'count_a': count_a, 'count_b': count_b, 'entries_offset': entries_off,
                                       'entries_b_offset': entries_b_off, 'strings_offset': strings_off,
                                       'reserved': [r2, r6, r7]},
            'entries': entries, 'warnings': warnings}


# ---------------------------------------------------------------------------------------------------------------------
# district level aggregation (CLI)
# ---------------------------------------------------------------------------------------------------------------------
def _bbox(points):
    if not points:
        return None
    lo = [min(p[a] for p in points) for a in range(3)]
    hi = [max(p[a] for p in points) for a in range(3)]
    return {'min': _r(lo, 3), 'max': _r(hi, 3)}


def build_district(assets, district, setup_source=None, game_root=None):
    """Parse every waypoint / DMO / location record of the loaded Sim assets and join them."""
    from arena_streams import cell_xz, iter_records

    wp_records, dmo_records, loc_records = [], [], []
    for aid, cell, rec in iter_records(assets, TYPE_WAYPOINT):
        parsed = parse_waypoint_record(rec, cell_xz(cell))
        parsed.update({'asset_id': '%016X' % aid, 'cell': cell, 'cell_xz': list(cell_xz(cell) or ())})
        wp_records.append(parsed)
    for aid, cell, rec in iter_records(assets, TYPE_DMO):
        parsed = parse_dmo_record(rec, cell_xz(cell))
        parsed.update({'asset_id': '%016X' % aid, 'cell': cell, 'cell_xz': list(cell_xz(cell) or ())})
        dmo_records.append(parsed)
    for aid, cell, rec in iter_records(assets, TYPE_LOCATION):
        parsed = parse_location_record(rec, cell_xz(cell))
        parsed.update({'asset_id': '%016X' % aid, 'cell': cell, 'cell_xz': list(cell_xz(cell) or ())})
        loc_records.append(parsed)

    # join waypoint groups to their DMO by guid
    by_guid = {}
    for rec in dmo_records:
        for e in rec['entries']:
            by_guid.setdefault(e['guid'], []).append((rec, e))
    link_problems = []
    for rec in wp_records:
        for g in rec['groups']:
            hits = by_guid.get(g['dmo_guid'], [])
            link = {'dmo_found': len(hits) == 1}
            if len(hits) == 1:
                drec, e = hits[0]
                parts = g['name_parts'] or {}
                path = parts.get('path') or []
                dparts = e['name_parts'] or {}
                dist = math.dist(g['position'], e['position'])
                link.update({
                    'dmo_asset_id': drec['asset_id'], 'dmo_index': e['index'], 'dmo_instance': dparts.get('instance'),
                    'dmo_model_id': e['model_id'], 'dmo_position': e['position'], 'dmo_cell': drec['cell'],
                    'same_cell': drec['cell'] == rec['cell'],
                    'instance_name_matches': bool(path) and path[0] == dparts.get('instance'),
                    'guid_prefix_matches': parts.get('guid') is not None and parts['guid'].lower() == g['dmo_guid'].lower(),
                    'group_to_dmo_distance': round(dist, 3),
                })
                if not (link['same_cell'] and link['instance_name_matches'] and link['guid_prefix_matches']):
                    link_problems.append((rec['asset_id'], g['index']))
            else:
                link_problems.append((rec['asset_id'], g['index']))
            g['dmo'] = link

    # summaries
    kinds = {}
    for rec in wp_records:
        for g in rec['groups']:
            k = kinds.setdefault(g['kind'] or g['kind_hash'], {'groups': 0, 'waypoints': 0, 'waypoints_per_group': set(),
                                                              'records': set(), 'prefabs': {}, 'points': [], 'aabb_pts': []})
            k['groups'] += 1
            k['waypoints'] += g['waypoint_count']
            k['waypoints_per_group'].add(g['waypoint_count'])
            k['records'].add(rec['asset_id'])
            prefab = ((g['name_parts'] or {}).get('path') or [None, None])[1]
            k['prefabs'][prefab] = k['prefabs'].get(prefab, 0) + 1
            k['points'].extend(w['position'] for w in g['waypoints'])
            k['aabb_pts'].extend([g['aabb_min'], g['aabb_max']])
    kind_summary = {}
    all_pts = []
    for name, k in kinds.items():
        kind_summary[name] = {'groups': k['groups'], 'waypoints': k['waypoints'],
                              'waypoints_per_group': sorted(k['waypoints_per_group']), 'records': len(k['records']),
                              'dmo_prefabs': dict(sorted(k['prefabs'].items())), 'waypoint_bbox': _bbox(k['points']),
                              'group_aabb_bbox': _bbox(k['aabb_pts'])}
        all_pts.extend(k['points'])

    dmo_kinds = {}
    for rec in dmo_records:
        for e in rec['entries']:
            base = dmo_base_name((e['name_parts'] or {}).get('instance'))
            dmo_kinds[base] = dmo_kinds.get(base, 0) + 1

    warnings = [(r['asset_id'], w) for r in wp_records for w in r['warnings']]
    groups_out = [(r['asset_id'], g['index']) for r in wp_records for g in r['groups'] if g['in_cell'] is False]
    waypoints_out = [(r['asset_id'], g['index'], w['index']) for r in wp_records for g in r['groups']
                     for w in g['waypoints'] if w['in_cell'] is False]
    summary = {
        'waypoint_records': len(wp_records),
        'waypoint_groups': sum(len(r['groups']) for r in wp_records),
        'waypoints': sum(r['header']['waypoint_count'] for r in wp_records),
        'waypoint_bytes': sum(r['size'] for r in wp_records),
        'kinds': kind_summary,
        'waypoint_bbox': _bbox(all_pts),
        'dmo_records': len(dmo_records),
        'dmo_entries': sum(len(r['entries']) for r in dmo_records),
        'dmo_bytes': sum(r['size'] for r in dmo_records),
        'dmo_kinds': dict(sorted(dmo_kinds.items(), key=lambda kv: (-kv[1], kv[0]))),
        'location_records': len(loc_records),
        'locations': sum(len(r['entries']) for r in loc_records),
        'location_bytes': sum(r['size'] for r in loc_records),
        'validation': {
            'waypoint_parse_warnings': warnings,
            'groups_without_unique_dmo_in_same_cell_or_name_mismatch': link_problems,
            'groups_outside_their_cell': groups_out,
            'waypoints_outside_their_cell': waypoints_out,
            'dmo_entries_outside_their_cell': [(r['asset_id'], e['index']) for r in dmo_records for e in r['entries'] if e['in_cell'] is False],
            'dmo_position_outside_aabb': [(r['asset_id'], e['index']) for r in dmo_records for e in r['entries'] if not e['position_in_aabb']],
            'locations_outside_their_cell': [(r['asset_id'], e['index']) for r in loc_records for e in r['entries'] if e['in_cell'] is False],
        },
    }
    plugins = load_plugin_info(setup_source, game_root, kinds.keys()) if setup_source and game_root else None
    return {
        'format': 'tools/livingworld/waypoint_data.py (see module docstring for the byte layouts)',
        'district': district,
        'summary': summary,
        'waypoint_kind_plugins': plugins,
        'waypoint_records': wp_records,
        'dmo_records': dmo_records,
        'location_records': loc_records,
    }


# ---------------------------------------------------------------------------------------------------------------------
# kind -> plugin descriptor (read from db.big vault + miscload.big PluginDescriptor xml; optional, read-only)
# ---------------------------------------------------------------------------------------------------------------------
# livingworld_props field hashes (names are not known: values are kept under their hash, role guesses are INFERRED).
PROPS_FIELD_PLUGIN_XML = 'Hash_48BD5E5A1C5EE7A1'  # Text "livingworld\\PluginDescriptor\\<name>.xml"


def load_plugin_info(setup_source, game_root, kind_names):
    """{kind: {plugin_descriptor, behaviour_plugin, graph, ..., props_fields}} or None when the sources are unreadable."""
    try:
        import xml.etree.ElementTree as ET
        from arena_streams import setup_imports
        setup_imports(setup_source)
        from tools.owned_game.big import BigArchive
        from tools.asset_pipeline.vlt import convert
        game_root = Path(game_root)
        names = (Path(setup_source) / 'tools/asset_pipeline/names.txt').read_text(encoding='utf-8').splitlines()
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            db = BigArchive(game_root / 'big/db.big')
            want = {'skaterschema.bin', 'skaterschema.vlt', 'skatercollections.bin', 'skatercollections.vlt'}
            for e in db.entries:
                n = Path(e.path).name.lower()
                if n in want:
                    (tmp / n).write_bytes(db.read(e))
            converted = convert(tmp / 'skaterschema', tmp / 'skatercollections', names)
        class_key = 'Hash_%016X' % hash64(PROPS_CLASS)
        props = {c['key']: c for c in converted['collections'] if c['class'] == class_key}

        def resolved(key):
            chain, c = [], props[key]
            while c:
                chain.append(c)
                c = props.get(c['parent']) if c['parent'] else None
            fields = {}
            for c in reversed(chain):
                fields.update(c['fields'])
            return fields

        def field_value(v):
            t, d = v['type'], v['data']
            if t.endswith('Float'):
                return round(struct.unpack('>f', bytes.fromhex(d)[:4])[0], 6)
            if t.endswith('Bool'):
                return bool(int(d[:2], 16))
            if t.endswith('Text'):
                return d
            return d

        misc = BigArchive(game_root / 'big/miscload.big')
        by_path = {e.path.lower(): e for e in misc.entries}
        out = {}
        for kind in sorted(k for k in kind_names if k in props):
            fields = resolved(kind)
            info = {'props_fields': {}}
            for fk, v in fields.items():
                if v['type'].endswith('tLWRefspecProbabilityPair'):
                    info['props_fields'][fk] = {'type': 'tLWRefspecProbabilityPair[]', 'items': v['array']['items']}
                else:
                    info['props_fields'][fk] = field_value(v)
            xml_path = fields.get(PROPS_FIELD_PLUGIN_XML, {}).get('data', '')
            info['plugin_descriptor'] = xml_path or None
            if xml_path:
                entry = by_path.get('data/' + xml_path.replace('\\', '/').lower())
                if entry is not None:
                    root = ET.fromstring(misc.read(entry).decode('utf-8', 'replace'))
                    plugin = root.find('BehaviourPlugin')
                    conds = [(c.get('name'), {k: v for k, v in c.attrib.items() if k != 'name'}) for c in root.iter('TransferCondition')]
                    info['behaviour_plugin'] = dict(plugin.attrib) if plugin is not None else None
                    info['transfer_conditions'] = [{'name': n, 'attrs': a} for n, a in conds]
            out[kind] = info
        return out
    except Exception as exc:  # optional enrichment only
        return {'error': '%s: %s' % (type(exc).__name__, exc)}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--setup-source', required=True, type=Path, help="old recomp project root (BigArchive / stream reader)")
    ap.add_argument('--game-root', required=True, type=Path, help="game 'data' directory (contains content/ and big/)")
    ap.add_argument('--district', default='University')
    ap.add_argument('--out', required=True, type=Path)
    ap.add_argument('--no-plugins', action='store_true', help='skip the db.big / miscload.big plugin descriptor lookup')
    a = ap.parse_args()

    from arena_streams import load_sim_assets
    big = a.game_root / 'content' / ('worldDIST_%s.big' % a.district)
    assets = load_sim_assets(a.setup_source, big)
    result = build_district(assets, a.district, None if a.no_plugins else a.setup_source,
                            None if a.no_plugins else a.game_root)
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_text(json.dumps(result, indent=1), encoding='utf-8')
    s = result['summary']
    print('%s: %d waypoint records, %d groups, %d waypoints; %d DMO entries; %d locators -> %s' % (
        a.district, s['waypoint_records'], s['waypoint_groups'], s['waypoints'], s['dmo_entries'], s['locations'], a.out))
    for kind, k in s['kinds'].items():
        print('  %-26s groups=%-3d waypoints=%-4d per-group=%s' % (kind, k['groups'], k['waypoints'], k['waypoints_per_group']))
    v = s['validation']
    for key, val in v.items():
        print('  %s: %d' % (key, len(val)))


if __name__ == '__main__':
    main()
