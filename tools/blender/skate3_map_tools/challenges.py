# SPDX-License-Identifier: GPL-3.0-only
"""The challenge box table (research/CUSTOM_MAPS.md) and the code that builds challenges from it.

One table (TYPES) describes every type: its colour, whether the main object is a box or a curve, its parts and its settings.
The panels, the overlay, the checks and the "Add Challenge" menu are all driven from it.
"""
import math

import bpy
from mathutils import Euler, Matrix, Vector

from . import export_map

# ---- the pieces
# A part's `kind`: "box" (a CUBE empty, half sizes in its scale), "marker" (an arrow, local +Y = facing), "camera".
PARTS = {
    "boundary": {"label": "Boundary", "kind": "box", "desc": "The area the players must stay inside."},
    "start": {"label": "Start", "kind": "marker", "desc": "Where a player starts (local +Y is the way they face)."},
    "wait": {"label": "Wait", "kind": "marker", "desc": "Where players wait for their turn."},
    "spot": {"label": "Spot", "kind": "box", "desc": "A box where tricks score."},
    "gate": {"label": "Gate", "kind": "box", "desc": "A checkpoint box; name order is gate order."},
}


def _s(key, label, kind, default, lo, hi, desc):
    return {"key": key, "label": label, "type": kind, "default": default, "min": lo, "max": hi, "desc": desc}


# ---- turn times: seconds in the file (the game's TimeLimit), minutes.seconds in the panel (the game's timer shows 1:05)
MAX_TIME = 99 * 60 + 59


def seconds_from_clock(value):
    """Minutes.seconds as typed (1.05 = 1 min 5 s) to whole seconds; a seconds part of 60 or more carries into the minutes
    (1.75 = 2:15). At least 1 second, at most 99:59."""
    value = max(0.0, float(value))
    minutes = int(math.floor(value + 1e-6))
    seconds = int(round((value - minutes) * 100.0))
    return max(1, min(MAX_TIME, minutes * 60 + seconds))


def clock_from_seconds(seconds):
    """Whole seconds to minutes.seconds (65 -> 1.05)."""
    seconds = max(0, int(round(float(seconds))))
    return seconds // 60 + (seconds % 60) / 100.0


def seconds_or_none(value):
    """A stored time (seconds, as the file holds it: a number or its text) as whole seconds, or None when it is not one the
    game uses (under 1 s, as custom_party_play.hpp custom_turn_time)."""
    try:
        seconds = float(value)
    except (TypeError, ValueError):
        return None
    return int(round(seconds)) if math.isfinite(seconds) and seconds >= 1.0 else None


