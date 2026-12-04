# SPDX-License-Identifier: GPL-3.0-only
"""New garments for Custom Cosmetics, modelled in Blender against the game's own body (HOST).

User, 2026-11-29: "were gonna add new clothing today like skirts and a different style of shirt at least" ... "are you able to
make them? like model em too" ... "ye start with that also want a off shoulder thing".

The body comes from your game: `skate3_cosmetics_tool rig RIG.json MODEL...` writes the named Create-A-Skater models composed on
one skeleton (bones with their bind matrices, skin weights, UVs). Nothing of the game goes into a pack: the garments are new
meshes built here around the body, weighted by copying the nearest body weights, and exported as glTF binaries a pack's item names
as its "mesh_file" (research/modding/CUSTOM_COSMETICS.md "Meshes").

    blender -b --factory-startup --python tools/blender/cosmetic_garments.py -- import RIG.json OUT.blend
    blender -b --factory-startup --python tools/blender/cosmetic_garments.py -- make RIG.json OUT_DIR [NAME...]

`make` builds each garment (all of them, or the NAMEs), writes OUT_DIR/<name>.glb and <name>.png (its texture), a preview render
OUT_DIR/<name>_preview.png on the body, and OUT_DIR/garments.blend with everything for hand edits (export again with
`export BLEND OBJECT OUT.glb`).

    blender -b --python tools/blender/cosmetic_garments.py -- setup RIG.json OUT_DIR [NAME...]
    blender -b --python tools/blender/cosmetic_garments.py -- finish YOUR.blend OUT_DIR [--style-of MODEL]

    skate3_cosmetics_tool skater gamedata/cache/files/private/cas/custom.s3skater SKATER_DIR
    blender -b --python tools/blender/cosmetic_garments.py -- workspace SKATER_DIR/skater.json OUT.blend

`workspace`: your own skater as the game built it (its parts on its body shape, textured, skinned to Skate3Rig) in "Skater" and an
empty "items" collection, the active one, for new things to be added around it (user, 2026-11-29: "make a blender file that has my
current skater ... with a collection called items im gonna add a bunch of stuff to this"). The textures stay beside the JSON and the
.blend names them relative to itself: keep the .blend in the same folder as the textures.

`setup` writes one .blend per garment for modelling by hand (user: "set me up with a blender file for each ill make em and then you
reweight and make em work in the game"); `finish` weights and exports what was made there. --style-of MODEL: the garment is a wear
style of that game item, modelled from it with its UVs kept (a crop of the female tee: "have it has a option on the normal shirt
as, it uses the same uv as"); it is exported unweighted and the game gives each vertex the item's own weights. Runs in Blender 4.2
and 5.2 (a .blend saved by 5.x opens only in 5.x).

Axes: the game is y up; Blender z up. A game point (x, y, z) is Blender (x, -z, y); glTF (written y up) is the game's space again.
Texture coordinates: the game's v runs down the image (as glTF's); Blender's runs up.
"""
import json
import math
import os
import sys

import bpy
import bmesh
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree


def game_to_blender(v):
    return Vector((v[0], -v[2], v[1]))


def blender_to_game(v):
    return (v[0], v[2], -v[1])


# ------------------------------------------------------------------ the rig
def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def joint_world(inverse_bind):
    f = inverse_bind  # the column-vector matrix in column order (the game's Mat4)
    m = Matrix(((f[0], f[4], f[8], f[12]), (f[1], f[5], f[9], f[13]), (f[2], f[6], f[10], f[14]), (f[3], f[7], f[11], f[15])))
    return m.inverted()


