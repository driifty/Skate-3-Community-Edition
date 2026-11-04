#!/usr/bin/env python3
"""Decoder for the AI skater path arena record `pegasus::tAIPathData` (type id 0x00EB0014), read-only.

A district's Sim stream (`cSim_<x>_<z>_high.xsf`, see arena_streams.py) holds a few of these records per cell. Each record is a
set of recorded AI skater paths ("Sk8::AIPath::Path"): a resampled trajectory of a skater with per-node orientation, speed,
trick/airborne/off-board events, plus a small branch table that links the path to other paths.

All data is big-endian. Offsets inside the record are *relative pointers*: a slot stores `target - address_of_the_container`
(null = 0); the container is the 96-byte path struct for the path's own slots, the 44-byte node for the node's ext slot, and the
12-byte branch element for the branch-destination slot (RECOVERED: pegasus::tAIPathData::Fixup 82964F60,
pegasus::tAIPath::Fixup 829650A0, ::Unfix 82964FD0 -- see AIPATH FORMAT below).

AIPATH FORMAT (every field RECOVERED from TU3 code unless marked INFERRED; "TU3 xxxx" = address in the TU3 executable)

  record                                   (the arena directory entry's bytes)
    +0x00 u32 path_count                   82964F60 loops `count` times over 96-byte paths
    +0x04 u32 paths_ptr                    relative to record start; always 0x10 in the University data
    +0x08 8 bytes 0xDEDEDEDE padding
    +0x10 path[path_count] (96 bytes each), then per path, in order: nodes, ext array, branch elements, branch destinations
          (each sub-array 16-byte aligned, padding = 0xDE bytes).  VALIDATED: sizes add up to len(record) exactly.

  path (96 bytes = Sk8::AIPath::Path = pegasus::tAIPath; the simulation hands the arena pointer straight to
        PathManager::AddPathToDatabase, 8285AF68 -> 824586E0, so there is no separate runtime layout)
    +0x00 vec4 aabb_min (x,y,z, w=1.0)     pegasus::tAABB; used by DoBBoxesOverlap 82456B60 (loads lanes 0..2 of both vec4s)
    +0x10 vec4 aabb_max (x,y,z, w=1.0)
    +0x20 AIPathID id (16 bytes)           AddPathToDatabase hashes/inserts &path->id (path+32); layout below
    +0x30 ptr  nodes                       relative to the path struct; Node[node_count], stride 44 (82964FD0/829650A0)
    +0x34 s32  node_count
    +0x38 ptr  ext                         relative; ExtendedNodeData[], stride 40, packed in node order (no stored count: it is
                                           the number of nodes whose ext slot is non-null)
    +0x3C ptr  branches                    relative; Branch[branch_count], stride 12, null if none
    +0x40 s32  branch_count
    +0x44 u32  flags                       TU3 82456970 (Path availability test): bit0/bit1/bit2 are "usable by skaters whose
                                           profile byte [+49]/[+48]/[+50] is set" (any one of the set bits suffices); bit (9+k)
                                           excludes AI-controller kind k (controller[+160]); bit 9 (0x200) also makes
                                           PathManager::IsPathLocked 82458860 test the path AABB against the trigger-volume
                                           group (DoBBoxesOverlap 82456B60 is only called from there).  No University path has
                                           a bit above 6.  Observed values: 1,4,5,7,0x41,0x44,0x45,0x47,0x64 (bits 5/6 are
                                           never read in the code I followed: meaning unknown)
    +0x48 u64  skater_mask                 TU3 82456970: path is usable only if (mask & (1 << skaterProfile[+44])) != 0; 0x3FFF
                                           FFFF_FFFF_FFFF = all 62 profile slots.  (u32 hi at +0x48, u32 lo at +0x4C)
    +0x50 16 bytes zero (reserved)

  AIPathID (16 bytes; Sk8::AIPath::AIPathID, 82457058/824570F0 builders, 82457620 CompareAgainstFilter)
    [0]     progression branch / id class (EPathIDProgressionBranch): 0 = recorded "free-roam / ambient" path (all 1411 University
            paths), 1 = challenge path (static, loaded from content\\aipaths\\AIPATH_Challenge_*.rx2 by 824597B8), 3 = another
            keyed class, 4 = wildcard in a filter
    [1..4]  4-char world/district tag copied from the current world (824537B0) -> 'univ' here
    class 0: the other 11 bytes are an opaque signature; CompareAgainstFilter compares all 16 bytes verbatim.  What I can
            say from the data (INFERRED): [5]=0, [6..10] = 5-byte recorder/session id (4 distinct values), [11] = 0 or 2,
            [12..15] = u32 BE that is a plausible Unix time (0x4A3A.. = Jun 2009 .. 0x4B7B.. = Feb 2010, i.e. recording time)
    class 1: [5] = EPathIDChallengeType (17 = wildcard), [6] = u8 index, [7..13] = 7-char name, [14..15] = u16 serial
            (0xFFFF = wildcard)  (ParseDescription 82457850, ParseToken 82457928, ParseNumber 824579C8)
    class 3: [6] = u8, [14..15] = u16 (0xFFFF wildcard)

  Node (44 bytes = Sk8::AIPath::Node; Reset 82453F60, SetGeneric 82454520, SetInterpolated 82454DB0)
    +0x00 vec3 position  world metres (x, y up, z); next 4 bytes are NOT w: +0x0C starts the direction
    +0x0C vec3 direction = velocity in metres PER FRAME (|dir| ~= distance to previous node / frames; x60 = m/s) -- used as the
                         Hermite tangent by Node::GetCurveMatrix 82454020 / GetInterpolatedDirection 82454210 and
                         scaled by 60.0 (float at TU3 0x8302EE08, "frames per second") in PathController::UpdateVelocity 8246BCF8
    +0x18 u8[4] board orientation   CompressedQuaternion (x,y,z,w): q_i = byte_i / 127.5 - 1, then normalised
                                    (CompressedQuaternion::operator Quaternion 82459BF0, operator= 82459B48 stores
                                    trunc((q+1)*127.5)); Node::GetBoardOrientationAsMatrix 82453970 reads +24
    +0x1C u8[4] skater orientation  same encoding; Node::GetSkaterOrientationAsMatrix 82453B70 reads +28
                         local +Z axis of the rotation = travel direction, +Y = up (validated against `direction`)
    +0x20 ptr  ext      relative to the node; 0 = none; points into the path's ext array (82964FD0 lines 82964FF4..)
    +0x24 u8   frames   frames elapsed since the PREVIOUS node (node 0 has 0); the path is a variable-rate resample.
                         Path::GetFutureNodeIndex 82456628 divides by node[i+1].frames, GetNextEventNodeIndex 82456550,
                         GetNodeFrameDifference 824567B8; SetInterpolated keeps it as the GetCurveMatrix time span
    +0x25 u8   width_a   corridor half-width on one side of the path, in units of 1/50 m (global 0x8309A4A8 = 1.0/50.0, set by
                         the static initialiser 82F71580 from 0x8302EE0C = 50.0); 0xFF = 5.1 m (0x8302EE10)
    +0x26 u8   width_b   same, other side (PathController::CalculatePathWidthRatio 8246CCC8 picks node+37 or node+38 depending
                         on which side of the path the skater is on; InterpolatedNode copy at 82459F10). Side labelling is
                         INFERRED (the code selects by the sign of a dot product I did not fully trace).
    +0x27 u8   event    ENodeEventType: 0 none, 1 trick (ext data holds the trick), 2 event, 4 ext-only event (observed);
                         names INFERRED from use: 1 -> PathController::GenerateTrickIntents 8246A2E0 / StartDataTrick,
                         Path::MatchesPattern 82456D30 (reads ext trick type only for event==1);
                         DoesNextTrajectoryLeadToGrind 824551C0 treats 1 as trick, 2 as "event node (flag 4 => airborne
                         trajectory)", 4 as terminator
    +0x28 u8   nflags   bit0 (1): switch/fakie stance: the effective board orientation is the stored one rotated 180 deg about Y
                                  (Node::GetEffectiveBoardOrientationAsMatrix 82453A58 negates matrix rows 0 and 2). VALIDATED:
                                  stored board +Z . velocity = +0.91 on unflagged ground nodes, -0.87 on flagged ones;
                         bit1 (2): trick-related (read by Path::MatchesSpinCount 82456EA8 and PathController 82469CB4), exact
                                  meaning UNKNOWN;
                         bit2 (4): airborne/off-ground sample (INFERRED; VALIDATED: width_a/width_b are 0 on 100% of flagged nodes;
                                  it is read by DoesNextTrajectoryLeadToGrind, by
                                  PathController::AttemptToJoin/Update 82470410 and FindSafeNodeIndex 824557CC; present on all
                                  ev==4 nodes; the nodes where it is set have the dir.y swings of ramp flight);
                         bit3 (8): skater is OFF the board (walking / standing / on foot): Node::GetMatrix 82453AD0 and 82453C58
                                  choose the skater matrix instead of the board matrix, PathController::TeleportToNode 8246E558
                                  passes !bit3 as the "on board" argument and CheckForImpendingOffBoard 824690B0 scans for it;
                         bit4 (16): seen only together with bit3 (value 24); meaning UNKNOWN
    +0x29 3 bytes zero

  ExtendedNodeData (40 bytes; Sk8::AIPath::ExtendedNodeData; GetTrajectory 82453870, GetTrickType 824545F0)
    +0x00 vec3 position      launch/trigger position of the trajectory (world m); all zero when the event has no trajectory
    +0x0C vec3 velocity      launch velocity (metres PER SECOND: |v| ~ 7.4 m/s where the node direction is ~0.14 m/frame)
                             ExtendedNodeData::GetTrajectory builds a Matrix44 from these two vec3 (reads +0,+4,+8,+12,+16,+20)
    +0x18 vec3 extra         3 floats copied to AIPhysicsInput+0x90 by PathController::AddTrajectory 8246DA18 (reads +24,+28,+32).
                             Observed (~0, 0.65..0.85, ~0): meaning UNKNOWN
    +0x24 s16 trick_type     EScorableID: index (0..331) into the scorable table at TU3 0x820862A8 (332 entries x 24 bytes:
                             +0 u32 id, +12 u32 category, +16 u32 trick class, +20 ptr to the name string); -1 = none.
                             Node::GetTrickType 824545F0 returns entry+16 (the class used by StartAerialTrick / StartDataTrick /
                             ...).  RECOVERED names, e.g. 128 ollie, 127 nollie, 96 kickflip, 92 heelflip, 54 bsgrab, 62 fsgrab,
                             67 gnd_bsgrab, 69 gnd_fsgrab, 124 popshuvit, 7 bs_50_50, 23 fs_50_50 (see the JSON "tricks" table)
    +0x26 s8  spin_count     signed spin amount (|x| compared by MatchesSpinCount 82456EA8); observed -3..2
    +0x27 u8  flags          bit0: aerial/trajectory trick (AddTrajectory 8246DA18 sets AIPhysicsInput.flags |= 0x4000000 and
                             calls DoesNextTrajectoryLeadToGrind when set; MatchesSpinCount tests it)

  Branch (12 bytes) -- PathController::CheckForBranch 8246BEE0
    +0x00 ptr  dests       relative to the branch element; -> Dest[dest_count]
    +0x04 u32  dest_count
    +0x08 s32  node        node index in THIS path at which the branch is offered (compared with the controller's current node)
  Dest (24 bytes, 16-byte aligned block): +0 AIPathID target (looked up with PathManager::GetAIPath 824587E8),
    +16 u32 target node index (stored as the new current node), +20 f32 fraction between target node and target node+1
    (observed 0..1; not used by CheckForBranch itself -- INFERRED as the interpolation ratio to join the target path at).

DATA-LEVEL FACTS (University: 99 records, 1411 path copies, 508 unique AIPathIDs, 155427 node copies / 47469 unique nodes)
  * a path is stored once per 100 m cell that its polyline passes through (checked: every unique path has a copy in exactly
    the cells its resampled polyline enters, none elsewhere); copies are byte-identical (903 duplicate copies, 0 differences)
  * the stored AABB is exactly the min/max of the node positions (1411/1411); ext positions may lie slightly outside it
  * branch destinations (11992) all resolve to a University path and a valid node index; node 0 of each path has frames == 0

Public API:  parse_record(bytes) -> dict ;  decode_quat(4 raw bytes) -> (x,y,z,w) ;  decode_path_id(16 bytes) -> dict
CLI: python tools/livingworld/aipath_data.py --setup-source <old recomp> --game-root <data> --district University --out <json>
"""
import argparse
import datetime
import json
import math
import struct
import sys
from pathlib import Path

