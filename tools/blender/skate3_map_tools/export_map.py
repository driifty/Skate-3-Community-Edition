# SPDX-License-Identifier: GPL-3.0-only
"""Skate 3 Community Edition: writes a .blend scene as a map the game loads (research/CUSTOM_MAPS.md).

The game runs this itself, in the background, whenever a map's .blend is newer than its cache:

    blender -b <map.blend> --python export_map.py -- <out.s3cm>

It is also the add-on's "Check My Map" back end (import export_map; export_map.collect(...)). It needs only what a plain
Blender has (no add-on registered), so every setting it reads is an ordinary custom property:

  Scene      s3_title          the map's name in the game's lists (default: the file's name)
             s3_sky            the retail world whose sky, sun and exposure the map borrows ("University", "DownTown",
                               "Industrial", ...; default "University")
             s3_auto_grind     off: no grind lines are found on the geometry (default on); s3_auto_grind_angle (30) and
                               s3_auto_grind_min_length (0.75) tune it
  Object     s3_role           "" / "both" (drawn and solid: the default for meshes), "visual" (drawn, not solid),
                               "collision" (solid, not drawn), "out_of_bounds" (not drawn; touching it respawns the
                               skater), "grind" (a curve or a mesh whose edges are rails), "spawn" (an empty; its
                               local +Y is the way the skater faces), "challenge" (a challenge box) and
                               "challenge_part" (a child of one: its s3_part says what it is), "picture" (a camera:
                               the Map Picture camera the game draws the map's thumbnail from when it packs the map), "ignore"
             (no property)     Blender's own restriction toggles (the Outliner's columns) on an object or its
                               collection: camera off = not drawn in the game (solid only), arrow off = not solid
                               (drawn only), both off or monitor off = left out; an unticked collection is left out
             (a curve)         every curve is a grind spline; a bevelled or extruded one is drawn and solid as well
                               (by the same toggles), with its rail along the top of the tube. Not a rail: a curve
                               whose s3_role is both (scenery), a challenge's route, and a curve that is only the
                               bevel or taper shape of another one
             s3_auto_grind     off / on: the auto-spliner for this mesh (default: on unless it has marked edges)
             s3_grind_type     "rail", "ledge" or "coping" (for the checks and the editor's colours)
             s3_default        on a spawn: the one the map starts at
             s3_*              anything else is passed to the game as text (the challenge boxes' settings)
  Material   s3_surface        "concrete", "asphalt", "wood", "metal", "grass", ... (SURFACES below)
             s3_alpha          "opaque", "clip" or "blend" (default: from the material, see Alpha below)
  Mesh       an edge attribute "s3_grind" (boolean): the edges that are grind rails
             a UV map called "Lightmap": the second UV set for baked lighting
  Node       an Image Texture node labelled "Lightmap" in a material: its baked lighting image
  Alpha      a Principled BSDF's Alpha: a value below 1 = see-through at that opacity (glass), with or without an image on
             Base Color; an image's alpha plugged in = a cut-out, or see-through with soft edges when the material's
             Settings > Render Method is Blended; Alpha 0 = never drawn (a collision-only helper). Transmission Weight above 0
             with Alpha left at 1 is see-through too (opacity 1 - 0.85 x weight)
  Emission   a Principled BSDF with Emission Strength > 0 and a colour (or an image on Emission Color): the material glows in
             the game (the retail lit signs' program) and each object using it is a light for the Graphics Overhaul's night
             lamps, with a halo in its colour around it (GLOW)
  Light      a Blender point / spot / area light lights the game as it is set: its colour, Power, Radius, Spot Size / Blend,
             the area's shape and size and Eevee's Custom Distance (LITE, LITX); s3_night_only on: lit only at night, with the
             Graphics Overhaul's street lamps (default: day and night). A sun is left out, and so is a light hidden in the
             viewport (the eye, its own or its collection's) or off for rendering: the game lights as the viewport shows

Coordinates: Blender is Z up, the game Y up, both right handed: (x, y, z) -> (x, z, -y). Metres in both.
The file is little endian: "S3CM", version, chunk count, then chunks {4-char tag, size, payload} (see write()).
"""
import math
import os
import struct
import sys
import zlib

import bpy
from mathutils import Matrix, Vector
from mathutils import geometry as mu_geometry

try:
    import numpy as np
except ImportError:  # every Blender build ships numpy; kept so the failure is a clear message
    np = None

FORMAT_VERSION = 1

# Surface names a material may carry. The game maps each name to the retail physics type and the wheel / grind / landing
# sound of that kind of ground through its own tables (db.big), so nothing here is a retail number.
SURFACES = (
    "concrete", "concrete_rough", "asphalt", "asphalt_rough", "brick", "tile", "wood", "wood_ramp", "metal", "metal_grate",
    "glass", "plastic", "grass", "dirt", "sand", "gravel", "water", "stairs", "slippery",
)
ROLES = ("both", "visual", "collision", "out_of_bounds", "grind", "spawn", "challenge", "challenge_part", "picture", "ignore")
# Challenge types custom maps no longer have (the add-on makes Party Play / online types only, 2026-11-27): the story (career)
# ones, and Own the Lot / Death Race, which the port's Party Play and online games do not run. An older map's boxes of these and
# their parts are left out of the export (challenges.py REMOVED_TYPES, checks.py says so).
REMOVED_CHALLENGE_TYPES = {"photo": "Photo", "film": "Film", "follow_the_leader": "Follow the Leader",
                           "street_contest": "Street Contest", "tranny_contest": "Tranny Contest",
                           "own_the_lot": "Own the Lot", "death_race": "Death Race"}


def story_challenge(obj):
    """True for a challenge box of a removed story type, or a part of one."""
    while obj is not None:
        if str(obj.get("s3_role", "") or "").strip().lower() == "challenge":
            return str(obj.get("s3_challenge", "") or "").strip().lower() in REMOVED_CHALLENGE_TYPES
        obj = obj.parent
    return False
GEOMETRY_TYPES = {"MESH", "SURFACE", "FONT", "META"}  # drawn and solid by default (a curve is a rail first)
GRIND_ATTRIBUTE = "s3_grind"
LIGHTMAP_NAMES = ("lightmap", "light_map", "uvmap_lightmap", "lightmapuv")
MAX_TEXTURE_SIZE = 4096


def to_game(v):
    """A Blender world-space vector in the game's axes."""
    return (v[0], v[2], -v[1])


def collection_restrictions(scene):
    """{collection name: (not rendered, not selectable, disabled in viewports)} for every collection of the scene, with
    the toggles of the collections above it. Under the key None: the names of the curves that are only the cross-section
    or the taper of another curve (they are no rails)."""
    out = {}

    def walk(collection, render, select, viewport):
        render = render or bool(collection.hide_render)
        select = select or bool(collection.hide_select)
        viewport = viewport or bool(collection.hide_viewport)
        out[collection.name_full] = (render, select, viewport)
        for child in collection.children:
            walk(child, render, select, viewport)

    walk(scene.collection, False, False, False)
    profiles = set()
    for curve in bpy.data.curves:
        for helper in (getattr(curve, "bevel_object", None), getattr(curve, "taper_object", None)):
            if helper is not None:
                profiles.add(helper.name)
    out[None] = profiles
    return out


def restrictions(obj, cache=None):
    """(not rendered, not selectable, disabled in viewports): the Outliner's restriction toggles of the object, or of
    every collection of the scene that holds it. `cache` is collection_restrictions(scene) when many objects are asked."""
    flags = cache if cache is not None else collection_restrictions(bpy.context.scene)
    held = [flags[c.name_full] for c in obj.users_collection if c.name_full in flags]

    def off(index, own):
        return bool(own) or (bool(held) and all(h[index] for h in held))

    return off(0, obj.hide_render), off(1, obj.hide_select), off(2, obj.hide_viewport)


def geometry_role(obj, cache=None):
    """Drawn and / or solid, from two of Blender's own restriction toggles (the Outliner's columns, no property of ours):
    the camera ("render") is "drawn in the game", the arrow ("selectable") is "solid in the game"."""
    no_render, no_select, _viewport = restrictions(obj, cache)
    if no_render and no_select:
        return "ignore"
    if no_render:
        return "collision"
    if no_select:
        return "visual"
    return "both"