def import_rig(rig_path):
    """The armature "Skate3Rig" and one mesh per model (named slot/model), skinned to it."""
    rig = json.load(open(rig_path))
    joints = rig["joints"]
    arm_data = bpy.data.armatures.new("Skate3Rig")
    arm = bpy.data.objects.new("Skate3Rig", arm_data)
    bpy.context.scene.collection.objects.link(arm)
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
    meshes = {}
    for m in rig["meshes"]:
        obj = make_mesh(m["name"], m["positions"], m["indices"], m["uvs"], m["normals"])
        for name in names:
            obj.vertex_groups.new(name=name)
        J, W = m["joints"], m["weights"]
        for v in range(len(m["positions"]) // 3):
            for k in range(4):
                w = W[4 * v + k]
                if w > 0:
                    obj.vertex_groups[J[4 * v + k]].add([v], w, "ADD")
        skin_to(obj, arm)
        meshes[m["name"]] = obj
    return arm, meshes


def make_mesh(name, positions, indices, uvs=None, normals=None):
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
    bpy.context.scene.collection.objects.link(obj)
    return obj


def skin_to(obj, arm):
    obj.parent = arm
    mod = obj.modifiers.new("Skate3Rig", "ARMATURE")
    mod.object = arm


def bvh_of(objs):
    """One BVH over the given meshes (world space)."""
    verts, polys = [], []
    for o in objs:
        base = len(verts)
        verts += [o.matrix_world @ v.co for v in o.data.vertices]
        polys += [[base + i for i in p.vertices] for p in o.data.polygons]
    return BVHTree.FromPolygons(verts, polys)


def find(meshes, part):
    for name, obj in meshes.items():
        if name.endswith("/" + part):
            return obj
    raise SystemExit("the rig has no model " + part + " (export it with skate3_cosmetics_tool rig)")


def smoothstep(e0, e1, x):
    t = max(0.0, min(1.0, (x - e0) / (e1 - e0))) if e1 != e0 else float(x >= e1)
    return t * t * (3 - 2 * t)


def world_verts(obj):
    return [obj.matrix_world @ v.co for v in obj.data.vertices]


def bone_head(arm, name):
    return arm.matrix_world @ arm.data.bones[name].head_local


# ------------------------------------------------------------------ skirts (rings around the hips, flared, pleated or plain)
def make_skirt(name, arm, meshes, top, hem, flare_deg, pleats=0, pleat_amp=0.0, band=0.035, rings=16, segments=120):
    """A skirt as rings from the waist (game height `top`) to the hem: each ring the hips' outline at that height (the
    base shorts, the thighs, the torso's bottom: their support in each direction from the body's axis) plus some ease, never
    narrower than the ring above, flared below the band; knife pleats as a saw in the radius. An inner shell (the lining) joins
    the outer at the waist and the hem. UVs: u around (the seam at the back), v down; the band takes the image's top tenth."""
    samples = []
    for part in ("retro_shorts_female", "female_leg_thighdown", "arms_female_wholetorso_female"):
        samples += [v for v in world_verts(find(meshes, part)) if abs(v.x) < 0.24 and v.z > hem - 0.05]
    per = 6 if pleats else 1
    if pleats:
        segments = pleats * per
    angles = []
    for s in range(segments + 1): # the seam column twice (u 0 and 1)
        angles.append(math.pi + 2 * math.pi * s / segments) # from the back, round by the left side (+x), front at pi
    def support(z, theta, window=0.025):
        d = Vector((math.sin(theta), -math.cos(theta), 0))
        best = None
        for v in samples:
            if abs(v.z - z) < window:
                h = v.x * d.x + v.y * d.y
                best = h if best is None or h > best else best
        return best
    band_bottom = top - band
    heights = [top, top - band * 0.5, band_bottom] + [band_bottom - (band_bottom - hem) * (k + 1) / rings for k in range(rings)]
    radii, prev = [], None
    for z in heights:
        row = []
        for i, th in enumerate(angles):
            h = support(z, th)
            if h is None:
                h = prev[i] if prev else 0.12
            ease = 0.009 + 0.006 * smoothstep(top, hem, z)
            r = h + ease
            if prev is not None and z < band_bottom - 1e-6:
                r = max(r, prev[i]) # never tucks in under the hips
            row.append(r)
        prev = row
        radii.append(row)
    widest = max(range(len(heights)), key=lambda k: sum(radii[k]))
    verts, uvs, weights = [], [], []
    def ring_vertices(k, inset):
        z = heights[k]
        flare = max(0.0, (heights[widest] - z)) * math.tan(math.radians(flare_deg)) if k > widest else 0.0
        amp = pleat_amp * smoothstep(band_bottom, band_bottom - 0.09, z)
        out = []
        for i, th in enumerate(angles):
            f = (i % per) / (per - 1) if per > 1 else 0.0
            if per > 1 and i == len(angles) - 1:
                f = 1.0
            r = radii[k][i] + flare + amp * (f - 0.5) - inset
            out.append(Vector((math.sin(th) * r, -math.cos(th) * r, z)))
        return out
    def v_of(z):
        if z >= band_bottom:
            return 0.1 * (top - z) / band
        return 0.1 + 0.9 * (band_bottom - z) / (band_bottom - hem)
    def weight(z, th):
        t = max(0.0, min(1.0, (band_bottom - z) / (band_bottom - hem)))
        leg = 0.72 * t ** 1.3
        side = math.sin(th)
        left = leg * max(0.0, min(1.0, 0.5 + 0.7 * side))
        right = leg * max(0.0, min(1.0, 0.5 - 0.7 * side))
        return {"Hips": 1.0 - left - right, "LeftUpLeg": left, "RightUpLeg": right}
    layers = []
    for inset in (0.0, 0.0035): # the outer shell, then the lining
        grid = []
        for k in range(len(heights)):
            row = []
            for i, p in enumerate(ring_vertices(k, inset)):
                row.append(len(verts))
                verts.append(p)
                uvs.append((i / (len(angles) - 1), v_of(heights[k])))
                weights.append(weight(heights[k], angles[i]))
            grid.append(row)
        layers.append(grid)
    faces = []
    outer, inner = layers
    cols = len(angles)
    for k in range(len(heights) - 1):
        for i in range(cols - 1):
            # pleats: a fold where the saw drops (two columns at one angle) is still a face; the outer faces out, the lining in
            faces.append((outer[k][i], outer[k + 1][i], outer[k + 1][i + 1], outer[k][i + 1]))
            faces.append((inner[k][i], inner[k][i + 1], inner[k + 1][i + 1], inner[k + 1][i]))
    last = len(heights) - 1
    for i in range(cols - 1): # the hem and the waist edge join the two shells
        faces.append((outer[last][i], inner[last][i], inner[last][i + 1], outer[last][i + 1]))
        faces.append((outer[0][i], outer[0][i + 1], inner[0][i + 1], inner[0][i]))
    if pleats: # the knife pleats' folds: the step between a pleat's last column and the next one's first
        for k in range(len(heights) - 1):
            for i in range(per - 1, cols - 1, per):
                pass # the columns at a fold share their angle: the quad between them is the fold face (already in the strips)
    return build_garment(name, arm, verts, faces, uvs, weights)


def build_garment(name, arm, verts, faces, uvs, weights):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.update()
    layer = me.uv_layers.new(name="UVMap")
    for loop in me.loops:
        u, v = uvs[loop.vertex_index]
        layer.data[loop.index].uv = (u, 1.0 - v) # the game's v runs down the image
    obj = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(obj)
    for v, w in enumerate(weights):
        for bone, value in w.items():
            if value > 1e-4:
                group = obj.vertex_groups.get(bone) or obj.vertex_groups.new(name=bone)
                group.add([v], value, "REPLACE")
    for p in me.polygons:
        p.use_smooth = True
    skin_to(obj, arm)
    return obj


# ------------------------------------------------------------------ tops (the body's own surface, thickened, remeshed, trimmed)
def make_top(name, arm, meshes, keep, cuts=(), offset=0.006, voxel=0.0045, faces=6000, smooth=6, extra=None):
    """A fitted top: the body (the bare torso, arms included) where `keep(point, bone)` says the garment is, thickened and
    pushed out by `offset` (extra(point) adds more somewhere: a band, loose sleeves), voxel remeshed into a closed shell of new
    topology (the cut edges become rolled hems), smoothed of the body's detail, decimated to about `faces` and weighted by
    copying the body's nearest weights. UVs: u round the body (the seam at the back), v down from the neck."""
    body = find(meshes, "arms_female_wholetorso_female")
    src = body.copy()
    src.data = body.data.copy()
    src.name = name + "_src"
    bpy.context.scene.collection.objects.link(src)
    src.modifiers.clear()
    src.parent = None
    groups = {g.index: g.name for g in src.vertex_groups}
    bm = bmesh.new()
    bm.from_mesh(src.data)
    deform = bm.verts.layers.deform.active
    for co, no in cuts: # the body cut exactly along the hems / neckline / cuffs first, so the trimmed edges are clean lines
        bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=co, plane_no=no)
    gone = []
    for v in bm.verts:
        bone = max(v[deform].items(), key=lambda kv: kv[1])[0] if deform and v[deform] else None
        if not keep(v.co, groups.get(bone, "")):
            gone.append(v)
    bmesh.ops.delete(bm, geom=gone, context="VERTS")
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0008) # the body's UV seams split its surface: one surface again
    bm.normal_update()
    for v in bm.verts: # out along the normal (and more where `extra` asks)
        v.co += v.normal * (offset + (extra(v.co) if extra else 0.0))
    bm.to_mesh(src.data)
    bm.free()
    src.vertex_groups.clear()
    bpy.context.view_layer.objects.active = src
    solid = src.modifiers.new("solid", "SOLIDIFY")
    solid.thickness = 0.02 # inward, into the body: the remesh needs a volume, and the hems end on the skin (no gap to see through)
    solid.offset = -1
    rem = src.modifiers.new("remesh", "REMESH")
    rem.mode = "VOXEL"
    rem.voxel_size = voxel
    sm = src.modifiers.new("smooth", "CORRECTIVE_SMOOTH")
    sm.iterations = smooth * 4
    sm.smooth_type = "SIMPLE"
    sm.use_only_smooth = True
    dec = src.modifiers.new("decimate", "DECIMATE")
    depsgraph = bpy.context.evaluated_depsgraph_get()
    count = len(src.evaluated_get(depsgraph).data.polygons)
    dec.ratio = min(1.0, faces / max(1, count))
    depsgraph = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(src.evaluated_get(depsgraph))
    bpy.data.objects.remove(src)
    obj = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(obj)
    # UVs round the body: u the angle from the back (through the left side), v down from the top
    zs = [v.co.z for v in me.vertices]
    ztop, zbot = max(zs), min(zs)
    layer = me.uv_layers.new(name="UVMap")
    for poly in me.polygons:
        angs = []
        for li in poly.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            a = (math.atan2(co.x, co.y) + 2 * math.pi) % (2 * math.pi) / (2 * math.pi) # 0 at the back (+y), 0.25 left (+x)
            angs.append(a)
        if max(angs) - min(angs) > 0.5: # across the seam: keep the face on one side
            angs = [a + 1.0 if a < 0.5 else a for a in angs]
        for li, a in zip(poly.loop_indices, angs):
            co = me.vertices[me.loops[li].vertex_index].co
            layer.data[li].uv = (a, 1.0 - (ztop - co.z) / max(1e-6, ztop - zbot))
        poly.use_smooth = True
    # the body's weights, nearest surface point (Data Transfer), then normalised to four
    bodies = [body, find(meshes, "arms_female_shoulderdown_female")]
    for b in bodies[:1]:
        for g in b.vertex_groups:
            if g.name not in obj.vertex_groups:
                obj.vertex_groups.new(name=g.name)
        dt = obj.modifiers.new("weights", "DATA_TRANSFER")
        dt.object = b
        dt.use_vert_data = True
        dt.data_types_verts = {"VGROUP_WEIGHTS"}
        dt.vert_mapping = "POLYINTERP_NEAREST"
        dt.layers_vgroup_select_src = "ALL"
        dt.layers_vgroup_select_dst = "NAME"
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.datalayout_transfer(modifier=dt.name)
        bpy.ops.object.modifier_apply(modifier=dt.name)
    bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
    bpy.ops.object.vertex_group_normalize_all(lock_active=False)
    skin_to(obj, arm)
    return obj


def arm_axis(arm, side):
    a = bone_head(arm, side + "Arm")
    b = bone_head(arm, side + "ForeArm")
    h = bone_head(arm, side + "Hand")
    return a, (b - a).normalized(), (b - a).length + (h - b).length


def along_arm(arm, co):
    """For a point on an arm: how far along it from the shoulder joint (metres), else None (the torso)."""
    side = "Left" if co.x > 0 else "Right"
    a, d, length = arm_axis(arm, side)
    s = (co - a).dot(d)
    lateral = abs(co.x) - abs(a.x)
    return s if lateral > -0.01 else None


def game_z(co):
    return co.z


# ------------------------------------------------------------------ textures (white-based: the colour rows tint them)
def save_png(path, w, h, pixel):
    img = bpy.data.images.new(os.path.basename(path), w, h, alpha=True)
    px = [0.0] * (w * h * 4)
    for y in range(h):
        for x in range(w):
            r, g, b, a = pixel(x / w, y / h)
            i = ((h - 1 - y) * w + x) * 4 # Blender's rows run up; the image's v runs down
            px[i:i + 4] = (r, g, b, a)
    img.pixels = px
    img.filepath_raw = path
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)


def grain(u, v, scale=97.0):
    return (math.sin(u * scale * 6.1 + v * scale * 2.3) * math.sin(v * scale * 5.7 - u * 1.9) + 1) * 0.5


def plaid_texture(path, pleats):
    def px(u, v):
        if v < 0.1: # the band: plain with a stitch line
            c = 0.9 - (0.12 if abs(v - 0.085) < 0.004 or abs(v - 0.012) < 0.004 else 0.0)
            return (c, c, c, 1)
        uu, vv = (u * pleats) % 1.0, (v - 0.1) * 9.0
        c = 0.93
        for p, w, d in ((0.5, 0.18, 0.13), (0.0, 0.05, 0.22)): # broad and thin stripes, both ways
            if min(abs(uu - p), 1 - abs(uu - p)) < w / 2: c -= d
            if min(abs(vv % 1.0 - p), 1 - abs(vv % 1.0 - p)) < w / 2: c -= d
        c -= 0.12 * (1.0 - smoothstep(0.0, 0.18, uu)) # the pleat's fold in shadow
        c -= 0.03 * grain(u, v)
        if v > 0.985: c -= 0.1 # the hem
        c = max(0.0, c)
        return (c, c, c, 1)
    save_png(path, 512, 512, px)


