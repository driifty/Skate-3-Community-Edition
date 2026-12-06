# SPDX-License-Identifier: GPL-3.0-only
import os

import bpy
from bpy.props import EnumProperty, StringProperty
from bpy_extras.io_utils import ExportHelper

from . import export, skaters


class S3COS_OT_spawn(bpy.types.Operator):
    """Bring in the game's default skater to model on, with the game's skeleton"""
    bl_idname = "s3cos.spawn"
    bl_label = "Spawn Skater"
    bl_options = {"REGISTER", "UNDO"}

    gender: EnumProperty(items=[("female", "Female", ""), ("male", "Male", "")], default="female")

    def execute(self, context):
        try:
            skaters.spawn(self.gender)
        except FileNotFoundError as e:
            self.report({"ERROR"}, str(e))
            return {"CANCELLED"}
        self.report({"INFO"}, "The %s skater is in. Model your item around them" % self.gender)
        return {"FINISHED"}


class S3COS_OT_make_item(bpy.types.Operator):
    """Make the selected objects cosmetic items of the pack (each one its own item; join pieces first, or parent them to one)"""
    bl_idname = "s3cos.make_item"
    bl_label = "Make Item"
    bl_options = {"REGISTER", "UNDO"}

    @classmethod
    def poll(cls, context):
        return any(o.type in ("MESH", "CURVE") for o in context.selected_objects)

    def execute(self, context):
        female, _ = skaters.skater("female")
        male, _ = skaters.skater("male")
        made = 0
        for o in context.selected_objects:
            if o.type not in ("MESH", "CURVE") or o.s3_item.enabled:
                continue
            s = o.s3_item
            s.enabled = True
            s.name = o.name.replace("_", " ").replace(".", " ").strip().title()
            s.modelled_on = "MALE" if (male is not None and female is None) else "FEMALE"
            s.category = "TSHIRT"
            made += 1
        self.report({"INFO"}, "%d item(s): pick each one's category in the panel" % made)
        return {"FINISHED"}


class S3COS_OT_unmake_item(bpy.types.Operator):
    """This object is no item of the pack any more"""
    bl_idname = "s3cos.unmake_item"
    bl_label = "Remove from Pack"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        if context.object:
            context.object.s3_item.enabled = False
        return {"FINISHED"}


class S3COS_OT_export(bpy.types.Operator, ExportHelper):
    """Make the cosmetics pack: every item as the game's mesh for each skater it is for, its textures, its Edit Skater picture,
    all in one .sce to import in the launcher (Mods > Import SCE)"""
    bl_idname = "s3cos.export"
    bl_label = "Export Pack"
    filename_ext = ".sce"
    filter_glob: StringProperty(default="*.sce", options={"HIDDEN"})

    def invoke(self, context, event):
        if not self.filepath:
            base = bpy.path.abspath("//") or os.path.expanduser("~")
            self.filepath = os.path.join(base, export.slug(context.scene.s3_pack.name, "my_cosmetics") + ".sce")
        return ExportHelper.invoke(self, context, event)

    def execute(self, context):
        lines = []
        try:
            entries = export.export_pack(context.scene, self.filepath, report=lines.append)
        except Exception as e:  # (a problem with an item: said, nothing written)
            self.report({"ERROR"}, str(e))
            return {"CANCELLED"}
        for line in lines:
            print("S3 Cosmetics:", line)
        self.report({"INFO"}, "%d entries written to %s: import it in the launcher (Mods > Import SCE)" % (len(entries), self.filepath))
        return {"FINISHED"}


classes = (S3COS_OT_spawn, S3COS_OT_make_item, S3COS_OT_unmake_item, S3COS_OT_export)
