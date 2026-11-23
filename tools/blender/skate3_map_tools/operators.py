# SPDX-License-Identifier: GPL-3.0-only
import os
import subprocess
import sys

import bmesh
import bpy
from bpy.props import BoolProperty, EnumProperty, IntProperty, StringProperty
from mathutils import Matrix, Vector

from . import bake, challenges, checks, export_map, prefs, tricks

GRIND = export_map.GRIND_ATTRIBUTE


# ---- helpers
def activate(context, obj):
    for o in list(context.view_layer.objects):
        if o.select_get():
            o.select_set(False)
    obj.select_set(True)
    context.view_layer.objects.active = obj


def _link(context, obj):
    (context.collection or context.scene.collection).objects.link(obj)
    return obj


def grind_layer(bm, create=False):
    """The bmesh layer of s3_grind. Blender 4.2's bmesh has no bool layers (a boolean attribute shows up as an int layer):
    there this returns the int layer when the attribute already exists, and None otherwise (callers use the object-mode path)."""
    layers = bm.edges.layers
    if hasattr(layers, "bool"):
        layer = layers.bool.get(GRIND)
        if layer is None and create:
            layer = layers.bool.new(GRIND)
        return layer
    return layers.int.get(GRIND)


def _has_bool_layers(bm):
    return hasattr(bm.edges.layers, "bool")


_count_cache = {}   # Blender 4.2 only: the mesh's attribute data is empty in edit mode, so the count is remembered


def _in_object_mode(obj, fn):
    """Runs fn(mesh) with the edit-mode edits flushed (object mode), then returns to edit mode."""
    bpy.ops.object.mode_set(mode="OBJECT")
    try:
        return fn(obj.data)
    finally:
        bpy.ops.object.mode_set(mode="EDIT")


def set_grind_on_selected(obj, value):
    """Writes s3_grind on the selected edges of the mesh in edit mode. Returns how many edges were touched."""
    bm = bmesh.from_edit_mesh(obj.data)
    if not _has_bool_layers(bm):  # Blender 4.2: write the attribute through the mesh
        import numpy as np

        def write(mesh):
            n = len(mesh.edges)
            selected = np.zeros(n, dtype=bool)
            mesh.edges.foreach_get("select", selected)
            attribute = mesh.attributes.get(GRIND)
            if attribute is None:
                if not value:
                    return 0
                attribute = mesh.attributes.new(GRIND, "BOOLEAN", "EDGE")
            flags = np.zeros(n, dtype=bool)
            attribute.data.foreach_get("value", flags)
            flags[selected] = value
            attribute.data.foreach_set("value", flags)
            _count_cache[mesh.name] = int(flags.sum())
            return int(selected.sum())
        return _in_object_mode(obj, write)
    layer = grind_layer(bm, create=value)
    if layer is None:
        return 0
    count = 0
    for edge in bm.edges:
        if edge.select:
            edge[layer] = value
            count += 1
    bmesh.update_edit_mesh(obj.data, loop_triangles=False, destructive=False)
    return count


def select_grind_edges(obj):
    bm = bmesh.from_edit_mesh(obj.data)
    if not _has_bool_layers(bm):
        import numpy as np

        def select(mesh):
            attribute = mesh.attributes.get(GRIND)
            n = len(mesh.edges)
            flags = np.zeros(n, dtype=bool)
            if attribute is not None:
                attribute.data.foreach_get("value", flags)
            edges = np.empty(n * 2, dtype=np.int32)
            mesh.edges.foreach_get("vertices", edges)
            verts = np.zeros(len(mesh.vertices), dtype=bool)
            verts[edges.reshape(-1, 2)[flags].reshape(-1)] = True
            mesh.vertices.foreach_set("select", verts)
            mesh.edges.foreach_set("select", flags)
            mesh.polygons.foreach_set("select", np.zeros(len(mesh.polygons), dtype=bool))
            _count_cache[mesh.name] = int(flags.sum())
            return int(flags.sum())
        return _in_object_mode(obj, select)
    layer = grind_layer(bm)
    if layer is None:
        return 0
    for item in list(bm.verts) + list(bm.edges) + list(bm.faces):
        item.select_set(False)
    count = 0
    for edge in bm.edges:
        if edge[layer]:
            edge.select_set(True)
            count += 1
    bm.select_flush_mode()
    bmesh.update_edit_mesh(obj.data, loop_triangles=False, destructive=False)
    return count