def denim_texture(path):
    base = (0.27, 0.38, 0.58)
    thread = (0.86, 0.62, 0.32)
    def px(u, v):
        t = 0.82 + 0.18 * grain(u * 3.0 + v * 2.0, v * 3.0 - u, 140.0) # the twill
        fade = 1.0 + 0.08 * math.exp(-((u - 0.5) ** 2) / 0.01) * math.exp(-((v - 0.45) ** 2) / 0.06) # worn at the front
        c = [min(1.0, ch * t * fade) for ch in base]
        stitch = False
        if v < 0.1:
            stitch = abs(v - 0.012) < 0.003 or abs(v - 0.088) < 0.003
            if any(abs(u - p) < 0.008 for p in (0.08, 0.3, 0.7, 0.92)) and 0.01 < v < 0.09: # belt loops
                c = [ch * 0.8 for ch in c]
        if abs(v - 0.975) < 0.003 or abs(v - 0.96) < 0.003: stitch = True # the hem, twice
        if abs(u - 0.5) < 0.0025 and v > 0.1: stitch = True # the front seam
        if abs(u - 0.5 + 0.012) < 0.0025 and 0.1 < v < 0.45: stitch = True # the fly
        if 0.1 < v < 0.45 and abs(u - 0.488) < 0.012: c = [ch * 0.9 for ch in c] # the placket
        for cu in (0.12, 0.88): # back patch pockets
            if 0.14 < v < 0.45 and abs(u - cu) < 0.075:
                edge = abs(abs(u - cu) - 0.072) < 0.003 or abs(v - 0.14) < 0.003 or abs(v - 0.45) < 0.003
                if edge: stitch = True
        if abs(u - 0.25) < 0.0025 or abs(u - 0.75) < 0.0025: stitch = True # side seams
        if stitch: c = list(thread)
        if v < 0.1 and abs(u - 0.5) < 0.012 and abs(v - 0.05) < 0.02: c = [0.75, 0.72, 0.62] # the button
        return (c[0], c[1], c[2], 1)
    save_png(path, 512, 512, px)


def knit_texture(path, band_top=0.0, rib=False):
    def px(u, v):
        c = 0.95 - 0.04 * grain(u, v, 160.0)
        if rib:
            c -= 0.05 * (0.5 + 0.5 * math.sin(u * 2 * math.pi * 90))
        if band_top and v < band_top: # a gathered elastic band
            c -= 0.08 * (0.5 + 0.5 * math.sin(u * 2 * math.pi * 140))
        return (c, c, c, 1)
    save_png(path, 512, 512, px)


# ------------------------------------------------------------------ export, previews
def export_glb(obj, arm, path):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    arm.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_skins=True, export_animations=False,
                              export_yup=True, export_materials="NONE", export_morph=False, export_apply=False)


def preview(path, show, textured):
    """Front, side and back of the garment on the body, side by side (Workbench, the garment textured)."""
    sc = bpy.context.scene
    for o in bpy.data.objects:
        if o.type == "MESH":
            o.hide_render = o.name not in show
    sc.render.engine = "BLENDER_WORKBENCH"
    sc.display.shading.light = "STUDIO"
    sc.display.shading.color_type = "TEXTURE"
    sc.render.resolution_x, sc.render.resolution_y = 520, 760
    cam_data = bpy.data.cameras.get("preview") or bpy.data.cameras.new("preview")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 1.15
    cam = bpy.data.objects.get("preview") or bpy.data.objects.new("preview", cam_data)
    if cam.name not in sc.collection.objects:
        sc.collection.objects.link(cam)
    sc.camera = cam
    for o, image in textured:
        mat = bpy.data.materials.new(o.name + "_mat")
        if mat.node_tree is None: # (Blender 5 always has one; use_nodes goes in 6.0)
            mat.use_nodes = True
        tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(image, check_existing=True)
        mat.node_tree.links.new(tex.outputs["Color"], mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"])
        o.data.materials.clear()
        o.data.materials.append(mat)
    for o in bpy.data.objects:
        if o.type == "MESH" and o.name in show and not o.data.materials:
            mat = bpy.data.materials.get("skin") or bpy.data.materials.new("skin")
            mat.diffuse_color = (0.85, 0.66, 0.55, 1)
            o.data.materials.append(mat)
    sc.display.shading.color_type = "TEXTURE"
    shots = []
    for view, loc, rot in (("front", (0, -4, 1.05), (math.radians(90), 0, 0)), ("side", (4, 0, 1.05), (math.radians(90), 0, math.radians(90))),
                           ("back", (0, 4, 1.05), (math.radians(90), 0, math.radians(180)))):
        cam.location, cam.rotation_euler = loc, rot
        sc.render.filepath = path.replace(".png", "_" + view + ".png")
        bpy.ops.render.render(write_still=True)
        shots.append(sc.render.filepath)
    return shots


def thumbnail(path, obj):
    """The garment alone from the front, a little turned, on a transparent square (the Edit Skater picture)."""
    sc = bpy.context.scene
    for o in bpy.data.objects:
        if o.type == "MESH":
            o.hide_render = o is not obj
    vs = world_verts(obj)
    lo, hi = Vector((min(v.x for v in vs), min(v.y for v in vs), min(v.z for v in vs))), Vector((max(v.x for v in vs), max(v.y for v in vs), max(v.z for v in vs)))
    centre = (lo + hi) / 2
    cam = sc.camera
    cam.data.ortho_scale = max(hi.x - lo.x, hi.z - lo.z) * 1.12
    turn = math.radians(20)
    cam.location = centre + Vector((4 * math.sin(turn), -4 * math.cos(turn), 0.35))
    cam.rotation_euler = (math.radians(85), 0, turn)
    sc.render.resolution_x = sc.render.resolution_y = 256
    sc.render.film_transparent = True
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)
    sc.render.film_transparent = False


GARMENTS = {}


def garment(fn):
    GARMENTS[fn.__name__] = fn
    return fn


@garment
def pleated_mini(arm, meshes, out):
    obj = make_skirt("pleated_mini", arm, meshes, top=1.022, hem=0.735, flare_deg=24, pleats=22, pleat_amp=0.032, band=0.035, rings=14)
    plaid_texture(os.path.join(out, "pleated_mini.png"), 22)
    return obj


@garment
def denim_mini(arm, meshes, out):
    obj = make_skirt("denim_mini", arm, meshes, top=1.012, hem=0.725, flare_deg=13, band=0.04, rings=12, segments=96)
    denim_texture(os.path.join(out, "denim_mini.png"))
    return obj


def sleeve_cuts(arm, s):
    out = []
    for side in ("Left", "Right"):
        a, d, _ = arm_axis(arm, side)
        out.append((a + d * s, d))
    return out


def neck_plane(front, slope):
    """A neckline plane: height `front` at the front of the chest (Blender y -0.05), rising `slope` per metre to the back."""
    n = Vector((0, -slope, 1)).normalized()
    return Vector((0, -0.05, front)), n, lambda co: co.z < front + slope * (co.y + 0.05)


@garment
def crop_top(arm, meshes, out):
    hem = 1.035 # at or under the short tank top's hem (1.048): its arms bring the tummy from there down
    sleeve = 0.11 # cap sleeves
    neck_co, neck_no, under_neck = neck_plane(1.395, 0.385) # a square neck, higher at the back

    def keep(co, bone):
        s = along_arm(arm, co)
        if s is not None:
            return s < sleeve
        return co.z > hem and under_neck(co)
    cuts = [(Vector((0, 0, hem)), Vector((0, 0, 1))), (neck_co, neck_no)] + sleeve_cuts(arm, sleeve)
    obj = make_top("crop_top", arm, meshes, keep, cuts=cuts, offset=0.005)
    knit_texture(os.path.join(out, "crop_top.png"), rib=True)
    return obj


@garment
def off_shoulder(arm, meshes, out):
    hem = 1.085 # cropped: the game shows the body's skin above the trousers (custom_cosmetic_skin)
    band_co, band_no, under_band = neck_plane(1.335, 0.12) # one line across the chest and the upper arms: off the shoulders
    cuff = 0.47 # the sleeves end at the wrist

    def keep(co, bone):
        s = along_arm(arm, co)
        if s is not None and s > cuff:
            return False
        return co.z > hem and under_band(co)
    cuts = [(Vector((0, 0, hem)), Vector((0, 0, 1))), (band_co, band_no)] + sleeve_cuts(arm, cuff)

    def extra(co): # a looser gathered band at the top, sleeves a little loose
        s = along_arm(arm, co)
        if s is not None:
            return 0.004 + 0.012 * smoothstep(0.25, 0.47, s)
        return 0.008 * smoothstep(1.335 - 0.05, 1.335, co.z)
    obj = make_top("off_shoulder", arm, meshes, keep, cuts=cuts, offset=0.006, extra=extra)
    knit_texture(os.path.join(out, "off_shoulder.png"), band_top=0.16)
    return obj


# ------------------------------------------------------------------ your own garments: a file to model in, then weights + export
# User, 2026-11-29: "set me up with a blender file for each ill make em and then you reweight and make em work in the game".
# Each garment: its kind (how `finish` weights it) and the retail model it stands in for (the pack item's "model").
KINDS = {"pleated_mini": ("skirt", "retro_shorts_female"), "denim_mini": ("skirt", "retro_shorts_female"),
         "crop_top": ("top", "tanktop_short_female"), "off_shoulder": ("top", "tanktop_long_female")}
BODY_PARTS = ("female_thin_head", "arms_female_wholetorso_female", "female_leg_thighdown", "natasha_shoes")
LEGS_START = 0.867 # female_leg_thighdown's top (game height): a skirt over short shorts must reach below it

