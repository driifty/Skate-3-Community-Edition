# SPDX-License-Identifier: GPL-3.0-only
"""Check My Map: the exporter's own checks plus a few cheap, useful ones."""
import os

import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

from . import challenges, export_map

Problem = export_map.Problem
SOLID_ROLES = {"both", "collision"}
_toggles = None  # the collections' toggles of the scene being checked (run_checks sets it for the many role lookups)


def _role(obj):
    return export_map.role_of(obj, _toggles)


def _dimensions(obj):
    """World size (metres) of a box-shaped object along its own axes."""
    scale = obj.matrix_world.to_scale()
    if obj.type == "EMPTY":
        s = obj.empty_display_size * 2.0
        return Vector((abs(scale.x) * s, abs(scale.y) * s, abs(scale.z) * s))
    return Vector(obj.dimensions)  # already includes the scale


def _live(scene):
    return [o for o in scene.objects if _role(o) != "ignore" and not export_map.restrictions(o, _toggles)[2]]


def check_challenges(scene, objects):
    out = []
    for obj in objects:
        role = _role(obj)
        if role == "challenge":
            key = str(obj.get("s3_challenge", "") or "").strip().lower()
            info = challenges.type_info(key)
            if info is None:
                removed = challenges.REMOVED_TYPES.get(key)
                if removed:
                    out.append(Problem("error", "%s is not a Party Play / online game, and custom maps now have only those (%s); "
                                       "it is left out of the export" % (removed, ", ".join(t["label"] for t in challenges.TYPES)), obj.name))
                else:
                    out.append(Problem("error", "challenge has %s type \"%s\"" % ("an unknown" if key else "no", key), obj.name))
                continue
            if info["main"] == "curve" and obj.type != "CURVE":
                out.append(Problem("error", "%s needs a curve (its route), not a %s" % (info["label"], obj.type.lower()), obj.name))
            elif info["main"] == "box":
                if obj.type == "CURVE":
                    out.append(Problem("error", "%s needs a box (an empty or mesh), not a curve" % info["label"], obj.name))
                else:
                    dims = _dimensions(obj)
                    if min(dims) < 1.0:
                        out.append(Problem("warning", "challenge box is thinner than 1 m (%.2f x %.2f x %.2f m)" % tuple(dims), obj.name))
            for s in info["settings"]:
                full = "s3_" + s["key"]
                if s["required"] and full not in obj.keys():
                    out.append(Problem("warning", "%s needs the setting %s (the game's default is used)" % (info["label"], full), obj.name))
                elif challenges.SETTINGS[s["key"]]["type"] == "time" and full in obj.keys() and challenges.seconds_or_none(obj[full]) is None:
                    out.append(Problem("warning", "%s's turn time (%s = %r) is not a number of seconds (the game's own is used)" % (info["label"], full, obj[full]), obj.name))
            parts = challenges.parts_of(obj)
            present = {str(p.get("s3_part", "")).strip().lower() for p in parts}
            for p in info["parts"]:
                if p["required"] and p["part"] not in present:
                    out.append(Problem("warning", "%s has no %s part (the game places a default)" % (info["label"], p["part"]), obj.name))
        elif role == "challenge_part":
            part = str(obj.get("s3_part", "") or "").strip().lower()
            root = challenges.challenge_root(obj.parent) if obj.parent else None
            if root is not None and str(root.get("s3_challenge", "") or "").strip().lower() in challenges.REMOVED_TYPES:
                continue  # its challenge's own error says it all (a removed type's camera / end / gate parts)
            if part not in challenges.PARTS:
                out.append(Problem("error", "challenge part has %s kind \"%s\"" % ("an unknown" if part else "no", part), obj.name))
                continue
            if root is None:
                out.append(Problem("error", "challenge part \"%s\" is not a child of a challenge box" % part, obj.name))
                continue
            info = challenges.type_info(root.get("s3_challenge"))
            if info is not None and part not in {p["part"] for p in info["parts"]}:
                out.append(Problem("error", "%s has no part \"%s\"" % (info["label"], part), obj.name))
            kind = challenges.PARTS[part]["kind"]
            if kind == "box" and obj.type != "CURVE" and min(_dimensions(obj)) < 1.0:
                out.append(Problem("warning", "challenge box is thinner than 1 m", obj.name))
    return out


