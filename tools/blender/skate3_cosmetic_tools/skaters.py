# SPDX-License-Identifier: GPL-3.0-only
"""The skaters to model on: the game's default female and male skaters (data/skaters.blend, built when the kit is packaged:
build_skaters.py), each with the game's skeleton, at the bind pose, standing on the origin facing -Y. Male and female share the
skeleton; only their bodies differ."""
import os

import bpy

DATA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "data", "skaters.blend")
COLLECTION = {"female": "S3 Female Skater", "male": "S3 Male Skater"}
SKELETON = {"female": "S3 Female Skeleton", "male": "S3 Male Skeleton"}


def available():
    return os.path.exists(DATA)


def skater(gender):
    """The skater of that gender in this file: its skeleton and body parts, or (None, [])."""
    coll = bpy.data.collections.get(COLLECTION[gender])
    if coll is None:
        return None, []
    arm = next((o for o in coll.all_objects if o.type == "ARMATURE"), None)
    parts = [o for o in coll.all_objects if o.type == "MESH" and o.get("s3_part")]
    return arm, parts


def spawn(gender, hidden=False):
    """Brings the skater in from the kit (once: a second spawn shows the one already here). Its body cannot be selected (so a click
    never picks it), its skeleton can (to add bones of your own under the game's)."""
    arm, parts = skater(gender)
    if arm is not None:
        coll = bpy.data.collections[COLLECTION[gender]]
    else:
        if not available():
            raise FileNotFoundError("the kit has no skaters (data/skaters.blend): install the kit's zip, not its source folder")
        with bpy.data.libraries.load(DATA, link=False) as (src, dst):
            dst.collections = [COLLECTION[gender]]
        coll = dst.collections[0]
        bpy.context.scene.collection.children.link(coll)
        arm, parts = skater(gender)
        for p in parts:
            p.hide_select = True
    layer = _layer(bpy.context.view_layer.layer_collection, coll)
    if layer is not None:
        layer.exclude = False
        layer.hide_viewport = hidden
    coll.hide_viewport = False
    return arm, parts


def shown(gender):
    coll = bpy.data.collections.get(COLLECTION[gender])
    layer = coll and _layer(bpy.context.view_layer.layer_collection, coll)
    return bool(layer) and not layer.exclude and not layer.hide_viewport


def show(gender, visible):
    coll = bpy.data.collections.get(COLLECTION[gender])
    layer = coll and _layer(bpy.context.view_layer.layer_collection, coll)
    if layer:
        layer.hide_viewport = not visible


def remove(gender):
    coll = bpy.data.collections.get(COLLECTION[gender])
    if coll is None:
        return
    for o in list(coll.all_objects):
        data = o.data
        bpy.data.objects.remove(o)
        if data is not None and data.users == 0:
            if isinstance(data, bpy.types.Mesh):
                bpy.data.meshes.remove(data)
            elif isinstance(data, bpy.types.Armature):
                bpy.data.armatures.remove(data)
    bpy.data.collections.remove(coll)


def _layer(layer, coll):
    if layer.collection == coll:
        return layer
    for child in layer.children:
        found = _layer(child, coll)
        if found is not None:
            return found
    return None