def role_of(obj, cache=None):
    role = str(obj.get("s3_role", "") or "").strip().lower()
    if role in ROLES and role != "both":
        return role  # said outright
    if obj.type in GEOMETRY_TYPES:
        return geometry_role(obj, cache)
    if obj.type == "CURVE":
        # any curve is a grind spline (a bevelled or extruded one is drawn and solid as well: curve_geometry_role). Only a
        # curve said to be scenery (s3_role = both) is its geometry and no rail, and one that is just the cross-section or
        # the taper of another curve is nothing at all
        if role == "both":
            return geometry_role(obj, cache)
        flags = cache if cache is not None else collection_restrictions(bpy.context.scene)
        return "ignore" if obj.name in flags.get(None, ()) else "grind"
    return "ignore"


def curve_has_geometry(obj):
    data = obj.data
    return data.bevel_depth != 0.0 or data.extrude != 0.0 or data.bevel_object is not None


def curve_geometry_role(obj, cache=None):
    """What the tube / ribbon of a grind curve is: drawn and solid by the restriction toggles ("ignore" with both off:
    a rail only), and "ignore" for a bare curve."""
    if not curve_has_geometry(obj):
        return "ignore"
    return geometry_role(obj, cache)


def curve_lift(obj):
    """How far above its spline the top of a curve's own geometry is (world metres): the rail of a bevelled curve runs
    along the top of the tube, not through its middle."""
    if not curve_has_geometry(obj):
        return 0.0
    data = obj.data
    scale = max(abs(s) for s in obj.matrix_world.to_scale())
    lift = abs(data.bevel_depth) + abs(data.extrude)
    if data.bevel_object is not None:  # a profile curve: its own height above its origin
        profile = data.bevel_object
        lift = max(lift, max(abs(c[1]) for c in profile.bound_box) * max(abs(s) for s in profile.scale))
    return lift * scale


def switch_of(value):
    """A custom property as an on / off switch: True, False, or None when it is not set."""
    if value is None:
        return None
    if isinstance(value, str):
        text = value.strip().lower()
        if text in {"", "default", "auto"}:
            return None
        return text not in {"0", "off", "false", "no"}
    return bool(value)


# ---- the auto-spliner: grind lines found on the solid geometry itself
NO_GRIND_SURFACES = {"stairs", "grass", "dirt", "sand", "gravel", "water"}
AUTO_GRIND_ANGLE = 30.0       # degrees between two faces for their shared edge to count as an edge
AUTO_GRIND_MIN_LENGTH = 0.75  # metres: shorter lines are dropped
AUTO_GRIND_BEND = 35.0        # degrees: a line is cut where it turns more than this
AUTO_GRIND_BAR = 0.15         # metres: a part no thicker than this around its long axis is a bar (a rail)
AUTO_GRIND_PAIR = 0.2         # metres: two lines closer than this, side by side, become one down their middle
AUTO_GRIND_NEAR = 0.25        # metres: an auto line this close to a rail of the author's, all along, is left out


def _components(count, edges):
    """The connected parts of a mesh: arrays of vertex indices."""
    parent = list(range(count))

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    for a, b in edges.tolist():
        ra, rb = find(a), find(b)
        if ra != rb:
            parent[ra] = rb
    groups = {}
    for i in range(count):
        groups.setdefault(find(i), []).append(i)
    return [np.array(g, dtype=np.int64) for g in groups.values()]


def _bar_line(points, min_length):
    """The line along the top of a bar-shaped part (a straight rail, a beam), or None when the part is not one."""
    centre = points.mean(axis=0)
    q = points - centre
    _values, vectors = np.linalg.eigh(q.T @ q)
    axis = vectors[:, 2]
    along = q @ axis
    if along.max() - along.min() < min_length or abs(axis[2]) > 0.75:  # too short, or a post
        return None
    side = q - np.outer(along, axis)
    if np.sqrt((side * side).sum(axis=1)).max() > AUTO_GRIND_BAR:
        return None
    if np.ptp(q @ vectors[:, 0]) < 0.005:  # a flat strip (a painted line, a decal) has no top to grind
        return None
    up = np.array([0.0, 0.0, 1.0]) - axis * axis[2]
    up /= np.linalg.norm(up)
    top = (side @ up).max()
    return [centre + axis * along.min() + up * top, centre + axis * along.max() + up * top]


def _split_at_bends(points, closed, degrees):
    """A chain of points cut where it turns sharply; a closed one starts at a corner (a smooth loop stays whole)."""
    limit = math.cos(math.radians(degrees))

    def direction(a, b):
        d = b - a
        length = float(np.linalg.norm(d))
        return d / length if length > 1e-9 else None

    def straight(a, b, c):
        d0, d1 = direction(a, b), direction(b, c)
        return d0 is not None and d1 is not None and float(d0 @ d1) >= limit

    count = len(points)
    if count < 2:
        return []
    if closed:
        start = next((i for i in range(count) if not straight(points[i - 1], points[i], points[(i + 1) % count])), None)
        if start is None:
            return [list(points) + [points[0]]]
        points = [points[(start + k) % count] for k in range(count)] + [points[start]]
    out, piece = [], [points[0], points[1]]
    for k in range(2, len(points)):
        if straight(piece[-2], piece[-1], points[k]):
            piece.append(points[k])
        else:
            out.append(piece)
            piece = [piece[-1], points[k]]
    out.append(piece)
    return out


def _line_length(points):
    return sum(float(np.linalg.norm(b - a)) for a, b in zip(points, points[1:]))


def _nearest_on_line(p, line):
    """(the nearest point of a polyline to p, its distance)."""
    best, best_d = line[0], float("inf")
    for a, b in zip(line, line[1:]):
        ab = b - a
        denominator = float(ab @ ab)
        t = 0.0 if denominator < 1e-12 else min(1.0, max(0.0, float((p - a) @ ab) / denominator))
        q = a + ab * t
        d = float(np.linalg.norm(p - q))
        if d < best_d:
            best, best_d = q, d
    return best, best_d


def _merge_pairs(lines, gap):
    """Two lines that run side by side closer than `gap` (the two top edges of a thin wall or a square bar) become one
    down their middle."""
    out, used = [], set()
    for i, a in enumerate(lines):
        if i in used:
            continue
        partner = None
        for j in range(i + 1, len(lines)):
            if j in used:
                continue
            b = lines[j]
            if all(_nearest_on_line(p, b)[1] <= gap for p in a) and all(_nearest_on_line(p, a)[1] <= gap for p in b):
                partner = j
                break
        if partner is None:
            out.append(a)
        else:
            used.add(partner)
            out.append([(p + _nearest_on_line(p, lines[partner])[0]) * 0.5 for p in a])
    return out