def check_grind_curves(objects):
    out = []
    for obj in objects:
        if obj.type == "CURVE" and _role(obj) == "grind":
            counts = [len(s.bezier_points) if s.type == "BEZIER" else len(s.points) for s in obj.data.splines]
            if not counts or min(counts) < 2:
                out.append(Problem("warning", "a grind rail with fewer than 2 points (it is not exported)", obj.name))
    return out


def check_spawns(scene, objects, depsgraph):
    out = []
    spawns = [o for o in objects if _role(o) == "spawn"]
    defaults = [o for o in spawns if o.get("s3_default")]
    if len(defaults) > 1:
        out.append(Problem("warning", "%d spawn points are marked default (%s): only one is used" % (len(defaults), ", ".join(o.name for o in defaults)), defaults[0].name))
    solids = []
    for obj in objects:
        if obj.type == "MESH" and _role(obj) in SOLID_ROLES:
            solids.append(obj)
    trees = {}
    for spawn in spawns:
        origin = spawn.matrix_world.translation + Vector((0, 0, 0.5))
        if not _ground_below(origin, 5.5, solids, depsgraph, trees):
            out.append(Problem("warning", "no solid ground within 5 m below this spawn point", spawn.name))
    return out


def check_picture(objects):
    """The Map Picture camera: one, and a camera."""
    out = []
    pictures = [o for o in objects if _role(o) == "picture"]
    for obj in pictures:
        if obj.type != "CAMERA":
            out.append(Problem("warning", "only a camera can be the Map Picture camera: this one is left out", obj.name))
    cameras = [o for o in pictures if o.type == "CAMERA"]
    if len(cameras) > 1:
        out.append(Problem("warning", "%d Map Picture cameras (%s): only one is used" % (len(cameras), ", ".join(o.name for o in cameras)), cameras[1].name))
    return out


def _ground_below(origin, distance, solids, depsgraph, trees):
    for obj in solids:
        corners = [obj.matrix_world @ Vector(c) for c in obj.bound_box]
        low = [min(c[i] for c in corners) for i in range(3)]
        high = [max(c[i] for c in corners) for i in range(3)]
        if not (low[0] - 0.01 <= origin.x <= high[0] + 0.01 and low[1] - 0.01 <= origin.y <= high[1] + 0.01):
            continue
        if low[2] > origin.z or high[2] < origin.z - distance:
            continue
        tree = trees.get(obj.name)
        if tree is None:
            try:
                tree = BVHTree.FromObject(obj, depsgraph)
            except Exception:
                tree = False
            trees[obj.name] = tree
        if not tree:
            continue
        inverse = obj.matrix_world.inverted()
        local_origin = inverse @ origin
        local_dir = (inverse.to_3x3() @ Vector((0, 0, -1))).normalized()
        hit = tree.ray_cast(local_origin, local_dir)
        if hit[0] is not None:
            world_hit = obj.matrix_world @ hit[0]
            if 0.0 <= origin.z - world_hit.z <= distance:
                return True
    return False


def check_collision_scale(objects):
    out = []
    for obj in objects:
        if obj.type == "MESH" and _role(obj) in {"both", "collision", "out_of_bounds"}:
            m = obj.matrix_world
            scale = m.to_scale()
            mags = [abs(scale.x), abs(scale.y), abs(scale.z)]
            if m.to_3x3().determinant() < 0 and (max(mags) - min(mags)) > 1e-4 * max(mags):
                out.append(Problem("warning", "negative non-uniform scale: the collision may be mirrored wrongly (apply the scale with Ctrl+A)", obj.name))
    return out


