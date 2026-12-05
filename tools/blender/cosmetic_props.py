# SPDX-License-Identifier: GPL-3.0-only
"""Props for Custom Cosmetics: your items from a workspace .blend as a cosmetics pack, for both genders (HOST).

User, 2026-12-04: "right got alot of props added, make these work, all of them are gender nuetral but some might need slightly
changing to work with men and women, for the chain and the headphone wires add stiff physics shi thats on the hair but like stiffer
as its a chain and the wire". Asked where each goes: headphones and earbuds in Props, the wallet chains in Belts, and the variants
(on the head / round the neck, both / one ear, one to three strands) as "One item, wear styles".

The items are modelled in a workspace .blend (`cosmetic_garments.py workspace`: your skater locked in "Skater", the items around it in
"items"); a spec (JSON, beside it) says which objects make which item and wear style, which list it goes in and how it hangs on the
body. Each wear style of each item is written as a .glb weighted to the game's skeleton (Skate3Rig): once as modelled (on the body
of the gender it was modelled on) and once fitted onto the other gender's body. Male and female skaters share the skeleton (every
joint's bind is the same); only the surfaces differ (a man's head, hands and hips), so the other gender's copy keeps each point as
far off that body as it was off the first: the surface offset carried across (see fit()). Small pieces (a stud, a pod, a chain
link) move whole. The pack folder gets info.json (one entry per item, wear style and gender), the meshes and the colour images:

    skate3_cosmetics_tool rig FEMALE.json female_thin_head arms_female_shoulderdown_female arms_female_wholetorso_female \\
        straight_leg_denim_pants_female
    skate3_cosmetics_tool rig MALE.json head_mesh male_arms_shoulderdown male_arms_wholetorso_male denim_straight_leg_pants_male
    blender -b ITEMS.blend --python tools/blender/cosmetic_props.py -- SPEC.json FEMALE.json MALE.json OUT_PACK_DIR

The spec:

    {"pack": {"id": ..., "name": ..., "version": ..., "author": ...}, "modelled_on": "female",
     "items": [{"id": "headphones", "name": "Headphones", "slot": "props", "model": {"female": "female_thin_head", "male": "head_mesh"},
                "surface": {"colour": [r, g, b], "roughness": 0.4, "metallic": 0.0, "image": "TEXTURE.png"},
                "rope": false, "cloth": 0.025, "location": "ear_left", "over_clothes": false,
                "styles": [{"id": "on", "name": "...", "objects": ["ON"], "weights": "rigid", "body": ["Rostral"],
                            "fit": 0.04, "side": "left", "mirror": false}, ...]}]}

slot / location / rope / cloth / over_clothes go to info.json as the game reads them (docs/MODDING.md); model: the game model each gender's entry
stands on (its skeleton binds and body shape: a head for what the head wears, so piercings follow the face sliders; jeans for the
chain on the hips). weights: "rigid" (the whole style moves as one: the joints of the body under it, averaged), "pieces" (each loose
piece as one: an ear stud each side, each link of a chain), "skin" (each point the body's nearest, smoothed; pieces under 3 cm whole).
body: the body parts (rig mesh slots: Rostral, Arm, OuterTorso, Pants, Leg) it sits on. fit: how far (metres) the other gender's
surface change is spread across the item (0: each piece moved whole). side: keep the pieces on that side only (left = the skater's
left, +x). links: a chain of crossed link cards made real rings (links_from_cards). double_sided: every face twice, back to back (cards). mirror: the style mirrored to the other side (a brow bar for the left brow from the right one). surface: the colour image
(a flat colour, or a texture: its alpha cuts the item out) and roughness / metallic maps beside it (_roughness, _metallic).
"""
import json
import math
import os
import shutil
import sys

import bpy
import bmesh
from mathutils import Vector
from mathutils.bvhtree import BVHTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cosmetic_garments as cg  # noqa: E402

try:
    import numpy as np
except ImportError:  # (Blender ships numpy)
    np = None


# ------------------------------------------------------------------ the workspace
def show_everything():
    """Every collection and object of the workspace in the view layer (the user hides variants to look at one at a time)."""
    def walk(lc):
        lc.exclude = False
        lc.hide_viewport = False
        lc.collection.hide_viewport = False
        lc.collection.hide_render = False
        for ch in lc.children:
            walk(ch)
    walk(bpy.context.view_layer.layer_collection)
    for o in bpy.data.objects:
        o.hide_set(False)
        o.hide_viewport = False
        o.hide_select = False
    active = bpy.context.view_layer.objects.active
    if active is not None and active.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    bpy.context.view_layer.update()