def auto_grind_lines(mesh, world_positions, m3, t3, normal_matrix, slot_surfaces, angle=AUTO_GRIND_ANGLE, min_length=AUTO_GRIND_MIN_LENGTH):
    """Grind lines found on a solid mesh, as lists of world points (Blender axes, Z up):
      - a bar-shaped part (a straight rail or beam, whatever its cross-section): one line along its top;
      - an edge where the surface turns by `angle` degrees or more, outward, with the open side up: the edges of ledges,
        kerbs, benches and wall tops, the lip of a ramp. Chains of such edges are cut at corners; two that run side by
        side on something thin become one.
    Stairs and soft ground (the material's surface) get none, nor do edges on the outline of an open mesh."""
    polygon_count, edge_count = len(mesh.polygons), len(mesh.edges)
    if polygon_count == 0 or edge_count == 0:
        return []
    v = world_positions
    edges = np.empty(edge_count * 2, dtype=np.int32)
    mesh.edges.foreach_get("vertices", edges)
    edges = edges.reshape(-1, 2)
    lines = []
    in_bar = np.zeros(len(v), dtype=bool)
    for part in _components(len(v), edges):
        if len(part) < 4:
            continue
        line = _bar_line(v[part], min_length)
        if line is not None:
            in_bar[part] = True
            lines.append(line)
    # every edge with exactly two faces, and those two faces
    loop_total = np.empty(polygon_count, dtype=np.int32)
    mesh.polygons.foreach_get("loop_total", loop_total)
    normals = np.empty(polygon_count * 3, dtype=np.float32)
    mesh.polygons.foreach_get("normal", normals)
    centres = np.empty(polygon_count * 3, dtype=np.float32)
    mesh.polygons.foreach_get("center", centres)
    slots = np.empty(polygon_count, dtype=np.int32)
    mesh.polygons.foreach_get("material_index", slots)
    loop_edge = np.empty(len(mesh.loops), dtype=np.int32)
    mesh.loops.foreach_get("edge_index", loop_edge)
    loop_polygon = np.repeat(np.arange(polygon_count, dtype=np.int64), loop_total)
    if len(loop_polygon) != len(loop_edge):
        return lines
    uses = np.bincount(loop_edge, minlength=edge_count)
    order = np.argsort(loop_edge, kind="stable")
    first = np.cumsum(uses) - uses
    two = np.nonzero(uses == 2)[0]
    if len(two) == 0:
        return lines
    p1, p2 = loop_polygon[order[first[two]]], loop_polygon[order[first[two] + 1]]
    n = normals.reshape(-1, 3).astype(np.float64) @ normal_matrix.T
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    c = centres.reshape(-1, 3).astype(np.float64) @ m3.T + t3
    a, b = v[edges[two, 0]], v[edges[two, 1]]
    d = b - a
    length = np.linalg.norm(d, axis=1)
    d = d / np.maximum(length, 1e-12)[:, None]
    n1, n2 = n[p1], n[p2]
    bisector = n1 + n2
    bisector /= np.maximum(np.linalg.norm(bisector, axis=1, keepdims=True), 1e-12)
    soft = np.array([s in NO_GRIND_SURFACES for s in slot_surfaces] or [False], dtype=bool)
    slot1, slot2 = np.minimum(slots[p1], len(soft) - 1), np.minimum(slots[p2], len(soft) - 1)
    keep = ((n1 * n2).sum(axis=1) <= math.cos(math.radians(angle)))          # the surface turns
    keep &= ((c[p2] - (a + b) * 0.5) * n1).sum(axis=1) < -1e-5               # outward (a convex edge)
    keep &= bisector[:, 2] >= 0.35                                            # its open side is up
    keep &= np.abs(d[:, 2]) <= 0.75                                           # not a line up a wall
    keep &= length > 1e-4
    keep &= ~(soft[slot1] | soft[slot2])
    found = edges[two][keep]
    found = found[~(in_bar[found[:, 0]] & in_bar[found[:, 1]])]
    pieces = []
    for chain, closed in chains(found):
        pieces.extend(_split_at_bends([v[i] for i in chain], closed, AUTO_GRIND_BEND))
    pieces = [p for p in pieces if _line_length(p) >= min_length]
    lines.extend(_merge_pairs(pieces, AUTO_GRIND_PAIR))
    return lines


def auto_settings(scene):
    """(on, the angle in degrees, the shortest line in metres): the auto-spliner's settings of a scene."""
    def number(key, default, low, high):
        try:
            value = float(scene.get(key, default) or default)
        except (TypeError, ValueError):
            value = default
        return min(high, max(low, value))

    return (switch_of(scene.get("s3_auto_grind")) is not False, number("s3_auto_grind_angle", AUTO_GRIND_ANGLE, 5.0, 89.0),
            number("s3_auto_grind_min_length", AUTO_GRIND_MIN_LENGTH, 0.1, 100.0))


def surface_of(material):
    surface = str(material.get("s3_surface", "concrete") or "concrete").strip().lower() if material else "concrete"
    return surface if surface in SURFACES else "concrete"


def marked_edges(mesh):
    """The edges of a mesh flagged s3_grind ([n, 2] vertex indices), or None when it has no such attribute."""
    attribute = mesh.attributes.get(GRIND_ATTRIBUTE)
    if attribute is None or attribute.domain != "EDGE" or attribute.data_type != "BOOLEAN" or len(attribute.data) != len(mesh.edges):
        return None
    flags = np.zeros(len(mesh.edges), dtype=bool)
    attribute.data.foreach_get("value", flags)
    edges = np.empty(len(mesh.edges) * 2, dtype=np.int32)
    mesh.edges.foreach_get("vertices", edges)
    return edges.reshape(-1, 2)[flags]


def world_arrays(matrix):
    """A 4x4 world matrix as (its 3x3 part, its translation), float64."""
    m3 = np.array([[matrix[r][c] for c in range(3)] for r in range(3)], dtype=np.float64)
    t3 = np.array([matrix[r][3] for r in range(3)], dtype=np.float64)
    return m3, t3


def curve_rails(obj):
    """The rails of a grind curve, one per spline, along the top of its own tube when it has one: {name, type, closed,
    points}, world points in Blender's axes."""
    lift = Vector((0.0, 0.0, curve_lift(obj)))
    kind = str(obj.get("s3_grind_type", "rail") or "rail")
    return [{"name": obj.name, "type": kind, "closed": closed, "points": [p + lift for p in line]} for line, closed in sample_curve(obj)]


def mesh_rails(obj, role, mesh, m3, t3, surfaces, auto_scene=True, angle=AUTO_GRIND_ANGLE, min_length=AUTO_GRIND_MIN_LENGTH, allow_auto=True):
    """(the rails the map's author put on a mesh, the lines the auto-spliner finds on it): lists of {name, type, closed,
    points}, world points in Blender's axes. The author's are the edges marked s3_grind, or every edge of a mesh whose
    role is grind. The auto-spliner runs on a solid mesh (never on a curve's tube: the curve is its rail) unless the mesh
    has marked edges or its s3_auto_grind says off; s3_auto_grind = on runs it beside the marked edges."""
    authored, auto = [], []
    vertex_count, edge_count = len(mesh.vertices), len(mesh.edges)
    if vertex_count == 0 or edge_count == 0:
        return authored, auto
    if role == "grind":  # a mesh whose every edge is a rail
        edges = np.empty(edge_count * 2, dtype=np.int32)
        mesh.edges.foreach_get("vertices", edges)
        edges = edges.reshape(-1, 2)
    else:
        edges = marked_edges(mesh)
    marked = edges is not None and len(edges) > 0
    switch = switch_of(obj.get("s3_auto_grind"))
    wanted = (allow_auto and role in {"both", "collision"} and obj.type != "CURVE"
              and (switch is True or (switch is None and auto_scene and not marked)))
    if not marked and not wanted:
        return authored, auto
    positions = np.empty(vertex_count * 3, dtype=np.float32)
    mesh.vertices.foreach_get("co", positions)
    world = positions.reshape(-1, 3).astype(np.float64) @ m3.T + t3
    if marked:
        kind = str(obj.get("s3_grind_type", "rail" if role == "grind" else "ledge") or "ledge")
        for line, closed in chains(edges):
            authored.append({"name": obj.name, "type": kind, "closed": closed, "points": [world[i] for i in line]})
    if wanted:
        normal_matrix = np.linalg.inv(m3).T if abs(np.linalg.det(m3)) > 1e-12 else m3
        for line in auto_grind_lines(mesh, world, m3, t3, normal_matrix, surfaces, angle, min_length):
            auto.append({"name": obj.name, "type": "auto", "closed": False, "points": line})
    return authored, auto


def drop_along(auto, authored, distance=AUTO_GRIND_NEAR):
    """The auto-spliner's lines without those that run along a rail the map's author made (a curve laid over a bar, the
    marked edges of a ledge)."""
    lines = []
    for rail in authored:
        points = [np.asarray(q, dtype=np.float64) for q in rail["points"]]
        if len(points) > 1:
            lines.append(points + [points[0]] if rail["closed"] else points)
    return [rail for rail in auto
            if not any(all(_nearest_on_line(np.asarray(q, dtype=np.float64), line)[1] <= distance for q in rail["points"]) for line in lines)]