def _material_images(material):
    if material is None or material.node_tree is None:
        return [], False
    images, lightmap = [], False
    for node in material.node_tree.nodes:
        if node.type == "TEX_IMAGE":
            if node.image is not None:
                images.append(node.image)
                if (node.label or node.name).strip().lower() in export_map.LIGHTMAP_NAMES:
                    lightmap = True
    return images, lightmap


def check_materials(objects):
    out = []
    seen_missing = set()
    for obj in objects:
        if obj.type != "MESH":
            continue
        has_lightmap_uv = any(l.name.strip().lower() in export_map.LIGHTMAP_NAMES for l in obj.data.uv_layers)
        for slot in obj.material_slots:
            images, lightmap = _material_images(slot.material)
            if lightmap and not has_lightmap_uv and _role(obj) in {"both", "visual"}:
                out.append(Problem("warning", "material %s has a Lightmap image but the mesh has no UV map called Lightmap" % slot.material.name, obj.name))
            for image in images:
                if image.name in seen_missing or image.source != "FILE" or image.packed_file:
                    continue
                if not os.path.isfile(bpy.path.abspath(image.filepath, library=image.library)):
                    seen_missing.add(image.name)
                    out.append(Problem("warning", "image %s is missing on disk (%s)" % (image.name, image.filepath), obj.name))
    return out


TOGGLE_TEXTS = {
    "visual": "drawn but not solid, the skater passes through (the arrow toggle is off in the Outliner)",
    "collision": "solid but not drawn (the camera toggle is off in the Outliner)",
    "ignore": "left out of the map (the camera and arrow toggles are both off)",
}


def check_toggles(context):
    """What the Outliner's toggles make of the geometry, said once per kind, so that nothing is switched off by accident
    (a floor made unselectable to keep it out of the way is not solid in the game)."""
    kinds = {"visual": [], "collision": [], "ignore": []}
    in_layer = {o.name for o in context.view_layer.objects}
    for obj in context.scene.objects:
        said = str(obj.get("s3_role", "") or "").strip().lower()
        if obj.name not in in_layer or obj.type not in export_map.GEOMETRY_TYPES or said not in {"", "both"}:
            continue
        if export_map.restrictions(obj, _toggles)[2]:
            continue  # disabled in viewports: switched off on purpose
        role = export_map.geometry_role(obj, _toggles)
        if role in kinds:
            kinds[role].append(obj.name)
    out = []
    for kind, names in kinds.items():
        if names:
            shown = ", ".join(names[:6]) + (" and %d more" % (len(names) - 6) if len(names) > 6 else "")
            out.append(Problem("warning", "%d object%s %s: %s" % (len(names), " is" if len(names) == 1 else "s are", TOGGLE_TEXTS[kind], shown), names[0]))
    return out


def run_checks(context):
    """The exporter's problems and the extra ones: a list of Problem, errors first."""
    global _toggles
    scene = context.scene
    data = export_map.collect(context, with_textures=False)
    problems = list(data.problems)
    _toggles = export_map.collection_restrictions(scene)
    try:
        objects = _live(scene)
        depsgraph = context.evaluated_depsgraph_get()
        extra = []
        for fn in (lambda: check_challenges(scene, objects), lambda: check_grind_curves(objects),
                   lambda: check_spawns(scene, objects, depsgraph), lambda: check_picture(objects), lambda: check_collision_scale(objects),
                   lambda: check_materials(objects), lambda: check_toggles(context)):
            try:
                extra.extend(fn())
            except Exception as error:  # a broken check must not hide the others
                extra.append(Problem("warning", "a check failed: %s" % error))
    finally:
        _toggles = None
    known = {(p.text.lower(), p.object) for p in problems}
    problems += [p for p in extra if (p.text.lower(), p.object) not in known]
    problems.sort(key=lambda p: 0 if p.severity == "error" else 1)
    return problems


def summary(problems):
    errors = sum(1 for p in problems if p.severity == "error")
    warnings = len(problems) - errors
    if not problems:
        return "Map looks good: no problems found."
    return "%d error%s, %d warning%s." % (errors, "" if errors == 1 else "s", warnings, "" if warnings == 1 else "s")
