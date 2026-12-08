# SPDX-License-Identifier: GPL-3.0-only
"""Export: the scene's items as a cosmetics pack the launcher imports (.sce: info.json, thumb.png, mod/), docs/MODDING.md "Custom
cosmetics". For each item and each gender it is for: one mesh in the game's space, weighted to the game's skeleton (automatic from the
skater's body under it, or its own painted weights with any added bones folded into the game's bone they hang from), fitted to the
other skater's body when it was modelled on the other one; its colour and maps from its material; its Edit Skater picture."""
import json
import math
import os
import re
import shutil
import tempfile
import zipfile

import bpy
from mathutils import Vector

from . import categories, kit, skaters


def slug(text, fallback="item"):
    s = re.sub(r"[^a-z0-9]+", "_", text.lower()).strip("_")
    return s[:48] or fallback


def item_objects(scene):
    """The items: objects marked as one, each with its children (meshes and curves) as part of it."""
    out = []
    for o in scene.objects:
        if o.type in ("MESH", "CURVE") and o.s3_item.enabled and not (o.parent and o.parent.s3_item.enabled):
            parts = [o] + [c for c in o.children_recursive if c.type in ("MESH", "CURVE")]
            out.append((o, parts))
    return out


def check(scene):
    """Problems that stop an export, and warnings, for the panel and the export."""
    errors, warnings = [], []
    items = item_objects(scene)
    if not items:
        errors.append("No items: select what you modelled and press Make Item")
    ids = {}
    for o, parts in items:
        s = o.s3_item
        name = s.name or o.name
        iid = slug(name)
        if iid in ids:
            errors.append("\"%s\" and \"%s\" have the same name" % (name, ids[iid]))
        ids[iid] = name
        for p in parts:
            if p.type == "MESH" and not p.data.uv_layers:
                warnings.append("\"%s\": %s has no UVs (its texture will be one colour)" % (name, p.name))
        loops = sum(len(p.data.loops) for p in parts if p.type == "MESH")
        if loops > 65535:
            warnings.append("\"%s\" may have more than 65,535 points in the game (%d face corners): it may not load" % (name, loops))
    return errors, warnings


def picture(obj, skater_parts, path, size=256):
    """The item on its skater, close on the item (the body faded behind it), as a transparent PNG. obj may be a list of objects
    (a whole character: its meshes, framed together)."""
    scene = bpy.context.scene
    targets = list(obj) if isinstance(obj, (list, tuple)) else [obj]
    saved = (scene.camera, scene.render.engine, scene.render.resolution_x, scene.render.resolution_y, scene.render.film_transparent,
             scene.render.filepath, scene.render.image_settings.file_format)
    hidden = []
    for o in scene.objects:
        if o not in targets and o not in skater_parts and not o.hide_render:
            o.hide_render = True
            hidden.append(o)
    cam_data = bpy.data.cameras.new("s3_picture")
    cam = bpy.data.objects.new("s3_picture", cam_data)
    scene.collection.objects.link(cam)
    pts = [t.matrix_world @ v.co for t in targets for v in t.data.vertices] or [Vector()]
    lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    centre = (lo + hi) / 2
    span = max((hi - lo).length, 0.08)
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = span * 1.15
    direction = Vector((0.45, -1.0, 0.25)).normalized()  # from the front, a little to the side and above
    cam.location = centre + direction * (span * 3 + 1.0)
    cam.rotation_euler = (-direction).to_track_quat("-Z", "Y").to_euler()
    cam_data.clip_end = 100
    light = None
    try:
        scene.camera = cam
        scene.render.engine = "BLENDER_WORKBENCH"
        scene.display.shading.light = "STUDIO"
        scene.display.shading.color_type = "TEXTURE"
        scene.render.resolution_x = scene.render.resolution_y = size
        scene.render.film_transparent = True
        scene.render.image_settings.file_format = "PNG"
        scene.render.filepath = path
        bpy.ops.render.render(write_still=True)
    finally:
        scene.camera, scene.render.engine, scene.render.resolution_x, scene.render.resolution_y, scene.render.film_transparent, \
            scene.render.filepath, scene.render.image_settings.file_format = saved
        bpy.data.objects.remove(cam)
        bpy.data.cameras.remove(cam_data)
        for o in hidden:
            o.hide_render = False
    return path


def write_pack(work, out_path):
    """Packs the folder `work` as a .sce (a zip) when out_path ends in .sce, else copies it as a folder. Returns the path."""
    out_path = bpy.path.abspath(out_path)
    if out_path.lower().endswith(".sce"):
        os.makedirs(os.path.dirname(os.path.abspath(out_path)) or ".", exist_ok=True)
        with zipfile.ZipFile(out_path, "w", zipfile.ZIP_DEFLATED) as z:
            for root, _, files in os.walk(work):
                for fn in files:
                    full = os.path.join(root, fn)
                    z.write(full, os.path.relpath(full, work).replace(os.sep, "/"))
    else:
        if os.path.isdir(out_path):
            shutil.rmtree(out_path)
        shutil.copytree(work, out_path)
    return out_path