def preview_rails(context=None, cache=None, visible_only=False, edit_limit=0):
    """The grind rails collect() would write and nothing else: (the author's, the auto-spliner's kept ones), lists of
    {name, type, closed, points} with world points in Blender's axes. It is what the add-on's overlay draws: `cache` (a
    dict the caller keeps, and empties of an object when its geometry changes) holds each mesh's lines between calls,
    `visible_only` leaves out what is hidden in the viewport, and a mesh in Edit Mode with more than `edit_limit` faces
    gets no auto lines while it is edited (0: no limit)."""
    if np is None:
        return [], []
    context = context or bpy.context
    scene = context.scene
    depsgraph = context.evaluated_depsgraph_get()
    toggles = collection_restrictions(scene)
    in_layer = {o.name for o in context.view_layer.objects}
    auto_scene, angle, min_length = auto_settings(scene)
    authored, auto = [], []
    for obj in scene.objects:
        if obj.name not in in_layer:
            continue
        role = role_of(obj, toggles)
        if role == "ignore" or restrictions(obj, toggles)[2] or (visible_only and not obj.visible_get()):
            continue
        if obj.type == "CURVE":
            if role == "grind":
                authored.extend(curve_rails(obj))
            continue
        if obj.type not in GEOMETRY_TYPES or role not in {"both", "visual", "collision", "out_of_bounds", "grind"}:
            continue
        evaluated = obj.evaluated_get(depsgraph)
        world = evaluated.matrix_world
        surfaces = [surface_of(slot.material) for slot in evaluated.material_slots]
        editing = obj.mode == "EDIT"
        signature = (role, auto_scene, angle, min_length, str(obj.get("s3_auto_grind", "")), str(obj.get("s3_grind_type", "")),
                     tuple(surfaces), tuple(round(value, 6) for row in world for value in row), editing)
        entry = cache.get(obj.name) if cache is not None else None
        if entry is None or entry[0] != signature:
            try:
                mesh = evaluated.to_mesh()
            except RuntimeError:
                mesh = None
            if mesh is None:
                continue
            try:
                m3, t3 = world_arrays(world)
                allow = not (editing and edit_limit and len(mesh.polygons) > edit_limit)
                found = mesh_rails(obj, role, mesh, m3, t3, surfaces, auto_scene, angle, min_length, allow)
            finally:
                evaluated.to_mesh_clear()
            entry = (signature, found[0], found[1])
            if cache is not None:
                cache[obj.name] = entry
        authored.extend(entry[1])
        auto.extend(entry[2])
    return authored, drop_along(auto, authored)


def prop_text(value):
    if isinstance(value, bool):
        return "1" if value else "0"
    if isinstance(value, float):
        return repr(round(value, 6))
    if isinstance(value, (int, str)):
        return str(value)
    try:  # an array property
        return " ".join(prop_text(v) for v in value)
    except TypeError:
        return str(value)


def custom_props(idblock):
    out = {}
    for key in idblock.keys():
        if key.startswith("s3_"):
            out[key] = prop_text(idblock[key])
    return out


class Problem:
    """One finding of the checks: severity "error" (the map would not load or would be unplayable) or "warning"."""

    def __init__(self, severity, text, obj=None):
        self.severity, self.text, self.object = severity, text, obj

    def __str__(self):
        return "%s: %s%s" % (self.severity.upper(), self.text, " [%s]" % self.object if self.object else "")


