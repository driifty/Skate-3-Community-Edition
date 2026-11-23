# SPDX-License-Identifier: GPL-3.0-only
"""The 3D view overlay. The geometry builders return plain lists (testable in background mode); only draw_* touch the GPU.

A "line batch" is (colour rgba, width, [point, point, point, point, ...]) with points taken pairwise (a LINES batch).
A "text" is (world position, string, colour rgba).
"""
import math

import bpy
from mathutils import Matrix, Vector

from . import challenges, export_map

RAIL = (1.0, 0.5, 0.05, 1.0)
LEDGE = (1.0, 0.9, 0.1, 1.0)
COPING = (0.1, 0.9, 1.0, 1.0)
GRIND_COLOURS = {"rail": RAIL, "ledge": LEDGE, "coping": COPING}
AUTO = (0.85, 0.35, 1.0, 1.0)   # a grind line the auto-spliner found
SPAWN = (0.3, 1.0, 0.3, 1.0)
OOB = (1.0, 0.1, 0.1, 1.0)
EDIT_AUTO_LIMIT = 20000         # faces: a bigger mesh gets no found lines while it is in Edit Mode (they come back after)

_UNIT_CORNERS = [Vector((x, y, z)) for z in (-1, 1) for y in (-1, 1) for x in (-1, 1)]
_BOX_EDGES = [(0, 1), (1, 3), (3, 2), (2, 0), (4, 5), (5, 7), (7, 6), (6, 4), (0, 4), (1, 5), (2, 6), (3, 7)]


def with_alpha(colour, alpha):
    return (colour[0], colour[1], colour[2], alpha)


def box_segments(matrix, half, centre=(0.0, 0.0, 0.0)):
    """The 12 edges of a box (as 24 points); `half` is the local half size, `centre` the local centre."""
    c = Vector(centre)
    corners = [matrix @ (c + Vector((v.x * half[0], v.y * half[1], v.z * half[2]))) for v in _UNIT_CORNERS]
    out = []
    for a, b in _BOX_EDGES:
        out += [corners[a], corners[b]]
    return out


def arrow_segments(origin, direction, length=1.5):
    """A shaft and two head strokes along `direction` (horizontal-ish head spread)."""
    d = Vector(direction).normalized()
    side = d.cross(Vector((0, 0, 1)))
    side = side.normalized() if side.length > 1e-4 else Vector((1, 0, 0))
    tip = Vector(origin) + d * length
    head = length * 0.25
    return [Vector(origin), tip, tip, tip - d * head + side * head * 0.6, tip, tip - d * head - side * head * 0.6]


def chevron_segments(points, every=5.0, size=0.6):
    """V marks along a polyline pointing in its direction."""
    out, carried = [], every * 0.5
    for a, b in zip(points, points[1:]):
        seg = b - a
        length = seg.length
        if length < 1e-6:
            continue
        d = seg / length
        side = d.cross(Vector((0, 0, 1)))
        side = side.normalized() if side.length > 1e-4 else Vector((1, 0, 0))
        at = carried
        while at < length:
            p = a + d * at
            out += [p, p - d * size + side * size * 0.6, p, p - d * size - side * size * 0.6]
            at += every
        carried = at - length
    return out