def realize(names, out_name):
    """The objects as one mesh in world space: geometry-node instances made real (a chain's links), curves made meshes (a wire's
    bevel), every modifier applied, the transforms applied."""
    bpy.ops.object.select_all(action="DESELECT")
    dups = []
    for n in names:
        o = bpy.data.objects.get(n)
        if o is None:
            raise SystemExit("the workspace has no object %r" % n)
        d = o.copy()
        d.data = o.data.copy()
        bpy.context.scene.collection.objects.link(d)
        dups.append(d)
    for d in dups:
        d.select_set(True)
    bpy.context.view_layer.objects.active = dups[0]
    bpy.ops.object.convert(target="MESH")
    if len(dups) > 1:
        bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    obj.name = out_name
    obj.parent = None
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    me = obj.data
    if not me.uv_layers:
        me.uv_layers.new(name="UVMap")
    cg.merge_uv_layers(obj, out_name)
    return obj


def pieces(obj):
    """Each vertex's loose piece (connected by edges) and the pieces' vertex lists."""
    n = len(obj.data.vertices)
    parent = list(range(n))
    def root(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i
    for e in obj.data.edges:
        a, b = root(e.vertices[0]), root(e.vertices[1])
        if a != b:
            parent[a] = b
    label, groups = [0] * n, {}
    for i in range(n):
        r = root(i)
        groups.setdefault(r, []).append(i)
    for k, (r, vs) in enumerate(groups.items()):
        for i in vs:
            label[i] = k
    return label, list(groups.values())


def keep_side(obj, side):
    """Only the pieces whose centre is on that side (left: the skater's left, +x)."""
    label, groups = pieces(obj)
    drop = []
    for vs in groups:
        cx = sum(obj.data.vertices[i].co.x for i in vs) / len(vs)
        if (cx > 0) != (side == "left"):
            drop += vs
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.verts.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[bm.verts[i] for i in drop], context="VERTS")
    bm.to_mesh(obj.data)
    bm.free()


def links_from_cards(obj, ring=(0.96, 0.84, 0.18), around=8, sides=4):
    """A chain of link cards (each link one quad, the ring cut out of a texture by its alpha; the user's chain instances a pair
    of them along a curve, one flat and the next on edge) as a chain of real rings: in the game a thin cut-out ring vanishes at
    any distance (the texture's smaller levels average its alpha under the half that the cut keeps), so each card becomes an oval
    tube in its own plane, its length along the card's. ring: the ring's outer length and width and its thickness, as shares of
    the card's length / height (the user's chainlink.png: the ring spans 96 % x 84 % of the card, about 15 % of its height
    thick; a little more here so it reads at a distance). Loose edges (the curve the links were laid on) go. Returns how many links."""
    me = obj.data
    pts = [obj.matrix_world @ v.co for v in me.vertices]
    cards = []
    for poly in me.polygons:
        if len(poly.vertices) != 4:
            continue
        q = [pts[i] for i in poly.vertices]
        c = sum(q, Vector()) / 4
        e1, e2 = q[1] - q[0], q[3] - q[0]
        if e1.length < e2.length:
            e1, e2 = e2, e1
        L, H = e1.length, e2.length
        if L < 1e-6 or H < 1e-6:
            continue
        u = e1.normalized()
        n = u.cross(e2).normalized()
        v = n.cross(u).normalized()
        cards.append((c, u, v, n, L, H))
    bm = bmesh.new()
    uvl = bm.loops.layers.uv.new("UVMap")
    for c, u, v, n, L, H in cards:
        t = ring[2] * H
        a, b, r = (ring[0] * L - t) / 2, (ring[1] * H - t) / 2, t / 2
        rows = []
        for i in range(around):
            th = 2 * math.pi * i / around
            centre = c + u * (a * math.cos(th)) + v * (b * math.sin(th))
            out = (u * (b * math.cos(th)) + v * (a * math.sin(th))).normalized() # the oval's outward normal
            rows.append([bm.verts.new(centre + out * (r * math.cos(2 * math.pi * j / sides)) + n * (r * math.sin(2 * math.pi * j / sides)))
                         for j in range(sides)])
        for i in range(around):
            for j in range(sides):
                f = bm.faces.new((rows[i][j], rows[(i + 1) % around][j], rows[(i + 1) % around][(j + 1) % sides], rows[i][(j + 1) % sides]))
                for loop, (uu, vv) in zip(f.loops, ((i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1))):
                    loop[uvl].uv = (uu / around, vv / sides)
    bm.normal_update()
    bm.to_mesh(me)
    bm.free()
    obj.matrix_world = obj.matrix_world.__class__.Identity(4)
    me.update()
    if hasattr(me, "shade_smooth"):
        me.shade_smooth()
    return len(cards)


