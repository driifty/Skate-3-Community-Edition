# SPDX-License-Identifier: GPL-3.0-only
import math
import os
import subprocess
import sys
import tempfile

import bmesh
import bpy
from bpy.props import BoolProperty, EnumProperty, IntProperty, StringProperty
from bpy_extras.io_utils import ExportHelper
from mathutils import Matrix, Vector

from . import bake, challenges, checks, export_map, prefs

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


class S3_OT_add_picture_camera(bpy.types.Operator):
    bl_idname = "s3.add_picture_camera"
    bl_label = "Map Picture Camera"
    bl_description = ("Add the camera the map's picture (its thumbnail in the game's map lists) is drawn from when the game packs the "
                      "map: placed where the 3D view looks from now. Move and aim it like any camera")
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        data = bpy.data.cameras.new("Map Picture")
        data.lens = 24.0
        obj = bpy.data.objects.new("Map Picture", data)
        obj["s3_role"] = "picture"
        space = context.space_data
        view = space.region_3d if space is not None and space.type == "VIEW_3D" else None
        if view is not None:
            obj.matrix_world = view.view_matrix.inverted()
        else:  # (no 3D view: above the cursor, looking down at it)
            obj.location = context.scene.cursor.location + Vector((0.0, -20.0, 15.0))
            obj.rotation_euler = (math.radians(55.0), 0.0, 0.0)
        _link(context, obj)
        activate(context, obj)
        others = [o.name for o in context.scene.objects if o is not obj and export_map.role_of(o) == "picture"]
        if others:
            self.report({"WARNING"}, "There is already a Map Picture camera (%s): only one is used" % ", ".join(others))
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
    bl_description = "Add a part (boundary, start, wait, gate) to the active challenge"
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


# ---- sharing: map packs (built and sealed by the game: viewer/map_pack.hpp, research/CUSTOM_MAPS.md "Map packs")
PACK_EXTENSION = ".s3map"


def pack_command(exe, blend, out, blender=""):
    """The game's own packer: Blender exports the map (this Blender when given), the game packs and seals it."""
    return [exe, "--pack-map", blend, out] + (["--blender", blender] if blender else [])


def pack_result(lines):
    """(ok, text) from the game's output lines: its S3PACK OK line, else what went wrong."""
    done = [l for l in lines if l.startswith("S3PACK OK ")]
    if done:
        return True, done[-1][len("S3PACK OK "):]
    errors = [l[len("S3PACK ERROR: "):] for l in lines if l.startswith("S3PACK ERROR: ")]
    return False, (errors[-1] if errors else "the game stopped without packing the map")


def pack_summary(text):
    """The OK line's file name and size, for the panel: "snow sesh.s3map: 11.2 MB"."""
    name, _, rest = text.partition(": ")
    return "%s: %s" % (name, rest.split(" (")[0])


