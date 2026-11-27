# SPDX-License-Identifier: GPL-3.0-only
"""The Edit Skater picture cameras, set up by hand in Blender (Cosmetic Builder, HOST).

User, 2026-11-27: "give me a blender file with the models setup with the textures linked and cameras for each one ill position
it for you and then you can do it".

Build: the game exports each item as the picture run poses it (`skate 3.exe --cosmetic-thumbnail OUT --cosmetic-thumbnail-export
[--cosmetic-thumbnail-retail NAMES]`: OUT/item<i>_scene/ model.obj, model.mtl, tex<n>.png and camera.json, the set camera and
the picture's crop). This makes one .blend from them: per item its model (textures linked from a folder beside the .blend) under
an empty "<label> origin" a few metres along x, and a square camera "CAM <label>" aimed as the picture is cropped now, with the
retail picture of the same item over its view (the camera's background image, half transparent) to line up against:

    blender -b --factory-startup --python tools/blender/cosmetic_picture_cameras.py -- build OUT.blend LABEL=SCENE_DIR[=RETAIL.png] ...

Read: each "CAM <label>" back in the game's space (its eye, look-at, up and vertical field of view, its origin's offset taken
off), as JSON for the game's picture run:

    blender -b OUT.blend --python tools/blender/cosmetic_picture_cameras.py -- read CAMERAS.json

Axes: the game is y up (the OBJ as written); Blender z up. A game point (x, y, z) is Blender (x, -z, y), the OBJ importer's
default (forward -Z, up Y).
"""
import json
import math
import os
import shutil
import sys

import bpy
from mathutils import Matrix, Vector

SPACING = 3.0  # metres between the items along Blender x


def game_to_blender(v):
    return Vector((v[0], -v[2], v[1]))


def blender_to_game(v):
    return [v[0], v[2], -v[1]]


def material_alpha(material):
    """Only the parts the game draws with coverage (hair, glasses: the MTL's map_d) are see-through; an opaque part's texture
    alpha is its gloss, so its image alpha is left out."""
    if not material or not material.node_tree:
        return
    nodes = material.node_tree.nodes
    bsdf = next((n for n in nodes if n.type == "BSDF_PRINCIPLED"), None)
    if not bsdf:
        return
    bsdf.inputs["Roughness"].default_value = 0.8
    if bsdf.inputs["Alpha"].is_linked:
        if hasattr(material, "surface_render_method"):
            material.surface_render_method = "DITHERED"
        elif hasattr(material, "blend_method"):
            material.blend_method = "CLIP"
    else:
        for image in (n for n in nodes if n.type == "TEX_IMAGE" and n.image):
            image.image.alpha_mode = "NONE"


def picture_camera(info):
    """The camera the picture is cropped from now: the set camera turned to the crop's centre, its field narrowed to the crop's
    side, rolled by the crop's turn. Returns (eye, forward, up, fov) in game space."""
    eye, target = Vector(info["eye"]), Vector(info["look_at"])
    width, height = info["width"], info["height"]
    tan_half = math.tan(math.radians(info["fov_y_degrees"]) / 2)
    forward = (target - eye).normalized()
    right = forward.cross(Vector((0, 1, 0))).normalized()
    up = right.cross(forward).normalized()
    crop = info["crop"]
    x = (crop["x"] - width / 2) / (height / 2) * tan_half
    y = -(crop["y"] - height / 2) / (height / 2) * tan_half
    direction = (forward + right * x + up * y).normalized()
    right2 = direction.cross(Vector((0, 1, 0))).normalized()
    up2 = right2.cross(direction).normalized()
    turn = crop.get("turn", 0.0)  # the crop samples the capture turned by `turn`: the camera rolls the same way
    up2 = (up2 * math.cos(turn) + right2 * math.sin(turn)).normalized()
    fov = 2 * math.atan(tan_half * crop["side"] / height)
    return eye, direction, up2, fov


def look_rotation(forward, up):
    """Blender camera rotation looking along `forward` (Blender space) with `up` as its screen up."""
    z = -forward.normalized()
    x = up.cross(z).normalized()
    y = z.cross(x)
    return Matrix((x, y, z)).transposed().to_quaternion()