def count_grind_edges(obj):
    if obj is None or obj.type != "MESH":
        return 0
    if obj.mode == "EDIT":
        bm = bmesh.from_edit_mesh(obj.data)
        layer = grind_layer(bm)
        if layer is not None:
            return sum(1 for e in bm.edges if e[layer])
        if _has_bool_layers(bm):
            return 0
        return _count_cache.get(obj.data.name)   # Blender 4.2 (None: not known yet)
    attribute = obj.data.attributes.get(GRIND)
    if attribute is None or attribute.domain != "EDGE":
        return 0
    return sum(1 for d in attribute.data if d.value)


class _EditMeshOperator:
    @classmethod
    def poll(cls, context):
        return context.edit_object is not None and context.edit_object.type == "MESH"


class S3_OT_mark_grind(_EditMeshOperator, bpy.types.Operator):
    bl_idname = "s3.mark_grind"
    bl_label = "Mark Grind Edge"
    bl_description = "Mark the selected edges as grind rails (the s3_grind edge attribute)"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        n = set_grind_on_selected(context.edit_object, True)
        self.report({"INFO"}, "Marked %d edge%s as grind" % (n, "" if n == 1 else "s"))
        return {"FINISHED"}


class S3_OT_clear_grind(_EditMeshOperator, bpy.types.Operator):
    bl_idname = "s3.clear_grind"
    bl_label = "Clear Grind Edge"
    bl_description = "Unmark the selected edges"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        n = set_grind_on_selected(context.edit_object, False)
        self.report({"INFO"}, "Cleared %d edge%s" % (n, "" if n == 1 else "s"))
        return {"FINISHED"}


class S3_OT_select_grind(_EditMeshOperator, bpy.types.Operator):
    bl_idname = "s3.select_grind"
    bl_label = "Select Grind Edges"
    bl_description = "Select only the edges that are marked as grind rails"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        n = select_grind_edges(context.edit_object)
        self.report({"INFO"}, "%d grind edge%s selected" % (n, "" if n == 1 else "s"))
        return {"FINISHED"}


# ---- Add
class S3_OT_add_spawn(bpy.types.Operator):
    bl_idname = "s3.add_spawn"
    bl_label = "Spawn Point"
    bl_description = "Add a spawn point at the 3D cursor (its local +Y is the way the skater faces)"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        obj = bpy.data.objects.new("Spawn", None)
        obj.empty_display_type, obj.empty_display_size = "SINGLE_ARROW", 1.5
        obj.location = context.scene.cursor.location
        obj["s3_role"] = "spawn"
        _link(context, obj)
        activate(context, obj)
        return {"FINISHED"}


def _box_mesh(name, size):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0, matrix=Matrix.Diagonal((size[0], size[1], size[2], 1.0)))
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    return mesh


class S3_OT_add_oob(bpy.types.Operator):
    bl_idname = "s3.add_out_of_bounds"
    bl_label = "Out Of Bounds Box"
    bl_description = "Add a wire box at the 3D cursor: touching it puts the skater back on the map"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        obj = bpy.data.objects.new("OutOfBounds", _box_mesh("OutOfBounds", (20.0, 20.0, 4.0)))
        obj.location = context.scene.cursor.location
        obj.display_type = "WIRE"
        obj["s3_role"] = "out_of_bounds"
        _link(context, obj)
        activate(context, obj)
        return {"FINISHED"}


class S3_OT_add_rail(bpy.types.Operator):
    bl_idname = "s3.add_rail"
    bl_label = "Grind Rail"
    bl_description = "Add a 2-point rail curve at the 3D cursor (add points in edit mode for a longer one)"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        obj = challenges.poly_curve(context, "Rail", [(0.0, -3.0, 0.0), (0.0, 3.0, 0.0)], context.scene.cursor.location.copy())
        obj["s3_role"] = "grind"
        obj["s3_grind_type"] = "rail"
        activate(context, obj)
        return {"FINISHED"}