def export_pack(scene, out_path, report=print):
    """Writes the pack: a .sce (a zip) when out_path ends in .sce, else a folder. Returns the entries written."""
    errors, warnings = check(scene)
    if errors:
        raise ValueError("; ".join(errors))
    for w in warnings:
        report("WARNING: " + w)
    pack = scene.s3_pack
    work = tempfile.mkdtemp(prefix="s3_pack_")
    mod = os.path.join(work, "mod")
    os.makedirs(mod)
    entries = []
    view = bpy.context.view_layer
    active, mode = view.objects.active, (view.objects.active.mode if view.objects.active else "OBJECT")
    if mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    temporary = []  # skaters brought in to fit or weigh an item (removed at the end)
    shown = []      # the skaters already here, and whether they were shown (as they were at the end)
    try:
        bodies = {}

        def body(gender, parts_wanted):
            key = (gender, parts_wanted)
            if key not in bodies:
                arm, parts = skaters.skater(gender)
                if arm is None:
                    temporary.append(gender)
                elif gender not in [g for g, _ in shown]:
                    shown.append((gender, skaters.shown(gender)))
                arm, parts = skaters.spawn(gender)  # visible while the export works (the glTF export takes what can be selected)
                use = [p for p in parts if p.get("s3_part") in parts_wanted] or [p for p in parts if p.get("s3_part") != "Hair"]
                b = kit.joined(use, "s3_body_%s_%s" % (gender, "_".join(parts_wanted)))
                bodies[key] = (arm, parts, b, kit.Surface(b))
            return bodies[key]
        thumb = None
        for o, parts in item_objects(scene):
            s = o.s3_item
            name = s.name or o.name
            iid = slug(name)
            first = s.modelled_on.lower()
            genders = ["female", "male"] if s.gender == "BOTH" else [s.gender.lower()]
            genders.sort(key=lambda g: g != first)  # the one it was modelled on first
            surf = kit.material_surface(o)
            fields = kit.write_surface(mod, iid, surf)
            source = kit.realize(parts, "s3_src_" + iid)
            wanted = categories.body_of(s.category)
            arm_first, parts_first, body_first, surface_first = body(first, wanted)
            if s.weights == "OWN":
                kit.own_weights(source, arm_first)
            for g in genders:
                obj = source.copy()
                obj.data = source.data.copy()
                scene.collection.objects.link(obj)
                arm, gparts, gbody, gsurface = body(g, wanted)
                moved = 0.0
                if g != first:
                    moved = kit.fit(obj, surface_first, gsurface, s.fit)
                if s.weights == "AUTO":
                    kit.weigh(obj, gbody, gsurface, s.movement)
                view.objects.active = obj
                bpy.ops.object.select_all(action="DESELECT")
                obj.select_set(True)
                bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
                bpy.ops.object.vertex_group_normalize_all(lock_active=False)
                kit.skin_to(obj, arm)
                mesh_file = "%s_%s.glb" % (iid, g)
                kit.export_glb(obj, arm, os.path.join(mod, mesh_file))
                entry = {"id": "%s_%s" % (iid, g[0]), "name": name, "model": categories.model_of(s.category, g), "mesh_file": mesh_file}
                entry.update(fields)
                word, slot = categories.category_word(s.category), categories.slot_of(s.category)
                if word:
                    entry["cosmetic_category"] = word
                if slot:
                    entry["slot"] = slot
                if s.category == "PIERCING":
                    entry["location"] = s.location
                if s.physics == "CLOTH":
                    entry["cloth"] = round(s.sway, 4)
                elif s.physics == "ROPE":
                    entry["rope"] = True
                    entry["cloth"] = round(s.sway, 4)
                if s.over_clothes:
                    entry["over_clothes"] = True
                if pack.pictures:
                    shot = os.path.join(mod, entry["id"] + "_thumb.png")
                    try:
                        picture(obj, gparts, shot)
                        entry["thumbnail"] = os.path.basename(shot)
                        thumb = thumb or shot
                    except Exception as e:  # (no picture is no failure: the launcher makes one)
                        report("WARNING: no picture for %s (%s)" % (name, e))
                entries.append(entry)
                report("%s (%s): %d points%s" % (name, g, len(obj.data.vertices), "" if g == first else ", fitted to the %s skater (moved up to %.1f mm)" % (g, moved * 1000)))
                bpy.data.objects.remove(obj)
            bpy.data.objects.remove(source)
        info = {"id": slug(pack.name, "my_cosmetics"), "name": pack.name or "My Cosmetics", "version": pack.version or "1.0.0",
                "author": pack.author, "description": pack.description, "type": "cosmetics_texture", "cosmetic_data": entries}
        with open(os.path.join(work, "info.json"), "w", encoding="utf-8") as f:
            json.dump(info, f, indent=2)
        if thumb:
            shutil.copyfile(thumb, os.path.join(work, "thumb.png"))
        out_path = write_pack(work, out_path)
        report("%d entries -> %s" % (len(entries), out_path))
        return entries
    finally:
        for key, (arm, parts, b, surface) in list(bodies.items()):
            if b.name in bpy.data.objects:
                bpy.data.objects.remove(b)
        for g in temporary:
            skaters.remove(g)
        for g, was in shown:
            skaters.show(g, was)
        shutil.rmtree(work, ignore_errors=True)
        if active is not None and active.name in bpy.data.objects:
            view.objects.active = active