def build(out, items):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    for engine in ("BLENDER_EEVEE_NEXT", "BLENDER_EEVEE", "CYCLES"):
        try:
            scene.render.engine = engine
            break
        except TypeError:
            continue
    scene.render.resolution_x = scene.render.resolution_y = 256
    scene.render.film_transparent = True
    world = bpy.data.worlds.new("Studio")
    if hasattr(world, "use_nodes") and not world.node_tree:
        world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 1.0
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.8, 0.8, 0.8, 1.0)
    scene.world = world
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    sun.data.energy = 3.0
    sun.rotation_euler = (math.radians(50), 0, math.radians(30))
    scene.collection.objects.link(sun)

    root = os.path.dirname(os.path.abspath(out))
    first = None
    for k, (label, scene_dir, retail) in enumerate(items):
        offset = Vector((k * SPACING, 0, 0))
        local = os.path.join(root, "models", label)  # the model and its textures beside the .blend (linked, not packed)
        shutil.rmtree(local, ignore_errors=True)
        shutil.copytree(scene_dir, local)
        collection = bpy.data.collections.new(label)
        scene.collection.children.link(collection)
        origin = bpy.data.objects.new(f"{label} origin", None)
        origin.location = offset
        origin.empty_display_size = 0.3
        collection.objects.link(origin)

        bpy.ops.object.select_all(action="DESELECT")
        bpy.ops.wm.obj_import(filepath=os.path.join(local, "model.obj"), forward_axis="NEGATIVE_Z", up_axis="Y")
        for obj in list(bpy.context.selected_objects):
            for c in obj.users_collection:
                c.objects.unlink(obj)
            collection.objects.link(obj)
            obj.name = f"{label} model"
            obj.parent = origin
            for slot in obj.material_slots:
                material_alpha(slot.material)

        info = json.load(open(os.path.join(local, "camera.json"), encoding="utf-8"))
        eye, forward, up, fov = picture_camera(info)
        data = bpy.data.cameras.new(f"CAM {label}")
        data.lens_unit = "FOV"
        data.sensor_fit = "AUTO"
        data.angle = fov
        data.clip_start = 0.01
        camera = bpy.data.objects.new(f"CAM {label}", data)
        camera.parent = origin
        camera.location = game_to_blender(eye)
        camera.rotation_mode = "QUATERNION"
        camera.rotation_quaternion = look_rotation(game_to_blender(forward), game_to_blender(up))
        camera["slot"] = info.get("slot", "")
        collection.objects.link(camera)
        if retail and os.path.isfile(retail):
            data.show_background_images = True
            background = data.background_images.new()
            reference = os.path.join(local, "retail.png")
            shutil.copyfile(retail, reference)
            background.image = bpy.data.images.load(reference)
            background.alpha = 0.5
            background.display_depth = "FRONT"
        first = first or camera
    scene.camera = first
    bpy.ops.wm.save_as_mainfile(filepath=out)
    bpy.ops.file.make_paths_relative()
    bpy.ops.wm.save_as_mainfile(filepath=out)
    print("COSMETIC_CAMERAS built", out, len(items), "items")


def render(out_dir):
    """Each camera's view as the game's picture would be (256 x 256, transparent), to check the set-up."""
    scene = bpy.context.scene
    os.makedirs(out_dir, exist_ok=True)
    for camera in [o for o in scene.objects if o.type == "CAMERA" and o.name.startswith("CAM ")]:
        scene.camera = camera
        scene.render.filepath = os.path.join(out_dir, camera.name[4:].replace(" ", "_") + ".png")
        bpy.ops.render.render(write_still=True)
        print("COSMETIC_CAMERAS rendered", scene.render.filepath)


def read(out_json):
    cameras = {}
    for camera in [o for o in bpy.context.scene.objects if o.type == "CAMERA" and o.name.startswith("CAM ")]:
        world = camera.matrix_world.copy()
        if camera.parent:
            world = Matrix.Translation(-camera.parent.matrix_world.translation) @ world
        eye = world.translation
        rotation = world.to_quaternion()
        forward = rotation @ Vector((0, 0, -1))
        up = rotation @ Vector((0, 1, 0))
        data = camera.data
        fov = data.angle if data.sensor_fit != "VERTICAL" else data.angle_y
        cameras[camera.name[4:]] = {
            "slot": camera.get("slot", ""),
            "eye": blender_to_game(eye),
            "look_at": blender_to_game(eye + forward),
            "up": blender_to_game(up),
            "fov_degrees": math.degrees(fov),
        }
    with open(out_json, "w", encoding="utf-8") as f:
        json.dump(cameras, f, indent=2)
    # the game's form (--cosmetic-thumbnail-cameras FILE): one line a slot, the first camera of each slot in PREFERRED order
    lines, taken = [], set()
    for label in [*PREFERRED, *sorted(cameras)]:
        c = cameras.get(label)
        if not c or not c["slot"] or c["slot"] in taken:
            continue
        taken.add(c["slot"])
        lines.append(" ".join([c["slot"], *(f"{v:.6g}" for v in (*c["eye"], *c["look_at"], *c["up"], c["fov_degrees"])), label]))
    with open(os.path.splitext(out_json)[0] + ".txt", "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print("COSMETIC_CAMERAS read", len(cameras), "cameras ->", out_json)


PREFERRED = ["Tee", "Trucker_cap", "Jeans", "Shoes", "Deck"]  # the camera a slot uses when several share it


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if not argv:
        raise SystemExit(__doc__)
    if argv[0] == "build":
        items = []
        for spec in argv[2:]:
            parts = spec.split("=")
            items.append((parts[0], parts[1], parts[2] if len(parts) > 2 else ""))
        build(argv[1], items)
    elif argv[0] == "render":
        render(argv[1])
    elif argv[0] == "read":
        read(argv[1])
    else:
        raise SystemExit(__doc__)


main()
