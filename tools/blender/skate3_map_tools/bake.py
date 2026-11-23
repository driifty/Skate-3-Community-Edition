# SPDX-License-Identifier: GPL-3.0-only
"""Lightmap baking: a `Lightmap` UV map, a `Lightmap` image node per material and a Cycles bake into it."""
import math

import bpy

from . import export_map

LIGHTMAP_UV = "Lightmap"
BAKE_TYPES = ("AO", "DIFFUSE")


def _get_active_render(layers):
    if hasattr(layers, "active_render"):
        return layers.active_render
    return next((l for l in layers if l.active_render), None)  # Blender 4.2: a flag on each layer


def _set_active_render(layers, layer):
    if hasattr(layers, "active_render"):
        layers.active_render = layer
    else:
        layer.active_render = True


def drawn_meshes(scene):
    return [o for o in scene.objects if o.type == "MESH" and not o.hide_viewport and o.visible_get() and export_map.role_of(o) in {"both", "visual"}]


def _material_tree(material):
    if bpy.app.version < (5, 0, 0) and not material.use_nodes:
        material.use_nodes = True
    return material.node_tree


def _enter_object_mode(context):
    if context.object is not None and context.object.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")


def ensure_lightmap_uv(context, obj, method="SMART", margin=0.02):
    """Makes sure the mesh has a UV map called Lightmap (unwrapped if new) without changing the first UV map.
    Returns True when it was created."""
    mesh = obj.data
    layers = mesh.uv_layers
    if layers.get(LIGHTMAP_UV) is not None:
        return False
    if len(layers) >= 8:
        raise RuntimeError("%s already has 8 UV maps" % obj.name)
    active, render = layers.active, _get_active_render(layers)
    active_name, render_name = (active.name if active else None), (render.name if render else None)
    layer = layers.new(name=LIGHTMAP_UV)
    layers.active = layer
    view_layer = context.view_layer
    previous = view_layer.objects.active
    for o in view_layer.objects:
        if o.select_get():
            o.select_set(False)
    obj.select_set(True)
    view_layer.objects.active = obj
    try:
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        if method == "LIGHTMAP":
            bpy.ops.uv.lightmap_pack(PREF_CONTEXT="ALL_FACES", PREF_PACK_IN_ONE=True, PREF_MARGIN_DIV=max(0.01, margin * 5.0))
        else:
            bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=margin)
    finally:
        if obj.mode != "OBJECT":
            bpy.ops.object.mode_set(mode="OBJECT")
    if active_name is not None and layers.get(active_name) is not None:
        layers.active = layers.get(active_name)
    if render_name is not None and layers.get(render_name) is not None:
        _set_active_render(layers, layers.get(render_name))
    if previous is not None:
        view_layer.objects.active = previous
    return True


def make_materials_single_user(obj):
    """Gives the object its own copy of every material that other things use too (so each pair bakes on its own).
    A mesh shared with other objects is copied first. Returns the list of materials of the object."""
    if obj.data.users > 1:
        obj.data = obj.data.copy()
    if not obj.data.materials:
        material = bpy.data.materials.new("%s_lightmap" % obj.name)
        material["s3_surface"] = "concrete"
        obj.data.materials.append(material)
    for index, slot in enumerate(obj.material_slots):
        material = slot.material
        if material is None:
            material = bpy.data.materials.new("%s_lightmap" % obj.name)
            material["s3_surface"] = "concrete"
            obj.data.materials[index] = material
        elif material.users > 1:
            copy = material.copy()
            copy.name = "%s.%s" % (material.name, obj.name)
            obj.data.materials[index] = copy
    seen, out = set(), []
    for slot in obj.material_slots:
        if slot.material is not None and slot.material.name not in seen:
            seen.add(slot.material.name)
            out.append(slot.material)
    return out


