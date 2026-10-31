"""Shared helpers for the living-world model converters (pedestrians, vehicles, AI skaters).

Read-only on the game data. Everything is decoded from the game's own files with the old recomp project's read-only
parsers (passed as --setup-source): EB BIG archives (tools/owned_game/big.py), RX2 models and skeletons
(tools/vendor/skate3_anim/rx2_skeleton.py), RX2 textures (tools/vendor/utt/rx2_parser.py via
tools/extract_default_skater.import_rx2_parser). Nothing is invented: geometry, UVs, tangent frames, skin weights,
inverse bind matrices, bone names and texture pixels are the game's; the only derived values are documented where they occur
(joint parent links for bones the RX2 does not link, normal-map channel selection, alpha mode from the material type).

Output container: S3SKTR06 (tools/glb_to_skater.py --native-frames, assets/src/skater_model.cpp):
  magic[8] 'S3SKTR06', u32 vertex_count, index_count, material_count, texture_count
  vertices 56 B: f32 pos[3], f32 tangent[3] (the loader's 'normal' slot), f32 uv[2], f32 uv2[2], u32 material (1-based),
                 f32 binormal[3] (decal_uv + tangent_frame bytes);  normal = cross(T, B) in the shader
  u32 indices[index_count]
  materials: u16 len + name, u32 albedo texture (1-based, 0 = white), u32 alpha mode (0 opaque, 1 mask, 2 blend), f32 cutoff
  textures: u16 len + name, u32 w, u32 h, u32 byte count (= w*h*4), RGBA8 rows top-down (PNG order)
  u32 joint_count (1..256); per joint u16 len + name, i32 parent (-1 root); per joint f32 inverse_bind[16] (RX2 ibp rows)
  per vertex: u8 joint[4], f32 weight[4] (sum 1)
"""
from __future__ import annotations

import io
import math
import os
import struct
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

import numpy as np
from PIL import Image


# --------------------------------------------------------------------------------------------------------------------
# Environment: old-project parsers + game data
# --------------------------------------------------------------------------------------------------------------------
class Env:
    """Resolves the game data directory and loads the old recomp project's parsers (read-only)."""

    def __init__(self, setup_source: Path, game_root: Path):
        self.setup_source = Path(setup_source).resolve()
        game_root = Path(game_root).resolve()
        # --game-root may be the folder that contains data/ (…\game) or the data folder itself (…\game\data).
        self.data = game_root / 'data' if (game_root / 'data' / 'content').is_dir() else game_root
        if not (self.data / 'content').is_dir():
            raise SystemExit('game root %s has no data/content (pass the folder that contains data/)' % game_root)
        for p in (self.setup_source, self.setup_source / 'tools' / 'vendor' / 'skate3_anim'):
            if str(p) not in sys.path:
                sys.path.insert(0, str(p))
        import rx2_skeleton
        import abin_importer
        from tools.owned_game.big import BigArchive
        from tools.extract_default_skater import import_rx2_parser
        self.rx2 = rx2_skeleton
        self.abin = abin_importer
        self.BigArchive = BigArchive
        self.tex_parser = import_rx2_parser(self.setup_source / 'tools' / 'vendor' / 'utt')

    def big(self, rel: str) -> 'Archive':
        return Archive(self.BigArchive(self.data / rel))


class Archive:
    """Case-insensitive path lookup over an EB BIG."""

    def __init__(self, big):
        self.big = big
        self.entries = {e.path.replace('\\', '/').lower(): e for e in big.entries}

    def has(self, path: str) -> bool:
        return path.replace('\\', '/').lower() in self.entries

    def read(self, path: str) -> bytes:
        try:
            return self.big.read(self.entries[path.replace('\\', '/').lower()])
        except KeyError:
            raise FileNotFoundError('%s is not in %s' % (path, self.big.path))

    def paths(self, prefix: str = '', suffix: str = ''):
        prefix, suffix = prefix.lower(), suffix.lower()
        return sorted(p for p in self.entries if p.startswith(prefix) and p.endswith(suffix))


# --------------------------------------------------------------------------------------------------------------------
# Recipes (data/content/recipe/<set>/<name>.xml, 'Skate Character Recipe v6.0')
# --------------------------------------------------------------------------------------------------------------------
def parse_recipe(xml: bytes) -> dict:
    root = ET.fromstring(xml)
    materials = {}
    for m in root.findall('mat'):
        materials[m.get('id')] = {'id': m.get('id'), 'type': m.get('type'),
                                  'textures': {s.get('chn'): s.get('id') for s in m.findall('sp')}}
    components = []
    for comp in root.findall('comp'):
        for mod in comp.findall('mod'):
            lods = {}
            for lod in mod.findall('lod'):
                lods[int(lod.get('idx'))] = {'arenaid': lod.get('arenaid'), 'id': lod.get('id'),
                                             'matvars': [mv.get('id') for mv in lod.findall('matinst/matvar')]}
            if lods:  # a <mod> without <lod> children is an empty variant slot (big_black_lw has one)
                components.append({'slot': comp.get('n'), 'mod': mod.get('n'), 'lods': lods})
    return {'name': root.get('n'), 'type': root.get('type'), 'materials': materials, 'components': components}


