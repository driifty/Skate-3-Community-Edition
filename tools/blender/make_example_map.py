# SPDX-License-Identifier: GPL-3.0-only
"""Builds the example custom map (maps/ExamplePlaza/ExamplePlaza.blend) from nothing, with Blender's Python:

    blender -b --factory-startup --python tools/blender/make_example_map.py -- maps/ExamplePlaza/ExamplePlaza.blend

A small plaza: a floor, a manual pad (box), a ledge, a flat rail, a bank, a quarter pipe with coping, a stair set with a
handrail, a spawn point, an out-of-bounds floor far below and one Own the Spot box on the ledge. Everything is original
(generated shapes and generated textures), so the .blend can live in the repository. It is the test map for the loader and
the reference for how a map is set up: roles, surfaces, grind edges, the Lightmap UV map and the challenge box.
"""
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "skate3_map_tools"))
import export_map  # noqa: E402  (GRIND_ATTRIBUTE)

import numpy as np  # noqa: E402


def texture(name, size, base, line, cell, noise=0.03, seed=1):
    """A tiling texture: a base colour with a little noise and grid lines every `cell` pixels."""
    rng = np.random.default_rng(seed)
    pixels = np.empty((size, size, 4), dtype=np.float32)
    pixels[:, :, :3] = np.array(base, dtype=np.float32)
    pixels[:, :, :3] += (rng.random((size, size, 1), dtype=np.float32) - 0.5) * 2.0 * noise
    if cell:
        pixels[::cell, :, :3] = np.array(line, dtype=np.float32)
        pixels[:, ::cell, :3] = np.array(line, dtype=np.float32)
    pixels[:, :, 3] = 1.0
    image = bpy.data.images.new(name, size, size, alpha=False)
    image.pixels.foreach_set(np.clip(pixels, 0.0, 1.0).reshape(-1))
    image.pack()
    return image