class S3_OT_add_collision(bpy.types.Operator):
    bl_idname = "s3.add_collision"
    bl_label = "Collision Box"
    bl_description = "Add a solid box that is not drawn, at the 3D cursor"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        obj = bpy.data.objects.new("Collision", _box_mesh("Collision", (2.0, 2.0, 2.0)))
        obj.location = context.scene.cursor.location + Vector((0, 0, 1.0))
        obj.display_type = "WIRE"
        obj["s3_role"] = "collision"
        _link(context, obj)
        activate(context, obj)
        return {"FINISHED"}


class S3_OT_show_outliner_toggles(bpy.types.Operator):
    bl_idname = "s3.show_outliner_toggles"
    bl_label = "Show Toggles in Outliner"
    bl_description = ("Show the camera and arrow columns in every Outliner: camera off = not drawn in the game, "
                      "arrow off = not solid in the game")

    def execute(self, context):
        count = 0
        for window in context.window_manager.windows:
            for area in window.screen.areas:
                if area.type != "OUTLINER":
                    continue
                for space in area.spaces:
                    if space.type == "OUTLINER":
                        space.show_restrict_column_render = True
                        space.show_restrict_column_select = True
                        count += 1
                area.tag_redraw()
        self.report({"INFO"}, "Camera and arrow columns shown in %d Outliner%s" % (count, "" if count == 1 else "s"))
        return {"FINISHED"}


# ---- challenges
class S3_OT_add_challenge(bpy.types.Operator):
    bl_idname = "s3.add_challenge"
    bl_label = "Add Challenge"
    bl_description = "Add a challenge box of this type at the 3D cursor, with its default parts"
    bl_options = {"REGISTER", "UNDO"}

    kind: EnumProperty(name="Type", items=[(t["key"], t["label"], t["desc"]) for t in challenges.TYPES])

    def execute(self, context):
        main = challenges.create_challenge(context, self.kind)
        self.report({"INFO"}, "Added %s (%d parts)" % (main.name, len(challenges.parts_of(main))))
        return {"FINISHED"}


class S3_MT_add_challenge(bpy.types.Menu):
    bl_idname = "S3_MT_add_challenge"
    bl_label = "Add Challenge"

    def draw(self, context):
        for t in challenges.TYPES:
            self.layout.operator("s3.add_challenge", text=t["label"]).kind = t["key"]


_part_items_keepalive = []


def _part_items(self, context):
    obj = context.object if context else None
    root = challenges.challenge_root(obj) if obj else None
    info = challenges.type_info(root.get("s3_challenge")) if root else None
    items = [(p["part"], p["label"], p["desc"]) for p in info["parts"]] if info else [("none", "(select a challenge)", "")]
    _part_items_keepalive[:] = items
    return items


class _ChallengeOperator:
    @classmethod
    def poll(cls, context):
        return context.object is not None and challenges.challenge_root(context.object) is not None


class S3_OT_add_part(_ChallengeOperator, bpy.types.Operator):
    bl_idname = "s3.add_part"
    bl_label = "Add Part"
    bl_description = "Add a part (boundary, start, camera, ...) to the active challenge"
    bl_options = {"REGISTER", "UNDO"}

    part: EnumProperty(name="Part", items=_part_items)

    def execute(self, context):
        root = challenges.challenge_root(context.object)
        if self.part == "none" or self.part not in challenges.PARTS:
            return {"CANCELLED"}
        obj = challenges.add_part(context, root, self.part)
        activate(context, obj)
        return {"FINISHED"}


class S3_OT_generate_gates(_ChallengeOperator, bpy.types.Operator):
    bl_idname = "s3.generate_gates"
    bl_label = "Generate Gates"
    bl_description = "Replace the generated gates with boxes every Gate Spacing metres along the race line (hand-made gates stay)"
    bl_options = {"REGISTER", "UNDO"}

    @classmethod
    def poll(cls, context):
        root = challenges.challenge_root(context.object) if context.object else None
        return root is not None and root.type == "CURVE"

    def execute(self, context):
        root = challenges.challenge_root(context.object)
        made = challenges.generate_gates(context, root)
        self.report({"INFO"}, "%d gates generated" % len(made))
        return {"FINISHED"}