class S3_OT_pack_map(bpy.types.Operator, ExportHelper):
    bl_idname = "s3.pack_map"
    bl_label = "Pack for Sharing"
    bl_description = ("Save this .blend and have the game pack the map into one file to share (.s3map): ready to play with no "
                      "Blender, smaller and quicker to load, and sealed, so it cannot be opened or changed after it is packed. "
                      "Keep your .blend: the pack is not a way back to it")

    filename_ext = PACK_EXTENSION
    filter_glob: StringProperty(default="*" + PACK_EXTENSION, options={"HIDDEN"})

    _process = None
    _timer = None
    _log = None

    def invoke(self, context, event):
        if not bpy.data.filepath:
            self.report({"ERROR"}, "Save the .blend first (File > Save As): the pack is made from the saved file")
            return {"CANCELLED"}
        self.filepath = os.path.splitext(bpy.data.filepath)[0] + PACK_EXTENSION
        context.window_manager.fileselect_add(self)
        return {"RUNNING_MODAL"}

    def draw(self, context):
        self.layout.label(text="Put it in the game's maps folder,")
        self.layout.label(text="or send it to the people you play with.")
        self.layout.label(text="It is sealed: keep your .blend to change the map.")

    def execute(self, context):
        exe = prefs.exe_path(context)
        if not exe or not os.path.isfile(exe):
            self.report({"ERROR"}, "Set the game's path first: Edit > Preferences > Add-ons > Skate 3 Map Tools (the game packs the map)")
            return {"CANCELLED"}
        if not bpy.data.filepath:
            self.report({"ERROR"}, "Save the .blend first (File > Save As): the pack is made from the saved file")
            return {"CANCELLED"}
        out = bpy.path.ensure_ext(bpy.path.abspath(self.filepath), PACK_EXTENSION)
        bpy.ops.wm.save_mainfile()
        handle, self._log = tempfile.mkstemp(prefix="s3pack_", suffix=".log")
        os.close(handle)
        flags = getattr(subprocess, "CREATE_NO_WINDOW", 0) if sys.platform == "win32" else 0
        try:
            with open(self._log, "wb") as log:
                self._process = subprocess.Popen(pack_command(exe, bpy.data.filepath, out, bpy.app.binary_path), cwd=os.path.dirname(exe) or None,
                                                 stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, creationflags=flags)
        except OSError as error:
            self.report({"ERROR"}, "Could not start the game to pack the map: %s" % error)
            return {"CANCELLED"}
        wm = context.window_manager
        wm.s3ui_pack_result = "Packing %s ..." % os.path.basename(out)
        self._timer = wm.event_timer_add(0.25, window=context.window)
        wm.modal_handler_add(self)
        context.workspace.status_text_set("Packing %s for sharing (Esc stops it)" % os.path.basename(out))
        return {"RUNNING_MODAL"}

    def _finish(self, context):
        context.window_manager.event_timer_remove(self._timer)
        context.workspace.status_text_set(None)
        for area in (context.screen.areas if context.screen else ()):
            area.tag_redraw()

    def modal(self, context, event):
        wm = context.window_manager
        if event.type == "ESC":
            self._process.kill()
            self._finish(context)
            wm.s3ui_pack_result = "Packing stopped"
            self.report({"WARNING"}, "Packing stopped")
            return {"CANCELLED"}
        if event.type != "TIMER" or self._process.poll() is None:
            return {"PASS_THROUGH"}
        self._finish(context)
        try:
            with open(self._log, "rb") as f:
                lines = [l.strip() for l in f.read().decode("utf-8", "replace").splitlines()]
            os.remove(self._log)
        except OSError:
            lines = []
        ok, text = pack_result(lines)
        if ok and self._process.returncode == 0:
            wm.s3ui_pack_result = "Packed " + pack_summary(text)
            self.report({"INFO"}, "Packed " + text)
            return {"FINISHED"}
        wm.s3ui_pack_result = "Not packed: " + text
        self.report({"ERROR"}, "The map was not packed: " + text)
        return {"CANCELLED"}


def menu_export(self, context):
    self.layout.operator(S3_OT_pack_map.bl_idname, text="Skate 3 Map Pack (.s3map)")


def register_menus():
    bpy.types.TOPBAR_MT_file_export.append(menu_export)


def unregister_menus():
    bpy.types.TOPBAR_MT_file_export.remove(menu_export)


classes = (
    S3_OT_mark_grind, S3_OT_clear_grind, S3_OT_select_grind,
    S3_OT_add_spawn, S3_OT_add_picture_camera, S3_OT_add_oob, S3_OT_add_rail, S3_OT_add_collision, S3_OT_show_outliner_toggles,
    S3_OT_add_challenge, S3_MT_add_challenge, S3_OT_add_part, S3_OT_generate_gates, S3_OT_select_challenge, S3_OT_select_parent,
    S3_OT_check_map, S3_OT_focus_object, S3_OT_bake_lighting, S3_OT_play, S3_OT_pack_map,
)