README = """{name}: a {kind} for the female skater (Custom Cosmetics, its own mesh). Replaces: {base}.

MODEL in the collection "Garment": one mesh object named exactly "{name}" (delete my starting mesh or edit it).
 - Metres, the skater as she stands in the game (front = Blender -Y). Keep it close around the body (1 cm off it is a good
   tight fit); the game moves it with the bones, nothing simulates it.
 - UV unwrap it; the colour image is textures/{name}.png (paint it, or replace it at the same name). Light, white-ish colours
   take Edit Skater's colour rows best (the colour multiplies the image).
 - Give the cloth some thickness or an inside (a second, flipped layer): the game draws one side of each face.
 - Don't weight paint, don't parent it: `finish` weights it to Skate3Rig and exports it.
{rules}
The collection "Body (reference)" is the female body from your game (locked: click the arrow in the outliner to edit); "Replaces"
is the retail piece the game swaps for yours (its arms / legs come with it).

THEN tell Claude, or run:
  blender -b {name}.blend --python cosmetic_garments.py -- finish {name}.blend OUT_DIR
"""
RULES = {
    "skirt": """ - The legs start {legs:.3f} m up (the marker "LEGS START" at the green line): the hem must be below it, or the top of the
   thighs shows a gap. The waist sits on the hips around 1.0-1.03 m.
 - Weights: hips at the waistband, blending into each thigh toward the hem (the skirt follows the legs without splitting).""",
    "top": """ - Wherever it leaves the torso bare (an off-shoulder neckline, a cropped hem) the game fills in the skater's own skin, in
   her skin colour: no need to model skin. Sleeves can be any length (the arms are under them).
 - That skin is the object "torso_skin" (collection "Torso skin (editable)"), yours to edit: extend it lower, reshape it, move
   its UVs (it shows the game's torso texture; the game takes the bra off it and uses the skater's own skin tone, so keep its
   UVs on that texture's skin). `finish` exports it with the top; delete it to keep the game's own torso.
 - Weights: copied from the body's nearest point (arms, shoulders, spine), smoothed.""",
}


def collection(name, parent=None):
    c = bpy.data.collections.new(name)
    (parent or bpy.context.scene.collection).children.link(c)
    return c


def move_to(obj, coll):
    for c in list(obj.users_collection):
        c.objects.unlink(obj)
    coll.objects.link(obj)


def textured(obj, image_path):
    mat = bpy.data.materials.new(obj.name + "_mat")
    if mat.node_tree is None: # (Blender 5 always has one; use_nodes goes in 6.0)
        mat.use_nodes = True
    tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(image_path, check_existing=True)
    mat.node_tree.links.new(tex.outputs["Color"], mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"])
    obj.data.materials.clear()
    obj.data.materials.append(mat)


def setup(rig, out, names):
    """One .blend per garment for modelling it by hand: the body (locked), the retail piece it replaces (wireframe), my version
    as a starting mesh with its texture, a marker for a skirt's legs, the README."""
    os.makedirs(os.path.join(out, "textures"), exist_ok=True)
    scratch = os.path.join(out, "textures")
    for name in names:
        kind, base = KINDS[name]
        clear_scene()
        arm, meshes = import_rig(rig)
        body = collection("Body (reference)")
        replaces = collection("Replaces (" + base + ")")
        work = collection("Garment")
        start = GARMENTS[name](arm, meshes, scratch)
        start.name = start.data.name = name
        start["cosmetic_kind"] = kind
        start["cosmetic_model"] = base
        textured(start, os.path.join(scratch, name + ".png"))
        move_to(start, work)
        start.modifiers.clear() # unweighted: `finish` weights it
        start.parent = None
        start.vertex_groups.clear()
        torso_tex = os.path.join(scratch, "torso_skin.png") # the game's own torso skin (skate3_cosmetics_tool template), to see its UVs
        for key, obj in meshes.items():
            part = key.split("/", 1)[1]
            if part == "arms_female_wholetorso_female" and kind == "top":
                # yours to edit (user: "allow me to edit the torso too"): the skin the game shows wherever the top leaves the torso
                # bare. `finish` exports it as torso_skin.glb; the game draws it in the skater's skin tone (the bra taken off).
                ref = obj.copy() # the game's own, untouched: `finish` takes weights from it (hidden)
                ref.data = obj.data.copy()
                move_to(ref, body)
                ref.hide_select = True
                ref.hide_viewport = True
                original = obj.name
                obj.name = obj.data.name = "torso_skin"
                ref.name = original # the name `finish` looks for
                obj["cosmetic_kind"] = "torso_skin"
                move_to(obj, collection("Torso skin (editable)"))
                if os.path.exists(torso_tex):
                    textured(obj, torso_tex)
                for m in list(obj.modifiers):
                    obj.modifiers.remove(m)
                obj.parent = None
            elif part in BODY_PARTS:
                move_to(obj, body)
                obj.hide_select = True
            elif part == base:
                move_to(obj, replaces)
                obj.display_type = "WIRE"
                obj.hide_select = True
            else:
                bpy.data.objects.remove(obj)
        move_to(arm, body)
        arm.hide_select = True
        if kind == "skirt": # the height the legs start at
            bpy.ops.mesh.primitive_circle_add(radius=0.22, vertices=48, location=(0, 0, LEGS_START), fill_type="NOTHING")
            ring = bpy.context.active_object
            ring.name = "LEGS START (hem below this)"
            move_to(ring, collection("Guides"))
            ring.hide_select = True
        text = bpy.data.texts.new("README")
        text.write(README.format(name=name, kind=kind, base=base, rules=RULES[kind].format(legs=LEGS_START)))
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out, name + ".blend"), relative_remap=True)
        print("GARMENTS set up", name, "->", os.path.join(out, name + ".blend"))


WORKSPACE_README = """Your skater, as the game built them from your save (Edit Skater's Finish), at the bind pose.

Collections:
  Skater  your skater's parts (one object per part slot: Hair, OuterTorso, Pants ...) and the armature Skate3Rig. Locked (not
          selectable) so a click never picks them. To unlock one: Outliner > Filter > Restriction Toggles, turn on the
          arrow (Selectable), then click the arrow beside it.
  items   new things go here: one object per item, named after it. Model them around the skater as they should sit when worn.

Units are metres, the skater stands on the origin facing -Y (Blender's front view). When the items are in, Claude asks which
Edit Skater category each one goes in and anything else the game needs (colours, which retail item it builds on, cloth).
"""


def workspace(rig_path, out_blend):
    """The skater `skate3_cosmetics_tool skater` exported, textured and locked in "Skater", and an empty, active "items" collection."""
    clear_scene()
    rig = json.load(open(rig_path))
    arm, meshes = import_rig(rig_path)
    out_dir = os.path.dirname(os.path.abspath(out_blend))
    os.makedirs(out_dir, exist_ok=True)
    skater = collection("Skater")
    for m in rig["meshes"]:
        obj = meshes[m["name"]]
        if m.get("texture"):
            mat = bpy.data.materials.new(m["name"])
            if mat.node_tree is None: # (Blender 5 always has one; use_nodes goes in 6.0)
                mat.use_nodes = True
            nodes, links = mat.node_tree.nodes, mat.node_tree.links
            tex = nodes.new("ShaderNodeTexImage")
            tex.location = (-500, 250)
            tex.image = bpy.data.images.load(os.path.join(os.path.dirname(os.path.abspath(rig_path)), m["texture"]), check_existing=True)
            bsdf = nodes["Principled BSDF"]
            links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
            bsdf.inputs["Roughness"].default_value = 0.8
            if "alpha_cutoff" in m: # a cut-out part (hair): the game cuts below the cutoff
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
            else: # the game keeps gloss in the colour texture's alpha: not a cut-out
                tex.image.alpha_mode = "CHANNEL_PACKED"
            obj.data.materials.clear()
            obj.data.materials.append(mat)
        move_to(obj, skater)
        obj.hide_select = True
    move_to(arm, skater)
    arm.hide_select = True
    items = collection("items")
    layer = bpy.context.view_layer.layer_collection.children[items.name]
    bpy.context.view_layer.active_layer_collection = layer
    for screen in bpy.data.screens: # the textures in the viewport
        for area in screen.areas:
            if area.type == "VIEW_3D":
                for space in area.spaces:
                    if space.type == "VIEW_3D":
                        space.shading.type = "MATERIAL"
    text = bpy.data.texts.new("README")
    text.write(WORKSPACE_README)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(out_blend), relative_remap=True)
    print("GARMENTS workspace", len(meshes), "parts ->", out_blend)


# ------------------------------------------------------------------ a garment from elsewhere (a download)
# User, 2026-11-29, a Sketchfab pleated mini (Marvelous Designer pattern pieces, 18,000 triangles, millimetres): "make this lower poly
# but this perfect for our skirts".
def tartan_texture(path, period_uv, size=1024):
    """A light tartan (greys, so Edit Skater's colour rows tint it) whose repeat is `period_uv` in UV units, with a twill grain."""
    import numpy as np
    y, x = np.mgrid[0:size, 0:size].astype(np.float32)
    u, v = (x + 0.5) / size, (y + 0.5) / size
    def bands(t):
        f = (t / period_uv) % 1.0
        d = np.zeros_like(f)
        for centre, width, dark in ((0.25, 0.24, 0.22), (0.75, 0.06, 0.38), (0.0, 0.025, 0.45), (0.5, 0.025, 0.25)):
            dist = np.minimum(np.abs(f - centre), 1.0 - np.abs(f - centre))
            d += dark * (dist < width / 2)
        return d
    c = np.maximum(0.95 - 0.8 * (bands(u) + bands(v)), 0.3) # (the game's light washes out a fainter one)
    c -= 0.035 * (np.sin((u + v) * size * 0.9) * 0.5 + 0.5) # twill
    c = np.clip(c, 0.0, 1.0)
    img = bpy.data.images.new(os.path.basename(path), size, size, alpha=True)
    px = np.stack([c, c, c, np.ones_like(c)], axis=-1)[::-1] # Blender's rows run up
    img.pixels.foreach_set(px.ravel())
    img.filepath_raw = path
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)


