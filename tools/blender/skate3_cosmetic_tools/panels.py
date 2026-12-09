# SPDX-License-Identifier: GPL-3.0-only
import bpy

from . import categories, character, export, skaters


class _Panel:
    bl_space_type = "VIEW_3D"
    bl_region_type = "UI"
    bl_category = "S3 Cosmetics"


class S3COS_PT_skaters(_Panel, bpy.types.Panel):
    bl_label = "1. Skaters"

    def draw(self, context):
        col = self.layout.column(align=True)
        if not skaters.available():
            col.label(text="The kit's skaters are missing", icon="ERROR")
            col.label(text="Install the kit's zip (Edit > Preferences > Add-ons)")
            return
        row = col.row(align=True)
        for g, label in (("female", "Female"), ("male", "Male")):
            arm, _ = skaters.skater(g)
            op = row.operator("s3cos.spawn", text=("Show " if arm else "Spawn ") + label, icon="OUTLINER_OB_ARMATURE")
            op.gender = g
        col.separator()
        col.label(text="Model your item around the skater.", icon="INFO")
        col.label(text="Need extra bones? Add them to the skeleton,")
        col.label(text="parented under one of the game's bones.")


class S3COS_PT_item(_Panel, bpy.types.Panel):
    bl_label = "2. Item"

    def draw(self, context):
        layout = self.layout
        o = context.object
        if o is None or o.type not in ("MESH", "CURVE") or not o.s3_item.enabled:
            layout.operator("s3cos.make_item", icon="ADD")
            layout.label(text="Select what you modelled first")
            return
        s = o.s3_item
        col = layout.column()
        col.prop(s, "name")
        col.prop(s, "category")
        cat = categories.BY_KEY[s.category]
        col.label(text=cat[8], icon="INFO")
        if s.category == "PIERCING":
            col.prop(s, "location")
        col.separator()
        col.prop(s, "gender")
        col.prop(s, "modelled_on")
        if s.gender == "BOTH" or s.gender != s.modelled_on:
            col.prop(s, "fit")
        col.separator()
        col.prop(s, "weights")
        if s.weights == "AUTO":
            col.prop(s, "movement")
        col.prop(s, "physics")
        if s.physics != "NONE":
            col.prop(s, "sway")
        if categories.slot_of(s.category) or s.category in ("NECKLACE", "BODY_PROP"):
            col.prop(s, "over_clothes")
        layout.separator()
        layout.label(text="Look: the item's material (Principled BSDF)", icon="MATERIAL")
        layout.operator("s3cos.unmake_item", icon="X")


class S3COS_PT_pack(_Panel, bpy.types.Panel):
    bl_label = "3. Export"

    def draw(self, context):
        layout = self.layout
        p = context.scene.s3_pack
        col = layout.column()
        col.prop(p, "name")
        col.prop(p, "author")
        col.prop(p, "version")
        col.prop(p, "description")
        col.prop(p, "pictures")
        items = export.item_objects(context.scene)
        layout.label(text="%d item(s) in the pack" % len(items))
        errors, warnings = export.check(context.scene)
        for e in errors:
            layout.label(text=e, icon="ERROR")
        for w in warnings[:4]:
            layout.label(text=w, icon="QUESTION")
        row = layout.row()
        row.scale_y = 1.5
        row.enabled = not errors
        row.operator("s3cos.export", icon="EXPORT")


class S3COS_PT_character(_Panel, bpy.types.Panel):
    bl_label = "Full Character"
    bl_options = {"DEFAULT_CLOSED"}

    def draw(self, context):
        layout = self.layout
        col = layout.column(align=True)
        col.label(text="A whole character from one .glb.", icon="INFO")
        col.label(text="Game bones keep their names: move them")
        col.label(text="(Edit Mode) to change proportions. Add your")
        col.label(text="own bones under them. Then Check, Export.")
        if not skaters.available():
            layout.label(text="The kit's skaters are missing", icon="ERROR")
            return
        row = layout.row(align=True)
        for g, label in (("female", "Female"), ("male", "Male")):
            row.operator("s3cos.new_character", text="New " + label, icon="OUTLINER_OB_ARMATURE").gender = g
        arm = character.find(context)
        if arm is None:
            layout.label(text="Select the character's skeleton")
            return
        c = context.scene.s3_char
        layout.label(text="%s character: %s" % (arm[character.TAG].title(), arm.name))
        col = layout.column()
        col.prop(c, "name")
        col.prop(c, "cid")
        layout.operator("s3cos.check_character", icon="CHECKMARK")
        errors = False
        for line in c.report.split("\n") if c.report else []:
            kind, text = line[:2], line[2:]
            errors = errors or kind == "E:"
            layout.label(text=text, icon={"E:": "ERROR", "W:": "QUESTION"}.get(kind, "DOT"))
        if any(line.startswith("E:") and ("Fix Bone Names" in line) for line in c.report.split("\n")):
            layout.operator("s3cos.fix_character_names", icon="SORTALPHA")
        if "Apply Transforms" in c.report:
            layout.operator("s3cos.fix_character_transforms", icon="OBJECT_ORIGIN")
        row = layout.row()
        row.scale_y = 1.5
        row.enabled = not errors
        row.operator("s3cos.export_character", icon="EXPORT")


classes = (S3COS_PT_skaters, S3COS_PT_item, S3COS_PT_pack, S3COS_PT_character)
