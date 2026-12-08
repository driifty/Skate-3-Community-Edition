# SPDX-License-Identifier: GPL-3.0-only
"""Full characters: a whole skater from one .glb in a cosmetics pack (docs/COSMETIC_KIT.md "Full characters"). New Character copies
the kit's skater (its skeleton and body) as a starting point; the modder reshapes the body, moves the game's bones (proportions) and
adds bones of their own under them; Check reports what the game would refuse; Export writes the .sce (info.json, mod/<id>.glb, a
picture). The game animates the bones that keep the game's names; any other bone follows the bone it hangs from."""
import json
import os
import re
import shutil
import struct
import tempfile

import bpy
from mathutils import Vector

from . import export, skaters

TAG = "s3_character"            # on the skeleton: the gender it was built on
COLLECTION = "S3 Character"
BONE_NAME = re.compile(r"^[A-Za-z0-9_]{1,48}$")
MAX_BONES = 255
MAX_MATERIALS = 16
MAX_VERTICES = 250000
ONLINE_VERTICES = 50000         # past this, other players see the default skater
MOVED = 0.005                   # metres: a game bone this far from where it was counts as moved


# ---- finding the character

def skeletons(scene):
    return [o for o in scene.objects if o.type == "ARMATURE" and TAG in o]


def _skeleton_of(o):
    if o is None:
        return None
    if o.type == "ARMATURE" and TAG in o:
        return o
    if o.parent is not None and o.parent.type == "ARMATURE" and TAG in o.parent:
        return o.parent
    for m in o.modifiers:
        if m.type == "ARMATURE" and m.object is not None and TAG in m.object:
            return m.object
    return None


def find(context):
    """The character the panel works on: the active object's (or a selected one's), else the only one in the scene."""
    for o in [context.object] + list(context.selected_objects):
        arm = _skeleton_of(o)
        if arm is not None:
            return arm
    every = skeletons(context.scene)
    return every[0] if len(every) == 1 else None


def meshes_of(arm):
    """The character's meshes: skinned to its skeleton (Armature modifier) or hanging from it (parented to it or to one of its bones)."""
    out = []
    for o in bpy.context.scene.objects:
        if o.type != "MESH":
            continue
        if o.parent is arm or any(m.type == "ARMATURE" and m.object is arm for m in o.modifiers):
            out.append(o)
    return out


# ---- new character

def new_character(gender):
    """The kit's skater of that gender copied as an editable character (its skeleton and body meshes, skinned to the copy), in a new
    collection. The skaters the item workflow uses stay as they are (hidden, so only the character shows)."""
    src_arm, _ = skaters.skater(gender)
    temporary = src_arm is None
    if temporary:
        skaters.spawn(gender, hidden=True)
        src_arm, _ = skaters.skater(gender)
    src_parts = skaters.skater(gender)[1]
    scene = bpy.context.scene
    coll = bpy.data.collections.new(COLLECTION)
    scene.collection.children.link(coll)
    arm = src_arm.copy()
    arm.data = src_arm.data.copy()
    arm.name = arm.data.name = "S3 Character Skeleton"
    arm.hide_select = False
    arm.hide_viewport = False
    arm[TAG] = gender
    # where each bone started, to tell afterwards which ones were moved
    arm["s3_original_heads"] = json.dumps({b.name: [round(c, 6) for c in b.head_local] for b in src_arm.data.bones
                                           if b.name in set(json.loads(src_arm.get("s3_game_bones", "[]")))})
    coll.objects.link(arm)
    for p in src_parts:
        o = p.copy()
        o.data = p.data.copy()
        o.name = o.data.name = "Character " + p.name.split(" ", 1)[-1]
        o.hide_select = False
        o.parent = arm
        for m in o.modifiers:
            if m.type == "ARMATURE":
                m.object = arm
        coll.objects.link(o)
    extra = [b.name for b in arm.data.bones if b.name not in set(json.loads(arm.get("s3_game_bones", "[]")))]
    if extra:  # (bones added to the spawned skater for an item are not part of the game's skeleton)
        view = bpy.context.view_layer
        for o in view.objects:
            o.select_set(False)
        view.objects.active = arm
        arm.select_set(True)
        bpy.ops.object.mode_set(mode="EDIT")
        for n in extra:
            arm.data.edit_bones.remove(arm.data.edit_bones[n])
        bpy.ops.object.mode_set(mode="OBJECT")
    if temporary:
        skaters.remove(gender)
    else:
        skaters.show(gender, False)
    layer = skaters._layer(bpy.context.view_layer.layer_collection, coll)
    if layer is not None:
        layer.exclude = False
        layer.hide_viewport = False
    return arm


