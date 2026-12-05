# SPDX-License-Identifier: GPL-3.0-only
"""The Christmas pack's light bulb (assets/mods/christmas/mod/models/bulb.glb): a low-poly C9 bulb, made here so it needs no download.

    python -I tools/christmas/make_bulb_glb.py assets/mods/christmas/mod/models/bulb.glb

The bulb hangs from the wire: the top of its socket is the origin and the glass points down -Y (metres, y up, glTF). Two materials:
"socket" (dark green plastic) and "glass" (white, emissive: the game gives each bulb its colour). 8 sides; about 100 triangles.
"""
import json
import math
import struct
import sys
from pathlib import Path

SIDES = 8
# (y, radius) rings from top to bottom
SOCKET = [(0.0, 0.0), (0.0, 0.010), (-0.004, 0.012), (-0.024, 0.012), (-0.026, 0.010)]
GLASS = [(-0.026, 0.010), (-0.034, 0.017), (-0.048, 0.021), (-0.066, 0.019), (-0.082, 0.012), (-0.092, 0.005), (-0.095, 0.0)]


def lathe(profile):
    """Vertices (position, normal, uv) and triangles of a profile turned about Y, with smooth normals from the profile's slope."""
    verts, tris = [], []
    n = len(profile)
    for i, (y, r) in enumerate(profile):
        # the profile's tangent (dr, dy) -> outward normal (dy, -dr) in the (r, y) plane
        y0, r0 = profile[max(i - 1, 0)]
        y1, r1 = profile[min(i + 1, n - 1)]
        dr, dy = r1 - r0, y1 - y0
        nr, ny = -dy, dr
        length = math.hypot(nr, ny) or 1.0
        nr, ny = nr / length, ny / length
        for s in range(SIDES + 1):
            a = 2 * math.pi * s / SIDES
            c, sn = math.cos(a), math.sin(a)
            verts.append(((r * c, y, r * sn), (nr * c, ny, nr * sn), (s / SIDES, i / (n - 1))))
    row = SIDES + 1
    for i in range(n - 1):
        for s in range(SIDES):
            a, b = i * row + s, i * row + s + 1
            c, d = (i + 1) * row + s, (i + 1) * row + s + 1
            # counter-clockwise seen from outside (glTF front faces)
            tris += [(a, b, c), (b, d, c)]
    return verts, tris


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("bulb.glb")
    parts = [lathe(SOCKET), lathe(GLASS)]
    binary = bytearray()
    views, accessors, primitives = [], [], []

    def view(data, target):
        while len(binary) % 4:
            binary.append(0)
        views.append({"buffer": 0, "byteOffset": len(binary), "byteLength": len(data), "target": target})
        binary.extend(data)
        return len(views) - 1

    for material, (verts, tris) in enumerate(parts):
        pos = b"".join(struct.pack("<3f", *v[0]) for v in verts)
        nrm = b"".join(struct.pack("<3f", *v[1]) for v in verts)
        uv = b"".join(struct.pack("<2f", *v[2]) for v in verts)
        idx = b"".join(struct.pack("<3H", *t) for t in tris)
        lo = [min(v[0][k] for v in verts) for k in range(3)]
        hi = [max(v[0][k] for v in verts) for k in range(3)]
        first = len(accessors)
        accessors += [
            {"bufferView": view(pos, 34962), "componentType": 5126, "count": len(verts), "type": "VEC3", "min": lo, "max": hi},
            {"bufferView": view(nrm, 34962), "componentType": 5126, "count": len(verts), "type": "VEC3"},
            {"bufferView": view(uv, 34962), "componentType": 5126, "count": len(verts), "type": "VEC2"},
            {"bufferView": view(idx, 34963), "componentType": 5123, "count": len(tris) * 3, "type": "SCALAR"},
        ]
        primitives.append({"attributes": {"POSITION": first, "NORMAL": first + 1, "TEXCOORD_0": first + 2},
                           "indices": first + 3, "material": material})
    doc = {
        "asset": {"version": "2.0", "generator": "Skate 3 Community Edition tools/christmas/make_bulb_glb.py"},
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": "bulb"}],
        "meshes": [{"name": "bulb", "primitives": primitives}],
        "materials": [
            {"name": "socket", "pbrMetallicRoughness": {"baseColorFactor": [0.03, 0.09, 0.03, 1.0], "metallicFactor": 0.0,
                                                        "roughnessFactor": 0.6}},
            {"name": "glass", "pbrMetallicRoughness": {"baseColorFactor": [1.0, 1.0, 1.0, 1.0], "metallicFactor": 0.0,
                                                       "roughnessFactor": 0.2}, "emissiveFactor": [1.0, 1.0, 1.0]},
        ],
        "accessors": accessors, "bufferViews": views, "buffers": [{"byteLength": len(binary)}],
    }
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    while len(binary) % 4:
        binary.append(0)
    glb = struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(text) + 8 + len(binary))
    glb += struct.pack("<II", len(text), 0x4E4F534A) + text + struct.pack("<II", len(binary), 0x004E4942) + bytes(binary)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(glb)
    print(f"{out}: {sum(len(p[0]) for p in parts)} vertices, {sum(len(p[1]) for p in parts)} triangles, {len(glb)} bytes")


if __name__ == "__main__":
    main()
