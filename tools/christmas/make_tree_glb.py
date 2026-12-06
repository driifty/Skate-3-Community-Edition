# SPDX-License-Identifier: GPL-3.0-only
"""The Christmas pack's tree (assets/mods/christmas/mod/models/christmas_tree.glb): a low-poly fir, made here (user, 2026-12-06: "trees
are too high poly find a low poly one or make it yourself").

    python -I tools/christmas/make_tree_glb.py assets/mods/christmas/mod/models/christmas_tree.glb

Five stacked cones with jagged, drooping rims (flat shaded), a trunk, a glowing star and baubles: about 400 triangles (the downloaded
tree of pack 1.0 had 32 669). Metres, y up, standing on its origin, 2.9 m to the star's tip. Its fairy lights are not geometry: empty
nodes named "light.NNN" mark where the game draws a glowing bulb card (tools/deck_viewer/christmas_pack.hpp), in the multicolour palette.
Deterministic (a fixed seed): the same file every run.
"""
import json
import math
import random
import struct
import sys
from pathlib import Path

random.seed(20261206)

# (rim height, apex height, rim radius) from the bottom tier up
TIERS = [(0.42, 1.30, 0.98), (0.88, 1.78, 0.80), (1.30, 2.18, 0.62), (1.70, 2.52, 0.45), (2.06, 2.80, 0.28)]
RIM = 22  # rim points a tier (alternating tips and notches)

MATERIALS = [  # name, base colour, emission (None: lit)
    ("needles", (0.010, 0.060, 0.022), None),
    ("needles_light", (0.016, 0.082, 0.030), None),
    ("trunk", (0.10, 0.052, 0.022), None),
    ("star", (0.95, 0.70, 0.15), (1.0, 0.75, 0.22)),
    ("bauble_red", (0.62, 0.03, 0.04), None),
    ("bauble_gold", (0.78, 0.56, 0.12), None),
    ("bauble_blue", (0.06, 0.16, 0.62), None),
    ("bauble_silver", (0.72, 0.74, 0.80), None),
]
M = {name: i for i, (name, _, _) in enumerate(MATERIALS)}


def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def norm(a):
    l = math.sqrt(a[0] ** 2 + a[1] ** 2 + a[2] ** 2) or 1.0
    return (a[0] / l, a[1] / l, a[2] / l)


class Mesh:
    """Flat-shaded triangles per material (each triangle its own three vertices, its face normal)."""
    def __init__(self):
        self.tris = {i: [] for i in range(len(MATERIALS))}

    def tri(self, material, a, b, c, outward=None):
        n = norm(cross(sub(b, a), sub(c, a)))
        if outward is not None and n[0] * outward[0] + n[1] * outward[1] + n[2] * outward[2] < 0:
            b, c = c, b
            n = (-n[0], -n[1], -n[2])
        self.tris[material].append((a, b, c, n))


def tiers(mesh):
    for t, (rim_y, apex_y, radius) in enumerate(TIERS):
        turn = random.uniform(0, 2 * math.pi)
        apex = (random.uniform(-0.02, 0.02), apex_y, random.uniform(-0.02, 0.02))
        rim = []
        for k in range(RIM):
            a = turn + 2 * math.pi * k / RIM
            tip = k % 2 == 0
            r = radius * (random.uniform(0.96, 1.06) if tip else random.uniform(0.74, 0.82))
            y = rim_y - (random.uniform(0.05, 0.10) if tip else 0.0)
            rim.append((r * math.cos(a), y, r * math.sin(a)))
        under = (0.0, rim_y + 0.16, 0.0)  # the underside rises into the cone (it shows from below)
        for k in range(RIM):
            a, b = rim[k], rim[(k + 1) % RIM]
            mid = ((a[0] + b[0]) / 2, 0.0, (a[2] + b[2]) / 2)
            shade = M["needles_light"] if (k + t) % 4 == 0 else M["needles"]
            mesh.tri(shade, apex, a, b, outward=mid)
            mesh.tri(M["needles"], under, b, a, outward=(0.0, -1.0, 0.0))


def trunk(mesh):
    sides, r, top = 7, 0.085, 0.55
    for k in range(sides):
        a0, a1 = 2 * math.pi * k / sides, 2 * math.pi * (k + 1) / sides
        p0, p1 = (r * math.cos(a0), 0.0, r * math.sin(a0)), (r * math.cos(a1), 0.0, r * math.sin(a1))
        q0, q1 = (p0[0] * 0.8, top, p0[2] * 0.8), (p1[0] * 0.8, top, p1[2] * 0.8)
        out = (math.cos((a0 + a1) / 2), 0.0, math.sin((a0 + a1) / 2))
        mesh.tri(M["trunk"], p0, q0, p1, outward=out)
        mesh.tri(M["trunk"], p1, q0, q1, outward=out)


def star(mesh):
    cy, outer, inner, depth = 2.84, 0.13, 0.055, 0.022
    points = []
    for k in range(10):
        a = math.pi / 2 + 2 * math.pi * k / 10
        r = outer if k % 2 == 0 else inner
        points.append((r * math.cos(a), cy + r * math.sin(a)))
    front, back = (0.0, cy, depth), (0.0, cy, -depth)
    for k in range(10):
        (x0, y0), (x1, y1) = points[k], points[(k + 1) % 10]
        a, b = (x0, y0, 0.0), (x1, y1, 0.0)
        mesh.tri(M["star"], front, a, b, outward=(0.0, 0.0, 1.0))
        mesh.tri(M["star"], back, b, a, outward=(0.0, 0.0, -1.0))