# --------------------------------------------------------------------------------------------------------------------
# Textures
# --------------------------------------------------------------------------------------------------------------------
def decode_texture(env: Env, data: bytes) -> dict:
    """Decode a one-texture .rx2 to RGBA8 (top-down). Cube maps are refused by the parser (RX2ParseError)."""
    parsed = env.tex_parser.parse_rx2(data)
    if len(parsed.textures) != 1:
        raise RuntimeError('expected one texture, found %d' % len(parsed.textures))
    t = parsed.textures[0]
    return {'width': t.width, 'height': t.height, 'format': t.fmt_name, 'rgba': bytes(t.rgba), 'warnings': list(parsed.warnings)}


def to_image(tex: dict) -> Image.Image:
    return Image.frombytes('RGBA', (tex['width'], tex['height']), tex['rgba'])


def normal_map_rgba(tex: dict) -> Image.Image:
    """Tangent-space normal map as RGB(x, y, z) in RGBA.

    The pro pipeline (native_roster.py) treats `normal` textures as DXT5nm: x in alpha, y in green. That holds for the
    DXT5 normals here too (alpha and green vary around 127, red/blue are unused). The pedestrian DXT1 normals are plain RGB
    (mean 128/126/250), so for them x,y come from red/green. INFERRED from channel statistics, not from shader code.
    """
    a = np.frombuffer(tex['rgba'], np.uint8).reshape(tex['height'], tex['width'], 4).astype(np.float32)
    if tex['format'].startswith('DXT5') or tex['format'].startswith('ATI'):
        x, y = a[:, :, 3] / 127.5 - 1.0, a[:, :, 1] / 127.5 - 1.0
    else:
        x, y = a[:, :, 0] / 127.5 - 1.0, a[:, :, 1] / 127.5 - 1.0
    s = np.maximum(np.sqrt(x * x + y * y), 1.0)
    x, y = x / s, y / s
    z = np.sqrt(np.maximum(0.0, 1.0 - x * x - y * y))
    rgb = np.rint((np.stack((x, y, z), 2) * 0.5 + 0.5) * 255.0).astype(np.uint8)
    out = np.concatenate([rgb, np.full(rgb.shape[:2] + (1,), 255, np.uint8)], axis=2)
    return Image.fromarray(out, 'RGBA')


# --------------------------------------------------------------------------------------------------------------------
# Models
# --------------------------------------------------------------------------------------------------------------------
POS_HALF4 = 0x001A2360  # four big-endian float16 (vehicle meshes); the character compressor uses SHORT4 (0x001A215A)