class MapData:
    def __init__(self):
        self.title = ""
        self.sky = "University"
        self.blend = ""
        self.textures = []    # {name, width, height, kind, rgba (bytes, rows bottom-up)}
        self.materials = []   # {name, albedo, lightmap, colour, alpha_mode, cutoff, flags, surface}
        self.vertices = []    # arrays per mesh, concatenated in write()
        self.indices = []
        self.collision = []   # (points float32 [n, 9], material uint32 [n], object uint32 [n], flags uint32 [n])
        self.rails = []       # {name, type, closed, points}; type "auto" = found by the auto-spliner
        self.auto_rails = []  # the auto-spliner's ones (also in rails)
        self.objects = []     # {name, role, parent, kind, origin, x, y, z, centre, half, points, fov, props}
        self.lights = []      # {position, size, spot, direction, and a Blender light's own settings (light_record)} in the game's axes
        self.glows = []       # {centre, radius, colour, strength}: each emissive object's halo (GLOW)
        self.problems = []
        self.vertex_count = 0
        self._images = {}
        self._materials = {}

    # ---- textures and materials
    def texture(self, image, kind):
        key = (image.name_full, kind)
        if key in self._images:
            return self._images[key]
        width, height = image.size[0], image.size[1]
        if width == 0 or height == 0:
            self.problems.append(Problem("warning", "image %s has no pixels (is its file missing?)" % image.name))
            self._images[key] = -1
            return -1
        pixels = np.empty(width * height * 4, dtype=np.float32)
        image.pixels.foreach_get(pixels)
        pixels = pixels.reshape(height, width, 4)
        linear = image.is_float or image.colorspace_settings.name not in {"sRGB", "Filmic sRGB"}
        if kind == 1 or linear:
            # The game's world shader squares what it samples (retail lightmaps and albedo are stored that way), so a linear
            # value is written as its square root. A baked lightmap is linear light: its alpha is left at 1.
            pixels[:, :, :3] = np.sqrt(np.clip(pixels[:, :, :3], 0.0, None))
        if kind == 1:
            pixels[:, :, 3] = 1.0
        while max(width, height) > MAX_TEXTURE_SIZE:  # halve (box filter) until it fits
            pixels = pixels[: height // 2 * 2, : width // 2 * 2]
            pixels = (pixels[0::2, 0::2] + pixels[1::2, 0::2] + pixels[0::2, 1::2] + pixels[1::2, 1::2]) * 0.25
            height, width = pixels.shape[0], pixels.shape[1]
        rgba = (np.clip(pixels, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8).tobytes()
        self.textures.append({"name": image.name, "width": width, "height": height, "kind": kind, "rgba": rgba})
        self._images[key] = len(self.textures) - 1
        return self._images[key]

    def material(self, material):
        key = material.name_full if material else ""
        if key in self._materials:
            return self._materials[key]
        entry = {"name": material.name if material else "s3_default", "albedo": -1, "lightmap": -1, "colour": (0.6, 0.6, 0.6, 1.0),
                 "alpha_mode": 0, "cutoff": 0.5, "flags": 0, "surface": "concrete",
                 "emission": (0.0, 0.0, 0.0), "emission_strength": 0.0, "emission_texture": -1}
        if material:
            surface = str(material.get("s3_surface", "concrete") or "concrete").strip().lower()
            if surface not in SURFACES:
                self.problems.append(Problem("warning", "material %s has an unknown surface \"%s\": concrete is used" % (material.name, surface)))
                surface = "concrete"
            entry["surface"] = surface
            colour = tuple(material.diffuse_color)
            alpha_linked = False
            alpha_value = 1.0
            if material.node_tree is not None and (bpy.app.version >= (5, 0, 0) or material.use_nodes):
                principled = next((n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None)
                if principled:
                    base = principled.inputs.get("Base Color")
                    if base is not None:
                        image = linked_image(base)
                        if image is not None:
                            entry["albedo"] = self.texture(image, 0)
                            colour = (1.0, 1.0, 1.0, 1.0)
                        else:
                            colour = tuple(base.default_value)
                    alpha = principled.inputs.get("Alpha")
                    if alpha is not None:
                        alpha_linked = alpha.is_linked
                        alpha_value = float(alpha.default_value)
                    # Blender's other way to make glass: Transmission Weight, with Alpha left at 1
                    transmission = principled.inputs.get("Transmission Weight") or principled.inputs.get("Transmission")
                    if transmission is not None and not transmission.is_linked and not alpha_linked and alpha_value >= 0.999:
                        alpha_value = 1.0 - 0.85 * min(max(float(transmission.default_value), 0.0), 1.0)
                    # emission (Blender 4+: "Emission Color", 3.x: "Emission"): glows in the game, lights the night (EMIS / LITE)
                    emit = principled.inputs.get("Emission Color") or principled.inputs.get("Emission")
                    strength = principled.inputs.get("Emission Strength")
                    level = float(strength.default_value) if strength is not None and not strength.is_linked else (1.0 if strength is not None else 0.0)
                    if emit is not None and level > 0.0:
                        image = linked_image(emit)
                        colour_in = tuple(emit.default_value)[:3]
                        if image is not None:
                            entry["emission_texture"] = self.texture(image, 0)
                            entry["emission"] = (1.0, 1.0, 1.0)
                            entry["emission_strength"] = level
                        elif max(colour_in) > 0.0 and not emit.is_linked:
                            entry["emission"] = colour_in
                            entry["emission_strength"] = level
                for node in material.node_tree.nodes:
                    if node.type == "TEX_IMAGE" and node.image and (node.label or node.name).strip().lower() in LIGHTMAP_NAMES:
                        entry["lightmap"] = self.texture(node.image, 1)
                        break
            entry["colour"] = (colour[0], colour[1], colour[2], alpha_value if not alpha_linked else 1.0)
            mode = str(material.get("s3_alpha", "") or "").strip().lower()
            if mode not in {"opaque", "clip", "blend"}:
                # an image's alpha: a cut-out, unless the material is set to Blended (Settings > Render Method; "Blend Mode" before 4.2)
                blended = getattr(material, "surface_render_method", "") == "BLENDED" or getattr(material, "blend_method", "") == "BLEND"
                mode = ("blend" if blended else "clip") if alpha_linked else ("blend" if alpha_value < 0.999 else "opaque")
            entry["alpha_mode"] = {"opaque": 0, "clip": 1, "blend": 2}[mode]
            entry["cutoff"] = float(getattr(material, "alpha_threshold", 0.5) or 0.5)
            if not material.use_backface_culling:
                entry["flags"] |= 1  # two sided
        self.materials.append(entry)
        self._materials[key] = len(self.materials) - 1
        return self._materials[key]


def linked_image(socket):
    """The image of the Image Texture node feeding a socket (through simple pass-through nodes), or None."""
    seen = 0
    while socket is not None and socket.is_linked and seen < 16:
        node = socket.links[0].from_node
        if node.type == "TEX_IMAGE":
            return node.image
        nxt = None
        for name in ("Color", "Color1", "A", "Base Color", "Image"):
            candidate = node.inputs.get(name)
            if candidate is not None and candidate.is_linked:
                nxt = candidate
                break
        socket = nxt
        seen += 1
    return None


def uv_layer_named(mesh, names):
    for layer in mesh.uv_layers:
        if layer.name.strip().lower() in names:
            return layer
    return None


def mesh_arrays(mesh):
    """Per triangle corner arrays of an evaluated mesh: positions, normals, uv, lightmap uv (local space), material slots."""
    mesh.calc_loop_triangles()
    tri_count = len(mesh.loop_triangles)
    if tri_count == 0:
        return None
    tri_loops = np.empty(tri_count * 3, dtype=np.int32)
    mesh.loop_triangles.foreach_get("loops", tri_loops)
    tri_verts = np.empty(tri_count * 3, dtype=np.int32)
    mesh.loop_triangles.foreach_get("vertices", tri_verts)
    tri_material = np.empty(tri_count, dtype=np.int32)
    mesh.loop_triangles.foreach_get("material_index", tri_material)
    tri_polys = np.empty(tri_count, dtype=np.int32)
    mesh.loop_triangles.foreach_get("polygon_index", tri_polys)
    positions = np.empty(len(mesh.vertices) * 3, dtype=np.float32)
    mesh.vertices.foreach_get("co", positions)
    positions = positions.reshape(-1, 3)
    loop_count = len(mesh.loops)
    normals = None
    if hasattr(mesh, "corner_normals") and len(mesh.corner_normals) == loop_count:  # Blender 4.1+
        normals = np.empty(loop_count * 3, dtype=np.float32)
        mesh.corner_normals.foreach_get("vector", normals)
    else:
        if hasattr(mesh, "calc_normals_split"):
            mesh.calc_normals_split()
        normals = np.empty(loop_count * 3, dtype=np.float32)
        mesh.loops.foreach_get("normal", normals)
    normals = normals.reshape(-1, 3)
    lightmap = uv_layer_named(mesh, LIGHTMAP_NAMES)
    # the UV map marked for rendering (a flag on each layer; Blender 4.2 has no uv_layers.active_render), else the first one
    base = next((layer for layer in mesh.uv_layers if layer.active_render and layer != lightmap), None)
    if base is None:
        base = next((layer for layer in mesh.uv_layers if layer != lightmap), None)

    def uv_array(layer):
        if layer is None:
            return np.zeros((loop_count, 2), dtype=np.float32)
        data = np.empty(loop_count * 2, dtype=np.float32)
        layer.data.foreach_get("uv", data)
        return data.reshape(-1, 2)

    grind = marked_edges(mesh)
    return {"positions": positions, "tri_verts": tri_verts, "normals": normals[tri_loops], "uv": uv_array(base)[tri_loops],
            "lightmap_uv": uv_array(lightmap)[tri_loops], "has_lightmap_uv": lightmap is not None, "material": tri_material,
            "grind_edges": grind, "tri_polys": tri_polys}


def chains(edges):
    """Polylines (lists of vertex indices; closed ones repeat nothing and are flagged) from a set of edges."""
    adjacency = {}
    for a, b in edges:
        a, b = int(a), int(b)
        adjacency.setdefault(a, []).append(b)
        adjacency.setdefault(b, []).append(a)
    used = set()
    out = []

    def walk(start, nxt):
        line = [start, nxt]
        used.add((min(start, nxt), max(start, nxt)))
        while len(adjacency[line[-1]]) == 2:
            a, b = adjacency[line[-1]]
            step = b if a == line[-2] else a
            key = (min(line[-1], step), max(line[-1], step))
            if key in used:
                break
            used.add(key)
            line.append(step)
            if step == line[0]:
                break
        return line

    for vertex, neighbours in adjacency.items():  # open chains start at ends and junctions
        if len(neighbours) != 2:
            for n in neighbours:
                if (min(vertex, n), max(vertex, n)) not in used:
                    out.append((walk(vertex, n), False))
    for vertex, neighbours in adjacency.items():  # what is left are closed loops
        for n in neighbours:
            if (min(vertex, n), max(vertex, n)) not in used:
                line = walk(vertex, n)
                closed = len(line) > 2 and line[-1] == line[0]
                out.append((line[:-1] if closed else line, closed))
    return out


def sample_curve(obj):
    """Each spline of a curve object as world-space points (Blender axes)."""
    out = []
    world = obj.matrix_world
    for spline in obj.data.splines:
        points = []
        if spline.type == "BEZIER":
            bezier = spline.bezier_points
            count = len(bezier)
            if count == 1:
                points = [bezier[0].co.copy()]
            segments = count if spline.use_cyclic_u else count - 1
            resolution = max(1, spline.resolution_u or obj.data.resolution_u)
            for i in range(segments):
                a, b = bezier[i], bezier[(i + 1) % count]
                straight = a.handle_right_type == "VECTOR" and b.handle_left_type == "VECTOR"
                steps = 2 if straight else resolution + 1
                part = mu_geometry.interpolate_bezier(a.co, a.handle_right, b.handle_left, b.co, steps)
                points.extend(part if i == 0 else part[1:])
            if spline.use_cyclic_u and len(points) > 1:
                points.pop()
        else:
            points = [Vector((p.co[0], p.co[1], p.co[2])) for p in spline.points]
        if len(points) >= 2:
            out.append(([world @ p for p in points], bool(spline.use_cyclic_u)))
    return out


def object_record(obj, role):
    world = obj.matrix_world
    origin = world.translation
    axes = [Vector((world[0][i], world[1][i], world[2][i])) for i in range(3)]
    if obj.type == "EMPTY":
        size = float(obj.empty_display_size)
        centre, half = Vector((0.0, 0.0, 0.0)), Vector((size, size, size))
    else:
        corners = [Vector(c) for c in obj.bound_box]
        low = Vector((min(c[i] for c in corners) for i in range(3)))
        high = Vector((max(c[i] for c in corners) for i in range(3)))
        centre, half = (low + high) * 0.5, (high - low) * 0.5
    points = []
    if obj.type == "CURVE":
        for line, _closed in sample_curve(obj):
            points.extend(line)
            break  # a route is its first spline
    fov = 0.0
    if obj.type == "CAMERA":
        fov = math.degrees(obj.data.angle_y)
    props = custom_props(obj)
    return {"name": obj.name, "role": role, "parent": obj.parent.name if obj.parent else "", "kind": obj.type,
            "origin": to_game(origin), "x": to_game(axes[0]), "y": to_game(axes[1]), "z": to_game(axes[2]),
            "centre": tuple(centre), "half": tuple(half), "points": [to_game(p) for p in points], "fov": fov, "props": props}


LIGHT_KINDS = {"POINT", "AREA", "SPOT"}  # a sun lights nothing at night


def light_size(level, reference):
    """The game lamp's size (0.5 Small .. 1 Medium .. 2 Large: its reach x size, its strength x size^2) from a strength."""
    return min(2.0, max(0.5, math.sqrt(max(float(level), 0.0) / reference)))


LIGHT_KIND_CODES = {"POINT": 0, "SPOT": 1, "AREA": 2}  # LITX


def light_shown(obj, view_layer=None):
    """A light lights the game when Blender's viewport shows its light: not hidden with the eye (its own or its collection's),
    not disabled in viewports, its collection not excluded; and not off for rendering (the camera toggle). Unlike a mesh, whose
    eye is only a working view, a light hidden with the eye lights nothing in the viewport's render, so it is left out (user
    report 2026-11-28: a 10000 W light hidden with the eye still flooded the game while Blender showed the two 0.2 W ones)."""
    try:
        shown = obj.visible_get(view_layer=view_layer) if view_layer is not None else obj.visible_get()
    except (RuntimeError, TypeError):
        shown = not obj.hide_get()
    return shown and not restrictions(obj)[0]


def _finite(value, fallback=0.0):
    try:
        value = float(value)
    except (TypeError, ValueError):
        return fallback
    return value if math.isfinite(value) else fallback


def light_record(obj):
    """A Blender light as a game light, with its own settings (LITX): its kind, colour, Power (W), the point / spot light's
    Radius, the spot's cone (Spot Size, Blend), the area light's rectangle (Size / Size Y, Disk and Ellipse as the square /
    rectangle of the same area, x the object's scale), Eevee's Custom Distance and the light's s3_night_only (lit only at night,
    with the street lamps; default: day and night). A spot and an area light shine along their -Z axis. None for a sun.
    LITE keeps the older reading for a game without LITX: a point or area light is a lamp, 1000 W a Medium one."""
    light = obj.data
    kind = light.type
    if kind not in LIGHT_KINDS:
        return None
    world = obj.matrix_world
    m3 = world.to_3x3()
    axis = m3 @ Vector((0.0, 0.0, -1.0))
    direction = to_game(axis.normalized()) if axis.length > 1e-9 else (0.0, -1.0, 0.0)
    watts = max(_finite(getattr(light, "energy", 1000.0), 1000.0), 0.0)
    half_u = half_v = (0.0, 0.0, 0.0)
    if kind == "AREA":
        shape = str(getattr(light, "shape", "SQUARE"))
        width = max(_finite(getattr(light, "size", 1.0), 1.0), 0.0)
        height = max(_finite(getattr(light, "size_y", width), width), 0.0) if shape in {"RECTANGLE", "ELLIPSE"} else width
        fill = math.sqrt(math.pi / 4.0) if shape in {"DISK", "ELLIPSE"} else 1.0  # a disk as the square of its area
        half_u = to_game(m3 @ Vector((0.5 * width * fill, 0.0, 0.0)))
        half_v = to_game(m3 @ Vector((0.0, 0.5 * height * fill, 0.0)))
    cutoff = 0.0
    if getattr(light, "use_custom_distance", False):
        cutoff = max(_finite(getattr(light, "cutoff_distance", 0.0)), 0.0)
    colour = tuple(max(_finite(c, 1.0), 0.0) for c in tuple(getattr(light, "color", (1.0, 1.0, 1.0)))[:3])
    return {"position": to_game(world.translation), "size": light_size(watts, 1000.0),
            "spot": kind == "SPOT", "direction": direction if kind in {"SPOT", "AREA"} else (0.0, 0.0, 0.0),
            "blender": True, "night_only": switch_of(obj.get("s3_night_only")) is True, "kind": LIGHT_KIND_CODES[kind],
            "colour": colour, "watts": watts, "radius": max(_finite(getattr(light, "shadow_soft_size", 0.1), 0.1), 0.0),
            "spot_angle": _finite(getattr(light, "spot_size", 0.0)) if kind == "SPOT" else 0.0,
            "spot_blend": _finite(getattr(light, "spot_blend", 0.15), 0.15) if kind == "SPOT" else 0.0,
            "half_u": half_u, "half_v": half_v, "cutoff": cutoff}


def emissive_lights(data, material, game, game_n):
    """One lamp per emissive material of a drawn object: at the area-weighted centre of its faces, 0.1 m out along their mean
    normal; Emission Strength 1 is a Medium lamp."""
    corners = game.reshape(-1, 3, 3).astype(np.float64)
    normals = game_n.reshape(-1, 3, 3).astype(np.float64)
    for index in sorted(set(int(i) for i in material)):
        m = data.materials[index]
        if m["emission_strength"] <= 0.0:
            continue
        mask = material == index
        tris = corners[mask]
        area = 0.5 * np.linalg.norm(np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0]), axis=1)
        weight = area if area.sum() > 1e-9 else np.ones(len(tris))
        centre = (tris.mean(axis=1) * weight[:, None]).sum(axis=0) / weight.sum()
        # the halo (GLOW): around the glowing faces, as wide as they are, in the emission's colour (an image's mean colour)
        radius = float(np.linalg.norm(tris.reshape(-1, 3) - centre, axis=1).max())
        colour = np.array(m["emission"], dtype=np.float64)
        if m["emission_texture"] >= 0 and data.textures[m["emission_texture"]]["rgba"]:
            pixels = np.frombuffer(data.textures[m["emission_texture"]]["rgba"], dtype=np.uint8).reshape(-1, 4)[:, :3] / 255.0
            colour = (pixels.astype(np.float64) ** 2).mean(axis=0)  # stored values are the square root of the light
        colour = colour / max(float(colour.max()), 1e-6)
        data.glows.append({"centre": tuple(float(c) for c in centre), "radius": radius, "colour": tuple(float(c) for c in colour),
                           "strength": float(m["emission_strength"])})
        normal = normals[mask].mean(axis=(0, 1))
        length = np.linalg.norm(normal)
        if length > 1e-6:
            centre = centre + normal / length * 0.1
        data.lights.append({"position": tuple(float(c) for c in centre), "size": light_size(m["emission_strength"], 1.0),
                            "spot": False, "direction": (0.0, 0.0, 0.0)})


def collect(context=None, with_textures=True):
    """Reads the scene. Returns MapData (its `problems` list holds what the checks found)."""
    if np is None:
        raise RuntimeError("this Blender has no numpy")
    context = context or bpy.context
    scene = context.scene
    data = MapData()
    data.blend = bpy.data.filepath
    data.title = str(scene.get("s3_title", "") or "") or os.path.splitext(os.path.basename(bpy.data.filepath))[0] or "Untitled Map"
    data.sky = str(scene.get("s3_sky", "") or "") or "University"
    depsgraph = context.evaluated_depsgraph_get()
    spawns = 0
    drawn = solid = 0
    object_index = 0
    toggles = collection_restrictions(scene)
    in_layer = {o.name for o in context.view_layer.objects}  # a collection unticked in the Outliner is left out
    auto_scene, auto_angle, auto_min_length = auto_settings(scene)
    authored, auto = [], []  # the rails, world points in Blender's axes until the end
    for obj in scene.objects:
        if obj.name not in in_layer:
            continue
        if obj.type == "LIGHT":  # a Blender light (not when hidden in the viewport or off for render: light_shown)
            hidden = restrictions(obj, toggles)
            if not hidden[0] and not hidden[2] and light_shown(obj, context.view_layer) and                     str(obj.get("s3_role", "") or "").strip().lower() != "ignore":
                light = light_record(obj)
                if light is not None:
                    data.lights.append(light)
            continue
        role = role_of(obj, toggles)
        if role == "ignore" or restrictions(obj, toggles)[2]:
            continue
        if role in {"spawn", "challenge", "challenge_part", "picture"}:
            if role == "picture" and obj.type != "CAMERA":
                continue  # (Check My Map says so)
            if role in {"challenge", "challenge_part"} and story_challenge(obj):
                continue  # a story type's box (or one of its parts) from an older map: custom maps keep Party Play / online types
            data.objects.append(object_record(obj, role))
            spawns += role == "spawn"
            continue
        if role == "grind" and obj.type == "CURVE":
            authored.extend(curve_rails(obj))
            role = curve_geometry_role(obj, toggles)  # a bevelled curve is drawn and solid as well
            if role == "ignore":
                continue
        if obj.type not in {"MESH", "CURVE", "SURFACE", "FONT", "META"}:
            continue
        evaluated = obj.evaluated_get(depsgraph)
        try:
            mesh = evaluated.to_mesh()
        except RuntimeError:
            mesh = None
        if mesh is None:
            continue
        try:
            arrays = mesh_arrays(mesh)
            m3, t3 = world_arrays(evaluated.matrix_world)
            flip = float(np.linalg.det(m3)) < 0.0
            slot_material = []
            if role != "grind" and arrays is not None:
                slots = evaluated.material_slots
                slot_material = [data.material(slots[i].material if i < len(slots) else None) for i in range(max(1, len(slots)))]
            # its rails: the marked edges (every edge of a grind mesh), and what the auto-spliner finds on a solid mesh
            found = mesh_rails(obj, role, mesh, m3, t3, [data.materials[i]["surface"] for i in slot_material], auto_scene, auto_angle, auto_min_length)
            authored.extend(found[0])
            auto.extend(found[1])
            if role == "grind" or arrays is None:
                continue
            corner_world = arrays["positions"][arrays["tri_verts"]].astype(np.float64) @ m3.T + t3
            game = np.stack([corner_world[:, 0], corner_world[:, 2], -corner_world[:, 1]], axis=1).astype(np.float32)
            normal_matrix = np.linalg.inv(m3).T if abs(np.linalg.det(m3)) > 1e-12 else m3
            n = arrays["normals"].astype(np.float64) @ normal_matrix.T
            length = np.linalg.norm(n, axis=1, keepdims=True)
            n = n / np.where(length > 1e-12, length, 1.0)
            game_n = np.stack([n[:, 0], n[:, 2], -n[:, 1]], axis=1).astype(np.float32)
            tri_count = len(arrays["material"])
            material = np.array([slot_material[min(int(i), len(slot_material) - 1)] for i in arrays["material"]], dtype=np.uint32)
            order = np.arange(tri_count * 3, dtype=np.int64).reshape(-1, 3)
            if flip:  # a mirrored object: keep the faces' front side
                order = order[:, ::-1]
            order = order.reshape(-1)
            if role in {"both", "visual"}:
                vertices = np.zeros(tri_count * 3, dtype=[("p", "<f4", 3), ("n", "<f4", 3), ("uv", "<f4", 2), ("lm", "<f4", 2), ("m", "<u4"), ("pad", "<u4")])
                vertices["p"] = game[order]
                vertices["n"] = game_n[order]
                vertices["uv"] = arrays["uv"][order]
                vertices["lm"] = arrays["lightmap_uv"][order]
                vertices["m"] = np.repeat(material, 3)
                vertices["pad"] = 1 if arrays["has_lightmap_uv"] else 0
                data.vertices.append(vertices)
                data.indices.append(np.arange(tri_count * 3, dtype=np.uint32) + data.vertex_count)
                data.vertex_count += tri_count * 3
                drawn += tri_count
                emissive_lights(data, material, game[order], game_n[order])
                for index in set(int(i) for i in material):
                    if data.materials[index]["lightmap"] >= 0 and not arrays["has_lightmap_uv"]:
                        data.problems.append(Problem("warning", "material %s has a Lightmap image but the mesh has no UV map called Lightmap" % data.materials[index]["name"], obj.name))
            if role in {"both", "collision", "out_of_bounds"}:
                points = game[order].reshape(-1, 9)
                flags = np.full(tri_count, 1 if role == "out_of_bounds" else 0, dtype=np.uint32)
                data.collision.append((points, material, np.full(tri_count, object_index, dtype=np.uint32), flags))
                solid += tri_count
                object_index += 1
        finally:
            evaluated.to_mesh_clear()
    # the rails in the game's axes; an auto line that runs along a rail the map's author made is left out
    def in_game(rail):
        return dict(rail, points=[tuple(float(c) for c in to_game(q)) for q in rail["points"]])

    data.auto_rails = [in_game(rail) for rail in drop_along(auto, authored)]
    data.rails = [in_game(rail) for rail in authored] + data.auto_rails
    # ---- the checks
    if drawn == 0:
        data.problems.append(Problem("error", "nothing to draw: the map has no mesh with the role both or visual"))
    if solid == 0:
        data.problems.append(Problem("error", "nothing to skate on: the map has no mesh with the role both or collision"))
    if spawns == 0:
        data.problems.append(Problem("warning", "no spawn point (an empty with s3_role = spawn): the skater starts above the middle of the map"))
    for rail in data.rails:
        length = sum((Vector(a) - Vector(b)).length for a, b in zip(rail["points"], rail["points"][1:]))
        if length < 0.3:
            data.problems.append(Problem("warning", "a grind rail shorter than 0.3 m", rail["name"]))
    if not with_textures:
        data.textures = [dict(t, rgba=b"") for t in data.textures]
    return data


# ---- the file
def render_preview(size=512):
    """The map from straight above (north up), drawn by Blender's Workbench: {width, height, rgba (rows top-down, sRGB)}.
    Only what the game draws is in it. The scene is changed in memory only (call this last; nothing is saved)."""
    import tempfile
    scene = bpy.context.scene
    low, high = [1e30] * 3, [-1e30] * 3
    toggles = collection_restrictions(scene)
    for obj in scene.objects:
        role = role_of(obj, toggles)
        if role == "grind" and obj.type == "CURVE":
            role = curve_geometry_role(obj, toggles)  # the tube of a bevelled rail is drawn too
        drawn = role in {"both", "visual"} and not restrictions(obj, toggles)[2]
        if not drawn:
            obj.hide_render = True
            continue
        for corner in obj.bound_box:
            p = obj.matrix_world @ Vector(corner)
            for k in range(3):
                low[k], high[k] = min(low[k], p[k]), max(high[k], p[k])
    if low[0] > high[0]:
        return None
    span = max(high[0] - low[0], high[1] - low[1], 1.0) * 1.04
    camera_data = bpy.data.cameras.new("S3MapPicture")
    camera_data.type = "ORTHO"
    camera_data.ortho_scale = span
    camera_data.clip_start, camera_data.clip_end = 0.1, (high[2] - low[2]) + 200.0
    camera = bpy.data.objects.new("S3MapPicture", camera_data)
    scene.collection.objects.link(camera)
    camera.location = ((low[0] + high[0]) * 0.5, (low[1] + high[1]) * 0.5, high[2] + 100.0)
    scene.camera = camera
    render = scene.render
    render.engine = "BLENDER_WORKBENCH"
    render.resolution_x = render.resolution_y = size
    render.resolution_percentage = 100
    render.film_transparent = True
    render.image_settings.file_format = "PNG"
    render.image_settings.color_mode = "RGBA"
    render.use_file_extension = True
    try:
        scene.view_settings.view_transform = "Standard"
    except TypeError:
        pass
    shading = scene.display.shading
    shading.light = "STUDIO"
    shading.color_type = "TEXTURE"
    shading.show_shadows = True
    shading.show_cavity = True
    folder = tempfile.mkdtemp(prefix="s3map_")
    render.filepath = os.path.join(folder, "picture")
    bpy.ops.render.render(write_still=True)
    image = bpy.data.images.load(os.path.join(folder, "picture.png"))
    image.colorspace_settings.name = "Non-Color"  # the file's own (sRGB) values, not scene linear
    width, height = image.size[0], image.size[1]
    pixels = np.empty(width * height * 4, dtype=np.float32)
    image.pixels.foreach_get(pixels)
    pixels = pixels.reshape(height, width, 4)[::-1]
    rgba = (np.clip(pixels, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8).tobytes()
    bpy.data.images.remove(image)
    try:
        os.remove(os.path.join(folder, "picture.png"))
        os.rmdir(folder)
    except OSError:
        pass
    return {"width": width, "height": height, "rgba": rgba}


def _string(text):
    raw = text.encode("utf-8")[:65535]
    return struct.pack("<H", len(raw)) + raw


def write(data, path):
    chunks = []
    info = _string(data.title) + _string(data.sky) + _string(data.blend) + _string(bpy.app.version_string)
    chunks.append((b"INFO", info))
    out = [struct.pack("<I", len(data.textures))]
    for t in data.textures:
        packed = zlib.compress(t["rgba"], 6)
        out.append(_string(t["name"]) + struct.pack("<IIII", t["width"], t["height"], t["kind"], len(packed)) + packed)
    chunks.append((b"TEXS", b"".join(out)))
    out = [struct.pack("<I", len(data.materials))]
    for m in data.materials:
        out.append(_string(m["name"]) + struct.pack("<ii4fIfI", m["albedo"], m["lightmap"], *m["colour"], m["alpha_mode"], m["cutoff"], m["flags"]) + _string(m["surface"]))
    chunks.append((b"MATS", b"".join(out)))
    # EMIS: per material, in MATS order: emission colour (linear RGB), Emission Strength, emission image (-1 none). A reader that
    # does not know the chunk skips it.
    out = [struct.pack("<I", len(data.materials))]
    for m in data.materials:
        out.append(struct.pack("<4fi", *m["emission"], m["emission_strength"], m["emission_texture"]))
    chunks.append((b"EMIS", b"".join(out)))
    # LITE: the lights: position, size, 1 = a spotlight (then its direction), all in the game's axes
    out = [struct.pack("<I", len(data.lights))]
    for light in data.lights:
        out.append(struct.pack("<4fI3f", *light["position"], light["size"], 1 if light["spot"] else 0, *light["direction"]))
    chunks.append((b"LITE", b"".join(out)))
    # LITX: beside LITE, in its order: each light's own settings. flags (1 a Blender light, 2 lit only at night), kind (0 point,
    # 1 spot, 2 area), colour (linear RGB), Power (W), Radius, Spot Size (radians, the whole cone), Spot Blend, the area's half
    # width and half height as vectors (game axes), Custom Distance (0 none). An emissive object's light is all zero (flags 0: the
    # LITE lamp as before). A reader that does not know the chunk skips it.
    out = [struct.pack("<I", len(data.lights))]
    for light in data.lights:
        flags = (1 if light.get("blender") else 0) | (2 if light.get("night_only") else 0)
        out.append(struct.pack("<II3f4f3f3ff", flags, light.get("kind", 0), *light.get("colour", (1.0, 1.0, 1.0)),
                               light.get("watts", 0.0), light.get("radius", 0.0), light.get("spot_angle", 0.0),
                               light.get("spot_blend", 0.0), *light.get("half_u", (0.0, 0.0, 0.0)),
                               *light.get("half_v", (0.0, 0.0, 0.0)), light.get("cutoff", 0.0)))
    chunks.append((b"LITX", b"".join(out)))
    # GLOW: each emissive object's halo: centre (game axes), radius, colour (linear, brightest channel 1), Emission Strength
    out = [struct.pack("<I", len(data.glows))]
    for g in data.glows:
        out.append(struct.pack("<8f", *g["centre"], g["radius"], *g["colour"], g["strength"]))
    chunks.append((b"GLOW", b"".join(out)))
    vertices = np.concatenate(data.vertices) if data.vertices else np.zeros(0, dtype=[("p", "<f4", 3), ("n", "<f4", 3), ("uv", "<f4", 2), ("lm", "<f4", 2), ("m", "<u4"), ("pad", "<u4")])
    indices = np.concatenate(data.indices) if data.indices else np.zeros(0, dtype=np.uint32)
    chunks.append((b"MESH", struct.pack("<II", len(vertices), len(indices)) + vertices.tobytes() + indices.astype("<u4").tobytes()))
    if data.collision:
        points = np.concatenate([c[0] for c in data.collision]).astype("<f4")
        material = np.concatenate([c[1] for c in data.collision]).astype("<u4")
        objects = np.concatenate([c[2] for c in data.collision]).astype("<u4")
        flags = np.concatenate([c[3] for c in data.collision]).astype("<u4")
    else:
        points, material, objects, flags = (np.zeros((0, 9), dtype="<f4"), np.zeros(0, dtype="<u4"), np.zeros(0, dtype="<u4"), np.zeros(0, dtype="<u4"))
    chunks.append((b"COLL", struct.pack("<I", len(points)) + points.tobytes() + material.tobytes() + objects.tobytes() + flags.tobytes()))
    out = [struct.pack("<I", len(data.rails))]
    for r in data.rails:
        out.append(_string(r["name"]) + _string(r["type"]) + struct.pack("<BI", 1 if r["closed"] else 0, len(r["points"])))
        out.append(np.array(r["points"], dtype="<f4").tobytes())
    chunks.append((b"RAIL", b"".join(out)))
    out = [struct.pack("<I", len(data.objects))]
    for o in data.objects:
        out.append(_string(o["name"]) + _string(o["role"]) + _string(o["parent"]) + _string(o["kind"]))
        out.append(struct.pack("<12f", *o["origin"], *o["x"], *o["y"], *o["z"]))
        out.append(struct.pack("<6f", *o["centre"], *o["half"]))
        out.append(struct.pack("<I", len(o["points"])) + np.array(o["points"], dtype="<f4").tobytes())
        out.append(struct.pack("<fI", o["fov"], len(o["props"])))
        for key in sorted(o["props"]):
            out.append(_string(key) + _string(o["props"][key]))
    chunks.append((b"OBJS", b"".join(out)))
    if getattr(data, "preview", None):  # the map's picture for the game's map list
        packed = zlib.compress(data.preview["rgba"], 6)
        chunks.append((b"PREV", struct.pack("<III", data.preview["width"], data.preview["height"], len(packed)) + packed))
    temp = path + ".tmp"
    with open(temp, "wb") as f:
        f.write(b"S3CM" + struct.pack("<II", FORMAT_VERSION, len(chunks)))
        for tag, payload in chunks:
            f.write(tag + struct.pack("<I", len(payload)))
            f.write(payload)
    os.replace(temp, path)


def main(argv):
    if "--" not in argv or len(argv) <= argv.index("--") + 1:
        print("S3MAP usage: blender -b <map.blend> --python export_map.py -- <out.s3cm>")
        return 2
    out = argv[argv.index("--") + 1]
    if not bpy.data.filepath:  # Blender went on with its start-up scene: the file is damaged, or saved by a much newer Blender
        print("S3MAP FAILED: Blender could not open the map file. It is damaged, or it was saved with a newer Blender than this one.")
        return 1
    data = collect()
    for problem in data.problems:
        print("S3MAP", problem)
    if any(p.severity == "error" for p in data.problems):
        print("S3MAP FAILED: fix the errors above")
        return 1
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    try:  # the picture is a nicety: a Blender that cannot render here still exports the map
        data.preview = render_preview()
    except Exception as error:
        data.preview = None
        print("S3MAP WARNING: no map picture (%s)" % error)
    write(data, out)
    triangles = sum(len(v) for v in data.vertices) // 3
    solid = sum(len(c[0]) for c in data.collision)
    print("S3MAP OK %s: %d triangles drawn, %d solid, %d materials, %d textures, %d rails, %d objects -> %s"
          % (data.title, triangles, solid, len(data.materials), len(data.textures), len(data.rails), len(data.objects), out))
    return 0


if __name__ == "__main__":
    try:
        code = main(sys.argv)
    except Exception as error:  # a clear line for the game's popup, then the traceback for the log
        import traceback
        print("S3MAP FAILED: %s" % error)
        traceback.print_exc()
        code = 1
    sys.exit(code)