# ---- bone names

def valid_name(name):
    return bool(BONE_NAME.match(name))


def fixed_names(arm):
    """{old: new} for the bones whose names the game would refuse: bad characters become _, cut to 48, kept unique ignoring case.
    Only bones of your own are renamed; a game bone keeps its name (the game animates it by that name)."""
    game = set(json.loads(arm.get("s3_game_bones", "[]")))
    taken = {n.lower() for n in game}
    renames = {}
    for b in arm.data.bones:
        if b.name in game:
            continue
        if valid_name(b.name) and b.name.lower() not in taken:
            taken.add(b.name.lower())
            continue
        base = re.sub(r"[^A-Za-z0-9_]", "_", b.name)[:48] or "Bone"
        new, n = base, 1
        while new.lower() in taken:
            n += 1
            suffix = "_%d" % n
            new = base[:48 - len(suffix)] + suffix
        taken.add(new.lower())
        renames[b.name] = new
    return renames


def fix_names(arm):
    """Renames the bones of your own with bad names (their vertex groups follow). Returns {old: new}."""
    renames = fixed_names(arm)
    for old, new in renames.items():
        arm.data.bones[old].name = new
    return renames


# ---- check

def _identity(m, tol=1e-5):
    return all(abs(m[i][j] - (1.0 if i == j else 0.0)) < tol for i in range(4) for j in range(4))


def gltf_points(o, depsgraph):
    """About how many points the .glb will hold for this mesh: the glTF format splits a point wherever its UV (or its look under
    light, its normal) differs between the faces around it, so it is more than the mesh's vertex count. Counted as the distinct (vertex, UV,
    normal) triples."""
    import numpy as np
    me = o.evaluated_get(depsgraph).data
    n = len(me.loops)
    if n == 0 or not me.uv_layers:
        return len(me.vertices)
    vi = np.empty(n, dtype=np.int64)
    me.loops.foreach_get("vertex_index", vi)
    uv = np.empty(n * 2, dtype=np.float32)
    me.uv_layers[0].uv.foreach_get("vector", uv)
    parts = [vi[:, None].astype(np.float64), np.round(uv.reshape(-1, 2), 5)]
    try:
        nrm = np.empty(n * 3, dtype=np.float32)
        me.corner_normals.foreach_get("vector", nrm)
        parts.append(np.round(nrm.reshape(-1, 3), 4))
    except Exception:  # (older Blender: no corner normals; UV splits only)
        pass
    key = np.concatenate(parts, axis=1)
    return len(np.unique(key, axis=0))


