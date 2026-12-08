# SPDX-License-Identifier: GPL-3.0-only
"""The geometry behind the cosmetic kit: the skaters' import (packaging), an item made into the game's mesh (weights on the game's
skeleton, the other gender's fit, the glTF binary) and its pictures. Taken from tools/blender/cosmetic_garments.py and cosmetic_props.py,
so the add-on needs nothing outside its own folder.

Space: the game's skaters stand on the origin facing -Y (Blender's front view), metres, Z up in Blender; the glTF export turns that into
the game's Y up. Male and female skaters share the skeleton (every joint's bind is the same); only their surfaces differ.
"""
import json
import os

import bmesh
import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

try:
    import numpy as np
except ImportError:  # (Blender ships numpy)
    np = None


def game_to_blender(v):
    return Vector((v[0], -v[2], v[1]))


def smoothstep(e0, e1, x):
    t = max(0.0, min(1.0, (x - e0) / (e1 - e0)))
    return t * t * (3 - 2 * t)


# ------------------------------------------------------------------ a skater from the game (packaging: build_skaters.py)
def joint_world(inverse_bind):
    f = inverse_bind  # the column-vector matrix in column order (the game's Mat4)
    m = Matrix(((f[0], f[4], f[8], f[12]), (f[1], f[5], f[9], f[13]), (f[2], f[6], f[10], f[14]), (f[3], f[7], f[11], f[15])))
    return m.inverted()