def parse_model(env: Env, data: bytes) -> dict:
    """RX2 -> rx2_skeleton.parse_rx2 dict, with half-float vehicle positions decoded as well.

    rx2_skeleton does not know the vehicle POSITION format (0x001A2360). It is four big-endian float16; the decoded range
    matches the 0xEB0023 / tRModelData bounding boxes (checked in `check_bounds`).
    """
    rx2 = env.rx2
    fd, name = tempfile.mkstemp(suffix='.rx2')
    try:
        with os.fdopen(fd, 'wb') as f:
            f.write(data)
        parsed = rx2.parse_rx2(name)
    finally:
        try:
            os.unlink(name)
        except OSError:
            pass
    hdr = rx2.parse_header(data)
    sections = rx2.parse_sections(data, hdr)
    mesh_sections = [s for s in sections if s['type_code'] == rx2.TYPE_MESH_DESC]
    for mesh, s in zip(parsed['meshes'], mesh_sections):
        if 'positions' in mesh:
            continue
        base = s['file_offset']
        vdesc_s = rx2._section_by_index(sections, rx2._u32(data, base + 0x28), rx2.TYPE_VTX_DESC)
        vbd_s = rx2._section_by_index(sections, rx2._u32(data, base + 0x34), rx2.TYPE_VB_DESC)
        if not (vdesc_s and vbd_s):
            continue
        vdesc = rx2._parse_vertex_descriptor(data, vdesc_s['file_offset'], vdesc_s['size'])
        pos = next((e for e in vdesc['elements'] if e['usage_name'] == 'POSITION' and e['usage_index'] == 0), None)
        if pos is None or pos['format'] != POS_HALF4:
            continue
        vbd = rx2._parse_vb_desc(data, vbd_s['file_offset'])
        raws = sorted([x for x in sections if x['type_code'] == rx2.TYPE_RAW_BUFFER], key=lambda x: x['offset'])
        vb = next((x for x in raws if x['size'] == vbd['byte_size']), raws[0] if raws else None)
        if vb is None:
            continue
        stride, count = vdesc['stride'], mesh['vertex_count']
        buf = np.frombuffer(data, dtype='>f2', count=count * stride // 2, offset=vb['file_offset'])
        buf = buf.reshape(count, stride // 2)[:, pos['offset'] // 2: pos['offset'] // 2 + 3].astype(np.float64)
        mesh['positions'] = [tuple(row) for row in buf]
        mesh['positions_format'] = 'float16x4'
    return parsed


def check_bounds(mesh: dict, tol: float = 0.01) -> float:
    """Largest deviation between decoded positions and the mesh descriptor's authored bounding box (metres)."""
    p = np.asarray(mesh['positions'])
    lo, hi = np.asarray(mesh['bbox_min'][:3]), np.asarray(mesh['bbox_max'][:3])
    if not np.any(hi - lo):  # reda_car/Misc has an all-zero authored box
        return 0.0
    return float(max(np.abs(p.min(0) - lo).max(), np.abs(p.max(0) - hi).max()))


def mat_flat(m) -> list:
    """RX2 matrices are row-vector/row-major; writing the rows directly gives the column-vector Mat4 the C++ expects."""
    return [float(lane) for row in m for lane in row]


class ModelBuilder:
    """Accumulates meshes of one asset into one S3SKTR06 bundle (joints are unified by upper-cased bone name)."""

    def __init__(self):
        self.joints = []          # {'name','parent_name','ibp'(16 floats)}
        self.joint_index = {}
        self.vertices = []        # 14-float rows: pos3 tan3 uv2 uv2b mat(float) bin3
        self.indices = []
        self.skin = []            # (joints[4], weights[4])
        self.materials = []       # (name, texture id (1-based), alpha mode, cutoff)
        self.textures = []        # (name, PIL RGBA image)
        self.warnings = []
        self._tex_ids = {}

    # -- textures / materials ------------------------------------------------------------------------------------
    def texture(self, key, name, image: Image.Image) -> int:
        if key not in self._tex_ids:
            self.textures.append((name, image))
            self._tex_ids[key] = len(self.textures)
        return self._tex_ids[key]

    def material(self, name, texture_id, alpha_mode=0, cutoff=0.5) -> int:
        self.materials.append((name, texture_id, alpha_mode, cutoff))
        return len(self.materials)

    # -- joints ---------------------------------------------------------------------------------------------------
    def add_bones(self, bones, parents):
        """Register a file's bones. `parents[i]` is the parent bone INDEX within that file (or -1). Returns file idx -> joint idx."""
        mapping = {}
        for b in bones:
            key = b['name'].upper()
            if key not in self.joint_index:
                self.joint_index[key] = len(self.joints)
                self.joints.append({'name': b['name'], 'parent_name': None, 'ibp': mat_flat(b['ibp_matrix'])})
            else:
                j = self.joints[self.joint_index[key]]
                dev = max(abs(a - c) for a, c in zip(j['ibp'], mat_flat(b['ibp_matrix'])))
                if dev > 1e-3:
                    self.warnings.append('bone %s inverse bind differs between files by %.5f' % (b['name'], dev))
            mapping[b['index']] = self.joint_index[key]
        by_index = {b['index']: b for b in bones}
        for b in bones:
            p = parents[b['index']]
            if p is None or p < 0:
                continue
            j = self.joints[mapping[b['index']]]
            parent_name = by_index[p]['name']
            if j['parent_name'] is None:
                j['parent_name'] = parent_name
            elif j['parent_name'].upper() != parent_name.upper():
                self.warnings.append('bone %s parent differs between files (%s vs %s)' % (b['name'], j['parent_name'], parent_name))
        return mapping

    # -- geometry ------------------------------------------------------------------------------------------------
    def add_mesh(self, mesh: dict, bones, mapping, material_id: int, label: str):
        n = len(mesh['positions'])
        for key in ('uvs', 'tangents', 'binormals', 'skin_bones', 'skin_weights', 'indices'):
            if key not in mesh:
                raise ValueError('%s: RX2 mesh lacks %s' % (label, key))
        if not (len(mesh['uvs']) == len(mesh['tangents']) == len(mesh['binormals']) == len(mesh['skin_bones']) == n):
            raise ValueError('%s: per-vertex stream length mismatch' % label)
        uv2 = mesh.get('uvs2') or mesh['uvs']  # single-UV materials reuse UV0 (as glb_to_skater.secondary_uvs does)
        base = len(self.vertices)
        for i in range(n):
            self.vertices.append([*mesh['positions'][i], *mesh['tangents'][i], *mesh['uvs'][i], *uv2[i], float(material_id), *mesh['binormals'][i]])
            pairs = [(mapping[int(j)], max(0.0, float(w))) for j, w in zip(mesh['skin_bones'][i], mesh['skin_weights'][i])]
            total = sum(w for _, w in pairs)
            if total <= 1e-8:
                raise ValueError('%s: vertex %d has no skin weight' % (label, i))
            self.skin.append(([j if w > 0.0 else 0 for j, w in pairs], [w / total for _, w in pairs]))
        idx = mesh['indices']
        if len(idx) % 3 or (idx and max(idx) >= n):
            raise ValueError('%s: bad index buffer' % label)
        self.indices.extend(base + int(i) for i in idx)

    # -- output --------------------------------------------------------------------------------------------------
    def resolve_parents(self) -> list:
        out = []
        for j in self.joints:
            out.append(self.joint_index.get(j['parent_name'].upper(), -1) if j['parent_name'] else -1)
        return out

    def write(self, path: Path) -> dict:
        if not self.vertices or not self.indices:
            raise ValueError('empty model')
        if not 0 < len(self.joints) <= 256:
            raise ValueError('joint count %d outside 1..256' % len(self.joints))
        parents = self.resolve_parents()
        path.parent.mkdir(parents=True, exist_ok=True)
        tmp = path.with_suffix(path.suffix + '.tmp')
        with tmp.open('wb') as out:
            out.write(struct.pack('<8sIIII', b'S3SKTR06', len(self.vertices), len(self.indices), len(self.materials), len(self.textures)))
            for v in self.vertices:
                out.write(struct.pack('<10fI3f', *v[:10], int(v[10]), *v[11:14]))
            out.write(struct.pack('<%dI' % len(self.indices), *self.indices))
            for name, tex, alpha, cutoff in self.materials:
                raw = name.encode('utf-8')
                out.write(struct.pack('<H', len(raw)) + raw + struct.pack('<IIf', tex, alpha, cutoff))
            for name, image in self.textures:
                raw = name.encode('utf-8')
                rgba = image.convert('RGBA').tobytes()
                out.write(struct.pack('<H', len(raw)) + raw + struct.pack('<III', image.width, image.height, len(rgba)) + rgba)
            out.write(struct.pack('<I', len(self.joints)))
            for j, p in zip(self.joints, parents):
                raw = j['name'].encode('utf-8')
                out.write(struct.pack('<H', len(raw)) + raw + struct.pack('<i', p))
            for j in self.joints:
                out.write(struct.pack('<16f', *j['ibp']))
            for joints4, weights4 in self.skin:
                out.write(struct.pack('<4B4f', *joints4, *weights4))
        os.replace(tmp, path)
        pos = np.asarray([v[:3] for v in self.vertices])
        return {'vertices': len(self.vertices), 'triangles': len(self.indices) // 3, 'materials': len(self.materials),
                'textures': len(self.textures), 'joints': len(self.joints), 'bytes': path.stat().st_size,
                'bounds_min': [round(float(x), 4) for x in pos.min(0)], 'bounds_max': [round(float(x), 4) for x in pos.max(0)],
                'warnings': list(self.warnings)}


def joint_table(builder: ModelBuilder) -> list:
    """JSON-friendly joint list with the bind-pose world position (translation of inverse(ibp))."""
    parents = builder.resolve_parents()
    rows = []
    for j, p in zip(builder.joints, parents):
        m = np.asarray(j['ibp'], dtype=np.float64).reshape(4, 4)
        # row-vector convention: bind = inverse(ibp); the translation row of a rigid inverse is -t * R^T
        try:
            bind = np.linalg.inv(m)
            pos = [round(float(x), 4) for x in bind[3, :3]]
        except np.linalg.LinAlgError:
            pos = None
        rows.append({'name': j['name'], 'parent': p, 'bind_pos': pos})
    return rows


# --------------------------------------------------------------------------------------------------------------------
# S3MATX01 sidecar (tools/material_maps.py): optional per-material normal maps (kind 1)
# --------------------------------------------------------------------------------------------------------------------
def write_matx(path: Path, entries) -> None:
    """entries: [(material name, kind, PIL RGBA image)]"""
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(path.suffix + '.tmp')
    with tmp.open('wb') as f:
        f.write(b'S3MATX01' + struct.pack('<I', len(entries)))
        for name, kind, image in entries:
            raw = name.encode('utf-8')
            rgba = image.convert('RGBA').tobytes()
            f.write(struct.pack('<H', len(raw)) + raw + struct.pack('<IIII', kind, image.width, image.height, len(rgba)) + rgba)
    os.replace(tmp, path)