def double_sided(obj):
    """Every face twice, the second facing the other way: thin cards (a chain's crossed link cards) seen from either side (the
    game culls a face's back)."""
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    faces = list(bm.faces)
    copy = bmesh.ops.duplicate(bm, geom=faces)
    new_faces = [g for g in copy["geom"] if isinstance(g, bmesh.types.BMFace)]
    bmesh.ops.reverse_faces(bm, faces=new_faces)
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()


def mirror_x(obj):
    for v in obj.data.vertices:
        v.co.x = -v.co.x
    obj.data.flip_normals()
    obj.data.update()


# ------------------------------------------------------------------ the bodies
def load_body(path, prefix):
    arm, meshes = cg.import_rig(path)
    arm.name = prefix + "rig"
    out = {}
    for n, o in meshes.items():
        slot = n.split("/")[0]
        o.name = prefix + slot
        o.hide_render = True
        out[slot] = o
    return arm, out


def joined(parts, name):
    """One temporary mesh of the given body parts (world space, their vertex groups kept) for weights and distances."""
    bpy.ops.object.select_all(action="DESELECT")
    dups = []
    for o in parts:
        d = o.copy()
        d.data = o.data.copy()
        d.modifiers.clear()
        d.parent = None
        d.matrix_world = o.matrix_world
        bpy.context.scene.collection.objects.link(d)
        dups.append(d)
    for d in dups:
        d.select_set(True)
    bpy.context.view_layer.objects.active = dups[0]
    if len(dups) > 1:
        bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    obj.name = name
    obj.hide_render = True
    return obj


class Surface:
    """A body's surface: signed distance (outside +) and the nearest point's normal."""
    def __init__(self, obj):
        pts = [obj.matrix_world @ v.co for v in obj.data.vertices]
        self.tree = BVHTree.FromPolygons(pts, [list(p.vertices) for p in obj.data.polygons])

    def signed(self, p):
        hit = self.tree.find_nearest(p)
        if hit[0] is None:
            return 1.0, Vector((0, 0, 1))
        d = p - hit[0]
        n = hit[1].normalized()
        return (d.length if d.dot(n) >= 0 else -d.length), n


# ------------------------------------------------------------------ weights
def nearest_weights(obj, body):
    """Each vertex's weights from the body's surface under it (the face's weights interpolated at the nearest point)."""
    obj.vertex_groups.clear()
    for g in body.vertex_groups:
        obj.vertex_groups.new(name=g.name)
    dt = obj.modifiers.new("weights", "DATA_TRANSFER")
    dt.object = body
    dt.use_vert_data = True
    dt.data_types_verts = {"VGROUP_WEIGHTS"}
    dt.vert_mapping = "POLYINTERP_NEAREST"
    dt.layers_vgroup_select_src = "ALL"
    dt.layers_vgroup_select_dst = "NAME"
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.datalayout_transfer(modifier=dt.name)
    bpy.ops.object.modifier_apply(modifier=dt.name)
    names = {g.index: g.name for g in obj.vertex_groups}
    return [{names[g.group]: g.weight for g in v.groups if g.weight > 1e-4} for v in obj.data.vertices]


def average(weights, idx):
    acc = {}
    for i in idx:
        total = sum(weights[i].values()) or 1.0
        for n, w in weights[i].items():
            acc[n] = acc.get(n, 0.0) + w / total
    top = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
    s = sum(w for _, w in top) or 1.0
    return {n: w / s for n, w in top if w / s > 0.02}


def set_weights(obj, per_vertex):
    obj.vertex_groups.clear()
    groups = {}
    for i, ws in enumerate(per_vertex):
        for n, w in ws.items():
            if n not in groups:
                groups[n] = obj.vertex_groups.new(name=n)
            groups[n].add([i], w, "REPLACE")