def baubles(mesh):
    colours = ["bauble_red", "bauble_gold", "bauble_blue", "bauble_silver"]
    n = 0
    for t, (rim_y, apex_y, radius) in enumerate(TIERS[:4]):
        count = [6, 5, 4, 3][t]
        turn = random.uniform(0, 2 * math.pi)
        for k in range(count):
            a = turn + 2 * math.pi * k / count
            r = radius * 0.80
            c = (r * math.cos(a), rim_y + 0.03, r * math.sin(a))
            s = 0.055 - 0.006 * t
            ax = [(s, 0, 0), (-s, 0, 0), (0, s, 0), (0, -s, 0), (0, 0, s), (0, 0, -s)]
            v = [(c[0] + d[0], c[1] + d[1], c[2] + d[2]) for d in ax]
            m = M[colours[n % len(colours)]]
            for i in (0, 1):
                for j in (2, 3):
                    for l in (4, 5):
                        f = (ax[i][0] + ax[j][0] + ax[l][0], ax[i][1] + ax[j][1] + ax[l][1], ax[i][2] + ax[j][2] + ax[l][2])
                        mesh.tri(m, v[i], v[j], v[l], outward=f)
            n += 1


def envelope(y):
    """The tree's outer radius at height y (the tiers' cones, the widest that covers y)."""
    best = 0.0
    for rim_y, apex_y, radius in TIERS:
        if rim_y <= y <= apex_y:
            best = max(best, radius * (apex_y - y) / (apex_y - rim_y))
    return best


def lights():
    """Fairy-light positions: a spiral round the tree, just outside the needles."""
    out, count, turns = [], 34, 4.5
    for i in range(count):
        t = (i + 0.5) / count
        y = 0.45 + t * (2.55 - 0.45)
        a = 2 * math.pi * turns * t + 0.4
        r = envelope(y) * 0.9 + 0.03
        out.append((round(r * math.cos(a), 4), round(y, 4), round(r * math.sin(a), 4)))
    return out


def write_glb(mesh, light_points, out):
    binary = bytearray()
    views, accessors, primitives = [], [], []

    def view(data, target):
        while len(binary) % 4:
            binary.append(0)
        views.append({"buffer": 0, "byteOffset": len(binary), "byteLength": len(data), "target": target})
        binary.extend(data)
        return len(views) - 1

    total = 0
    for material, tris in mesh.tris.items():
        if not tris:
            continue
        verts = [(p, n) for (a, b, c, n) in tris for p in (a, b, c)]
        pos = b"".join(struct.pack("<3f", *p) for p, _ in verts)
        nrm = b"".join(struct.pack("<3f", *n) for _, n in verts)
        uv = struct.pack("<2f", 0.5, 0.5) * len(verts)
        idx = b"".join(struct.pack("<H", i) for i in range(len(verts)))
        lo = [min(p[k] for p, _ in verts) for k in range(3)]
        hi = [max(p[k] for p, _ in verts) for k in range(3)]
        first = len(accessors)
        accessors += [
            {"bufferView": view(pos, 34962), "componentType": 5126, "count": len(verts), "type": "VEC3", "min": lo, "max": hi},
            {"bufferView": view(nrm, 34962), "componentType": 5126, "count": len(verts), "type": "VEC3"},
            {"bufferView": view(uv, 34962), "componentType": 5126, "count": len(verts), "type": "VEC2"},
            {"bufferView": view(idx, 34963), "componentType": 5123, "count": len(verts), "type": "SCALAR"},
        ]
        primitives.append({"attributes": {"POSITION": first, "NORMAL": first + 1, "TEXCOORD_0": first + 2},
                           "indices": first + 3, "material": material})
        total += len(tris)
    materials = []
    for name, colour, emission in MATERIALS:
        m = {"name": name, "pbrMetallicRoughness": {"baseColorFactor": [*colour, 1.0], "metallicFactor": 0.0, "roughnessFactor": 0.8}}
        if emission:
            m["emissiveFactor"] = list(emission)
        materials.append(m)
    nodes = [{"mesh": 0, "name": "tree"}] + [{"name": f"light.{i:03d}", "translation": list(p)} for i, p in enumerate(light_points)]
    doc = {
        "asset": {"version": "2.0", "generator": "Skate 3 Community Edition tools/christmas/make_tree_glb.py"},
        "scene": 0, "scenes": [{"nodes": list(range(len(nodes)))}], "nodes": nodes,
        "meshes": [{"name": "tree", "primitives": primitives}], "materials": materials,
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
    return total, len(glb)


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("christmas_tree.glb")
    mesh = Mesh()
    tiers(mesh)
    trunk(mesh)
    star(mesh)
    baubles(mesh)
    points = lights()
    triangles, size = write_glb(mesh, points, out)
    print(f"{out}: {triangles} triangles, {len(points)} light markers, {size} bytes")


if __name__ == "__main__":
    main()