def lightmap_image(obj, material, resolution):
    name = "%s_%s_lightmap" % (obj.name, material.name)
    image = bpy.data.images.get(name)
    if image is not None and tuple(image.size) != (resolution, resolution):
        for m in bpy.data.materials:
            if m.node_tree:
                for n in m.node_tree.nodes:
                    if getattr(n, "image", None) is image:
                        n.image = None
        bpy.data.images.remove(image)
        image = None
    if image is None:
        image = bpy.data.images.new(name, resolution, resolution, alpha=False)
    image.colorspace_settings.name = "Non-Color"
    image.generated_color = (0.0, 0.0, 0.0, 1.0)
    return image


def lightmap_node(material, image):
    tree = _material_tree(material)
    node = next((n for n in tree.nodes if n.type == "TEX_IMAGE" and (n.label or n.name).strip().lower() in export_map.LIGHTMAP_NAMES), None)
    if node is None:
        node = tree.nodes.new("ShaderNodeTexImage")
        node.label = "Lightmap"
        node.name = "Lightmap"
        node.location = (-700, -300)
    node.image = image
    return node


def bake_lighting(context, objects, resolution=512, bake_type="AO", samples=16, margin=4, method="SMART", uv_margin=0.02):
    """Bakes lighting for the mesh objects. Returns a list of (object name, material name, image name).
    Each object gets its own copy of any material it shares (so the bakes do not overlap)."""
    if bake_type not in BAKE_TYPES:
        raise ValueError("bake_type must be one of %s" % (BAKE_TYPES,))
    objects = [o for o in objects if o.type == "MESH"]
    if not objects:
        return []
    scene = context.scene
    saved = (scene.render.engine, scene.cycles.samples, scene.cycles.use_denoising, scene.render.bake.margin, scene.render.bake.use_clear)
    view_layer = context.view_layer
    previous_active = view_layer.objects.active
    previous_selection = [o for o in view_layer.objects if o.select_get()]
    results = []
    try:
        _enter_object_mode(context)
        scene.render.engine = "CYCLES"
        scene.cycles.samples = int(samples)
        scene.cycles.use_denoising = False
        scene.render.bake.margin = int(margin)
        scene.render.bake.use_clear = True
        targets = []
        for obj in objects:
            ensure_lightmap_uv(context, obj, method, uv_margin)
            pairs = []
            for material in make_materials_single_user(obj):
                image = lightmap_image(obj, material, int(resolution))
                lightmap_node(material, image)
                pairs.append((material, image))
            targets.append((obj, pairs))
        for obj, pairs in targets:
            mesh = obj.data
            saved_uv = (mesh.uv_layers.active.name if mesh.uv_layers.active else None)
            mesh.uv_layers.active = mesh.uv_layers.get(LIGHTMAP_UV)
            for o in view_layer.objects:
                if o.select_get():
                    o.select_set(False)
            obj.select_set(True)
            view_layer.objects.active = obj
            for material, image in pairs:  # the active node of each material is its bake target
                tree = material.node_tree
                for n in tree.nodes:
                    n.select = False
                node = next(n for n in tree.nodes if n.type == "TEX_IMAGE" and n.image is image)
                node.select = True
                tree.nodes.active = node
            try:
                if bake_type == "AO":
                    bpy.ops.object.bake(type="AO", margin=int(margin), use_clear=True)
                else:
                    bpy.ops.object.bake(type="DIFFUSE", pass_filter={"DIRECT", "INDIRECT"}, margin=int(margin), use_clear=True)
            finally:
                if saved_uv is not None and mesh.uv_layers.get(saved_uv) is not None:
                    mesh.uv_layers.active = mesh.uv_layers.get(saved_uv)
            for material, image in pairs:
                image.pack()
                results.append((obj.name, material.name, image.name))
    finally:
        scene.render.engine, scene.cycles.samples, scene.cycles.use_denoising, scene.render.bake.margin, scene.render.bake.use_clear = saved
        for o in view_layer.objects:
            if o.select_get():
                o.select_set(False)
        for o in previous_selection:
            if o.name in view_layer.objects:
                o.select_set(True)
        if previous_active is not None and previous_active.name in view_layer.objects:
            view_layer.objects.active = previous_active
    return results
