# SPDX-License-Identifier: GPL-3.0-only
"""Skate 3 Community Edition: writes a .blend scene as a map the game loads (research/CUSTOM_MAPS.md).

The game runs this itself, in the background, whenever a map's .blend is newer than its cache:

    blender -b <map.blend> --python export_map.py -- <out.s3cm>

It is also the add-on's "Check My Map" back end (import export_map; export_map.collect(...)). It needs only what a plain
Blender has (no add-on registered), so every setting it reads is an ordinary custom property:

  Scene      s3_title          the map's name in the game's lists (default: the file's name)
             s3_sky            the retail world whose sky, sun and exposure the map borrows ("University", "DownTown",
                               "Industrial", ...; default "University")
  Object     s3_role           "" / "both" (drawn and solid: the default for meshes), "visual" (drawn, not solid),
                               "collision" (solid, not drawn), "out_of_bounds" (not drawn; touching it respawns the
                               skater), "grind" (a curve or a mesh whose edges are rails), "spawn" (an empty; its
                               local +Y is the way the skater faces), "challenge" (a challenge box) and
                               "challenge_part" (a child of one: its s3_part says what it is), "ignore"
             s3_grind_type     "rail", "ledge" or "coping" (for the checks and the editor's colours)
             s3_default        on a spawn: the one the map starts at
             s3_*              anything else is passed to the game as text (the challenge boxes' settings)
  Material   s3_surface        "concrete", "asphalt", "wood", "metal", "grass", ... (SURFACES below)
             s3_alpha          "opaque", "clip" or "blend" (default: from the material's alpha)
  Mesh       an edge attribute "s3_grind" (boolean): the edges that are grind rails
             a UV map called "Lightmap": the second UV set for baked lighting
  Node       an Image Texture node labelled "Lightmap" in a material: its baked lighting image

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
ROLES = ("both", "visual", "collision", "out_of_bounds", "grind", "spawn", "challenge", "challenge_part", "ignore")
GRIND_ATTRIBUTE = "s3_grind"
LIGHTMAP_NAMES = ("lightmap", "light_map", "uvmap_lightmap", "lightmapuv")
MAX_TEXTURE_SIZE = 4096


def to_game(v):
    """A Blender world-space vector in the game's axes."""
    return (v[0], v[2], -v[1])


def role_of(obj):
    role = str(obj.get("s3_role", "") or "").strip().lower()
    if role in ROLES:
        return role
    if obj.type == "MESH" or obj.type in {"SURFACE", "FONT", "META"}:
        return "both"
    if obj.type == "CURVE":
        # a bare curve (no bevel, no extrude) is a rail; a bevelled one is scenery
        data = obj.data
        return "grind" if (data.bevel_depth == 0.0 and data.extrude == 0.0 and data.bevel_object is None) else "both"
    return "ignore"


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
        self.rails = []       # {name, type, closed, points}
        self.objects = []     # {name, role, parent, kind, origin, x, y, z, centre, half, points, fov, props}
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
                 "alpha_mode": 0, "cutoff": 0.5, "flags": 0, "surface": "concrete"}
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
                for node in material.node_tree.nodes:
                    if node.type == "TEX_IMAGE" and node.image and (node.label or node.name).strip().lower() in LIGHTMAP_NAMES:
                        entry["lightmap"] = self.texture(node.image, 1)
                        break
            entry["colour"] = (colour[0], colour[1], colour[2], alpha_value if not alpha_linked else 1.0)
            mode = str(material.get("s3_alpha", "") or "").strip().lower()
            if mode not in {"opaque", "clip", "blend"}:
                mode = "clip" if alpha_linked else ("blend" if alpha_value < 0.999 else "opaque")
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

    grind = None
    attribute = mesh.attributes.get(GRIND_ATTRIBUTE)
    if attribute is not None and attribute.domain == "EDGE" and attribute.data_type == "BOOLEAN" and len(attribute.data) == len(mesh.edges):
        flags = np.zeros(len(mesh.edges), dtype=bool)
        attribute.data.foreach_get("value", flags)
        edges = np.empty(len(mesh.edges) * 2, dtype=np.int32)
        mesh.edges.foreach_get("vertices", edges)
        grind = edges.reshape(-1, 2)[flags]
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
    for obj in scene.objects:
        role = role_of(obj)
        if role == "ignore" or obj.hide_viewport:
            continue
        if role in {"spawn", "challenge", "challenge_part"}:
            data.objects.append(object_record(obj, role))
            spawns += role == "spawn"
            continue
        if role == "grind" and obj.type == "CURVE":
            for line, closed in sample_curve(obj):
                data.rails.append({"name": obj.name, "type": str(obj.get("s3_grind_type", "rail") or "rail"), "closed": closed,
                                   "points": [to_game(p) for p in line]})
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
            world = evaluated.matrix_world
            m3 = np.array([[world[r][c] for c in range(3)] for r in range(3)], dtype=np.float64)
            t3 = np.array([world[r][3] for r in range(3)], dtype=np.float64)
            flip = float(np.linalg.det(m3)) < 0.0
            if role == "grind":  # a mesh whose every edge is a rail
                edges = np.empty(len(mesh.edges) * 2, dtype=np.int32)
                mesh.edges.foreach_get("vertices", edges)
                grind_edges = edges.reshape(-1, 2)
                positions = np.empty(len(mesh.vertices) * 3, dtype=np.float32)
                mesh.vertices.foreach_get("co", positions)
                positions = positions.reshape(-1, 3)
            else:
                grind_edges = arrays["grind_edges"] if arrays else None
                positions = arrays["positions"] if arrays else None
            if grind_edges is not None and len(grind_edges):
                world_positions = positions.astype(np.float64) @ m3.T + t3
                for line, closed in chains(grind_edges):
                    data.rails.append({"name": obj.name, "type": str(obj.get("s3_grind_type", "rail" if role == "grind" else "ledge") or "ledge"),
                                       "closed": closed, "points": [to_game(world_positions[i]) for i in line]})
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
            slots = evaluated.material_slots
            slot_material = [data.material(slots[i].material if i < len(slots) else None) for i in range(max(1, len(slots)))]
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
    for obj in scene.objects:
        drawn = role_of(obj) in {"both", "visual"} and not obj.hide_viewport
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