RECORD_TYPE = 0x00EB0014
PATH_STRIDE = 96
NODE_STRIDE = 44
EXT_STRIDE = 40
BRANCH_STRIDE = 12
DEST_STRIDE = 24
FRAMES_PER_SECOND = 60.0          # float at TU3 0x8302EE08 (PathController::UpdateVelocity scales m/frame by it)
WIDTH_UNIT_M = 1.0 / 50.0         # TU3 0x8309A4A8 = 1.0 / 0x8302EE0C(50.0)
PAD = 0xDE

_NODE = struct.Struct('>6f8BI5B3x')   # 44 bytes
_EXT = struct.Struct('>9fhbB')        # 40 bytes
_PATH_HEAD = struct.Struct('>8f16s')  # aabb_min vec4, aabb_max vec4, id
_PATH_TAIL = struct.Struct('>IiIIiIII16s')
assert _NODE.size == NODE_STRIDE and _EXT.size == EXT_STRIDE and _PATH_HEAD.size == 48 and _PATH_TAIL.size == 48

NODE_FIELDS = ['x', 'y', 'z', 'dx', 'dy', 'dz',
               'bqx', 'bqy', 'bqz', 'bqw', 'sqx', 'sqy', 'sqz', 'sqw',
               'board_q_raw', 'skater_q_raw', 'ext', 'frames', 'width_a', 'width_b', 'event', 'flags']