def planks(name, size, seed=2):
    """Wood planks running along U."""
    rng = np.random.default_rng(seed)
    pixels = np.empty((size, size, 4), dtype=np.float32)
    rows = 8
    for r in range(rows):
        tone = 0.75 + 0.25 * rng.random()
        pixels[r * size // rows:(r + 1) * size // rows, :, :3] = np.array((0.52, 0.36, 0.20), dtype=np.float32) * tone
        pixels[r * size // rows, :, :3] = (0.2, 0.13, 0.07)
    pixels[:, :, :3] += (rng.random((1, size, 1), dtype=np.float32) - 0.5) * 0.06
    pixels[:, :, 3] = 1.0
    image = bpy.data.images.new(name, size, size, alpha=False)
    image.pixels.foreach_set(np.clip(pixels, 0.0, 1.0).reshape(-1))
    image.pack()
    return image


def material(name, surface, image=None, colour=(0.6, 0.6, 0.6, 1.0)):
    m = bpy.data.materials.new(name)
    if bpy.app.version < (5, 0, 0):
        m.use_nodes = True
    m["s3_surface"] = surface
    m.use_backface_culling = True
    principled = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    principled.inputs["Roughness"].default_value = 0.8
    if image is not None:
        node = m.node_tree.nodes.new("ShaderNodeTexImage")
        node.image = image
        node.location = (-400, 300)
        m.node_tree.links.new(node.outputs["Color"], principled.inputs["Base Color"])
    else:
        principled.inputs["Base Color"].default_value = colour
    m.diffuse_color = colour
    return m


def add_object(name, mesh, collection, role=None):
    obj = bpy.data.objects.new(name, mesh)
    collection.objects.link(obj)
    if role:
        obj["s3_role"] = role
    return obj


def box_mesh(name, size, materials, uv_scale=1.0, origin=(0.0, 0.0, 0.0)):
    """A box with its base centre at `origin` (local), size (x, y, z); materials = (top, sides); UVs in metres x uv_scale."""
    sx, sy, sz = size
    ox, oy, oz = origin
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    v = [bm.verts.new((ox + x * sx * 0.5, oy + y * sy * 0.5, oz + z * sz)) for z in (0, 1) for y in (-1, 1) for x in (-1, 1)]
    quads = [((4, 5, 7, 6), 0, "xy"), ((0, 2, 3, 1), 1, "xy"), ((0, 1, 5, 4), 1, "xz"), ((2, 6, 7, 3), 1, "xz"),
             ((1, 3, 7, 5), 1, "yz"), ((0, 4, 6, 2), 1, "yz")]
    for corners, slot, plane in quads:
        face = bm.faces.new([v[i] for i in corners])
        face.material_index = slot
        for loop in face.loops:
            co = loop.vert.co
            a, b = {"xy": (co.x, co.y), "xz": (co.x, co.z), "yz": (co.y, co.z)}[plane]
            loop[uv].uv = (a * uv_scale, b * uv_scale)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    for m in materials:
        mesh.materials.append(m)
    return mesh


def mark_grind_edges(mesh, predicate):
    """Marks the edges whose two vertices satisfy predicate(co_a, co_b) as grind rails (the s3_grind edge attribute)."""
    attribute = mesh.attributes.get(export_map.GRIND_ATTRIBUTE) or mesh.attributes.new(export_map.GRIND_ATTRIBUTE, "BOOLEAN", "EDGE")
    for edge in mesh.edges:
        a, b = mesh.vertices[edge.vertices[0]].co, mesh.vertices[edge.vertices[1]].co
        attribute.data[edge.index].value = bool(predicate(a, b))


def quarter_pipe_mesh(name, width, radius, deck, materials, segments=12):
    """A quarter pipe: the transition rises along +Y from y = 0 to the lip at y = radius, z = radius; a deck behind it.
    Returns the mesh; its coping edge (the lip) is marked as a grind rail."""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    half = width * 0.5
    profile = []
    for i in range(segments + 1):
        angle = (math.pi * 0.5) * i / segments
        profile.append((radius * math.sin(angle), radius * (1.0 - math.cos(angle))))  # (y, z) along the curve
    left = [bm.verts.new((-half, y, z)) for y, z in profile]
    right = [bm.verts.new((half, y, z)) for y, z in profile]
    arc = 0.0
    for i in range(segments):
        step = math.hypot(profile[i + 1][0] - profile[i][0], profile[i + 1][1] - profile[i][1])
        face = bm.faces.new((left[i], right[i], right[i + 1], left[i + 1]))
        face.material_index = 0
        for loop, (u, t) in zip(face.loops, ((0.0, arc), (width, arc), (width, arc + step), (0.0, arc + step))):
            loop[uv].uv = (u, t)
        arc += step
    top_y, top_z = profile[-1]
    back = [bm.verts.new((-half, top_y + deck, top_z)), bm.verts.new((half, top_y + deck, top_z))]
    face = bm.faces.new((left[-1], right[-1], back[1], back[0]))
    face.material_index = 0
    for loop, t in zip(face.loops, ((0.0, 0.0), (width, 0.0), (width, deck), (0.0, deck))):
        loop[uv].uv = t
    floor = [bm.verts.new((-half, top_y + deck, 0.0)), bm.verts.new((half, top_y + deck, 0.0))]
    face = bm.faces.new((back[0], back[1], floor[1], floor[0]))  # the back wall
    face.material_index = 1
    for loop, t in zip(face.loops, ((0.0, top_z), (width, top_z), (width, 0.0), (0.0, 0.0))):
        loop[uv].uv = t
    for side, verts, sign in ((0, left, -1), (1, right, 1)):  # the two side walls (a fan from the floor corner)
        corner_back = floor[side]
        ring = verts + [back[side], corner_back]
        ordered = ring if sign > 0 else list(reversed(ring))
        face = bm.faces.new(ordered)
        face.material_index = 1
        for loop in face.loops:
            loop[uv].uv = (loop.vert.co.y, loop.vert.co.z)
    bm.normal_update()
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    for m in materials:
        mesh.materials.append(m)
    mark_grind_edges(mesh, lambda a, b: abs(a.y - top_y) < 1e-4 and abs(b.y - top_y) < 1e-4 and abs(a.z - top_z) < 1e-4 and abs(b.z - top_z) < 1e-4)
    return mesh


def bank_mesh(name, width, length, height, materials):
    """A bank (wedge): rises along +Y from z = 0 to `height` over `length`, then drops straight down."""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    half = width * 0.5
    v = [bm.verts.new(p) for p in ((-half, 0, 0), (half, 0, 0), (half, length, height), (-half, length, height), (-half, length, 0), (half, length, 0))]
    slope = math.hypot(length, height)
    faces = (((0, 1, 2, 3), 0, ((0, 0), (width, 0), (width, slope), (0, slope))),
             ((3, 2, 5, 4), 1, ((0, height), (width, height), (width, 0), (0, 0))),
             ((0, 3, 4), 1, ((0, 0), (length, height), (length, 0))),
             ((1, 5, 2), 1, ((0, 0), (length, 0), (length, height))))
    for corners, slot, uvs in faces:
        face = bm.faces.new([v[i] for i in corners])
        face.material_index = slot
        for loop, t in zip(face.loops, uvs):
            loop[uv].uv = t
    bm.normal_update()
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    for m in materials:
        mesh.materials.append(m)
    return mesh


def stairs_mesh(name, width, steps, tread, rise, materials):
    """Stairs going DOWN along +Y from the top landing edge at y = 0, z = steps * rise."""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    half = width * 0.5
    top = steps * rise
    for s in range(steps):
        z_top, z_low = top - s * rise, top - (s + 1) * rise
        y0, y1 = s * tread, (s + 1) * tread
        riser = [bm.verts.new(p) for p in ((-half, y0, z_top), (half, y0, z_top), (half, y0, z_low), (-half, y0, z_low))]
        face = bm.faces.new(list(reversed(riser)))
        face.material_index = 1
        for loop in face.loops:
            loop[uv].uv = (loop.vert.co.x, loop.vert.co.z)
        step = [bm.verts.new(p) for p in ((-half, y0, z_low), (half, y0, z_low), (half, y1, z_low), (-half, y1, z_low))]
        face = bm.faces.new(step)
        face.material_index = 0
        for loop in face.loops:
            loop[uv].uv = (loop.vert.co.x, loop.vert.co.y)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bm.normal_update()
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    for m in materials:
        mesh.materials.append(m)
    return mesh


def poly_curve(name, points, collection, grind_type="rail"):
    curve = bpy.data.curves.new(name, "CURVE")
    curve.dimensions = "3D"
    spline = curve.splines.new("POLY")
    spline.points.add(len(points) - 1)
    for p, co in zip(spline.points, points):
        p.co = (co[0], co[1], co[2], 1.0)
    obj = bpy.data.objects.new(name, curve)
    collection.objects.link(obj)
    obj["s3_role"] = "grind"
    obj["s3_grind_type"] = grind_type
    return obj


def empty(name, collection, location, display="PLAIN_AXES", size=1.0, rotation_z=0.0):
    obj = bpy.data.objects.new(name, None)
    obj.empty_display_type = display
    obj.empty_display_size = size
    obj.location = location
    obj.rotation_euler = (0.0, 0.0, rotation_z)
    collection.objects.link(obj)
    return obj


def build(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.name = "ExamplePlaza"
    scene["s3_title"] = "Example Plaza"
    scene["s3_sky"] = "University"
    scene.unit_settings.system = "METRIC"

    def collection(name):
        c = bpy.data.collections.new(name)
        scene.collection.children.link(c)
        return c

    world, grinds, markers, challenges = collection("Map"), collection("Grinds"), collection("Spawns"), collection("Challenges")

    concrete = material("Concrete", "concrete", texture("concrete", 256, (0.56, 0.56, 0.55), (0.42, 0.42, 0.41), 128, seed=1))
    paving = material("Paving", "concrete_rough", texture("paving", 256, (0.48, 0.47, 0.45), (0.33, 0.32, 0.31), 64, seed=2))
    brick = material("Brick", "brick", texture("brick", 256, (0.55, 0.27, 0.20), (0.75, 0.72, 0.68), 32, noise=0.05, seed=3))
    wood = material("Wood", "wood", planks("wood", 256))
    ramp = material("RampWood", "wood_ramp", planks("ramp", 256, seed=5))
    steel = material("Steel", "metal", None, (0.62, 0.64, 0.68, 1.0))
    kill = material("OutOfBounds", "concrete", None, (1.0, 0.0, 1.0, 1.0))

    # The floor: 60 m x 60 m, split in 5 m tiles so the lighting has vertices to work with and the seams get tested.
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    bmesh.ops.create_grid(bm, x_segments=12, y_segments=12, size=30.0)
    for face in bm.faces:
        for loop in face.loops:
            loop[uv].uv = (loop.vert.co.x * 0.5, loop.vert.co.y * 0.5)
    floor_mesh = bpy.data.meshes.new("Floor")
    bm.to_mesh(floor_mesh)
    bm.free()
    floor_mesh.materials.append(paving)
    add_object("Floor", floor_mesh, world)

    # A manual pad: 4 m x 2 m x 0.3 m, wood top. Its long top edges are ledges.
    pad = add_object("ManualPad", box_mesh("ManualPad", (2.0, 4.0, 0.3), (wood, concrete), 0.5), world)
    pad.location = (-6.0, 4.0, 0.0)
    mark_grind_edges(pad.data, lambda a, b: a.z > 0.29 and b.z > 0.29 and abs(a.x - b.x) < 1e-4)

    # A ledge: 8 m long, 0.45 m high, 0.6 m wide. Nothing is marked on it: the game finds its top edges itself (the
    # auto-spliner), as it does for the platform and the bank below. The manual pad above shows marking by hand.
    ledge = add_object("Ledge", box_mesh("Ledge", (0.6, 8.0, 0.45), (concrete, brick), 1.0), world)
    ledge.location = (0.0, 6.0, 0.0)

    # A flat rail: a 6 m bar 0.45 m off the ground on two posts; the rail is a curve along its top.
    rail_y0, rail_y1, rail_x, rail_h = 2.0, 8.0, 6.0, 0.45
    bar = add_object("RailBar", box_mesh("RailBar", (0.05, rail_y1 - rail_y0, 0.05), (steel, steel), 1.0, origin=(0.0, 0.0, -0.05)), world)
    bar.location = (rail_x, (rail_y0 + rail_y1) * 0.5, rail_h)
    for i, y in enumerate((rail_y0 + 0.5, rail_y1 - 0.5)):
        post = add_object("RailPost%d" % (i + 1), box_mesh("RailPost%d" % (i + 1), (0.05, 0.05, rail_h - 0.05), (steel, steel)), world)
        post.location = (rail_x, y, 0.0)
    poly_curve("Rail", [(rail_x, rail_y0, rail_h), (rail_x, rail_y1, rail_h)], grinds, "rail")

    # A bank: 4 m wide, 3 m long, 1 m high.
    bank = add_object("Bank", bank_mesh("Bank", 4.0, 3.0, 1.0, (concrete, brick)), world)
    bank.location = (-12.0, 10.0, 0.0)

    # A quarter pipe: 6 m wide, 1.8 m radius, a 2 m deck; its lip is the coping.
    quarter = add_object("QuarterPipe", quarter_pipe_mesh("QuarterPipe", 6.0, 1.8, 2.0, (ramp, wood)), world)
    quarter.location = (0.0, 18.0, 0.0)
    quarter["s3_grind_type"] = "coping"

    # A raised platform with a five-stair and a handrail down it.
    platform = add_object("Platform", box_mesh("Platform", (8.0, 6.0, 0.9), (concrete, brick), 0.5), world)
    platform.location = (14.0, -9.0, 0.0)
    stairs = add_object("Stairs", stairs_mesh("Stairs", 3.0, 5, 0.32, 0.18, (concrete, concrete)), world)
    stairs.location = (14.0, -6.0, 0.0)
    stair_material = concrete.copy()
    stair_material.name = "StairConcrete"
    stair_material["s3_surface"] = "stairs"
    stairs.data.materials.clear()
    stairs.data.materials.append(stair_material)
    stairs.data.materials.append(stair_material)
    hand_top, hand_low = (14.0, -6.0, 0.9 + 0.75), (14.0, -6.0 + 5 * 0.32, 0.75)
    poly_curve("Handrail", [hand_top, hand_low], grinds, "rail")
    length = (Vector(hand_low) - Vector(hand_top)).length
    hand = add_object("HandrailBar", box_mesh("HandrailBar", (0.05, length, 0.05), (steel, steel), 1.0, origin=(0.0, length * 0.5, -0.05)), world)
    hand.location = hand_top
    hand.rotation_euler = (math.atan2(hand_low[2] - hand_top[2], hand_low[1] - hand_top[1]), 0.0, 0.0)
    for i, t in enumerate((0.1, 0.9)):
        at = Vector(hand_top).lerp(Vector(hand_low), t)
        ground = 0.9 - (5 * 0.18) * min(1.0, max(0.0, (at.y - hand_top[1]) / (5 * 0.32)))
        post = add_object("HandrailPost%d" % (i + 1), box_mesh("HandrailPost%d" % (i + 1), (0.05, 0.05, max(0.1, at.z - 0.05 - ground)), (steel, steel)), world)
        post.location = (at.x, at.y, ground)

    # Far below: touching it puts the skater back (the edge of the floor is open).
    under = add_object("OutOfBounds", box_mesh("OutOfBounds", (400.0, 400.0, 1.0), (kill, kill)), world, role="out_of_bounds")
    under.location = (0.0, 0.0, -12.0)
    under.display_type = "WIRE"

    # Spawns: local +Y is the way the skater faces.
    start = empty("Spawn", markers, (0.0, -8.0, 0.0), "SINGLE_ARROW", 1.5)
    start["s3_role"] = "spawn"
    start["s3_default"] = True
    second = empty("SpawnQuarterPipe", markers, (0.0, 12.0, 0.0), "SINGLE_ARROW", 1.5)
    second["s3_role"] = "spawn"

    # An Own the Spot on the ledge: the box is the spot; its children are the area the player must stay in and the start.
    spot = empty("OwnTheSpot_Ledge", challenges, (0.0, 6.0, 0.9), "CUBE", 1.0)
    spot.scale = (2.5, 5.5, 1.5)
    spot["s3_role"] = "challenge"
    spot["s3_challenge"] = "own_the_spot"
    spot["s3_title"] = "Ledge Lord"
    spot["s3_own_score"] = 500
    spot["s3_kill_score"] = 1500
    area = empty("OwnTheSpot_Ledge.Area", challenges, (0.0, 4.0, 3.0), "CUBE", 1.0)
    area.scale = (9.0, 13.0, 4.0)
    area["s3_role"] = "challenge_part"
    area["s3_part"] = "boundary"
    area.parent = spot
    begin = empty("OwnTheSpot_Ledge.Start", challenges, (0.0, -3.0, 0.0), "SINGLE_ARROW", 1.5)
    begin["s3_role"] = "challenge_part"
    begin["s3_part"] = "start"
    begin.parent = spot
    # children keep their world placement (the parent is scaled)
    bpy.context.view_layer.update()
    for child, world_location in ((area, (0.0, 4.0, 3.0)), (begin, (0.0, -3.0, 0.0))):
        child.matrix_parent_inverse = spot.matrix_world.inverted()
        child.location = world_location

    # One challenge of every other type. Each start is its own sign-up spot, so they are kept apart.
    def challenge(name, kind, centre, half, settings, parts):
        """A challenge box. parts: (label, part, world location, half sizes or None for a marker, yaw about Z)."""
        main = empty(name, challenges, centre, "CUBE", 1.0)
        main.scale = half
        main["s3_role"] = "challenge"
        main["s3_challenge"] = kind
        for key, value in settings.items():
            main["s3_" + key] = value
        attach(main, parts)
        return main

    def route(name, kind, points, settings, parts):
        """A challenge drawn as a curve (the leader's route, the race line)."""
        curve = bpy.data.curves.new(name, "CURVE")
        curve.dimensions = "3D"
        spline = curve.splines.new("POLY")
        spline.points.add(len(points) - 1)
        for p, co in zip(spline.points, points):
            p.co = (co[0], co[1], co[2], 1.0)
        main = bpy.data.objects.new(name, curve)
        challenges.objects.link(main)
        main["s3_role"] = "challenge"
        main["s3_challenge"] = kind
        for key, value in settings.items():
            main["s3_" + key] = value
        attach(main, parts)
        return main

    def attach(main, parts):
        bpy.context.view_layer.update()
        for label, part, location, part_half, yaw in parts:
            if part == "camera":
                child = bpy.data.objects.new("%s.%s" % (main.name, label), bpy.data.cameras.new("%s.%s" % (main.name, label)))
                challenges.objects.link(child)
                child.location = location
                child.rotation_euler = (Vector(yaw) - Vector(location)).to_track_quat("-Z", "Y").to_euler()  # `yaw` is the point it looks at
            else:
                child = empty("%s.%s" % (main.name, label), challenges, location, "CUBE" if part_half else "SINGLE_ARROW", 1.0 if part_half else 1.5, yaw)
                if part_half:
                    child.scale = part_half
            child["s3_role"] = "challenge_part"
            child["s3_part"] = part
            child.parent = main
            child.matrix_parent_inverse = main.matrix_world.inverted()

    left, right = math.pi * 0.5, -math.pi * 0.5  # a marker's yaw: facing -X / +X (0 faces +Y)
    challenge("HallOfMeat_Stairs", "hall_of_meat", (14.0, -6.0, 2.0), (6.0, 8.0, 3.0),
              {"title": "Stair Diver", "own_score": 2000, "kill_score": 6000},
              [("Start", "start", (14.0, -11.0, 0.9), None, 0.0)])
    challenge("OwnTheLot_Plaza", "own_the_lot", (0.0, 4.0, 4.0), (26.0, 24.0, 5.0),
              {"title": "Own the Plaza", "own_score": 3000, "time_limit": 180},
              [("Start", "start", (-10.0, -14.0, 0.0), None, 0.0)])
    challenge("OneUp_Pad", "one_up", (-6.0, 4.0, 1.5), (4.0, 6.0, 2.5),
              {"title": "Pad 1-Up", "time_limit": 25, "pro_score": 800},
              [("Start", "start", (-8.0, -3.0, 0.0), None, 0.0), ("Wait", "wait", (-11.0, 0.0, 0.0), None, right)])
    challenge("Skate_Plaza", "skate", (0.0, 2.0, 3.0), (16.0, 16.0, 4.0),
              {"title": "Plaza S.K.A.T.E."},
              [("Start", "start", (0.0, -16.0, 0.0), None, 0.0), ("Wait", "wait", (4.0, -18.0, 0.0), None, 0.0)])
    challenge("StreetContest_Plaza", "street_contest", (2.0, 5.0, 3.0), (12.0, 10.0, 4.0),
              {"title": "Plaza Street Jam", "round_time": 90, "own_score": 3000},
              [("Start", "start", (4.0, -14.0, 0.0), None, 0.0), ("Wait", "wait", (8.0, -17.0, 0.0), None, 0.0)])
    challenge("TrannyContest_Quarter", "tranny_contest", (0.0, 17.0, 3.0), (7.0, 6.0, 5.0),
              {"title": "Quarter Pipe Jam", "round_time": 90, "own_score": 2000, "signup_radius": 1.5},
              [("Start", "start", (2.5, 13.0, 0.0), None, 0.0), ("Wait", "wait", (7.0, 13.0, 0.0), None, left)])
    challenge("Photo_Rail", "photo", (6.0, 5.0, 1.2), (1.5, 4.0, 1.5),
              {"title": "Rail Shot", "trick": ""},
              [("Start", "start", (7.5, -3.0, 0.0), None, 0.0), ("Camera", "camera", (11.0, 5.0, 1.4), None, (6.0, 5.0, 0.8))])
    challenge("Film_Bank", "film", (-12.0, 11.5, 1.5), (4.0, 4.0, 2.5),
              {"title": "Bank Footage", "tricks": ""},
              [("Start", "start", (-13.0, 5.0, 0.0), None, 0.0)])
    route("FollowTheLeader_Lap", "follow_the_leader",
          [(-18.0, -20.0, 0.0), (-18.0, 20.0, 0.0), (-12.0, 25.0, 0.0), (18.0, 25.0, 0.0), (23.0, 20.0, 0.0), (23.0, -18.0, 0.0)],
          {"title": "Follow the Lap", "max_distance": 20.0, "speed": 7.0},
          [("Start", "start", (-18.0, -22.0, 0.0), None, 0.0), ("End", "end", (23.0, -18.0, 2.0), (4.0, 4.0, 2.0), 0.0)])
    route("DeathRace_Lap", "death_race",
          [(-26.0, -24.0, 0.0), (-26.0, 22.0, 0.0), (-22.0, 27.0, 0.0), (22.0, 27.0, 0.0), (27.0, 22.0, 0.0), (27.0, -22.0, 0.0), (22.0, -27.0, 0.0),
           (-14.0, -27.0, 0.0)],
          {"title": "Plaza Death Race", "time_limit": 120, "kill_time": 45, "racers": 3, "ai_speed": 7.0},
          [("Start", "start", (-26.0, -27.0, 0.0), None, 0.0),
           ("Gate.001", "gate", (-26.0, 0.0, 2.5), (4.0, 0.75, 2.5), 0.0), ("Gate.002", "gate", (0.0, 27.0, 2.5), (4.0, 0.75, 2.5), right),
           ("Gate.003", "gate", (27.0, 0.0, 2.5), (4.0, 0.75, 2.5), 0.0), ("Gate.004", "gate", (-14.0, -27.0, 2.5), (4.0, 0.75, 2.5), left)])

    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(path), compress=True)
    print("EXAMPLE saved", os.path.abspath(path))


if __name__ == "__main__":
    argv = sys.argv
    out = argv[argv.index("--") + 1] if "--" in argv and len(argv) > argv.index("--") + 1 else "ExamplePlaza.blend"
    build(out)