def check(arm):
    """What the game would refuse (errors), what it may not like (warnings), and the facts (info), for the panel and the export.
    Returns (errors, warnings, info)."""
    errors, warnings, info = [], [], []
    if arm is None:
        return ["No character: press New Character, or select its skeleton"], warnings, info
    if arm.mode == "EDIT":
        return ["Leave Edit Mode first (Tab)"], warnings, info
    bpy.context.view_layer.update()  # (matrix_world is current)
    bones = arm.data.bones
    game = set(json.loads(arm.get("s3_game_bones", "[]")))
    if len(bones) > MAX_BONES:
        errors.append("%d bones: the most is %d" % (len(bones), MAX_BONES))
    seen = {}
    for b in bones:
        if not valid_name(b.name):
            errors.append("Bone \"%s\": a name needs 1 to 48 letters, digits or _ (Fix Bone Names renames it)" % b.name)
        key = b.name.lower()
        if key in seen:
            errors.append("Bones \"%s\" and \"%s\" have the same name (capitals do not count)" % (seen[key], b.name))
        seen[key] = b.name
    if not _identity(arm.matrix_world):
        errors.append("The skeleton is moved, turned or scaled in the scene (Apply Transforms fixes it)")
    added = [b for b in bones if b.name not in game]
    for b in bones:
        if b.name in game:
            if b.parent is not None and b.parent.name not in game:
                errors.append("Game bone \"%s\" hangs under your bone \"%s\": a game bone must stay under game bones" % (b.name, b.parent.name))
        else:
            top = b
            while top.parent is not None and top.parent.name not in game:
                top = top.parent
            if top.parent is None:
                errors.append("Your bone \"%s\" does not hang under a game bone (parent it to one)" % b.name)
    missing = sorted(game - {b.name for b in bones})
    if missing:
        warnings.append("%d game bone(s) are gone (%s): they will not animate" % (len(missing), ", ".join(missing[:3]) + ("..." if len(missing) > 3 else "")))
    try:
        original = json.loads(arm.get("s3_original_heads", "{}"))
    except ValueError:
        original = {}
    moved = sum(1 for b in bones if b.name in original and (b.head_local - Vector(original[b.name])).length > MOVED)
    info.append("%d bones: %d game bones (%d moved), %d added" % (len(bones), len(bones) - len(added), moved, len(added)))

    meshes = meshes_of(arm)
    if not meshes:
        errors.append("The character has no mesh (a mesh with an Armature modifier on the skeleton, or parented to one of its bones)")
    names = {b.name for b in bones}
    depsgraph = bpy.context.evaluated_depsgraph_get()
    vertices, materials = 0, set()
    for o in meshes:
        me = o.data
        if not me.uv_layers:
            errors.append("\"%s\" has no UVs" % o.name)
        if not _identity(o.matrix_world):
            warnings.append("\"%s\" is moved, turned or scaled in the scene (Apply Transforms)" % o.name)
        for s in o.material_slots:
            if s.material:
                materials.add(s.material)
        if not o.material_slots or not any(s.material for s in o.material_slots):
            warnings.append("\"%s\" has no material (it will be plain grey)" % o.name)
        vertices += gltf_points(o, depsgraph)
        if o.parent is arm and o.parent_type == "BONE":
            if o.parent_bone not in names:
                errors.append("\"%s\" is parented to a bone that is not there (\"%s\")" % (o.name, o.parent_bone))
            continue  # it rides that bone: no weights needed
        if not any(m.type == "ARMATURE" and m.object is arm for m in o.modifiers):
            errors.append("\"%s\" has no Armature modifier on the skeleton: it would not move (parent it with Ctrl+P > With Automatic Weights, or to a bone)" % o.name)
            continue
        groups = {g.index for g in o.vertex_groups if g.name in names}
        bare = sum(1 for v in me.vertices if not any(g.group in groups and g.weight > 0 for g in v.groups))
        if bare:
            errors.append("\"%s\": %d point(s) have no bone weight (paint or assign them to a bone)" % (o.name, bare))
    if len(materials) > MAX_MATERIALS:
        errors.append("%d materials: the most is %d" % (len(materials), MAX_MATERIALS))
    if vertices > MAX_VERTICES:
        errors.append("%d points: the most is %d" % (vertices, MAX_VERTICES))
    elif vertices > ONLINE_VERTICES:
        warnings.append("%d points: past %d, other players online see the default skater instead (you still see yours)" % (vertices, ONLINE_VERTICES))
    info.append("%d mesh(es), about %d points in the game, %d material(s)" % (len(meshes), vertices, len(materials)))
    return errors, warnings, info


def fix_transforms(arm):
    """Applies the skeleton's and the meshes' transforms (the game reads the character as it stands at the origin)."""
    meshes = meshes_of(arm)
    for o in bpy.context.view_layer.objects:
        o.select_set(False)
    for o in [arm] + meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)


# ---- export