def make_mesh(name, positions, indices, uvs=None, normals=None, coll=None):
    me = bpy.data.meshes.new(name)
    verts = [game_to_blender(positions[3 * i:3 * i + 3]) for i in range(len(positions) // 3)]
    faces = [tuple(indices[t:t + 3]) for t in range(0, len(indices), 3)]
    me.from_pydata(verts, [], faces)
    if uvs:
        layer = me.uv_layers.new(name="UVMap")
        for loop in me.loops:
            u, v = uvs[2 * loop.vertex_index], uvs[2 * loop.vertex_index + 1]
            layer.data[loop.index].uv = (u, 1.0 - v)
    me.update()
    if normals:
        me.normals_split_custom_set_from_vertices([game_to_blender(normals[3 * i:3 * i + 3]).normalized() for i in range(len(verts))])
    obj = bpy.data.objects.new(name, me)
    (coll or bpy.context.scene.collection).objects.link(obj)
    return obj


def skin_to(obj, arm):
    obj.parent = arm
    for m in [m for m in obj.modifiers if m.type == "ARMATURE"]:
        obj.modifiers.remove(m)
    mod = obj.modifiers.new("Skeleton", "ARMATURE")
    mod.object = arm


def import_skater(rig_path, arm_name, coll):
    """The armature (the game's joints, named as the game names them) and one mesh per part (its slot), skinned and textured."""
    rig = json.load(open(rig_path))
    joints = rig["joints"]
    arm_data = bpy.data.armatures.new(arm_name)
    arm = bpy.data.objects.new(arm_name, arm_data)
    coll.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    heads = [game_to_blender(joint_world(j["inverse_bind"]).translation) for j in joints]
    children = {}
    for i, j in enumerate(joints):
        children.setdefault(j["parent"], []).append(i)
    bones = []
    for i, j in enumerate(joints):
        b = arm_data.edit_bones.new(j["name"])
        b.head = heads[i]
        kids = [heads[c] for c in children.get(i, []) if (heads[c] - heads[i]).length > 0.01]
        tail = sum(kids, Vector()) / len(kids) if kids else heads[i] + Vector((0, 0, 0.04))
        if (tail - heads[i]).length < 0.01:
            tail = heads[i] + Vector((0, 0, 0.04))
        b.tail = tail
        bones.append(b)
    for i, j in enumerate(joints):
        if j["parent"] >= 0:
            bones[i].parent = bones[j["parent"]]
    bpy.ops.object.mode_set(mode="OBJECT")
    names = [j["name"] for j in joints]
    arm["s3_game_bones"] = json.dumps(names)  # the game's own joints (an item may add bones of its own under them)
    base = os.path.dirname(os.path.abspath(rig_path))
    parts = {}
    for m in rig["meshes"]:
        obj = make_mesh(m["name"], m["positions"], m["indices"], m["uvs"], m["normals"], coll)
        for name in names:
            obj.vertex_groups.new(name=name)
        J, W = m["joints"], m["weights"]
        for v in range(len(m["positions"]) // 3):
            for k in range(4):
                w = W[4 * v + k]
                if w > 0:
                    obj.vertex_groups[J[4 * v + k]].add([v], w, "ADD")
        skin_to(obj, arm)
        if m.get("texture"):
            mat = bpy.data.materials.new(arm_name + " " + m["name"])
            if mat.node_tree is None:
                mat.use_nodes = True
            nodes, links = mat.node_tree.nodes, mat.node_tree.links
            tex = nodes.new("ShaderNodeTexImage")
            tex.location = (-500, 250)
            tex.image = bpy.data.images.load(os.path.join(base, m["texture"]), check_existing=False)
            tex.image.name = arm_name + " " + m["name"]
            bsdf = nodes["Principled BSDF"]
            links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
            bsdf.inputs["Roughness"].default_value = 0.8
            if "alpha_cutoff" in m:  # a cut-out part (hair): the game cuts below the cutoff
                cut = nodes.new("ShaderNodeMath")
                cut.operation = "GREATER_THAN"
                cut.inputs[1].default_value = m["alpha_cutoff"]
                cut.location = (-200, -100)
                links.new(tex.outputs["Alpha"], cut.inputs[0])
                links.new(cut.outputs["Value"], bsdf.inputs["Alpha"])
                if hasattr(mat, "surface_render_method"):
                    mat.surface_render_method = "DITHERED"
                else:
                    mat.blend_method = "CLIP"
            else:  # the game keeps gloss in the colour texture's alpha: not a cut-out
                tex.image.alpha_mode = "CHANNEL_PACKED"
            obj.data.materials.append(mat)
        obj["s3_part"] = m["name"]  # the game slot this part fills (Rostral, OuterTorso, Pants ...)
        parts[m["name"]] = obj
    return arm, parts


# ------------------------------------------------------------------ an item as one mesh
def realize(objects, out_name):
    """The objects as one mesh in world space: instances made real, curves made meshes, every modifier but the skeleton applied, the
    transforms applied. Its vertex groups are kept (the item's own weights)."""
    view = bpy.context.view_layer
    bpy.ops.object.select_all(action="DESELECT")
    dups = []
    for o in objects:
        d = o.copy()
        d.data = o.data.copy()
        for m in [m for m in d.modifiers if m.type == "ARMATURE"]:
            d.modifiers.remove(m)  # the rest pose is the shape (the skeleton is not posed while modelling)
        d.parent = None
        d.matrix_world = o.matrix_world
        bpy.context.scene.collection.objects.link(d)
        dups.append(d)
    for d in dups:
        d.hide_set(False)
        d.select_set(True)
    view.objects.active = dups[0]
    bpy.ops.object.convert(target="MESH")
    if len(dups) > 1:
        bpy.ops.object.join()
    obj = view.objects.active
    obj.name = out_name
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    me = obj.data
    if not me.uv_layers:
        me.uv_layers.new(name="UVMap")
    while len(me.uv_layers) > 1:  # the game reads the first UV map
        me.uv_layers.remove(me.uv_layers[-1])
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
        groups.setdefault(root(i), []).append(i)
    for k, vs in enumerate(groups.values()):
        for i in vs:
            label[i] = k
    return label, list(groups.values())


def joined(parts, name):
    """One temporary mesh of the given body parts (world space, their vertex groups kept) for weights and distances."""
    dups = []
    for o in parts:
        d = o.copy()
        d.data = o.data.copy()
        d.modifiers.clear()
        d.parent = None
        d.matrix_world = o.matrix_world
        bpy.context.scene.collection.objects.link(d)
        dups.append(d)
    bpy.ops.object.select_all(action="DESELECT")
    for d in dups:
        d.hide_set(False)
        d.hide_select = False
        d.select_set(True)
    bpy.context.view_layer.objects.active = dups[0]
    if len(dups) > 1:
        bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    obj.name = name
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
    """From the body under the item. rigid: the whole item one set (the joints of the body it touches, averaged over its points within
    2 cm of it); pieces: one set per loose piece; skin: per point, smoothed, the pieces under 3 cm whole."""
    near = nearest_weights(obj, body)
    pts = [obj.matrix_world @ v.co for v in obj.data.vertices]
    touching = [i for i, p in enumerate(pts) if abs(surface.signed(p)[0]) < 0.02] or list(range(len(pts)))
    if mode == "RIGID":
        set_weights(obj, [average(near, touching)] * len(pts))
        return
    label, groups = pieces(obj)
    out = list(near)
    if mode == "SKIN":
        set_weights(obj, near)
        bpy.ops.object.mode_set(mode="WEIGHT_PAINT")
        bpy.ops.object.vertex_group_smooth(group_select_mode="ALL", factor=0.5, repeat=3)
        bpy.ops.object.mode_set(mode="OBJECT")
        names = {g.index: g.name for g in obj.vertex_groups}
        out = [{names[g.group]: g.weight for g in v.groups if g.weight > 1e-4} for v in obj.data.vertices]
    touch = set(touching)
    for vs in groups:
        span = max((pts[vs[0]] - pts[b]).length for b in vs) if vs else 0
        if mode == "PIECES" or span < 0.03:
            close = [i for i in vs if i in touch] or vs
            w = average(near, close)
            for i in vs:
                out[i] = w
    set_weights(obj, out)


def own_weights(obj, arm):
    """The item's own weights (painted to the skater's skeleton): a bone the item added (not one of the game's) passes its weight to
    the nearest of the game's bones above it, so it moves with that bone in the game. Raises ValueError naming a group that is no bone
    of the skeleton, or a bone with none of the game's above it."""
    game = set(json.loads(arm.get("s3_game_bones", "[]")))
    bones = arm.data.bones
    target = {}
    for g in obj.vertex_groups:
        if g.name in game:
            target[g.index] = g.name
            continue
        b = bones.get(g.name)
        if b is None:
            raise ValueError("the weight group \"%s\" is no bone of %s" % (g.name, arm.name))
        up = b.parent
        while up is not None and up.name not in game:
            up = up.parent
        if up is None:
            raise ValueError("the bone \"%s\" is not linked to the skater's skeleton (parent it to one of the game's bones)" % g.name)
        target[g.index] = up.name
    per = []
    for v in obj.data.vertices:
        acc = {}
        for g in v.groups:
            if g.weight > 1e-4 and g.group in target:
                acc[target[g.group]] = acc.get(target[g.group], 0.0) + g.weight
        per.append(acc)
    if not any(per):
        raise ValueError("it has no weights: paint it to the skater's bones, or pick automatic weights")
    set_weights(obj, per)


# ------------------------------------------------------------------ the other gender's fit
def fit(obj, src, dst, radius):
    """Each point kept as far off `dst` as it was off `src` (signed: inside stays inside), the change spread over the item: points
    within 3 cm of the body say how far the surface moved under them (along dst's normal), every point takes the nearby ones' (gaussian,
    `radius`), loose pieces under 3 cm move whole; then a point that was outside `src` and ended inside `dst` is pushed out to 0.5 mm.
    Returns the largest move (metres)."""
    me = obj.data
    pts = [obj.matrix_world @ v.co for v in me.vertices]
    n = len(pts)
    delta, conf = [], []
    for p in pts:
        ds, _ = src.signed(p)
        dd, nd = dst.signed(p)
        c = 1.0 - smoothstep(0.01, 0.03, abs(ds))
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
            lone = s < 1e-6  # a point no contact reaches keeps the nearest contact's move
            if lone.any() and C.max() > 0:
                idx = np.where(C > 0)[0]
                for r in np.where(lone)[0]:
                    j = idx[np.argmin(((P[idx] - P[a + r]) ** 2).sum(-1))]
                    out[a + r] = D[j]
        moved = [Vector(tuple(map(float, row))) for row in out]
    else:
        moved = list(delta)
    for vs in groups:  # loose small pieces (a stud, a pod, a link) whole: their contact points' mean move
        span = max((pts[vs[0]] - pts[b]).length for b in vs)
        if radius <= 0 or span < 0.03:
            wsum = sum(conf[i] for i in vs)
            m = sum((delta[i] * conf[i] for i in vs), Vector()) / wsum if wsum > 0 else sum((moved[i] for i in vs), Vector()) / len(vs)
            for i in vs:
                moved[i] = m
    biggest = 0.0
    inv = obj.matrix_world.inverted()
    for i, v in enumerate(me.vertices):
        p = pts[i] + moved[i]
        ds, _ = src.signed(pts[i])
        dd, nd = dst.signed(p)
        if ds >= 0 and dd < 0.0005 and abs(ds) < 0.03:
            p = p + nd * (0.0005 - dd)
        biggest = max(biggest, (p - pts[i]).length)
        v.co = inv @ p
    me.update()
    return biggest


# ------------------------------------------------------------------ files
def export_glb(obj, arm, path):
    """The item skinned to the skater's skeleton as the game reads a pack mesh (joints by name, metres, Y up)."""
    for o in bpy.context.view_layer.objects:
        o.select_set(False)
    arm.hide_set(False)
    obj.select_set(True)
    arm.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_skins=True, export_animations=False,
                              export_yup=True, export_materials="NONE", export_morph=False, export_apply=False)


def save_png(path, w, h, rgba):
    img = bpy.data.images.new(os.path.basename(path), w, h, alpha=True)
    img.pixels[:] = rgba
    img.filepath_raw = path
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)


def flat_png(path, rgb, alpha=1.0, size=8):
    save_png(path, size, size, [rgb[0], rgb[1], rgb[2], alpha] * (size * size))


def copy_image(image, path):
    """A Blender image (packed, generated or on disk) as a PNG file."""
    if image.size[0] == 0 or image.size[1] == 0:
        raise ValueError("the image \"%s\" has no pixels (is its file missing?)" % image.name)
    out = image.copy()
    out.filepath_raw = path
    out.file_format = "PNG"
    out.save()
    bpy.data.images.remove(out)


def material_surface(obj):
    """The item's look from its first material's Principled BSDF: the base colour (an image linked to it, else the colour), its
    alpha, the normal map's image (through a Normal Map node), roughness and metallic (an image or the value)."""
    out = {"colour": [0.8, 0.8, 0.8], "image": None, "alpha": 1.0, "normal": None, "normal_opengl": True,
           "roughness": 0.5, "roughness_image": None, "metallic": 0.0, "metallic_image": None}
    mat = next((s.material for s in obj.material_slots if s.material and s.material.node_tree), None)
    if mat is None:
        return out
    nodes = mat.node_tree.nodes
    bsdf = next((x for x in nodes if x.type == "BSDF_PRINCIPLED"), None)
    if bsdf is None:
        return out

    def linked_image(socket, through=None):
        for link in socket.links:
            node = link.from_node
            if through and node.type == through:  # a Normal Map node between
                return linked_image(node.inputs["Color"])
            if node.type == "TEX_IMAGE" and node.image:
                return node.image
            if node.type in ("SEPARATE_COLOR", "SEPRGB"):  # one channel of an image (a packed roughness / metallic)
                return linked_image(node.inputs[0])
        return None
    out["colour"] = list(bsdf.inputs["Base Color"].default_value)[:3]
    out["image"] = linked_image(bsdf.inputs["Base Color"])
    out["alpha"] = bsdf.inputs["Alpha"].default_value
    out["normal"] = linked_image(bsdf.inputs["Normal"], through="NORMAL_MAP")  # Blender's normal maps are OpenGL style (green up)
    out["roughness"] = bsdf.inputs["Roughness"].default_value
    out["roughness_image"] = linked_image(bsdf.inputs["Roughness"])
    out["metallic"] = bsdf.inputs["Metallic"].default_value
    out["metallic_image"] = linked_image(bsdf.inputs["Metallic"])
    return out


def write_surface(mod_dir, base, surf):
    """mod/<base>.png (the colour: the texture, or a flat swatch of the colour) and its maps beside it: <base>_normal.png,
    <base>_roughness.png, <base>_metallic.png. Returns the entry's fields."""
    fields = {"image_file": base + ".png"}
    if surf["image"] is not None:
        copy_image(surf["image"], os.path.join(mod_dir, base + ".png"))
    else:
        c = [max(0.0, min(1.0, x)) ** (1 / 2.2) for x in surf["colour"]]  # (linear in Blender, sRGB in the image)
        flat_png(os.path.join(mod_dir, base + ".png"), c, surf["alpha"])
    if surf["normal"] is not None:
        copy_image(surf["normal"], os.path.join(mod_dir, base + "_normal.png"))
        fields["normal_file"] = base + "_normal.png"
        fields["normal_format"] = "opengl" if surf["normal_opengl"] else "directx"
    for key in ("roughness", "metallic"):
        name = "%s_%s.png" % (base, key)
        if surf[key + "_image"] is not None:
            copy_image(surf[key + "_image"], os.path.join(mod_dir, name))
        else:
            v = surf[key]
            flat_png(os.path.join(mod_dir, name), (v, v, v))
        fields[key + "_file"] = name
    return fields
