#!/usr/bin/env python3
"""Parse .s3skater bundles back, mirroring assets/src/skater_model.cpp (load_skater_model), and print a summary table.

Read-only. Checks, exactly like the C++ loader: magic S3SKTR01..07, vertex/index/material/texture counts against the file
size, 56-byte vertices, material and texture records (pixel byte count = w*h*4), rigid body ids (V2/V3/V7), board rig
floats (V3/V7), skin joint table (1..256 joints, parent in [-1, count)), V6 inverse binds (finite), per-vertex joint
indices < joint count and weights finite, >= 0 and summing to 1 within 1e-3, no trailing bytes, indices < vertex count,
vertex material in [1, material count], material albedo <= texture count, alpha mode <= 2, finite authored T/B for the
native-frame versions. It additionally reports bounds, per-model texture sizes, and a per-joint influence count.

Usage:
  validate_bundles.py PATH [PATH ...]      (files or directories; directories are searched recursively for *.s3skater)
  --json OUT.json                          also write the full per-bundle summary
  --quiet                                  print only the table and the failure list
"""
from __future__ import annotations

import argparse
import json
import math
import struct
import sys
from pathlib import Path

VERTEX = struct.Struct('<10fI3f')  # 56 bytes: pos3, normal-or-tangent3, uv2, uv2b, material, 3 floats (decal_uv + tangent_frame bytes)


class BundleError(Exception):
    pass


class Reader:
    def __init__(self, data: bytes):
        self.data, self.pos = data, 0

    @property
    def remaining(self) -> int:
        return len(self.data) - self.pos

    def take(self, n: int) -> bytes:
        if n > self.remaining:
            raise BundleError('truncated input')
        out = self.data[self.pos:self.pos + n]
        self.pos += n
        return out

    def u32(self) -> int:
        return struct.unpack('<I', self.take(4))[0]

    def i32(self) -> int:
        return struct.unpack('<i', self.take(4))[0]

    def f32(self) -> float:
        return struct.unpack('<f', self.take(4))[0]

    def string(self) -> str:
        n = struct.unpack('<H', self.take(2))[0]
        return self.take(n).decode('utf-8')


def load(path: Path) -> dict:
    r = Reader(path.read_bytes())
    magic = r.take(8).decode('ascii', 'replace')
    retail_skin = magic == 'S3SKTR06'
    rig = magic in ('S3SKTR03', 'S3SKTR07')
    native_frames = magic in ('S3SKTR05', 'S3SKTR06', 'S3SKTR07')
    skinned = magic in ('S3SKTR04', 'S3SKTR05', 'S3SKTR06')
    rigid = rig or magic == 'S3SKTR02'
    if not (rigid or skinned or magic == 'S3SKTR01'):
        raise BundleError('bad magic/version %r' % magic)
    vertex_count, index_count, material_count, texture_count = struct.unpack('<4I', r.take(16))
    if vertex_count > r.remaining // VERTEX.size:
        raise BundleError('invalid vertex count')
    raw_vertices = r.take(vertex_count * VERTEX.size)
    vertices = list(VERTEX.iter_unpack(raw_vertices))
    if index_count > r.remaining // 4:
        raise BundleError('invalid index count')
    indices = list(struct.unpack('<%dI' % index_count, r.take(index_count * 4)))
    if material_count > 65535:
        raise BundleError('too many materials')
    materials = []
    for _ in range(material_count):
        name = r.string()
        albedo, alpha_mode = r.u32(), r.u32()
        cutoff = r.f32()
        materials.append({'name': name, 'albedo': albedo, 'alpha_mode': alpha_mode, 'alpha_cutoff': cutoff})
    if texture_count > 65535:
        raise BundleError('too many textures')
    textures = []
    for _ in range(texture_count):
        name = r.string()
        w, h, nbytes = r.u32(), r.u32(), r.u32()
        pixels = w * h
        if not w or not h or pixels > 0xFFFFFFFF // 4 or pixels * 4 != nbytes or nbytes > r.remaining:
            raise BundleError('invalid texture dimensions')
        textures.append({'name': name, 'width': w, 'height': h, 'rgba': r.take(nbytes)})
    rigid_bodies = None
    if rigid:
        rigid_bodies = list(r.take(vertex_count))
        if any(b >= 7 for b in rigid_bodies):
            raise BundleError('rigid body outside board')
    if rig:
        for _ in range(7 * 16):
            if not math.isfinite(r.f32()):
                raise BundleError('non-finite bind matrix')
        for _ in range(4):
            v = r.f32()
            if not math.isfinite(v) or v < 0.0:
                raise BundleError('invalid pose setting')
    skin = None
    if skinned:
        joint_count = r.u32()
        if not joint_count or joint_count > 256:
            raise BundleError('invalid joint count %d' % joint_count)
        names, parents = [], []
        for _ in range(joint_count):
            names.append(r.string())
            parent = r.i32()
            if parent < -1 or parent >= joint_count:
                raise BundleError('joint parent out of range')
            parents.append(parent)
        inverse_bind = []
        if retail_skin:
            for _ in range(joint_count):
                m = struct.unpack('<16f', r.take(64))
                if not all(math.isfinite(x) for x in m):
                    raise BundleError('non-finite inverse bind matrix')
                inverse_bind.append(m)
        sj, sw = [], []
        for _ in range(vertex_count):
            j = tuple(r.take(4))
            w = struct.unpack('<4f', r.take(16))
            if any((not math.isfinite(x)) or x < 0.0 for x in w):
                raise BundleError('invalid skin weight')
            if abs(sum(w) - 1.0) > 1e-3:
                raise BundleError('skin weights are not normalized')
            if any(x >= joint_count for x in j):
                raise BundleError('skin joint out of range')
            sj.append(j)
            sw.append(w)
        skin = {'names': names, 'parents': parents, 'inverse_bind': inverse_bind, 'joints': sj, 'weights': sw}
    if r.remaining:
        raise BundleError('trailing data (%d bytes)' % r.remaining)
    for i in indices:
        if i >= vertex_count:
            raise BundleError('index outside vertex array')
    for v in vertices:
        if not v[10] or v[10] > material_count:
            raise BundleError('vertex material out of range')
    for m in materials:
        if m['albedo'] > texture_count or m['alpha_mode'] > 2:
            raise BundleError('material reference out of range')
    if native_frames:
        for v in vertices:
            if not all(math.isfinite(x) for x in (v[3], v[4], v[5], v[8], v[9], v[11], v[12], v[13])):
                raise BundleError('nonfinite authored tangent/binormal')
    # Extra sanity the C++ loader does not do (reported as warnings).
    warnings = []
    if index_count % 3:
        warnings.append('index count not a multiple of 3')
    if any(not math.isfinite(c) for v in vertices for c in v[0:3]):
        warnings.append('non-finite position')
    if skin is not None:
        used = set()
        for j, w in zip(skin['joints'], skin['weights']):
            for a, b in zip(j, w):
                if b > 0.0:
                    used.add(a)
        skin['used'] = used
        # parent cycle check
        for start in range(len(skin['parents'])):
            seen, cur = set(), start
            while cur != -1:
                if cur in seen:
                    warnings.append('joint parent cycle at %s' % skin['names'][start])
                    break
                seen.add(cur)
                cur = skin['parents'][cur]
    return {'path': path, 'magic': magic, 'vertices': vertices, 'indices': indices, 'materials': materials, 'textures': textures,
            'skin': skin, 'rigid_bodies': rigid_bodies, 'warnings': warnings, 'size': len(r.data), 'native_frames': native_frames}