def adopt(src, template, out, tris=2400, top=1.022, clearance=0.009):
    """`template` (a skirt file `setup` wrote) with its garment replaced by the downloaded `src` (.glb): its meshes joined, in metres
    (a millimetre / centimetre export recognised by its size), seams welded, faces turned out, reduced to about `tris` triangles,
    its waistband fitted round the body's hips with the top at game height `top`, kept 9 mm off the body and thighs, an inside
    layer (a Solidify modifier: the game draws one side of a face), its UVs (the pattern pieces) scaled into the image, and a
    light tartan drawn for them. Written to `out` (the template is not changed)."""
    import numpy as np
    from mathutils.bvhtree import BVHTree
    bpy.ops.wm.open_mainfile(filepath=os.path.abspath(template))
    work = bpy.data.collections.get("Garment")
    old = next((o for o in (work.objects if work else []) if o.type == "MESH"), None)
    if old is None:
        raise SystemExit("%s has no garment mesh in \"Garment\"" % template)
    name, props = old.name, {k: old[k] for k in old.keys()}
    if props.get("cosmetic_kind", "skirt") != "skirt":
        raise SystemExit("adopt fits skirts only so far (%s is a %s)" % (name, props.get("cosmetic_kind")))
    bpy.data.objects.remove(old)
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.abspath(src))
    new = [o for o in bpy.data.objects if o not in before]
    parts = [o for o in new if o.type == "MESH"]
    if not parts:
        raise SystemExit(src + " has no mesh")
    tris_in = sum(len(p.vertices) - 2 for o in parts for p in o.data.polygons)
    for o in parts:
        mw = o.matrix_world.copy()
        o.parent = None
        o.matrix_world = mw
    for o in new:
        if o.type != "MESH":
            bpy.data.objects.remove(o)
    bpy.ops.object.select_all(action="DESELECT")
    for o in parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    if len(parts) > 1:
        bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    me = obj.data
    zs = [v.co.z for v in me.vertices]
    height = max(zs) - min(zs)
    unit = 0.001 if height > 50 else 0.01 if height > 5 else 1.0 # millimetres, centimetres, metres
    me.transform(Matrix.Scale(unit, 4))
    me.materials.clear()
    # welded seams, each piece's faces turned away from the skirt's axis
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0005)
    bm.faces.ensure_lookup_table()
    cx = sum(v.co.x for v in bm.verts) / len(bm.verts)
    cy = sum(v.co.y for v in bm.verts) / len(bm.verts)
    seen, flipped = set(), 0
    for f0 in bm.faces:
        if f0.index in seen:
            continue
        island, stack = [], [f0]
        while stack:
            f = stack.pop()
            if f.index in seen:
                continue
            seen.add(f.index)
            island.append(f)
            for e in f.edges:
                stack.extend(g for g in e.link_faces if g.index not in seen)
        score = 0.0
        for f in island:
            c = f.calc_center_median()
            radial = Vector((c.x - cx, c.y - cy, 0.0))
            if radial.length > 1e-6:
                score += f.calc_area() * f.normal.dot(radial.normalized())
        if score < 0:
            bmesh.ops.reverse_faces(bm, faces=island)
            flipped += 1
    bm.to_mesh(me)
    bm.free()
    # fewer triangles
    tris_now = sum(len(p.vertices) - 2 for p in me.polygons)
    if tris < tris_now:
        dec = obj.modifiers.new("decimate", "DECIMATE")
        dec.ratio = tris / tris_now
        bpy.ops.object.modifier_apply(modifier=dec.name)
    tris_out = sum(len(p.vertices) - 2 for p in me.polygons)
    # the fit: the waistband (its top 3 cm) round the body's hips at `top` (6 mm ease), the length scaled with the girth
    body = [o for o in bpy.data.objects if o.type == "MESH" and any(o.name.endswith(p) for p in
            ("arms_female_wholetorso_female", "female_leg_thighdown"))]
    samples = [o.matrix_world @ v.co for o in body for v in o.data.vertices]
    def extent(z, window=0.02):
        near = [p for p in samples if abs(p.z - z) < window and abs(p.x) < 0.24]
        return (min(p.x for p in near), max(p.x for p in near), min(p.y for p in near), max(p.y for p in near))
    gtop = max(v.co.z for v in me.vertices)
    gbottom = min(v.co.z for v in me.vertices)
    band = [v.co for v in me.vertices if v.co.z > gtop - 0.03]
    gx0, gx1 = min(p.x for p in band), max(p.x for p in band)
    gy0, gy1 = min(p.y for p in band), max(p.y for p in band)
    bx0, bx1, by0, by1 = extent(top - 0.015)
    ease = 0.006
    sx = (bx1 - bx0 + 2 * ease) / (gx1 - gx0)
    sy = (by1 - by0 + 2 * ease) / (gy1 - gy0)
    sz = (sx + sy) / 2
    g0 = Vector(((gx0 + gx1) / 2, (gy0 + gy1) / 2, gtop))
    b0 = Vector(((bx0 + bx1) / 2, (by0 + by1) / 2, top))
    for v in me.vertices:
        d = v.co - g0
        v.co = b0 + Vector((d.x * sx, d.y * sy, d.z * sz))
    hem = top - (gtop - gbottom) * sz
    # kept off the body, straight out from her axis: a point closer to the axis than the outermost surface in its direction (at its
    # height, up to `clearance` + 2 cm beyond it) plus `clearance` goes out to there (horizontally only, so nothing spikes up or
    # down); smoothed once. The body here: the torso and thighs within 24 cm of her centre (never the arms or hands), and the
    # model the garment stands in for ("Replaces": the game draws it under the skirt with the pack's "base_under"; user: "could
    # you add the short shorts that skate 3 already has otherwise lowcam is just getting flashed")
    replaced = [o for c in bpy.data.collections if c.name.startswith("Replaces") for o in c.objects if o.type == "MESH"]
    verts, polys = [], []
    for o in body + replaced:
        base = len(verts)
        verts += [o.matrix_world @ v.co for v in o.data.vertices]
        polys += [[base + i for i in p.vertices] for p in o.data.polygons if abs((o.matrix_world @ p.center).x - b0.x) < 0.24]
    tree = BVHTree.FromPolygons(verts, polys)
    def body_reach(z, d, r):
        origin, at, reach = Vector((b0.x, b0.y, z)), Vector((b0.x, b0.y, z)), 0.0
        for _ in range(12): # every surface along the ray up to just past the point: the farthest is the body's outside there
            hit = tree.ray_cast(at, d, r + clearance + 0.02 - (at - origin).dot(d))
            if hit[0] is None:
                break
            reach = (hit[0] - origin).dot(d)
            at = hit[0] + d * 1e-4
        return reach
    moved = set()
    bm = bmesh.new()
    bm.from_mesh(me)
    for rnd in range(2 if clearance > 0 else 0):
        for v in bm.verts:
            flat = Vector((v.co.x - b0.x, v.co.y - b0.y, 0.0))
            r = flat.length
            if r < 1e-6:
                continue
            d = flat / r
            need = body_reach(v.co.z, d, r) + clearance
            if r < need:
                v.co.x, v.co.y = b0.x + d.x * need, b0.y + d.y * need
                moved.add(v.index)
        if rnd == 0 and moved:
            bm.verts.ensure_lookup_table()
            ring = [bm.verts[i] for i in {w.index for i in moved for e in bm.verts[i].link_edges for w in e.verts}]
            bmesh.ops.smooth_vert(bm, verts=ring, factor=0.5, use_axis_x=True, use_axis_y=True, use_axis_z=False)
    bm.to_mesh(me)
    bm.free()
    for p in me.polygons:
        p.use_smooth = True
    # the inside: the game draws one side of each face (Solidify, applied by `finish`)
    sol = obj.modifiers.new("inside", "SOLIDIFY")
    sol.thickness = 0.0015
    sol.offset = -1.0
    sol.use_rim = True
    sol.use_even_offset = False # (even thickness throws points far out at a pleat's sharp fold)
    sol.use_quality_normals = True
    # UVs: the pattern pieces scaled (uniformly) into the image, then a tartan at a 7 cm repeat
    uv = me.uv_layers.active
    if uv is None:
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project()
        bpy.ops.object.mode_set(mode="OBJECT")
        uv = me.uv_layers.active
    co = np.array([d.uv[:] for d in uv.data])
    lo, hi = co.min(0), co.max(0)
    span = float(max(hi - lo))
    for d in uv.data:
        d.uv = (0.01 + 0.98 * (d.uv[0] - lo[0]) / span, 0.01 + 0.98 * (d.uv[1] - lo[1]) / span)
    uv_area = area = 0.0
    for p in me.polygons:
        pts = [uv.data[li].uv for li in p.loop_indices]
        uv_area += abs(sum(pts[i].x * pts[(i + 1) % len(pts)].y - pts[(i + 1) % len(pts)].x * pts[i].y for i in range(len(pts)))) / 2
        area += p.area
    per_metre = math.sqrt(uv_area / area)
    tex = os.path.join(os.path.dirname(os.path.abspath(out)), "textures", name + "_plaid.png")
    os.makedirs(os.path.dirname(tex), exist_ok=True)
    tartan_texture(tex, 0.07 * per_metre)
    obj.name = me.name = name
    for k, val in props.items():
        obj[k] = val
    obj["cosmetic_source"] = os.path.basename(src)
    textured(obj, tex)
    move_to(obj, work)
    bpy.data.orphans_purge(do_recursive=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(out), relative_remap=True)
    bpy.ops.file.make_paths_relative() # its texture beside the file (textures\...), so the folder can move
    bpy.ops.wm.save_mainfile()
    print("GARMENTS adopted %s as %s: %d -> %d triangles (+ the inside layer), %s units, %d pieces turned out, scale %.3f x %.3f x %.3f, "
          "waist %.3f m, hem %.3f m (legs start %.3f), %d points kept off the body, UVs %.0f per metre; texture %s -> %s"
          % (os.path.basename(src), name, tris_in, tris_out, {0.001: "millimetre", 0.01: "centimetre"}.get(unit, "metre"), flipped,
             sx, sy, sz, top, hem, LEGS_START, len(moved), per_metre, os.path.basename(tex), out))