def weigh(obj, body, surface, mode):
    """rigid: one set for the whole style (the joints of the body it touches, averaged over its points within 2 cm of it); pieces:
    one set per loose piece; skin: per point, smoothed, the pieces under 3 cm whole."""
    near = nearest_weights(obj, body)
    pts = [obj.matrix_world @ v.co for v in obj.data.vertices]
    touching = [i for i, p in enumerate(pts) if abs(surface.signed(p)[0]) < 0.02] or list(range(len(pts)))
    if mode == "rigid":
        w = average(near, touching)
        set_weights(obj, [w] * len(pts))
        return
    label, groups = pieces(obj)
    out = list(near)
    if mode == "skin":
        set_weights(obj, near)
        bpy.ops.object.mode_set(mode="WEIGHT_PAINT")
        bpy.ops.object.vertex_group_smooth(group_select_mode="ALL", factor=0.5, repeat=3)
        bpy.ops.object.mode_set(mode="OBJECT")
        names = {g.index: g.name for g in obj.vertex_groups}
        out = [{names[g.group]: g.weight for g in v.groups if g.weight > 1e-4} for v in obj.data.vertices]
    touch = set(touching)
    for vs in groups:
        span = max((pts[vs[0]] - pts[b]).length for b in vs) if vs else 0
        if mode == "pieces" or span < 0.03:
            close = [i for i in vs if i in touch] or vs
            w = average(near, close)
            for i in vs:
                out[i] = w
    set_weights(obj, out)


# ------------------------------------------------------------------ the other gender's fit
def fit(obj, src, dst, radius):
    """Each point kept as far off `dst` as it was off `src` (signed: inside stays inside), the change spread over the item:
    points within 3 cm of the body say how far the surface moved under them (along dst's normal), every point takes the
    nearby ones' (gaussian, `radius`), loose pieces under 3 cm move whole; then a point that was outside `src` and ended inside
    `dst` is pushed out to 0.5 mm. Returns the largest move (metres)."""
    me = obj.data
    pts = [obj.matrix_world @ v.co for v in me.vertices]
    n = len(pts)
    delta, conf = [], []
    for p in pts:
        ds, _ = src.signed(p)
        dd, nd = dst.signed(p)
        c = 1.0 - cg.smoothstep(0.01, 0.03, abs(ds))
        delta.append(nd * (ds - dd) if c > 0 else Vector())
        conf.append(c)
    label, groups = pieces(obj)
    if radius > 0 and np is not None:
        P = np.array([tuple(p) for p in pts], dtype=np.float32)
        D = np.array([tuple(d) for d in delta], dtype=np.float32)
        C = np.array(conf, dtype=np.float32)
        out = np.zeros_like(D)
        step = 1024
        for a in range(0, n, step):
            d2 = ((P[a:a + step, None, :] - P[None, :, :]) ** 2).sum(-1)
            k = np.exp(-d2 / (radius * radius)) * C[None, :]
            s = k.sum(1)
            out[a:a + step] = (k @ D) / np.maximum(s, 1e-9)[:, None]
            # a point no contact reaches keeps the nearest contact's move
            lone = s < 1e-6
            if lone.any() and C.max() > 0:
                idx = np.where(C > 0)[0]
                for r in np.where(lone)[0]:
                    j = idx[np.argmin(((P[idx] - P[a + r]) ** 2).sum(-1))]
                    out[a + r] = D[j]
        moved = [Vector(tuple(map(float, row))) for row in out]
    else:
        moved = list(delta)
    for vs in groups: # loose small pieces (a stud, a pod, a link) whole: their contact points' mean move
        span = max((pts[vs[0]] - pts[b]).length for b in vs)
        if radius <= 0 or span < 0.03:
            wsum = sum(conf[i] for i in vs)
            if wsum > 0:
                m = sum((delta[i] * conf[i] for i in vs), Vector()) / wsum
            else:
                m = sum((moved[i] for i in vs), Vector()) / len(vs)
            for i in vs:
                moved[i] = m
    biggest = 0.0
    inv = obj.matrix_world.inverted()
    for i, v in enumerate(me.vertices):
        p = pts[i] + moved[i]
        ds, _ = src.signed(pts[i])
        dd, nd = dst.signed(p)
        if ds >= 0 and dd < 0.0005 and abs(ds) < 0.03 and label is not None:
            p = p + nd * (0.0005 - dd)
        biggest = max(biggest, (p - pts[i]).length)
        v.co = inv @ p
    me.update()
    return biggest