def summarize(b: dict) -> dict:
    xs = [v[0] for v in b['vertices']]
    ys = [v[1] for v in b['vertices']]
    zs = [v[2] for v in b['vertices']]
    skin = b['skin']
    return {
        'file': str(b['path']), 'magic': b['magic'], 'bytes': b['size'], 'vertices': len(b['vertices']), 'triangles': len(b['indices']) // 3,
        'materials': [m['name'] for m in b['materials']], 'textures': ['%s %dx%d' % (t['name'], t['width'], t['height']) for t in b['textures']],
        'joints': len(skin['names']) if skin else 0, 'joints_used': len(skin['used']) if skin else 0,
        'parents_before_children': all(p < i for i, p in enumerate(skin['parents'])) if skin else None,
        'bounds_min': [min(xs), min(ys), min(zs)] if xs else None, 'bounds_max': [max(xs), max(ys), max(zs)] if xs else None,
        'warnings': b['warnings'],
    }


def collect(paths):
    out = []
    for p in paths:
        p = Path(p)
        out.extend(sorted(p.rglob('*.s3skater')) if p.is_dir() else [p])
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('paths', nargs='+')
    ap.add_argument('--json', type=Path)
    ap.add_argument('--quiet', action='store_true')
    a = ap.parse_args()
    files = collect(a.paths)
    rows, failures = [], []
    for f in files:
        try:
            rows.append(summarize(load(f)))
        except (BundleError, struct.error, UnicodeDecodeError, OSError) as e:
            failures.append((f, str(e)))
    if rows:
        print('%-40s %-9s %7s %7s %4s %5s %4s %-28s %s' % ('bundle', 'magic', 'verts', 'tris', 'mat', 'tex', 'jnt', 'height(y) / extent xz', 'KB'))
        for r in rows:
            lo, hi = r['bounds_min'], r['bounds_max']
            ext = '%.2f..%.2f / %.2fx%.2f' % (lo[1], hi[1], hi[0] - lo[0], hi[2] - lo[2]) if lo else '-'
            name = Path(r['file']).name
            print('%-40s %-9s %7d %7d %4d %5d %4s %-28s %d%s' % (name[:40], r['magic'][-2:] and r['magic'], r['vertices'], r['triangles'], len(r['materials']),
                  len(r['textures']), r['joints'] or '-', ext, r['bytes'] // 1024, ('  WARN ' + '; '.join(r['warnings'])) if r['warnings'] else ''))
    if not a.quiet:
        print('\n%d bundle(s) parsed OK, %d failed' % (len(rows), len(failures)))
    for f, why in failures:
        print('FAIL %s: %s' % (f, why))
    if a.json:
        a.json.parent.mkdir(parents=True, exist_ok=True)
        a.json.write_text(json.dumps({'ok': rows, 'failed': [{'file': str(f), 'error': w} for f, w in failures]}, indent=1))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