def glb_facts(path):
    """What the game will see in the .glb: skins, joints, points (from its JSON chunk)."""
    with open(path, "rb") as f:
        data = f.read()
    length = struct.unpack_from("<I", data, 12)[0]
    g = json.loads(data[20:20 + length])
    points = 0
    for m in g.get("meshes", []):
        for p in m["primitives"]:
            points += g["accessors"][p["attributes"]["POSITION"]]["count"]
    skins = g.get("skins", [])
    return {"skins": len(skins), "joints": len(skins[0]["joints"]) if skins else 0, "points": points,
            "materials": len(g.get("materials", []))}


def export_glb(arm, meshes, path):
    """The character's skeleton and meshes as one .glb: skinned, modifiers applied (not the Armature one), materials and their
    images inside, Y up."""
    for o in bpy.context.view_layer.objects:
        o.select_set(False)
    for o in [arm] + meshes:
        o.hide_set(False)
        o.select_set(True)
    bpy.context.view_layer.objects.active = arm
    wanted = dict(filepath=path, export_format="GLB", use_selection=True, export_skins=True, export_animations=False, export_yup=True,
                  export_morph=False, export_apply=True, export_materials="EXPORT", export_image_format="AUTO",
                  export_def_bones=False, export_rest_position_armature=True, export_cameras=False, export_lights=False)
    have = bpy.ops.export_scene.gltf.get_rna_type().properties.keys()  # (names differ a little between Blender versions)
    bpy.ops.export_scene.gltf(**{k: v for k, v in wanted.items() if k in have})


def export_character(arm, name, cid, out_path, author="", version="1.0.0", description="", pictures=True, report=print):
    """Writes the .sce: info.json, mod/<id>.glb and mod/<id>_thumb.png. Returns the entry written."""
    errors, warnings, info = check(arm)
    if errors:
        raise ValueError("; ".join(errors))
    for w in warnings:
        report("WARNING: " + w)
    for line in info:
        report(line)
    gender = arm[TAG]
    meshes = meshes_of(arm)
    view = bpy.context.view_layer
    active = view.objects.active
    if active is not None and active.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    work = tempfile.mkdtemp(prefix="s3_char_")
    mod = os.path.join(work, "mod")
    os.makedirs(mod)
    try:
        mesh_file = cid + ".glb"
        export_glb(arm, meshes, os.path.join(mod, mesh_file))
        facts = glb_facts(os.path.join(mod, mesh_file))
        if facts["skins"] != 1:
            raise ValueError("the .glb has %d skins (the game needs exactly one)" % facts["skins"])
        if facts["points"] > MAX_VERTICES:
            raise ValueError("%d points in the .glb: the most is %d" % (facts["points"], MAX_VERTICES))
        if facts["points"] > ONLINE_VERTICES:
            report("WARNING: %d points in the .glb: past %d, other players online see the default skater" % (facts["points"], ONLINE_VERTICES))
        entry = {"id": cid, "name": name, "character": True, "gender": gender, "mesh_file": mesh_file}
        thumb = None
        if pictures:
            shot = os.path.join(mod, cid + "_thumb.png")
            try:
                export.picture(meshes, [], shot)
                entry["thumbnail"] = os.path.basename(shot)
                thumb = shot
            except Exception as e:  # (no picture is no failure)
                report("WARNING: no picture (%s)" % e)
        pack = {"id": cid, "name": name, "version": version or "1.0.0", "author": author, "description": description,
                "type": "cosmetics_texture", "cosmetic_data": [entry]}
        with open(os.path.join(work, "info.json"), "w", encoding="utf-8") as f:
            json.dump(pack, f, indent=2)
        if thumb:
            shutil.copyfile(thumb, os.path.join(work, "thumb.png"))
        path = export.write_pack(work, out_path)
        report("%s: %d bones, %d points, %d material(s) -> %s" % (name, facts["joints"], facts["points"], facts["materials"], path))
        return entry
    finally:
        shutil.rmtree(work, ignore_errors=True)
        if active is not None and active.name in bpy.data.objects:
            view.objects.active = active