# ------------------------------------------------------------------ images
def flat_png(path, rgb, alpha=1.0, size=8):
    cg.save_png(path, size, size, lambda u, v: (rgb[0], rgb[1], rgb[2], alpha))


def surface_of(obj_names, spec_surface):
    """The style's colour, roughness and metallic: the spec's, else its objects' first material's (Principled BSDF), else white."""
    out = {"colour": None, "roughness": None, "metallic": None, "image": None, "alpha_image": None}
    for n in obj_names:
        o = bpy.data.objects.get(n)
        if o is None or o.type not in ("MESH", "CURVE"):
            continue
        for slot in o.material_slots:
            m = slot.material
            if not m or not m.node_tree:
                continue
            bsdf = next((x for x in m.node_tree.nodes if x.type == "BSDF_PRINCIPLED"), None)
            tex = next((x for x in m.node_tree.nodes if x.type == "TEX_IMAGE" and x.image), None)
            if bsdf is not None and out["colour"] is None:
                out["colour"] = list(bsdf.inputs["Base Color"].default_value)[:3]
                out["roughness"] = bsdf.inputs["Roughness"].default_value
                out["metallic"] = bsdf.inputs["Metallic"].default_value
            if tex is not None and out["image"] is None and out["alpha_image"] is None:
                # the image as the colour (linked to Base Color), or only as the cut-out (its alpha linked to Alpha: the user's chain
                # link, a black ring whose colour is the material's silver)
                to = {(l.from_socket.name, l.to_socket.name) for l in m.node_tree.links if l.from_node == tex}
                if ("Color", "Base Color") in to:
                    out["image"] = bpy.path.abspath(tex.image.filepath)
                elif ("Alpha", "Alpha") in to:
                    out["alpha_image"] = bpy.path.abspath(tex.image.filepath)
    for k, v in (spec_surface or {}).items():
        out[k] = v
    if out["colour"] is None:
        out["colour"] = [0.9, 0.9, 0.9]
    if out["roughness"] is None:
        out["roughness"] = 0.5
    if out["metallic"] is None:
        out["metallic"] = 0.0
    return out


def write_surface(out_dir, base, surf):
    """mod/<base>.png (the colour: a flat swatch, or the texture), <base>_roughness.png, <base>_metallic.png (found by name)."""
    mod = os.path.join(out_dir, "mod")
    image = base + ".png"
    if surf.get("image"):
        src = surf["image"]
        if not os.path.isabs(src):
            src = os.path.join(SPEC_DIR, src)
        shutil.copyfile(src, os.path.join(mod, image))
    elif surf.get("alpha_image") and np is not None: # the material's colour, the image's alpha
        src = bpy.data.images.load(surf["alpha_image"], check_existing=False)
        w, h = src.size
        px = np.array(src.pixels[:], dtype=np.float32).reshape(h * w, 4)
        c = [max(0.0, min(1.0, x)) ** (1 / 2.2) for x in surf["colour"]]
        px[:, 0], px[:, 1], px[:, 2] = c[0], c[1], c[2]
        dst = bpy.data.images.new(base, w, h, alpha=True)
        dst.pixels[:] = px.ravel()
        dst.filepath_raw = os.path.join(mod, image)
        dst.file_format = "PNG"
        dst.save()
        bpy.data.images.remove(dst)
        bpy.data.images.remove(src)
    else:
        c = surf["colour"]
        flat_png(os.path.join(mod, image), [max(0.0, min(1.0, x)) ** (1 / 2.2) for x in c]) # (linear in Blender, sRGB in the image)
    r, m = surf["roughness"], surf["metallic"]
    flat_png(os.path.join(mod, base + "_roughness.png"), (r, r, r))
    flat_png(os.path.join(mod, base + "_metallic.png"), (m, m, m))
    return image


SPEC_DIR = ""


