# SPDX-License-Identifier: GPL-3.0-only
import os

import bpy
from bpy.props import EnumProperty, StringProperty
from bpy_extras.io_utils import ExportHelper

from . import character, export, skaters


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


def _object_mode(context):
    if context.object is not None and context.object.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")


def _run_check(context, arm):
    errors, warnings, info = character.check(arm)
    context.scene.s3_char.report = "\n".join(["E:" + e for e in errors] + ["W:" + w for w in warnings] + ["I:" + i for i in info])
    return errors, warnings, info


class S3COS_OT_new_character(bpy.types.Operator):
    """Start a full character from the game's skater: a copy of its skeleton and body to reshape, replace, move bones of and add bones to"""
    bl_idname = "s3cos.new_character"
    bl_label = "New Character"
    bl_options = {"REGISTER", "UNDO"}

    gender: EnumProperty(items=[("female", "Female", ""), ("male", "Male", "")], default="female")

    def execute(self, context):
        _object_mode(context)
        try:
            arm = character.new_character(self.gender)
        except FileNotFoundError as e:
            self.report({"ERROR"}, str(e))
            return {"CANCELLED"}
        for o in context.view_layer.objects:
            o.select_set(False)
        arm.select_set(True)
        context.view_layer.objects.active = arm
        context.scene.s3_char.report = ""
        self.report({"INFO"}, "A %s character is in (the skater's own is hidden). Reshape it, move or add bones, then Check" % self.gender)
        return {"FINISHED"}


class S3COS_OT_check_character(bpy.types.Operator):
    """Check the character against what the game accepts"""
    bl_idname = "s3cos.check_character"
    bl_label = "Check Character"

    def execute(self, context):
        _object_mode(context)
        errors, warnings, _ = _run_check(context, character.find(context))
        self.report({"ERROR"} if errors else {"INFO"}, "%d problem(s), %d warning(s): see the panel" % (len(errors), len(warnings)))
        return {"FINISHED"}


class S3COS_OT_fix_character_names(bpy.types.Operator):
    """Rename the bones of your own whose names the game refuses (a game bone keeps its name)"""
    bl_idname = "s3cos.fix_character_names"
    bl_label = "Fix Bone Names"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        _object_mode(context)
        arm = character.find(context)
        if arm is None:
            return {"CANCELLED"}
        renames = character.fix_names(arm)
        _run_check(context, arm)
        self.report({"INFO"}, "%d bone(s) renamed" % len(renames))
        return {"FINISHED"}


class S3COS_OT_fix_character_transforms(bpy.types.Operator):
    """Apply the skeleton's and the meshes' location, rotation and scale (the game reads the character where it stands)"""
    bl_idname = "s3cos.fix_character_transforms"
    bl_label = "Apply Transforms"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        _object_mode(context)
        arm = character.find(context)
        if arm is None:
            return {"CANCELLED"}
        character.fix_transforms(arm)
        _run_check(context, arm)
        return {"FINISHED"}


class S3COS_OT_export_character(bpy.types.Operator, ExportHelper):
    """Make the character's pack (.sce): its .glb (skeleton, meshes, materials), its picture and info.json, to import in the launcher"""
    bl_idname = "s3cos.export_character"
    bl_label = "Export Character"
    filename_ext = ".sce"
    filter_glob: StringProperty(default="*.sce", options={"HIDDEN"})

    def invoke(self, context, event):
        if not self.filepath:
            base = bpy.path.abspath("//") or os.path.expanduser("~")
            self.filepath = os.path.join(base, character_id(context) + ".sce")
        return ExportHelper.invoke(self, context, event)

    def execute(self, context):
        _object_mode(context)
        arm = character.find(context)
        c, p = context.scene.s3_char, context.scene.s3_pack
        lines = []
        try:
            entry = character.export_character(arm, c.name or "My Character", character_id(context), self.filepath, author=p.author,
                                               version=p.version, description=p.description, pictures=p.pictures, report=lines.append)
        except Exception as e:  # (a problem with the character: said, nothing written)
            self.report({"ERROR"}, str(e))
            return {"CANCELLED"}
        for line in lines:
            print("S3 Cosmetics:", line)
        self.report({"INFO"}, "%s written to %s: import it in the launcher (Mods > Import SCE)" % (entry["name"], self.filepath))
        return {"FINISHED"}


def character_id(context):
    c = context.scene.s3_char
    return export.slug(c.cid or c.name, "my_character")


classes = (S3COS_OT_spawn, S3COS_OT_make_item, S3COS_OT_unmake_item, S3COS_OT_export, S3COS_OT_new_character, S3COS_OT_check_character,
           S3COS_OT_fix_character_names, S3COS_OT_fix_character_transforms, S3COS_OT_export_character)