# ------------------------------------------------------------------ a new wear style of a game item
# User, 2026-11-29: "for the off should can you just put the normal shirt in off shoulder the game uses and were gonna do a cropped
# off shoulder to so make a file for that too that starts with the normal crop as the garmet atm ill model em to change em".
STYLE_README = """{name}: a new wear style of {base} (Custom Cosmetics). Every print of {base}, and every pack item made on it,
gets it in Edit Clothing's wear style row, each drawn with its own image.

MODEL in the collection "Garment": the mesh object "{name}" (it starts as {start}).
 - KEEP ITS UVs: don't unwrap it again or move its UVs; every print is laid out on them (textures/{base}.png shows one).
   Faces you add (a hem turned in, a wider neckline) need UVs on the print too: copy them from the faces beside them.
 - Cut, move, stretch and reshape as you like; delete what goes (a cropped hem, a bare shoulder).
 - Metres, the skater as she stands in the game (front = Blender -Y). The game draws one side of each face: keep the inside layer.
 - Don't weight paint, don't parent it: the game moves each point with the nearest point of {base}.
{rules}
The collection "Body (reference)" is the female body from your game (locked); "Replaces ({base})" is the item as a wireframe.

THEN tell Claude, or run:
  blender -b --python cosmetic_garments.py -- finish {name}.blend OUT_DIR
(the pack entry: {{"model": "{base}", "wear_style": true, "mesh_file": "{name}.glb", "skin_mesh_file": "{name}_torso_skin.glb"}})
"""
STYLE_RULES = {
    "top": """ - Wherever it leaves the torso bare (an off-shoulder neckline, a cropped hem) the game fills in the skater's own skin, in
   her skin colour: no need to model skin.
 - That skin is the object "torso_skin" (collection "Torso skin (editable)"), yours to edit (keep its UVs on the torso texture).""",
}


def append_object(spec):
    """FILE.blend:OBJECT appended into this scene (a copy: the file is not changed)."""
    path, _, obj_name = spec.rpartition(":")
    with bpy.data.libraries.load(os.path.abspath(path), link=False) as (src, dst):
        if obj_name not in src.objects:
            raise SystemExit("%s has no object %s" % (path, obj_name))
        dst.objects = [obj_name]
    obj = dst.objects[0]
    bpy.context.scene.collection.objects.link(obj)
    return obj


def bake_shape(obj):
    """Its modifiers applied (the armature dropped), no parent, its transform applied: the shape as seen, in world space."""
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    for m in list(obj.modifiers):
        if m.type == "ARMATURE":
            obj.modifiers.remove(m)
        else:
            bpy.ops.object.modifier_apply(modifier=m.name)
    mw = obj.matrix_world.copy()
    obj.parent = None
    obj.matrix_world = mw
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)


def uv_pairs(obj, ref):
    """(obj vertex, ref vertex) pairs at the same UV (within 0.004) and within 3 cm of each other (world space)."""
    from mathutils.kdtree import KDTree
    rm, om = ref.data, obj.data
    ruv, ouv = rm.uv_layers.active.data, om.uv_layers.active.data
    tree = KDTree(len(rm.loops))
    for l in rm.loops:
        u = ruv[l.index].uv
        tree.insert((u[0], u[1], 0.0), l.vertex_index)
    tree.balance()
    rpos = [ref.matrix_world @ v.co for v in rm.vertices]
    opos = [obj.matrix_world @ v.co for v in om.vertices]
    best = {}
    for l in om.loops:
        u = ouv[l.index].uv
        for _, rv, _ in tree.find_range((u[0], u[1], 0.0), 0.004):
            d = (opos[l.vertex_index] - rpos[rv]).length
            if d < 0.03 and d < best.get(l.vertex_index, (1e9, -1))[0]:
                best[l.vertex_index] = (d, rv)
    return [(ov, rv) for ov, (d, rv) in best.items()], opos, rpos