# ------------------------------------------------------------------ the pack
def run(spec_path, female_rig, male_rig, out_dir):
    global SPEC_DIR
    SPEC_DIR = os.path.dirname(os.path.abspath(spec_path))
    spec = json.load(open(spec_path, encoding="utf-8"))
    show_everything()
    arm_f, body_f = load_body(female_rig, "F_")
    arm_m, body_m = load_body(male_rig, "M_")
    bodies = {"female": body_f, "male": body_m}
    arm = arm_f
    first = spec.get("modelled_on", "female")
    other = "male" if first == "female" else "female"
    os.makedirs(os.path.join(out_dir, "mod"), exist_ok=True)
    entries = []
    report = []
    cache = {}
    def body_of(gender, parts):
        key = gender + "|" + "+".join(parts)
        if key not in cache:
            b = joined([bodies[gender][p] for p in parts], "body_" + key)
            cache[key] = (b, Surface(b))
        return cache[key]
    for item in spec["items"]:
        surf_base = None
        for s_index, style in enumerate(item["styles"]):
            objects = style["objects"]
            surf = surface_of(objects, item.get("surface"))
            if surf_base is None or style.get("surface"):
                base = item["id"] + ("" if s_index == 0 or not style.get("surface") else "_" + style["id"])
                if style.get("surface"):
                    surf = dict(surf, **style["surface"])
                image = write_surface(out_dir, base, surf)
                surf_base = image
            for gender in (first, other):
                obj = realize(objects, "%s_%s_%s" % (item["id"], style["id"], gender))
                if style.get("side"):
                    keep_side(obj, style["side"])
                if style.get("mirror"):
                    mirror_x(obj)
                if style.get("links", item.get("links")):
                    links_from_cards(obj)
                if style.get("double_sided", item.get("double_sided")):
                    double_sided(obj)
                parts = style.get("body", ["Rostral"])
                src_body, src_surface = body_of(first, parts)
                moved = 0.0
                if gender != first:
                    dst_body, dst_surface = body_of(gender, parts)
                    moved = fit(obj, src_surface, dst_surface, float(style.get("fit", 0.0)))
                body, surface = body_of(gender, parts)
                weigh(obj, body, surface, style.get("weights", "rigid"))
                bpy.context.view_layer.objects.active = obj
                bpy.ops.object.select_all(action="DESELECT")
                obj.select_set(True)
                bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
                bpy.ops.object.vertex_group_normalize_all(lock_active=False)
                cg.skin_to(obj, arm)
                mesh_name = "%s_%s_%s.glb" % (item["id"], style["id"], gender)
                cg.export_glb(obj, arm, os.path.join(out_dir, "mod", mesh_name))
                g = gender[0]
                entry = {"id": "%s_%s_%s" % (item["id"], style["id"], g), "name": style.get("name", item["name"]),
                         "model": item["model"][gender] if isinstance(item["model"], dict) else item["model"],
                         "image_file": surf_base, "mesh_file": mesh_name}
                for k in ("slot", "location", "cosmetic_category"):
                    if item.get(k) or style.get(k):
                        entry[k] = style.get(k, item.get(k))
                if item.get("rope") or style.get("rope"):
                    entry["rope"] = True
                if style.get("over_clothes", item.get("over_clothes")):
                    entry["over_clothes"] = True
                if item.get("cloth") or style.get("cloth"):
                    entry["cloth"] = style.get("cloth", item.get("cloth"))
                if s_index > 0:
                    entry["style_of"] = "%s_%s_%s" % (item["id"], item["styles"][0]["id"], g)
                if style.get("thumbnail") or item.get("thumbnail"):
                    entry["thumbnail"] = style.get("thumbnail", item.get("thumbnail"))
                elif os.path.exists(os.path.join(out_dir, "mod", entry["id"] + "_thumb.png")): # a picture made earlier (the game's
                    entry["thumbnail"] = entry["id"] + "_thumb.png"                          # --cosmetic-thumbnail) is kept
                entries.append(entry)
                report.append("%-34s %-6s %5d verts, %s weights on %s%s" % (mesh_name, gender, len(obj.data.vertices), style.get("weights", "rigid"),
                              "+".join(parts), "" if gender == first else ", fitted (moved up to %.1f mm)" % (moved * 1000)))
                bpy.data.objects.remove(obj)
    pack = dict(spec["pack"])
    pack["type"] = "cosmetics_texture"
    pack["cosmetic_data"] = entries
    with open(os.path.join(out_dir, "info.json"), "w", encoding="utf-8") as f:
        json.dump(pack, f, indent=2)
    for line in report:
        print("PROPS", line)
    print("PROPS %d entries -> %s" % (len(entries), out_dir))


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if len(argv) < 4:
        raise SystemExit("blender -b ITEMS.blend --python cosmetic_props.py -- SPEC.json FEMALE_RIG.json MALE_RIG.json OUT_PACK_DIR")
    run(*argv[:4])