class S3_OT_select_challenge(_ChallengeOperator, bpy.types.Operator):
    bl_idname = "s3.select_challenge"
    bl_label = "Select Challenge and Parts"
    bl_description = "Select the challenge and everything that belongs to it"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        challenges.select_challenge(context, context.object)
        return {"FINISHED"}


class S3_OT_select_parent(_ChallengeOperator, bpy.types.Operator):
    bl_idname = "s3.select_parent"
    bl_label = "Select Challenge"
    bl_description = "Select this part's challenge box"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        activate(context, challenges.challenge_root(context.object))
        return {"FINISHED"}


# ---- tricks
class S3_OT_pick_trick(bpy.types.Operator):
    bl_idname = "s3.pick_trick"
    bl_label = "Pick Trick Group"
    bl_description = "Search the trick groups"
    bl_property = "group"
    bl_options = {"REGISTER", "UNDO"}

    target: EnumProperty(items=[("s3_trick", "Trick", ""), ("s3_tricks", "Tricks", "")], options={"HIDDEN", "SKIP_SAVE"})
    group: EnumProperty(name="Trick Group", items=tricks.group_items)

    @classmethod
    def poll(cls, context):
        return context.object is not None

    def invoke(self, context, event):
        context.window_manager.invoke_search_popup(self)
        return {"RUNNING_MODAL"}

    def execute(self, context):
        obj = context.object
        if self.target == "s3_tricks":
            obj["s3_tricks"] = tricks.append_group(obj.get("s3_tricks", ""), self.group)
        else:
            obj["s3_trick"] = self.group
        return {"FINISHED"}


class S3_OT_clear_trick(bpy.types.Operator):
    bl_idname = "s3.clear_trick"
    bl_label = "Clear"
    bl_description = "Empty the trick setting"
    bl_options = {"REGISTER", "UNDO"}

    target: EnumProperty(items=[("s3_trick", "Trick", ""), ("s3_tricks", "Tricks", "")], options={"HIDDEN", "SKIP_SAVE"})

    @classmethod
    def poll(cls, context):
        return context.object is not None

    def execute(self, context):
        context.object[self.target] = ""
        return {"FINISHED"}


class S3_OT_refresh_tricks(bpy.types.Operator):
    bl_idname = "s3.refresh_tricks"
    bl_label = "Refresh Trick List"
    bl_description = "Ask the game for its trick groups (runs the game exe with --dump-tricks)"

    def execute(self, context):
        ok, message = tricks.refresh(prefs.exe_path(context))
        self.report({"INFO"} if ok else {"ERROR"}, message)
        return {"FINISHED"} if ok else {"CANCELLED"}


# ---- check, bake, play
class S3_OT_check_map(bpy.types.Operator):
    bl_idname = "s3.check_map"
    bl_label = "Check My Map"
    bl_description = "Look for problems the game would complain about (or silently ignore)"

    def execute(self, context):
        problems = checks.run_checks(context)
        wm = context.window_manager
        wm.s3ui_problems.clear()
        for p in problems:
            item = wm.s3ui_problems.add()
            item.severity, item.text, item.object_name = p.severity, p.text, p.object or ""
        wm.s3ui_problem_index = 0
        text = checks.summary(problems)
        self.report({"ERROR"} if any(p.severity == "error" for p in problems) else {"INFO"}, text)
        return {"FINISHED"}


class S3_OT_focus_object(bpy.types.Operator):
    bl_idname = "s3.focus_object"
    bl_label = "Show Object"
    bl_description = "Select the object and frame it"

    name: StringProperty(options={"HIDDEN", "SKIP_SAVE"})

    def execute(self, context):
        obj = bpy.data.objects.get(self.name)
        if obj is None or obj.name not in context.view_layer.objects:
            return {"CANCELLED"}
        if context.object is not None and context.object.mode != "OBJECT":
            bpy.ops.object.mode_set(mode="OBJECT")
        activate(context, obj)
        try:
            bpy.ops.view3d.view_selected()
        except RuntimeError:
            pass
        return {"FINISHED"}