def frustum_segments(obj, length=2.0):
    world = obj.matrix_world
    data = obj.data
    try:
        angle = float(data.angle_y)
    except AttributeError:
        angle = 0.8
    half_h = math.tan(angle * 0.5) * length
    half_w = half_h * 16.0 / 9.0
    origin = world.translation.copy()
    corners = [world @ Vector((x * half_w, y * half_h, -length)) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    out = []
    for i, c in enumerate(corners):
        out += [origin, c, c, corners[(i + 1) % 4]]
    return out


def polyline_to_segments(points):
    out = []
    for a, b in zip(points, points[1:]):
        out += [Vector(a), Vector(b)]
    return out


def rail_batches(context, lines):
    """Adds every grind rail the game will have, as the exporter finds them: the curves and marked edges in their type's
    colour, the auto-spliner's lines thinner in their own. Returns (the author's, the found ones) as counts."""
    authored, auto = export_map.preview_rails(context, _state["rails"], visible_only=True, edit_limit=EDIT_AUTO_LIMIT)
    for rails, width in ((authored, 4.0), (auto, 2.5)):
        for rail in rails:
            points = [Vector(p) for p in rail["points"]]
            if rail["closed"]:
                points.append(points[0])
            colour = AUTO if rail["type"] == "auto" else GRIND_COLOURS.get(rail["type"].strip().lower(), RAIL)
            lines.append((colour, width, polyline_to_segments(points)))
    return len(authored), len(auto)


def _facing(obj):
    return (obj.matrix_world.to_3x3() @ Vector((0, 1, 0)))


def challenge_batches(obj, lines, texts):
    """Adds the wire / marker / route / gate / camera preview of one challenge and its parts."""
    info = challenges.type_info(obj.get("s3_challenge"))
    colour = info["colour"] + (1.0,) if info else (1.0, 0.0, 1.0, 1.0)
    title = str(obj.get("s3_title", "") or (info["label"] if info else "Challenge"))
    if obj.type == "CURVE":
        pts = challenges.route_points(obj)
        if len(pts) > 1:
            lines.append((colour, 4.0, polyline_to_segments(pts)))
            lines.append((with_alpha(colour, 0.9), 2.0, chevron_segments(pts)))
            texts.append((pts[0] + Vector((0, 0, 1.5)), title, colour))
    else:
        if obj.type == "EMPTY":
            half = challenges.main_half(obj)
            segs = box_segments(_rigid(obj), half)
        else:
            half = Vector(obj.dimensions) * 0.5
            segs = _bound_box_segments(obj)
        lines.append((colour, 3.0, segs))
        texts.append((obj.matrix_world.translation + Vector((0, 0, half.z + 0.5)), title, colour))
    gates = []
    for part in challenges.parts_of(obj):
        kind = str(part.get("s3_part", "")).strip().lower()
        if kind not in challenges.PARTS:
            continue
        pkind = challenges.PARTS[kind]["kind"]
        if kind == "gate":
            gates.append(part)
            continue
        if pkind == "box":
            half = challenges.main_half(part) if part.type == "EMPTY" else Vector(part.dimensions) * 0.5
            dim = 0.45 if kind == "boundary" else 0.8
            matrix = _rigid(part)
            lines.append((with_alpha(colour, dim), 2.0, box_segments(matrix, half)))
            texts.append((part.matrix_world.translation, kind, with_alpha(colour, 0.8)))
        elif pkind == "marker":
            lines.append((colour, 3.0, arrow_segments(part.matrix_world.translation, _facing(part), 1.5)))
            texts.append((part.matrix_world.translation + Vector((0, 0, 0.3)), kind, colour))
        elif pkind == "camera" and part.type == "CAMERA":
            lines.append((colour, 2.0, frustum_segments(part)))
            lines.append((with_alpha(colour, 0.6), 1.5, [part.matrix_world.translation.copy(), obj.matrix_world.translation.copy()]))
            texts.append((part.matrix_world.translation, "camera", colour))
    for number, gate in enumerate(sorted(gates, key=lambda o: o.name), 1):
        half = challenges.main_half(gate) if gate.type == "EMPTY" else Vector(gate.dimensions) * 0.5
        matrix = _rigid(gate)
        lines.append((colour, 2.0, box_segments(matrix, half)))
        texts.append((gate.matrix_world.translation, str(number), colour))


def _bound_index(i):
    """Our unit-corner index -> Blender bound_box index."""
    return _BOUND[(i & 1, (i >> 1) & 1, (i >> 2) & 1)]


def _bound_box_segments(obj):
    corners = [obj.matrix_world @ Vector(c) for c in obj.bound_box]
    out = []
    for a, b in _BOX_EDGES:
        out += [corners[_bound_index(a)], corners[_bound_index(b)]]
    return out


def _rigid(obj):
    """The object's world matrix without scale (the box's half sizes carry it)."""
    world = obj.matrix_world
    return Matrix.LocRotScale(world.translation, world.to_quaternion(), Vector((1, 1, 1)))


_BOUND = {(0, 0, 0): 0, (0, 0, 1): 1, (0, 1, 1): 2, (0, 1, 0): 3, (1, 0, 0): 4, (1, 0, 1): 5, (1, 1, 1): 6, (1, 1, 0): 7}


def build(context):
    """Everything the overlay draws for the scene: {"lines": [...], "texts": [...], "rails": (yours, found) or None}.
    Never raises."""
    lines, texts = [], []
    try:
        scene = context.scene
        toggles = export_map.collection_restrictions(scene)
    except Exception:
        return {"lines": lines, "texts": texts, "rails": None}
    for obj in scene.objects:
        try:
            if obj.hide_viewport or not obj.visible_get():
                continue
            role = export_map.role_of(obj, toggles)
            if role == "ignore":
                continue
            if role == "spawn":
                pos = obj.matrix_world.translation.copy()
                default = bool(obj.get("s3_default"))
                lines.append((SPAWN, 4.0 if default else 2.5, arrow_segments(pos, _facing(obj), 1.8)))
                texts.append((pos + Vector((0, 0, 0.4)), "spawn (default)" if default else "spawn", SPAWN))
            elif role == "out_of_bounds" and obj.type != "EMPTY":
                lines.append((OOB, 2.0, _bound_box_segments(obj)))
            elif role == "challenge":
                challenge_batches(obj, lines, texts)
        except Exception:
            continue
    counts = None
    try:
        counts = rail_batches(context, lines)
    except Exception as error:
        if not _state["failed"]:
            _state["failed"] = True
            print("Skate 3 overlay (rails):", error)
    return {"lines": lines, "texts": texts, "rails": counts}


# ---- drawing (GPU)
_state = {"dirty": True, "data": None, "batches": None, "handles": [], "shader": None, "poly": False, "failed": False,
          "rails": {}}  # rails: each mesh's grind lines, kept until its geometry changes (export_map.preview_rails)


def mark_dirty(*args):
    """Blender's handlers: something in the scene changed (scene, depsgraph), or a file was loaded."""
    _state["dirty"] = True
    updates = getattr(args[1], "updates", None) if len(args) > 1 else None
    if updates is None:
        _state["rails"].clear()
        return
    shapes = set()
    for update in updates:
        if isinstance(update.id, bpy.types.Object):
            if update.is_updated_geometry:
                _state["rails"].pop(update.id.name, None)
        elif isinstance(update.id, (bpy.types.Mesh, bpy.types.Curve, bpy.types.MetaBall)):
            shapes.add(update.id.name)
    if shapes:  # every object that shows a changed mesh (linked duplicates)
        objects = getattr(args[0], "objects", None)
        for name in list(_state["rails"]):
            obj = objects.get(name) if objects is not None else None
            if obj is None or (obj.data is not None and obj.data.name in shapes):
                _state["rails"].pop(name, None)


def touch():
    """A setting of ours changed: draw again (the kept grind lines know which settings they were made with)."""
    _state["dirty"] = True


def rail_counts():
    """(your grind rails, the found ones) as last drawn, or None before the overlay has run."""
    data = _state["data"]
    return data.get("rails") if data else None


def _shader():
    if _state["shader"] is None:
        import gpu
        try:
            _state["shader"], _state["poly"] = gpu.shader.from_builtin("POLYLINE_UNIFORM_COLOR"), True
        except Exception:
            _state["shader"], _state["poly"] = gpu.shader.from_builtin("UNIFORM_COLOR"), False
    return _state["shader"]


def _refresh(context):
    if _state["dirty"] or _state["data"] is None:
        _state["data"] = build(context)
        _state["batches"] = None
        _state["dirty"] = False
    return _state["data"]


def draw_lines():
    try:
        import gpu
        from gpu_extras.batch import batch_for_shader
        context = bpy.context
        if not context.window_manager.s3ui_overlay or context.region is None:
            return
        data = _refresh(context)
        shader = _shader()
        if _state["batches"] is None:
            _state["batches"] = [(c, w, batch_for_shader(shader, "LINES", {"pos": [tuple(p) for p in pts]})) for c, w, pts in data["lines"] if pts]
        gpu.state.blend_set("ALPHA")
        gpu.state.depth_test_set("NONE")
        region = context.region
        for colour, width, batch in _state["batches"]:
            shader.bind()
            shader.uniform_float("color", colour)
            if _state["poly"]:
                shader.uniform_float("viewportSize", (region.width, region.height))
                shader.uniform_float("lineWidth", width)
            else:
                gpu.state.line_width_set(width)
            batch.draw(shader)
        gpu.state.line_width_set(1.0)
        gpu.state.blend_set("NONE")
    except Exception as error:
        if not _state["failed"]:
            _state["failed"] = True
            print("Skate 3 overlay (lines):", error)


def draw_text():
    try:
        import blf
        from bpy_extras.view3d_utils import location_3d_to_region_2d
        context = bpy.context
        if not context.window_manager.s3ui_overlay or context.region is None or context.region_data is None:
            return
        data = _refresh(context)
        blf.size(0, 13.0)
        for pos, text, colour in data["texts"]:
            p = location_3d_to_region_2d(context.region, context.region_data, pos)
            if p is not None:
                blf.position(0, p[0] + 4, p[1] + 4, 0)
                blf.color(0, *colour)
                blf.draw(0, text)
    except Exception as error:
        if not _state["failed"]:
            _state["failed"] = True
            print("Skate 3 overlay (text):", error)


def register():
    if bpy.app.background:
        return
    _state["handles"] = [bpy.types.SpaceView3D.draw_handler_add(draw_lines, (), "WINDOW", "POST_VIEW"),
                         bpy.types.SpaceView3D.draw_handler_add(draw_text, (), "WINDOW", "POST_PIXEL")]
    for handler in (bpy.app.handlers.depsgraph_update_post, bpy.app.handlers.load_post):
        if mark_dirty not in handler:
            handler.append(mark_dirty)


def unregister():
    for handle in _state["handles"]:
        bpy.types.SpaceView3D.draw_handler_remove(handle, "WINDOW")
    _state["handles"] = []
    for handler in (bpy.app.handlers.depsgraph_update_post, bpy.app.handlers.load_post):
        if mark_dirty in handler:
            handler.remove(mark_dirty)
    _state.update(dirty=True, data=None, batches=None, shader=None)
    _state["rails"].clear()