def time_text(seconds):
    """What the game's timer shows at the start of a turn: 1:05, or 20 under a minute."""
    seconds = max(0, int(round(float(seconds))))
    return "%d:%02d" % (seconds // 60, seconds % 60) if seconds >= 60 else "%d" % seconds


# Every setting there is. A type lists the keys it uses (with an optional default of its own and "required").
SETTINGS = {s["key"]: s for s in (
    _s("title", "Title", "text", "", None, None, "Shown in the Party Play and online lists and in the HUD."),
    _s("description", "Description", "text", "", None, None, "Shown with the title."),
    # Stored as seconds (the game's TimeLimit), typed and shown as minutes.seconds like the game's own timer (see time_text).
    _s("time_limit", "Turn Time (min.sec)", "time", 15, 1, MAX_TIME,
       "How long a turn lasts, typed like the game's timer reads: minutes, a point, then seconds. "
       "1.05 is 1:05 (Megapark's Session Spot), 0.20 is 20 seconds, 2 is 2:00"),
    _s("gate_spacing", "Gate Spacing (m)", "float", 10.0, 2.0, 500.0, "Metres between the generated gates."),
)}
COMMON_SETTINGS = ("title", "description")


def _t(key, label, colour, main, desc, parts, settings):
    return {"key": key, "label": label, "colour": colour, "main": main, "desc": desc,
            "parts": [dict(PARTS[p[0]], part=p[0], required=p[1], create=p[2], multiple=len(p) > 3 and p[3]) for p in parts],
            "settings": [{"key": s[0], "default": s[1] if len(s) > 1 and s[1] is not None else SETTINGS[s[0]]["default"],
                          "required": len(s) > 2 and s[2]} for s in settings]}


# Party Play and online games only (the user, 2026-11-27: "change the challenges that blender plugin has too to be party play and
# online challenges we dont care for the story at all"): the types the game's Party Play and online games run (Spot Battle and
# Session Spot, S.K.A.T.E., Hall of Meat, 1-Up), played by players taking turns, in Party Play and in an online game between
# Community Edition players. Own the Lot and Death Race are not Party Play / online games in the port yet
# (export_map.REMOVED_CHALLENGE_TYPES).
# A Session Spot is the game's other kind of spot (the user, 2026-11-28: "theres 2 kinds of spots in skate 3 a session spot and a
# spot battle, we need both"): a Spot Battle whose record has CumulativeScoring on, so a turn's score is everything landed in the
# spot before the time runs out, not the best line (retail: Megapark, Rosalita Park, research/CUSTOM_MAPS.md "Session Spots").
# Every type has a turn time ("they need the ability to set the time"); the defaults are the retail games' own (Spot Battle,
# S.K.A.T.E. and Hall of Meat 15 s; Session Spots 20 to 65 s, most 25 or 30).
TYPES = [
    _t("skate", "S.K.A.T.E.", (0.4, 0.7, 1.0), "box", "Players take turns setting a trick; a miss of a set trick earns a letter.",
       [("start", True, True), ("wait", False, False)], [("time_limit", 15)]),
    _t("own_the_spot", "Spot Battle", (1.0, 0.75, 0.1), "box", "Players take turns; a turn scores its best line landed in the spot.",
       [("boundary", False, True), ("start", True, True)], [("time_limit", 15)]),
    _t("session_spot", "Session Spot", (1.0, 0.5, 0.0), "box", "Players take turns; a turn scores everything landed in the spot until the time runs out.",
       [("boundary", False, True), ("start", True, True)], [("time_limit", 30)]),
    _t("one_up", "1-Up", (0.3, 0.9, 0.3), "box", "Players take turns beating each other's score.",
       [("start", True, True, True), ("wait", False, False)], [("time_limit", 25, True)]),
    _t("hall_of_meat", "Hall of Meat", (0.9, 0.2, 0.2), "box", "Players take turns bailing from the start; the biggest bail wins (the box marks the place).",
       [("start", True, True)], [("time_limit", 15)]),
]
BY_KEY = {t["key"]: t for t in TYPES}
# Story (career) types the add-on no longer makes: a box of one of them from an older map is reported by the checks and left
# out of the export.
REMOVED_TYPES = export_map.REMOVED_CHALLENGE_TYPES
ALL_PART_KEYS = tuple(PARTS)
MAX_GATES = 12  # a Death Race runs on a retail race's records: 11 gates and the finish
GENERATED = "s3_generated"


def type_info(key):
    return BY_KEY.get(str(key or "").strip().lower())


def setting_default(type_key, key):
    info = type_info(type_key)
    if info:
        for s in info["settings"]:
            if s["key"] == key:
                return s["default"]
    return SETTINGS[key]["default"]


def role(obj):
    return str(obj.get("s3_role", "") or "").strip().lower()


def challenge_root(obj):
    """The challenge object an object belongs to (itself, or the nearest challenge parent), or None."""
    while obj is not None:
        if role(obj) == "challenge":
            return obj
        obj = obj.parent
    return None


def parts_of(challenge):
    """Every descendant with the role challenge_part, name order."""
    out = []

    def walk(o):
        for c in o.children:
            if role(c) == "challenge_part":
                out.append(c)
            walk(c)
    walk(challenge)
    return sorted(out, key=lambda o: o.name)


# ---- building
def _collection(context, near=None):
    if near is not None and near.users_collection:
        return near.users_collection[0]
    return context.collection or context.scene.collection


def _activate(context, obj):
    for o in list(context.view_layer.objects):
        if o.select_get():
            o.select_set(False)
    obj.select_set(True)
    context.view_layer.objects.active = obj


def route_points(obj):
    """The first spline of a curve as world-space points."""
    for line, _closed in export_map.sample_curve(obj):
        return list(line)
    return []


def poly_curve(context, name, local_points, location):
    curve = bpy.data.curves.new(name, "CURVE")
    curve.dimensions = "3D"
    spline = curve.splines.new("POLY")
    spline.points.add(len(local_points) - 1)
    for p, co in zip(spline.points, local_points):
        p.co = (co[0], co[1], co[2], 1.0)
    obj = bpy.data.objects.new(name, curve)
    obj.location = location
    _collection(context).objects.link(obj)
    return obj


def _yaw_facing(direction):
    """Rotation about Z that turns local +Y towards `direction` (its XY part)."""
    return math.atan2(-direction.x, direction.y) if (direction.x or direction.y) else 0.0


def main_half(main):
    """Half sizes (world metres, along the object's own axes) of a box challenge or part."""
    scale = main.matrix_world.to_scale()
    size = main.empty_display_size if main.type == "EMPTY" else 1.0
    return Vector((abs(scale.x) * size, abs(scale.y) * size, abs(scale.z) * size))


def _part_placement(main, part, index):
    """(location, yaw or rotation Euler, half size or None) in world space for a default part of `main`."""
    pos = main.matrix_world.translation.copy()
    yaw = main.matrix_world.to_euler().z
    rot = Matrix.Rotation(yaw, 3, "Z")
    if main.type == "CURVE":
        pts = route_points(main)
        if pts and len(pts) > 1:
            return pts[0] + Vector((index * 2.0, 0, 0)), Euler((0, 0, _yaw_facing(pts[1] - pts[0]))), None
        return pos, Euler((0, 0, 0)), None
    half = main_half(main)
    ground = pos.z - half.z
    if part == "boundary":
        grown = Vector((half.x + 10.0, half.y + 10.0, half.z + 5.0))
        return Vector((pos.x, pos.y, ground + grown.z)), Euler((0, 0, yaw)), grown
    if part in {"spot", "gate"}:
        return pos + Vector((index * 2.0, 0, 0)), Euler((0, 0, yaw)), Vector((3, 3, 1.5))
    if part == "wait":
        return Vector((pos.x, pos.y, ground)) + rot @ Vector((half.x + 4.0 + index * 2.0, 0, 0)), Euler((0, 0, yaw)), None
    # start
    return Vector((pos.x, pos.y, ground)) + rot @ Vector((index * 2.0, -(half.y + 6.0), 0)), Euler((0, 0, yaw)), None


def add_part(context, main, part, name=None):
    """Creates a part of `main` (a child that keeps its world placement). Returns the new object."""
    info = PARTS[part]
    context.view_layer.update()
    index = sum(1 for c in parts_of(main) if c.get("s3_part") == part)
    location, rotation, half = _part_placement(main, part, index)
    name = name or "%s.%s" % (main.name, info["label"])
    if info["kind"] == "camera":
        obj = bpy.data.objects.new(name, bpy.data.cameras.new(name))
    else:
        obj = bpy.data.objects.new(name, None)
        if info["kind"] == "box":
            obj.empty_display_type, obj.empty_display_size = "CUBE", 1.0
            obj.scale = half or Vector((3, 3, 1.5))
        else:
            obj.empty_display_type, obj.empty_display_size = "SINGLE_ARROW", 1.5
    obj.location = location
    obj.rotation_euler = rotation
    _collection(context, main).objects.link(obj)
    obj["s3_role"] = "challenge_part"
    obj["s3_part"] = part
    obj.parent = main
    obj.matrix_parent_inverse = main.matrix_world.inverted()
    return obj


_BOX_HALF = {"own_the_spot": (3.0, 3.0, 1.5), "session_spot": (3.0, 3.0, 1.5)}
_ROUTE = {"death_race": [(0, 0, 0), (0, 25, 0), (20, 45, 0), (20, 70, 0), (0, 90, 0)]}


def create_challenge(context, key):
    """A new challenge of type `key` at the 3D cursor, with its default settings and parts. Returns the main object."""
    info = BY_KEY[key]
    cursor = context.scene.cursor.location.copy()
    name = info["label"].replace(" ", "").replace(".", "").replace("-", "")
    if info["main"] == "curve":
        main = poly_curve(context, name, _ROUTE[key], cursor)
    else:
        half = Vector(_BOX_HALF.get(key, (10.0, 10.0, 4.0)))
        main = bpy.data.objects.new(name, None)
        main.empty_display_type, main.empty_display_size = "CUBE", 1.0
        main.scale = half
        main.location = cursor + Vector((0, 0, half.z))
        _collection(context).objects.link(main)
    main["s3_role"] = "challenge"
    main["s3_challenge"] = key
    main["s3_title"] = info["label"]
    main["s3_description"] = ""
    for s in info["settings"]:
        main["s3_" + s["key"]] = s["default"]
    context.view_layer.update()
    for p in info["parts"]:
        if p["create"]:
            add_part(context, main, p["part"])
    if key == "death_race":
        generate_gates(context, main)
    _activate(context, main)
    return main


def generate_gates(context, curve_obj):
    """Gate boxes every s3_gate_spacing metres along the curve, across it. Replaces the generated gates only."""
    context.view_layer.update()
    for child in list(curve_obj.children):
        if child.get(GENERATED):
            bpy.data.objects.remove(child, do_unlink=True)
    try:
        spacing = float(curve_obj.get("s3_gate_spacing", SETTINGS["gate_spacing"]["default"]))
    except (TypeError, ValueError):
        spacing = SETTINGS["gate_spacing"]["default"]
    spacing = max(2.0, spacing)
    pts = route_points(curve_obj)
    made = []
    if len(pts) < 2:
        return made
    inverse = curve_obj.matrix_world.inverted()
    # evenly spaced, the last one on the line's end (it is the finish); the game's races hold at most MAX_GATES
    total = sum((pts[i + 1] - pts[i]).length for i in range(len(pts) - 1))
    count = max(1, min(MAX_GATES, int(round(total / spacing))))
    targets = [total * (k + 1) / count for k in range(count)]
    walked, seg = 0.0, 0
    while seg < len(pts) - 1 and len(made) < len(targets):
        target = targets[len(made)]
        a, b = pts[seg], pts[seg + 1]
        length = (b - a).length
        if length <= 1e-6:
            seg += 1
            continue
        if walked + length >= target - 1e-4:
            t = min(1.0, max(0.0, (target - walked) / length))
            at, tangent = a.lerp(b, t), (b - a)
            gate = bpy.data.objects.new("%s.Gate.%03d" % (curve_obj.name, len(made) + 1), None)
            gate.empty_display_type, gate.empty_display_size = "CUBE", 1.0
            gate.scale = Vector((4.0, 0.75, 2.5))
            gate.location = Vector((at.x, at.y, at.z + 2.5))
            gate.rotation_euler = Euler((0, 0, _yaw_facing(tangent)))
            _collection(context, curve_obj).objects.link(gate)
            gate["s3_role"] = "challenge_part"
            gate["s3_part"] = "gate"
            gate[GENERATED] = True
            gate.parent = curve_obj
            gate.matrix_parent_inverse = curve_obj.matrix_world.inverted()
            made.append(gate)
        else:
            walked += length
            seg += 1
    return made


def select_challenge(context, obj):
    root = challenge_root(obj)
    if root is None:
        return []
    group = [root] + parts_of(root)
    for o in context.view_layer.objects:
        if o.select_get():
            o.select_set(False)
    for o in group:
        if o.name in context.view_layer.objects:
            o.select_set(True)
    context.view_layer.objects.active = root
    return group