class S3_OT_bake_lighting(bpy.types.Operator):
    bl_idname = "s3.bake_lighting"
    bl_label = "Bake Lighting"
    bl_description = ("Bake lighting into a Lightmap texture for the selected meshes (all drawn meshes if none are selected). "
                      "Adds a Lightmap UV map and an image per material; a material or mesh shared by several objects is "
                      "made single-user per object first so the bakes do not overlap")
    bl_options = {"REGISTER", "UNDO"}

    resolution: EnumProperty(name="Resolution", items=[(str(r), "%d px" % r, "") for r in (256, 512, 1024, 2048)], default="512")
    bake_type: EnumProperty(name="Bake", items=[("AO", "Ambient Occlusion", "Soft shadow in the corners"),
                                                 ("DIFFUSE", "Diffuse Lighting", "Direct and indirect light from the scene, no colour")], default="AO")
    samples: IntProperty(name="Samples", default=32, min=1, max=4096)
    margin: IntProperty(name="Margin (px)", default=4, min=0, max=64)
    unwrap: EnumProperty(name="Unwrap", items=[("SMART", "Smart UV Project", ""), ("LIGHTMAP", "Lightmap Pack", "")], default="SMART")

    def invoke(self, context, event):
        return context.window_manager.invoke_props_dialog(self)

    def execute(self, context):
        objects = [o for o in context.selected_objects if o.type == "MESH"] or bake.drawn_meshes(context.scene)
        if not objects:
            self.report({"ERROR"}, "No mesh to bake")
            return {"CANCELLED"}
        try:
            done = bake.bake_lighting(context, objects, int(self.resolution), self.bake_type, self.samples, self.margin, self.unwrap)
        except Exception as error:
            self.report({"ERROR"}, "Bake failed: %s" % error)
            return {"CANCELLED"}
        self.report({"INFO"}, "Baked %d lightmap%s for %d object%s" % (len(done), "" if len(done) == 1 else "s", len(objects), "" if len(objects) == 1 else "s"))
        return {"FINISHED"}


def play_command(exe, blend):
    return [exe, "retail", blend]


class S3_OT_play(bpy.types.Operator):
    bl_idname = "s3.play"
    bl_label = "Play in Game"
    bl_description = "Save this .blend and start the game on it"

    def execute(self, context):
        exe = prefs.exe_path(context)
        if not exe or not os.path.isfile(exe):
            self.report({"ERROR"}, "Set the game's path first: Edit > Preferences > Add-ons > Skate 3 Map Tools")
            return {"CANCELLED"}
        if not bpy.data.filepath:
            self.report({"ERROR"}, "Save the .blend first (File > Save As): the game loads it from disk")
            return {"CANCELLED"}
        bpy.ops.wm.save_mainfile()
        flags = (getattr(subprocess, "DETACHED_PROCESS", 0) | getattr(subprocess, "CREATE_NEW_PROCESS_GROUP", 0)) if sys.platform == "win32" else 0
        try:
            subprocess.Popen(play_command(exe, bpy.data.filepath), cwd=os.path.dirname(exe) or None, creationflags=flags, close_fds=True)
        except OSError as error:
            self.report({"ERROR"}, "Could not start the game: %s" % error)
            return {"CANCELLED"}
        self.report({"INFO"}, "Started the game on %s" % os.path.basename(bpy.data.filepath))
        return {"FINISHED"}


classes = (
    S3_OT_mark_grind, S3_OT_clear_grind, S3_OT_select_grind,
    S3_OT_add_spawn, S3_OT_add_oob, S3_OT_add_rail, S3_OT_add_collision, S3_OT_show_outliner_toggles,
    S3_OT_add_challenge, S3_MT_add_challenge, S3_OT_add_part, S3_OT_generate_gates, S3_OT_select_challenge, S3_OT_select_parent,
    S3_OT_pick_trick, S3_OT_clear_trick, S3_OT_refresh_tricks,
    S3_OT_check_map, S3_OT_focus_object, S3_OT_bake_lighting, S3_OT_play,
)