QUAT_FIELDS = frozenset(NODE_FIELDS[6:14])   # the 8 decoded orientation floats
EXT_FIELDS = ['node', 'x', 'y', 'z', 'vx', 'vy', 'vz', 'ex', 'ey', 'ez', 'trick_type', 'spin', 'flags']
EVENT_NAMES = {0: 'none', 1: 'trick', 2: 'event', 4: 'ext_event'}


def decode_quat(b):
    """CompressedQuaternion -> (x, y, z, w) unit quaternion (TU3 82459BF0): q_i = byte_i/127.5 - 1, normalised."""
    q = [c * (1.0 / 127.5) - 1.0 for c in b]
    n = math.sqrt(sum(c * c for c in q)) or 1.0
    return tuple(c / n for c in q)


def encode_quat(q):
    """Inverse used by the game when recording (TU3 82459B48): trunc((q_i + 1.0) * 127.5) per component."""
    return bytes(int((c + 1.0) * 127.5) & 0xFF for c in q)


def quat_to_matrix(q):
    """Row-major 3x3, columns are the images of the local axes (+Z = forward, +Y = up for node orientations)."""
    x, y, z, w = q
    return [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
            [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
            [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]


def decode_path_id(raw):
    """Describe a 16-byte AIPathID (see the module docstring for what is RECOVERED vs INFERRED)."""
    branch = raw[0]
    tag = raw[1:5]
    out = {'raw': raw.hex(), 'branch': branch,
           'tag': tag.decode('latin1') if all(32 <= c < 127 for c in tag) else tag.hex()}
    if branch == 1:
        name = raw[7:14].split(b'\0')[0]
        out.update(challenge_type=raw[5], index=raw[6], name=name.decode('latin1'), serial=struct.unpack('>H', raw[14:16])[0])
    elif branch == 3:
        out.update(index=raw[6], serial=struct.unpack('>H', raw[14:16])[0])
    else:
        t = struct.unpack('>I', raw[12:16])[0]
        out.update(byte5=raw[5], recorder=raw[6:11].hex(), byte11=raw[11], stamp=t)
        try:   # INFERRED: plausible Unix time of the recording session
            out['stamp_utc'] = datetime.datetime.fromtimestamp(t, datetime.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')
        except (OverflowError, OSError, ValueError):
            pass
    return out


def _align16(n):
    return (n + 15) & ~15


def parse_record(rb):
    """Decode one tAIPathData record (bytes) -> dict. Raises ValueError on structurally impossible data; softer problems are
    collected in result['issues'] (an empty list means the layout validated: contiguous regions, 0xDE padding, in-range pointers)."""
    rb = bytes(rb)
    size = len(rb)
    issues = []
    if size < 16:
        raise ValueError('record too small')
    path_count, paths_ptr = struct.unpack_from('>II', rb, 0)
    if paths_ptr + PATH_STRIDE * path_count > size:
        raise ValueError('path array outside record')
    regions = [(0, 8, 'header')]            # (start, end, name) of every byte range that has meaning (pad checked afterwards)
    regions.append((paths_ptr, paths_ptr + PATH_STRIDE * path_count, 'paths'))
    paths = []
    for pi in range(path_count):
        pb = paths_ptr + PATH_STRIDE * pi
        head = _PATH_HEAD.unpack_from(rb, pb)
        bmin, bmax, raw_id = head[0:4], head[4:8], head[8]
        (nodes_ptr, node_count, ext_ptr, br_ptr, br_count, flags, mask_hi, mask_lo, reserved) = _PATH_TAIL.unpack_from(rb, pb + 48)
        if reserved != b'\0' * 16:
            issues.append(f'path {pi}: reserved tail not zero')
        if node_count < 0 or br_count < 0:
            raise ValueError(f'path {pi}: negative counts')
        nodes_abs = pb + nodes_ptr if nodes_ptr else 0
        if node_count and (not nodes_ptr or nodes_abs + NODE_STRIDE * node_count > size):
            raise ValueError(f'path {pi}: nodes outside record')
        nodes, ext_owner = [], []
        for ni in range(node_count):
            nb = nodes_abs + NODE_STRIDE * ni
            v = _NODE.unpack_from(rb, nb)
            bq = bytes(v[6:10])
            sq = bytes(v[10:14])
            extp = v[14]
            frames, wa, wb, ev, nfl = v[15:20]
            ext_abs = nb + extp if extp else 0
            if extp:
                ext_owner.append((ni, ext_abs))
            bd, sd = decode_quat(bq), decode_quat(sq)
            nodes.append([v[0], v[1], v[2], v[3], v[4], v[5], *bd, *sd,
                          int.from_bytes(bq, 'big'), int.from_bytes(sq, 'big'),
                          -1, frames, wa, wb, ev, nfl])
        if node_count:
            regions.append((nodes_abs, nodes_abs + NODE_STRIDE * node_count, f'p{pi}.nodes'))
        # extended node data: packed in node order starting at ext_ptr
        exts = []
        ext_abs0 = pb + ext_ptr if ext_ptr else 0
        for k, (ni, ea) in enumerate(ext_owner):
            if ea != ext_abs0 + EXT_STRIDE * k:
                issues.append(f'path {pi}: node {ni} ext slot not at ext_array[{k}]')
            if ea + EXT_STRIDE > size:
                raise ValueError(f'path {pi}: ext outside record')
            e = _EXT.unpack_from(rb, ea)
            nodes[ni][16] = k
            exts.append([ni, *e])
        if ext_owner:
            regions.append((ext_abs0, ext_abs0 + EXT_STRIDE * len(ext_owner), f'p{pi}.ext'))
        # branch table
        branches = []
        br_abs = pb + br_ptr if br_ptr else 0
        if br_count:
            if not br_ptr or br_abs + BRANCH_STRIDE * br_count > size:
                raise ValueError(f'path {pi}: branch table outside record')
            regions.append((br_abs, br_abs + BRANCH_STRIDE * br_count, f'p{pi}.branches'))
            for bi in range(br_count):
                eb = br_abs + BRANCH_STRIDE * bi
                dptr, dcount, bnode = struct.unpack_from('>IIi', rb, eb)
                dabs = eb + dptr
                if dptr == 0 or dabs + DEST_STRIDE * dcount > size:
                    raise ValueError(f'path {pi}: branch {bi} dests outside record')
                dests = []
                for di in range(dcount):
                    tid, tnode, tfrac = struct.unpack_from('>16sIf', rb, dabs + DEST_STRIDE * di)
                    dests.append({'id': tid.hex(), 'node': tnode, 'frac': tfrac})
                regions.append((dabs, dabs + DEST_STRIDE * dcount, f'p{pi}.b{bi}.dests'))
                branches.append({'node': bnode, 'dests': dests})
        paths.append({
            'index': pi,
            'aabb_min': list(bmin[:3]), 'aabb_max': list(bmax[:3]), 'aabb_w': [bmin[3], bmax[3]],
            'id': decode_path_id(raw_id),
            'node_count': node_count, 'ext_count': len(exts), 'branch_count': br_count,
            'flags': flags, 'skater_mask': f'{(mask_hi << 32) | mask_lo:016x}',
            'offsets': {'path': pb, 'nodes': nodes_abs, 'ext': ext_abs0, 'branches': br_abs},
            'nodes': nodes, 'ext': exts, 'branches': branches,
        })
    # layout validation: regions must tile the record (16-byte aligned gaps filled with 0xDE) up to the end
    regions.sort()
    cursor = 0
    for start, end, name in regions:
        if start < cursor:
            issues.append(f'overlap at {name}: {start:#x} < {cursor:#x}')
        elif start > cursor:
            gap = rb[cursor:start]
            if any(c != PAD for c in gap) or start - cursor >= 16 and name != 'paths':
                issues.append(f'gap {cursor:#x}..{start:#x} before {name} is not <16 bytes of 0xDE')
        cursor = max(cursor, end)
    tail = rb[cursor:]
    if len(tail) >= 16 or any(c != PAD for c in tail):
        issues.append(f'trailing bytes {cursor:#x}..{size:#x} not 0xDE padding')
    return {'size': size, 'path_count': path_count, 'paths_ptr': paths_ptr, 'paths': paths, 'issues': issues}



def load_scorables(image_path):
    """Read the TU3 scorable table (332 x 24 bytes at 0x820862A8) from a mapped image (base 0x82000000) -> {index: (category, class, name)}."""
    data = Path(image_path).read_bytes()
    base = 0x82000000

    def u32(a):
        return struct.unpack_from('>I', data, a - base)[0]

    def cstr(a):
        end = data.index(b'\0', a - base)
        return data[a - base:end].decode('latin1')
    out = {}
    for i in range(332):
        e = 0x820862A8 + 24 * i
        if u32(e) != i:
            raise ValueError('scorable table does not start at 0x820862A8 in this image')
        out[i] = (u32(e + 12), u32(e + 16), cstr(u32(e + 20)))
    return out

# ----------------------------------------------------------------------------------------------------------------- analysis
def path_stats(path):
    """Derived numbers for one parsed path (metres, seconds)."""
    nodes = path['nodes']
    n = len(nodes)
    frames = sum(nd[17] for nd in nodes)
    length = 0.0
    maxseg = 0.0
    for a, b in zip(nodes, nodes[1:]):
        d = math.dist(a[0:3], b[0:3])
        length += d
        maxseg = max(maxseg, d)
    sp = [math.sqrt(nd[3] ** 2 + nd[4] ** 2 + nd[5] ** 2) * FRAMES_PER_SECOND for nd in nodes]
    ev = {}
    fl_air = fl_off = fl_switch = 0
    for nd in nodes:
        ev[nd[20]] = ev.get(nd[20], 0) + 1
        fl_air += (nd[21] >> 2) & 1
        fl_off += (nd[21] >> 3) & 1
        fl_switch += nd[21] & 1
    tricks = {}
    for e in path['ext']:
        if nodes[e[0]][20] == 1:
            tricks[e[10]] = tricks.get(e[10], 0) + 1
    return {
        'nodes': n, 'frames': frames, 'seconds': frames / FRAMES_PER_SECOND, 'length_m': length,
        'speed_mps_min': min(sp) if sp else 0.0, 'speed_mps_max': max(sp) if sp else 0.0,
        'speed_mps_mean': (length / (frames / FRAMES_PER_SECOND)) if frames else 0.0,
        'max_segment_m': maxseg, 'events': ev, 'airborne_nodes': fl_air, 'offboard_nodes': fl_off, 'switch_nodes': fl_switch,
        'trick_types': tricks,
        'start': nodes[0][0:3] if n else None, 'end': nodes[-1][0:3] if n else None,
        'start_end_gap_m': math.dist(nodes[0][0:3], nodes[-1][0:3]) if n else 0.0,
    }


def validate_path(path, tol=0.01):
    """Cheap per-path consistency checks. Returns a list of problem strings (empty = all good)."""
    out = []
    lo, hi = path['aabb_min'], path['aabb_max']
    nodes = path['nodes']
    outside = sum(1 for nd in nodes if any(nd[i] < lo[i] - tol or nd[i] > hi[i] + tol for i in range(3)))
    if outside:
        out.append(f'{outside} nodes outside the stored AABB')
    for nd_i, nd in enumerate(nodes):
        for raw in (nd[14], nd[15]):
            q = [((raw >> s) & 0xFF) / 127.5 - 1.0 for s in (24, 16, 8, 0)]
            if abs(math.sqrt(sum(c * c for c in q)) - 1.0) > 0.03:
                out.append(f'node {nd_i}: orientation not unit length')
                break
        if nd_i == 0 and nd[17] != 0:
            out.append('first node has non-zero frame delta')
    for e in path['ext']:
        if e[1:4] != [0.0, 0.0, 0.0] and any(e[1 + i] < lo[i] - 1.0 or e[1 + i] > hi[i] + 1.0 for i in range(3)):
            out.append(f'ext at node {e[0]} outside AABB+1m')
    for br in path['branches']:
        if not 0 <= br['node'] < len(nodes):
            out.append(f"branch node {br['node']} out of range")
    return out


def summarize(paths_by_id, anomalies_kmh=40.0):
    """District summary over UNIQUE paths (copies in neighbouring cells are byte-identical). paths_by_id: {raw id hex: parsed path}."""
    import statistics as st
    ps = list(paths_by_id.values())
    stats = [p['stats'] for p in ps]

    def rng(vals):
        vals = sorted(vals)
        return {'min': round(vals[0], 3), 'median': round(st.median(vals), 3), 'mean': round(st.mean(vals), 3), 'max': round(vals[-1], 3)}
    ev, trick_nodes, flagbits = {}, {}, [0] * 5
    anomalies = []
    for p in ps:
        for ni, nd in enumerate(p['nodes']):
            ev[nd[20]] = ev.get(nd[20], 0) + 1
            for b in range(5):
                flagbits[b] += (nd[21] >> b) & 1
            sp = math.sqrt(nd[3] ** 2 + nd[4] ** 2 + nd[5] ** 2) * FRAMES_PER_SECOND
            if sp > anomalies_kmh:
                anomalies.append({'id': p['id']['raw'], 'node': ni, 'speed_mps': round(sp, 2), 'frames': nd[17],
                                  'dir': [round(c, 4) for c in nd[3:6]], 'pos': [round(c, 3) for c in nd[0:3]]})
        for e in p['ext']:
            if p['nodes'][e[0]][20] == 1:
                trick_nodes[e[10]] = trick_nodes.get(e[10], 0) + 1
    return {
        'unique_paths': len(ps), 'unique_nodes': sum(s['nodes'] for s in stats), 'unique_frames': sum(s['frames'] for s in stats),
        'unique_minutes': round(sum(s['frames'] for s in stats) / FRAMES_PER_SECOND / 60, 2),
        'unique_length_km': round(sum(s['length_m'] for s in stats) / 1000, 2),
        'nodes_per_path': rng([s['nodes'] for s in stats]), 'seconds_per_path': rng([s['seconds'] for s in stats]),
        'length_m_per_path': rng([s['length_m'] for s in stats]), 'mean_speed_mps_per_path': rng([s['speed_mps_mean'] for s in stats]),
        'max_node_speed_mps_per_path': rng([s['speed_mps_max'] for s in stats]),
        'node_events': {EVENT_NAMES.get(k, str(k)): v for k, v in sorted(ev.items())},
        'node_flag_bit_counts': {f'bit{b}': flagbits[b] for b in range(5)},
        'paths_with_trick': sum(1 for s in stats if s['trick_types']), 'paths_with_airborne': sum(1 for s in stats if s['airborne_nodes']),
        'paths_with_offboard': sum(1 for s in stats if s['offboard_nodes']), 'paths_with_switch_nodes': sum(1 for s in stats if s['switch_nodes']),
        'paths_with_branches': sum(1 for p in ps if p['branches']), 'branch_elements': sum(len(p['branches']) for p in ps),
        'branch_destinations': sum(len(b['dests']) for p in ps for b in p['branches']),
        'closed_loops_gap_lt_2m': sum(1 for s in stats if s['start_end_gap_m'] < 2.0),
        'path_flags': {str(k): sum(1 for p in ps if p['flags'] == k) for k in sorted({p['flags'] for p in ps})},
        'skater_masks': {k: sum(1 for p in ps if p['skater_mask'] == k) for k in sorted({p['skater_mask'] for p in ps})},
        'trick_node_counts': {str(k): v for k, v in sorted(trick_nodes.items())},
        'speed_anomalies': anomalies,
    }


def _round_rows(rows, nd):
    return [[round(v, nd) if isinstance(v, float) else v for v in row] for row in rows]


def to_json_path(path, quats=True):
    """Compact JSON form of a path (arrays of arrays with the NODE_FIELDS / EXT_FIELDS headers kept once in the document).
    quats=False drops the 8 decoded orientation floats (the raw u32s stay; use decode_quat to expand)."""
    nodes = []
    for nd in path['nodes']:
        row = [round(nd[0], 4), round(nd[1], 4), round(nd[2], 4), round(nd[3], 5), round(nd[4], 5), round(nd[5], 5)]
        if quats:
            row += [round(c, 3) for c in nd[6:14]]
        row += [nd[14], nd[15], nd[16], nd[17], nd[18], nd[19], nd[20], nd[21]]
        nodes.append(row)
    d = {k: path[k] for k in ('index', 'id', 'node_count', 'ext_count', 'branch_count', 'flags', 'skater_mask', 'offsets')}
    d['aabb_min'] = [round(c, 4) for c in path['aabb_min']]
    d['aabb_max'] = [round(c, 4) for c in path['aabb_max']]
    d['nodes'] = nodes
    d['ext'] = _round_rows(path['ext'], 5)
    d['branches'] = [{'node': b['node'], 'dests': [dict(x, frac=round(x['frac'], 6)) for x in b['dests']]} for b in path['branches']]
    return d


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--setup-source', required=True, type=Path, help='old recomp project root (BigArchive / stream reader)')
    ap.add_argument('--game-root', required=True, type=Path, help='game data folder (contains content/worldDIST_<district>.big)')
    ap.add_argument('--district', default='University')
    ap.add_argument('--out', required=True, type=Path)
    ap.add_argument('--no-quats', action='store_true', help='drop the decoded orientation floats (raw u32s are kept): ~19 MB instead of ~26 MB')
    ap.add_argument('--tu3-image', type=Path, default=Path(__file__).resolve().parents[2] / 'research/private/tu3/tu3-mapped.bin',
                    help='mapped TU3 image (base 0x82000000) used only to name trick_type indices; skipped if missing')
    ap.add_argument('--no-nodes', action='store_true', help='omit node/ext arrays (headers, counts, links and stats only)')
    ap.add_argument('--archive', type=Path, help='a DLC package big holding the world (with --stream), instead of content/worldDIST_<district>.big')
    ap.add_argument('--stream', help='the world folder in --archive, e.g. DIST_AGPark (data/content/world/stream/<stream>/)')
    a = ap.parse_args()
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import arena_streams as A
    big = a.archive
    for rel in (f'content/worldDIST_{a.district}.big', f'data/content/worldDIST_{a.district}.big',
                f'game/data/content/worldDIST_{a.district}.big'):
        if big is None and (a.game_root / rel).is_file():
            big = a.game_root / rel
    if big is None or not big.is_file():
        sys.exit(f'worldDIST_{a.district}.big not found under {a.game_root}')
    assets = A.load_sim_assets(a.setup_source, big, stream=a.stream)

    records, all_ids = [], {}
    n_issue = 0
    for asset_id, cell, rb in A.iter_records(assets, RECORD_TYPE):
        rec = parse_record(rb)
        xz = A.cell_xz(cell)
        for p in rec['paths']:
            p['problems'] = validate_path(p)
            p['stats'] = path_stats(p)
            all_ids.setdefault(p['id']['raw'], []).append((asset_id, p['index']))
        n_issue += len(rec['issues'])
        records.append((asset_id, cell, xz, rec))

    unique = {}
    for _, _, _, rec in records:
        for p in rec['paths']:
            unique.setdefault(p['id']['raw'], p)
    scorables = None
    if a.tu3_image.is_file():
        scorables = load_scorables(a.tu3_image)
    summary = summarize(unique)
    if scorables:
        summary['tricks'] = {k: {'name': scorables[int(k)][2], 'category': scorables[int(k)][0], 'class': scorables[int(k)][1], 'nodes': v}
                             for k, v in summary['trick_node_counts'].items() if int(k) in scorables}
    out_records = []
    tot_paths = tot_nodes = tot_frames = 0
    for asset_id, cell, xz, rec in records:
        paths_json = []
        for p in rec['paths']:
            # resolve branch targets against every path of the district
            for br in p['branches']:
                for d in br['dests']:
                    hit = all_ids.get(d['id'])
                    d['resolved'] = [[f'{r:x}', i] for r, i in hit] if hit else None
            pj = to_json_path(p, quats=not a.no_quats)
            if a.no_nodes:
                pj.pop('nodes'), pj.pop('ext')
            pj['stats'] = {k: (round(v, 4) if isinstance(v, float) else v) for k, v in p['stats'].items()
                           if k not in ('start', 'end')}
            pj['stats']['start'] = [round(c, 3) for c in p['stats']['start']]
            pj['stats']['end'] = [round(c, 3) for c in p['stats']['end']]
            if p['problems']:
                pj['problems'] = p['problems'][:8]
            paths_json.append(pj)
            tot_paths += 1
            tot_nodes += p['node_count']
            tot_frames += p['stats']['frames']
        out_records.append({'asset_id': f'{asset_id:x}', 'cell': cell, 'cell_xz': list(xz) if xz else None,
                            'size': rec['size'], 'path_count': rec['path_count'], 'issues': rec['issues'], 'paths': paths_json})

    doc = {
        'district': a.district, 'record_type': f'{RECORD_TYPE:#010x}', 'frames_per_second': FRAMES_PER_SECOND,
        'width_unit_m': WIDTH_UNIT_M, 'node_fields': [f for f in NODE_FIELDS if not (a.no_quats and f in QUAT_FIELDS)],
        'ext_fields': EXT_FIELDS,
        'node_field_notes': {
            'x,y,z': 'world metres', 'dx,dy,dz': 'velocity, metres per frame (x60 = m/s)',
            'bq*,sq*': 'decoded board / skater orientation quaternion (x,y,z,w); local +Z = forward, +Y = up',
            'board_q_raw,skater_q_raw': 'the 4 compressed bytes as big-endian u32',
            'ext': 'index into this path ext[] or -1', 'frames': 'frames since previous node (60 fps)',
            'width_a,width_b': 'corridor half-widths in 1/50 m',
            'event': '0 none, 1 trick, 2 event, 4 ext_event', 'flags': 'bit0 mirrored board, bit2 airborne, bit3 off-board'},
        'ext_field_notes': {'node': 'owning node index', 'x..z': 'trajectory origin m', 'vx..vz': 'launch velocity m/s',
                            'ex..ez': 'unknown vec3', 'trick_type': 'scorable table index, -1 none', 'spin': 's8', 'flags': 'bit0 aerial'},
        'summary': summary,
        'totals': {'records': len(out_records), 'paths': tot_paths, 'nodes': tot_nodes, 'frames': tot_frames,
                   'seconds': tot_frames / FRAMES_PER_SECOND, 'layout_issues': n_issue},
        'records': out_records,
    }
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_text(json.dumps(doc, separators=(',', ':')), encoding='utf-8')
    print(f"{len(out_records)} records, {tot_paths} paths, {tot_nodes} nodes, {tot_frames / FRAMES_PER_SECOND / 60:.1f} min of path, "
          f"{n_issue} layout issues -> {a.out} ({a.out.stat().st_size / 1e6:.1f} MB)")


if __name__ == '__main__':
    main()