def fit_onto(obj, ref):
    """A copy of `ref` placed a little off by hand (scaled, shifted) put back on it: the scale and shift that bring its same-UV
    vertices onto ref's, when they then sit within a millimetre (most of them). Its own edits stay. Returns what it did."""
    pairs, opos, rpos = uv_pairs(obj, ref)
    if len(pairs) * 2 < len(obj.data.vertices):
        return "not fitted: %d of %d vertices match %s by UV" % (len(pairs), len(obj.data.vertices), ref.name)
    ca = sum((opos[o] for o, r in pairs), Vector()) / len(pairs)
    cb = sum((rpos[r] for o, r in pairs), Vector()) / len(pairs)
    num = sum((opos[o] - ca).dot(rpos[r] - cb) for o, r in pairs)
    den = sum((opos[o] - ca).length_squared for o, r in pairs)
    s = num / den if den > 1e-12 else 1.0
    before = sorted((opos[o] - rpos[r]).length for o, r in pairs)[len(pairs) // 2]
    after = sorted((cb + s * (opos[o] - ca) - rpos[r]).length for o, r in pairs)[len(pairs) // 2]
    if not (after < 0.001 and after < before * 0.5 and abs(s - 1) < 0.05 and (cb - ca).length < 0.03):
        return "not fitted (median %.2f mm off %s; a fit would leave %.2f mm)" % (before * 1000, ref.name, after * 1000)
    inv = obj.matrix_world.inverted()
    for v in obj.data.vertices:
        v.co = inv @ (cb + s * ((obj.matrix_world @ v.co) - ca))
    obj.data.update()
    return "fitted onto %s by its UVs: scale %.4f, shift %.1f mm, median %.2f -> %.2f mm" % (ref.name, s, (cb - ca).length * 1000, before * 1000, after * 1000)


def merge_seams(obj):
    """Vertices at the same place joined (the game's models are split at their UV seams); the UVs stay as they are."""
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bm.to_mesh(obj.data)
    bm.free()
    bpy.context.view_layer.objects.active = obj
    if obj.data.has_custom_normals:
        bpy.ops.mesh.customdata_custom_splitnormals_clear()
    for p in obj.data.polygons:
        p.use_smooth = True


def style(rig, out_blend, name, base, start=None, torso=None):
    """A .blend for modelling a new wear style of the game item `base` (it must be in RIG): the garment starts as the item itself
    (its UVs kept, seams joined, no weights) or as `start` (FILE.blend:OBJECT, a copy of the item cut or reshaped: fitted back onto
    the item when it was placed a little off); the item as a wireframe beside it; the body; for a top the editable torso skin (the
    game's, or `torso` FILE.blend's "torso_skin")."""
    out_blend = os.path.abspath(out_blend)
    clear_scene()
    arm, meshes = import_rig(rig)
    item = find(meshes, base)
    kind = "top" if item.name.split("/")[0] in ("OuterTorso", "InnerTorso") else "other"
    body = collection("Body (reference)")
    replaces = collection("Replaces (" + base + ")")
    work = collection("Garment")
    if start:
        garment = append_object(start)
        bake_shape(garment)
        garment.vertex_groups.clear()
        print("GARMENTS", name, "starts as", start + ":", fit_onto(garment, item))
        what = start.rpartition(":")[0].replace("\\", "/").rpartition("/")[2] + "'s " + start.rpartition(":")[2]
    else:
        garment = item.copy()
        garment.data = item.data.copy()
        bpy.context.scene.collection.objects.link(garment)
        garment.modifiers.clear()
        garment.parent = None
        garment.vertex_groups.clear()
        merge_seams(garment)
        what = base + " itself"
    garment.name = garment.data.name = name
    garment["cosmetic_kind"] = kind
    garment["cosmetic_model"] = base
    garment["cosmetic_style_of"] = base # `finish` exports it as a wear style of base
    print_png = os.path.join(os.path.dirname(out_blend), "textures", base + ".png")
    if os.path.exists(print_png):
        textured(garment, print_png)
    move_to(garment, work)
    torso_tex = os.path.join(os.path.dirname(out_blend), "textures", "torso_skin.png")
    for key, obj in list(meshes.items()):
        part = key.split("/", 1)[1]
        if part == "arms_female_wholetorso_female" and kind == "top":
            move_to(obj, body) # the game's own torso: hidden (finish takes the torso skin's weights from it)
            obj.hide_select = True
            obj.hide_viewport = True
            skin = append_object(torso + ":torso_skin") if torso else None
            if skin is None:
                skin = obj.copy()
                skin.data = obj.data.copy()
                bpy.context.scene.collection.objects.link(skin)
            for m in list(skin.modifiers):
                if m.type == "ARMATURE":
                    skin.modifiers.remove(m)
            skin.parent = None
            skin.name = skin.data.name = "torso_skin"
            skin["cosmetic_kind"] = "torso_skin"
            move_to(skin, collection("Torso skin (editable)"))
            if not skin.data.materials and os.path.exists(torso_tex):
                textured(skin, torso_tex)
        elif part in BODY_PARTS:
            move_to(obj, body)
            obj.hide_select = True
        elif part == base:
            move_to(obj, replaces)
            obj.display_type = "WIRE"
            obj.hide_select = True
        else:
            bpy.data.objects.remove(obj)
    move_to(arm, body)
    arm.hide_select = True
    text = bpy.data.texts.new("README")
    text.write(STYLE_README.format(name=name, base=base, start=what, rules=STYLE_RULES.get(kind, "")))
    bpy.data.orphans_purge(do_recursive=True) # what the start object brought and no longer uses (its old material, image)
    bpy.ops.wm.save_as_mainfile(filepath=out_blend, relative_remap=True)
    print("GARMENTS set up", name, "(a wear style of %s, starting as %s) ->" % (base, what), out_blend)


def skirt_weights(obj, arm):
    """Hips at the waist, blending into each thigh toward the hem by side (front / back: both thighs half each)."""
    vs = obj.data.vertices
    top = max(v.co.z for v in vs)
    hem = min(v.co.z for v in vs)
    groups = {n: obj.vertex_groups.new(name=n) for n in ("Hips", "LeftUpLeg", "RightUpLeg")}
    for v in vs:
        t = max(0.0, min(1.0, (top - 0.03 - v.co.z) / max(1e-6, top - 0.03 - hem)))
        leg = 0.72 * t ** 1.3
        r = math.hypot(v.co.x, v.co.y)
        side = v.co.x / r if r > 1e-6 else 0.0 # +x is the skater's left
        left = leg * max(0.0, min(1.0, 0.5 + 0.7 * side))
        right = leg * max(0.0, min(1.0, 0.5 - 0.7 * side))
        groups["Hips"].add([v.index], 1.0 - left - right, "REPLACE")
        if left > 1e-4: groups["LeftUpLeg"].add([v.index], left, "REPLACE")
        if right > 1e-4: groups["RightUpLeg"].add([v.index], right, "REPLACE")


def skirt_weights_v2(obj, arm):
    """(User, 2026-11-29: "when crouched the legs clip into the skirt") The waistband on the hips; below it the thighs take over
    toward the hem, almost all of it at the front and the sides (a crouch lifts the knees forward through a skirt that stays on the
    hips, and the thighs out through its sides) and about half at the back centre (the seat does not swing with the thighs); between the two thighs by distance to each thigh's bone, so
    the front centre follows both. Smooth in position, so neighbouring pleat layers move together."""
    vs = obj.data.vertices
    mw = obj.matrix_world
    pts = [mw @ v.co for v in vs]
    top = max(p.z for p in pts)
    hem = min(p.z for p in pts)
    band_bottom = top - 0.04
    cx = sum(p.x for p in pts) / len(pts)
    cy = sum(p.y for p in pts) / len(pts)
    thighs = {}
    for side in ("Left", "Right"):
        b = arm.data.bones[side + "UpLeg"]
        thighs[side] = (arm.matrix_world @ b.head_local, arm.matrix_world @ b.tail_local)
    def seg_dist(p, a, b):
        ab = b - a
        t = max(0.0, min(1.0, (p - a).dot(ab) / max(1e-9, ab.length_squared)))
        return (a + ab * t - p).length
    # (user, 2026-11-29: "its still clipping here", the top of the thigh through the skirt at the hip crease in a crouch) near the
    # model the skirt stands in for (the game's short shorts, "Replaces"), a point takes that model's own weights, which the game
    # made to bend at the hip crease without cutting into her: fully within 2 cm of it, blending out to the thigh rule by 6 cm
    from mathutils.bvhtree import BVHTree
    shorts = next((o for c in bpy.data.collections if c.name.startswith("Replaces") for o in c.objects if o.type == "MESH"), None)
    near = [None] * len(vs)
    if shorts is not None and shorts.vertex_groups:
        sm = shorts.data
        spts = [shorts.matrix_world @ v.co for v in sm.vertices]
        tree = BVHTree.FromPolygons(spts, [list(p.vertices) for p in sm.polygons])
        names = {g.index: g.name for g in shorts.vertex_groups}
        for k, p in enumerate(pts):
            loc, _, face, dist = tree.find_nearest(p, 0.06)
            if loc is None:
                continue
            poly = sm.polygons[face]
            inv = [1.0 / max(1e-5, (loc - spts[i]).length) for i in poly.vertices] # inverse distance over the face's corners
            total = sum(inv)
            mix = {}
            for i, w in zip(poly.vertices, inv):
                for g in sm.vertices[i].groups:
                    if g.weight > 0 and g.group in names:
                        mix[names[g.group]] = mix.get(names[g.group], 0.0) + g.weight * w / total
            near[k] = (mix, 1.0 - smoothstep(0.02, 0.06, dist))
    groups = {}
    def add(name, index, weight):
        if weight <= 1e-4:
            return
        if name not in groups:
            groups[name] = obj.vertex_groups.get(name) or obj.vertex_groups.new(name=name)
        groups[name].add([index], weight, "REPLACE")
    for k, (v, p) in enumerate(zip(vs, pts)):
        t = max(0.0, min(1.0, (band_bottom - p.z) / max(1e-6, band_bottom - hem)))
        r = math.hypot(p.x - cx, p.y - cy)
        back = max(0.0, min(1.0, (p.y - cy) / r)) if r > 1e-6 else 0.0 # Blender +y is her back
        # the front and the sides all the way, the back centre half; from a little under the band (the pleats there crumpled)
        leg = 0.95 * smoothstep(0.15, 0.9, t) * (1.0 - 0.5 * back)
        dl = seg_dist(p, *thighs["Left"])
        dr = seg_dist(p, *thighs["Right"])
        wl, wr = 1.0 / max(1e-4, dl) ** 2, 1.0 / max(1e-4, dr) ** 2
        rule = {"Hips": 1.0 - leg, "LeftUpLeg": leg * wl / (wl + wr), "RightUpLeg": leg * wr / (wl + wr)}
        mix, a = near[k] if near[k] else ({}, 0.0)
        mixed = {n: w * (1.0 - a) for n, w in rule.items()}
        for n, w in mix.items():
            mixed[n] = mixed.get(n, 0.0) + w * a
        for n, w in mixed.items():
            add(n, v.index, w)


def style_weights(obj, base, body):
    """(User, 2026-11-29: "its the chest clipping through, probably weighting differences") A wear style's weights: the game item's
    own (`base`, the "Replaces" model) where the garment still lies on it, her body's (`body`, the reference torso) where it was moved
    away from it (a neckline pulled down over the chest takes the chest's weights, not those of the nearest point of the tee, which
    may be its shoulder or sleeve), blended from 0.5 cm to 2 cm off the item."""
    from mathutils.bvhtree import BVHTree
    def transfer(src):
        obj.vertex_groups.clear()
        for g in src.vertex_groups:
            obj.vertex_groups.new(name=g.name)
        dt = obj.modifiers.new("weights", "DATA_TRANSFER")
        dt.object = src
        dt.use_vert_data = True
        dt.data_types_verts = {"VGROUP_WEIGHTS"}
        dt.vert_mapping = "POLYINTERP_NEAREST"
        dt.layers_vgroup_select_src = "ALL"
        dt.layers_vgroup_select_dst = "NAME"
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.datalayout_transfer(modifier=dt.name)
        bpy.ops.object.modifier_apply(modifier=dt.name)
        names = {g.index: g.name for g in obj.vertex_groups}
        return [{names[g.group]: g.weight for g in v.groups if g.weight > 0} for v in obj.data.vertices]
    on_item, on_body = transfer(base), transfer(body)
    bm_pts = [base.matrix_world @ v.co for v in base.data.vertices]
    tree = BVHTree.FromPolygons(bm_pts, [list(p.vertices) for p in base.data.polygons])
    obj.vertex_groups.clear()
    groups = {}
    moved = 0
    for v, a_w, b_w in zip(obj.data.vertices, on_item, on_body):
        p = obj.matrix_world @ v.co
        hit = tree.find_nearest(p)
        d = hit[3] if hit[0] is not None else 1.0
        a = 1.0 - smoothstep(0.005, 0.02, d)
        moved += a < 0.5
        mix = {}
        for n, w in a_w.items(): mix[n] = mix.get(n, 0.0) + w * a
        for n, w in b_w.items(): mix[n] = mix.get(n, 0.0) + w * (1.0 - a)
        for n, w in mix.items():
            if w > 1e-4:
                if n not in groups:
                    groups[n] = obj.vertex_groups.new(name=n)
                groups[n].add([v.index], w, "REPLACE")
    print("GARMENTS style weights: %d of %d points off the item take her body's weights" % (moved, len(obj.data.vertices)))


def body_weights(obj, body):
    for g in body.vertex_groups:
        obj.vertex_groups.new(name=g.name)
    dt = obj.modifiers.new("weights", "DATA_TRANSFER")
    dt.object = body
    dt.use_vert_data = True
    dt.data_types_verts = {"VGROUP_WEIGHTS"}
    dt.vert_mapping = "POLYINTERP_NEAREST"
    dt.layers_vgroup_select_src = "ALL"
    dt.layers_vgroup_select_dst = "NAME"
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.datalayout_transfer(modifier=dt.name)
    bpy.ops.object.modifier_apply(modifier=dt.name)
    bpy.ops.object.mode_set(mode="WEIGHT_PAINT")
    bpy.ops.object.vertex_group_smooth(group_select_mode="ALL", factor=0.5, repeat=3)
    bpy.ops.object.mode_set(mode="OBJECT")


def export_static_glb(obj, path):
    """The mesh alone (no skin): the game gives each vertex the weights and body shape of the nearest vertex of the item it is a
    style of."""
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_skins=False, export_animations=False,
                              export_yup=True, export_materials="NONE", export_morph=False, export_apply=False)


def merge_uv_layers(obj, name):
    """One UV layer for the export (glTF's TEXCOORD_0 is the active one): a face blank in it (all its corners at one point, as a
    piece joined in from an object whose UVs had another name leaves it) takes its UVs from the first other layer where it has
    some. (User's off_shoulder.blend, 2026-11-29: the crop's faces in "DiffuseUV", the tee's in "UVMap".) A face across the join
    (some corners from each piece) keeps its corners that have UVs in the active layer, and each corner at (0, 0) there takes the
    first other layer's UV where that corner has one (user, 2026-11-29: "uvs messup on the longer shirt": the row joining the crop's
    hem to the tee below had two corners of each face at (0, 0), a black band across the print)."""
    me = obj.data
    if len(me.uv_layers) < 2:
        return
    active = me.uv_layers.active
    others = [l for l in me.uv_layers if l != active]
    def blank(layer, p):
        first = layer.data[p.loop_indices[0]].uv
        return all((layer.data[li].uv - first).length < 1e-7 for li in p.loop_indices)
    taken = corners = 0
    for p in me.polygons:
        if not blank(active, p):
            for li in p.loop_indices:
                if active.data[li].uv.length < 1e-7:
                    for other in others:
                        if other.data[li].uv.length >= 1e-7:
                            active.data[li].uv = other.data[li].uv
                            corners += 1
                            break
            continue
        for other in others:
            if not blank(other, p):
                for li in p.loop_indices:
                    active.data[li].uv = other.data[li].uv
                taken += 1
                break
    keep, drop = active.name, [l.name for l in others] # (by name: removing a layer moves the others)
    for n in drop:
        me.uv_layers.remove(me.uv_layers[n])
    me.uv_layers.active = me.uv_layers[keep]
    print("GARMENTS", name, "UVs: one layer, %s (%d faces took theirs from another, %d corners of faces across a join)" % (keep, taken, corners))


def finish(blend, out, style_of=None):
    """Your garment weighted to Skate3Rig and exported: OUT/<name>.glb, its texture OUT/<name>.png, a thumbnail and previews.
    style_of: the garment is a wear style of that game item (it kept the item's UVs, so each of the item's prints fits it; user:
    "crop top is done have it has a option on the normal shirt as, it uses the same uv as"): exported without weights (the game
    takes the item's own, vertex by vertex), no texture of its own; the preview shows textures/<style_of>.png when it is there."""
    bpy.ops.wm.open_mainfile(filepath=os.path.abspath(blend))
    name = os.path.splitext(os.path.basename(blend))[0]
    arm = bpy.data.objects["Skate3Rig"]
    obj = bpy.data.objects.get(name)
    if obj is None or obj.type != "MESH":
        garment = bpy.data.collections.get("Garment")
        found = [o for o in (garment.objects if garment else []) if o.type == "MESH"]
        if len(found) != 1:
            raise SystemExit('no mesh named "%s" (and not exactly one mesh in "Garment")' % name)
        obj = found[0]
    kind = obj.get("cosmetic_kind") or KINDS.get(name, ("top", ""))[0]
    style_of = style_of or obj.get("cosmetic_style_of") # a file `style` set up
    for o in bpy.data.objects:
        o.hide_select = False
        o.hide_set(False)
    active = bpy.context.view_layer.objects.active # a file saved in Edit / Weight Paint mode opens in it: back to Object mode
    if active is not None and active.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    for m in list(obj.modifiers): # the shape as you see it (mirror, solidify, subdivision ...), then no rig yet
        if m.type == "ARMATURE":
            obj.modifiers.remove(m)
        else:
            bpy.ops.object.modifier_apply(modifier=m.name)
    obj.parent = None
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    if not obj.data.uv_layers:
        print("GARMENTS", name, "had no UVs: smart-projected")
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project()
        bpy.ops.object.mode_set(mode="OBJECT")
    merge_uv_layers(obj, name)
    obj.vertex_groups.clear()
    os.makedirs(out, exist_ok=True)
    item = next((o for c in bpy.data.collections if c.name.startswith("Replaces") for o in c.objects
                 if o.type == "MESH" and style_of and o.name.endswith("/" + style_of)), None)
    torso_ref = next((o for o in bpy.data.objects if o.type == "MESH" and o.name.endswith("arms_female_wholetorso_female")), None)
    if style_of and item is not None and torso_ref is not None: # the item's own weights on it, her body's where it was moved off it
        style_weights(obj, item, torso_ref)
        bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
        bpy.ops.object.vertex_group_normalize_all(lock_active=False)
        skin_to(obj, arm)
        export_glb(obj, arm, os.path.join(out, name + ".glb"))
    elif style_of: # no copy of the item here: the game gives each point its nearest point's of the item
        export_static_glb(obj, os.path.join(out, name + ".glb"))
    else:
        if kind == "skirt":
            skirt_weights_v2(obj, arm) # (the thighs carry the hem: the old split let them clip through it in a crouch)
        else:
            body = next(o for o in bpy.data.objects if o.name.endswith("arms_female_wholetorso_female"))
            body_weights(obj, body)
        bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
        bpy.ops.object.vertex_group_normalize_all(lock_active=False)
        skin_to(obj, arm)
        export_glb(obj, arm, os.path.join(out, name + ".glb"))
    torso = bpy.data.objects.get("torso_skin") # your torso skin: weighted from the game's own, exported beside the top
    if torso is not None and torso.type == "MESH" and kind == "top":
        bpy.ops.object.select_all(action="DESELECT")
        bpy.context.view_layer.objects.active = torso
        torso.select_set(True)
        for m in list(torso.modifiers):
            if m.type == "ARMATURE": torso.modifiers.remove(m)
            else: bpy.ops.object.modifier_apply(modifier=m.name)
        torso.parent = None
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        torso.vertex_groups.clear()
        body_weights(torso, next(o for o in bpy.data.objects if o.name.endswith("arms_female_wholetorso_female")))
        bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
        bpy.ops.object.vertex_group_normalize_all(lock_active=False)
        skin_to(torso, arm)
        export_glb(torso, arm, os.path.join(out, name + "_torso_skin.glb"))
        print("GARMENTS finished", name, "torso skin", len(torso.data.vertices), "vertices")
    show = {o.name for o in bpy.data.objects if o.type == "MESH" and any(o.name.endswith(p) for p in BODY_PARTS if "wholetorso" not in p)}
    show.add(obj.name)
    if style_of: # the item's own prints: none to copy; one of them on the preview when it is beside the .blend
        image = os.path.join(os.path.dirname(os.path.abspath(blend)), "textures", style_of + ".png")
        preview(os.path.join(out, name + "_preview.png"), show, [(obj, image)] if os.path.exists(image) else [])
    else:
        image = None # its texture: the image on its material, else textures/<name>.png beside the .blend
        for slot in obj.material_slots:
            if slot.material and slot.material.node_tree:
                for node in slot.material.node_tree.nodes:
                    if node.type == "TEX_IMAGE" and node.image:
                        image = bpy.path.abspath(node.image.filepath)
        if not image or not os.path.exists(image):
            image = os.path.join(os.path.dirname(os.path.abspath(blend)), "textures", name + ".png")
        import shutil
        shutil.copyfile(image, os.path.join(out, name + ".png"))
        preview(os.path.join(out, name + "_preview.png"), show, [(obj, os.path.join(out, name + ".png"))])
    thumbnail(os.path.join(out, name + "_thumb.png"), obj)
    print("GARMENTS finished", name, kind, len(obj.data.vertices), "vertices ->", os.path.join(out, name + ".glb"))


def run(argv):
    cmd = argv[0]
    if cmd == "setup":
        setup(argv[1], os.path.abspath(argv[2]), argv[3:] or list(KINDS))
        return
    if cmd == "finish": # finish BLEND OUT_DIR [--style-of MODEL]
        style_of = argv[argv.index("--style-of") + 1] if "--style-of" in argv else None
        finish(argv[1], os.path.abspath(argv[2]), style_of)
        return
    if cmd == "adopt": # adopt SRC.glb TEMPLATE.blend OUT.blend [--tris N] [--top Z]
        opt = lambda flag, d: type(d)(argv[argv.index(flag) + 1]) if flag in argv else d
        adopt(argv[1], argv[2], argv[3], opt("--tris", 2400), opt("--top", 1.022), opt("--clearance", 0.009))
        return
    if cmd == "style": # style RIG.json OUT.blend NAME MODEL [--start FILE.blend:OBJECT] [--torso FILE.blend]
        opt = lambda flag: argv[argv.index(flag) + 1] if flag in argv else None
        style(argv[1], argv[2], argv[3], argv[4], opt("--start"), opt("--torso"))
        return
    if cmd == "workspace": # workspace SKATER.json OUT.blend
        workspace(argv[1], argv[2])
        return
    if cmd == "import":
        clear_scene()
        import_rig(argv[1])
        bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(argv[2]))
        print("GARMENTS imported", argv[1], "->", argv[2])
        return
    if cmd == "make":
        rig, out = argv[1], os.path.abspath(argv[2])
        names = argv[3:] or list(GARMENTS)
        os.makedirs(out, exist_ok=True)
        clear_scene()
        arm, meshes = import_rig(rig)
        body = [m.name for m in meshes.values() if any(k in m.name for k in ("female_thin_head", "arms_female_shoulderdown_female",
                                                                              "female_leg_thighdown", "natasha_shoes"))]
        torso = [m.name for m in meshes.values() if m.name.endswith("arms_female_shorttanktop")]
        for name in names:
            obj = GARMENTS[name](arm, meshes, out)
            path = os.path.join(out, name + ".glb")
            export_glb(obj, arm, path)
            show = body + [obj.name] + (torso if name == "crop_top" else [])
            preview(os.path.join(out, name + "_preview.png"), set(show), [(obj, os.path.join(out, name + ".png"))])
            thumbnail(os.path.join(out, name + "_thumb.png"), obj)
            print("GARMENTS made", name, len(obj.data.vertices), "vertices", len(obj.data.polygons), "faces ->", path)
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out, "garments.blend"))
        return
    if cmd == "export":
        bpy.ops.wm.open_mainfile(filepath=os.path.abspath(argv[1]))
        export_glb(bpy.data.objects[argv[2]], bpy.data.objects["Skate3Rig"], os.path.abspath(argv[3]))
        return
    raise SystemExit("unknown command " + cmd)


if __name__ == "__main__":
    run(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])
