# SPDX-License-Identifier: GPL-3.0-only
import bpy

from . import challenges, export_map, operators, overlay, props


def context_view_layer():
    return getattr(bpy.context, "view_layer", None)


class _View3DPanel:
    bl_space_type = "VIEW_3D"
    bl_region_type = "UI"
    bl_category = "Skate 3"


def draw_material_rows(layout, material):
    layout.prop(material, "s3ui_surface")
    layout.prop(material, "s3ui_alpha")


class S3_PT_map(_View3DPanel, bpy.types.Panel):
    bl_label = "Map"
    bl_idname = "S3_PT_map"

    def draw(self, context):
        layout, scene = self.layout, context.scene
        layout.prop(scene, "s3ui_title")
        layout.prop(scene, "s3ui_sky")
        if scene.s3ui_sky == "Other":
            layout.prop(scene, "s3ui_sky_other")
        layout.prop(context.window_manager, "s3ui_overlay")
        box = layout.box()
        box.prop(scene, "s3ui_auto_grind")
        if scene.s3ui_auto_grind:
            col = box.column(align=True)
            col.prop(scene, "s3ui_auto_grind_angle")
            col.prop(scene, "s3ui_auto_grind_min_length")
            counts = overlay.rail_counts()
            if counts is not None:
                box.label(text="%d found, %d of your own" % (counts[1], counts[0]), icon="INFO")
        col = layout.column(align=True)
        col.operator("s3.check_map", icon="CHECKMARK")
        col.operator("s3.bake_lighting", icon="LIGHT")
        col.operator("s3.play", icon="PLAY")
        box = layout.box()
        box.label(text="Share", icon="PACKAGE")
        box.operator("s3.pack_map", text="Pack for Sharing", icon="EXPORT")
        result = context.window_manager.s3ui_pack_result
        if result:
            box.label(text=result, icon="ERROR" if result.startswith("Not packed") else "INFO")


class S3_UL_problems(bpy.types.UIList):
    def draw_item(self, context, layout, data, item, icon, active_data, active_propname, index):
        row = layout.row(align=True)
        row.label(text="", icon="ERROR" if item.severity == "error" else "INFO")
        row.label(text=item.text)
        if item.object_name:
            op = row.operator("s3.focus_object", text=item.object_name, icon="RESTRICT_SELECT_OFF")
            op.name = item.object_name


class S3_PT_check_results(_View3DPanel, bpy.types.Panel):
    bl_label = "Check Results"
    bl_parent_id = "S3_PT_map"
    bl_options = {"DEFAULT_CLOSED"}

    def draw(self, context):
        wm = context.window_manager
        if not wm.s3ui_problems:
            self.layout.label(text="Press Check My Map")
            return
        self.layout.template_list("S3_UL_problems", "", wm, "s3ui_problems", wm, "s3ui_problem_index", rows=4)


class S3_PT_object(_View3DPanel, bpy.types.Panel):
    bl_label = "Object"

    @classmethod
    def poll(cls, context):
        return context.object is not None

    def draw(self, context):
        layout, obj = self.layout, context.object
        if obj.type == "LIGHT":
            self.draw_light(layout, obj)
            return
        role = export_map.role_of(obj)
        layout.prop(obj, "s3ui_role")
        layout.label(text=props.ROLE_INFO[role][1], icon="INFO")
        self.draw_toggles(layout, obj, role)
        if obj.type in export_map.GEOMETRY_TYPES and role in {"both", "collision"}:
            layout.prop(obj, "s3ui_auto_grind")
        if role == "grind":
            layout.prop(obj, "s3ui_grind_type")
        elif role == "spawn":
            layout.prop(obj, "s3ui_default")
        elif role == "picture" and obj.type != "CAMERA":
            layout.label(text="Only a camera can be the Map Picture camera", icon="ERROR")
        elif role == "challenge":
            self.draw_challenge(layout, obj)
        elif role == "challenge_part":
            self.draw_part(layout, obj)

    def draw_light(self, layout, obj):
        """A Blender light lights the game as it is set (colour, Power, Radius, spot cone, area shape and size, Custom
        Distance); Night Only keeps it for the night."""
        kind = obj.data.type
        if kind not in export_map.LIGHT_KINDS:
            layout.label(text="A sun is left out of the game (its sky has its own)", icon="INFO")
            return
        if not export_map.light_shown(obj, context_view_layer()) or obj.get("s3_role", "") == "ignore":
            layout.label(text="Left out: hidden in the viewport (eye), off for rendering, or role Ignore", icon="INFO")
            return
        layout.prop(obj, "s3ui_night_only")
        when = "At night only, with the street lamps" if obj.s3ui_night_only else "Day and night"
        layout.label(text="%s: %s light, %g W" % (when, kind.title(), obj.data.energy), icon="LIGHT_%s" % kind)

    def draw_toggles(self, layout, obj, role):
        """Drawn / solid in the game: Blender's own restriction toggles (the Outliner's camera and arrow columns)."""
        said = str(obj.get("s3_role", "") or "").strip().lower()
        if obj.type in export_map.GEOMETRY_TYPES:
            if said in {"visual", "collision"}:
                layout.label(text="Drawn / solid is set by the Role above")
                return
            if said not in {"", "both"}:
                return
        elif obj.type == "CURVE":
            if not (said == "both" or (role == "grind" and export_map.curve_has_geometry(obj))):
                return
        else:
            return
        col = layout.column(align=True)
        col.prop(obj, "hide_render", text="Drawn in Game", toggle=False, invert_checkbox=True)
        col.prop(obj, "hide_select", text="Solid in Game", toggle=False, invert_checkbox=True)
        no_render, no_select, _viewport = export_map.restrictions(obj)
        if (no_render and not obj.hide_render) or (no_select and not obj.hide_select):
            col.label(text="Switched off by its collection", icon="OUTLINER_COLLECTION")
        if obj.type == "CURVE" and role == "grind":
            col.label(text="The tube; the curve is a rail either way")
        col.operator("s3.show_outliner_toggles", icon="OUTLINER")

    def draw_challenge(self, layout, obj):
        layout.prop(obj, "s3ui_challenge")
        info = challenges.type_info(obj.get("s3_challenge"))
        if info is None:
            layout.label(text="Pick a challenge type", icon="ERROR")
            return
        layout.label(text=info["desc"])
        layout.prop(obj, "s3ui_title")
        layout.prop(obj, "s3ui_description")
        for s in info["settings"]:
            layout.prop(obj, "s3ui_" + s["key"])
            if challenges.SETTINGS[s["key"]]["type"] == "time":
                seconds = challenges.seconds_or_none(obj.get("s3_" + s["key"], s["default"]))
                if seconds is None:
                    layout.label(text="Not a time: the game's own is used", icon="ERROR")
                else:
                    layout.label(text="The timer starts at %s (%d s)" % (challenges.time_text(seconds), seconds), icon="TIME")
        parts = challenges.parts_of(obj)
        box = layout.box()
        box.label(text="Parts: " + (", ".join("%s x%d" % (k, n) for k, n in _count(parts).items()) or "none"))
        for p in info["parts"]:
            if p["required"] and p["part"] not in {x.get("s3_part") for x in parts}:
                box.label(text="Missing: %s (the game places one)" % p["part"], icon="ERROR")
        col = layout.column(align=True)
        col.operator_menu_enum("s3.add_part", "part", text="Add Part", icon="ADD")
        if info["main"] == "curve" and info["key"] == "death_race":
            col.operator("s3.generate_gates", icon="MOD_ARRAY")
        col.operator("s3.select_challenge", icon="RESTRICT_SELECT_OFF")

    def draw_part(self, layout, obj):
        layout.prop(obj, "s3ui_part")
        root = challenges.challenge_root(obj.parent) if obj.parent else None
        if root is None:
            layout.label(text="Not parented to a challenge box", icon="ERROR")
        else:
            layout.label(text="Belongs to %s" % root.name)
            layout.operator("s3.select_parent", icon="RESTRICT_SELECT_OFF")


def _count(parts):
    out = {}
    for p in parts:
        k = str(p.get("s3_part", "?"))
        out[k] = out.get(k, 0) + 1
    return out


class S3_PT_material(_View3DPanel, bpy.types.Panel):
    bl_label = "Material"

    @classmethod
    def poll(cls, context):
        return context.object is not None and context.object.active_material is not None

    def draw(self, context):
        self.layout.label(text=context.object.active_material.name, icon="MATERIAL")
        draw_material_rows(self.layout, context.object.active_material)


class S3_PT_material_props(bpy.types.Panel):
    bl_label = "Skate 3"
    bl_space_type = "PROPERTIES"
    bl_region_type = "WINDOW"
    bl_context = "material"

    @classmethod
    def poll(cls, context):
        return getattr(context, "material", None) is not None

    def draw(self, context):
        draw_material_rows(self.layout, context.material)


class S3_PT_grinds(_View3DPanel, bpy.types.Panel):
    bl_label = "Grinds"

    @classmethod
    def poll(cls, context):
        return context.object is not None and context.object.type == "MESH" and context.object.mode == "EDIT"

    def draw(self, context):
        layout = self.layout
        col = layout.column(align=True)
        col.operator("s3.mark_grind", icon="ADD")
        col.operator("s3.clear_grind", icon="REMOVE")
        col.operator("s3.select_grind", icon="RESTRICT_SELECT_OFF")
        count = operators.count_grind_edges(context.object)
        layout.label(text="%d grind edges marked" % count if count is not None else "Marked edges: press Select Grind Edges to count")
        layout.prop(context.object, "s3ui_grind_type")
        layout.prop(context.object, "s3ui_auto_grind")
        if count and export_map.switch_of(context.object.get("s3_auto_grind")) is None:
            layout.label(text="Marked edges: no lines are found on this mesh", icon="INFO")


class S3_PT_add(_View3DPanel, bpy.types.Panel):
    bl_label = "Add"

    def draw(self, context):
        col = self.layout.column(align=True)
        col.operator("s3.add_spawn", icon="EMPTY_SINGLE_ARROW")
        col.operator("s3.add_picture_camera", icon="OUTLINER_OB_CAMERA")
        col.operator("s3.add_out_of_bounds", icon="MESH_CUBE")
        col.operator("s3.add_rail", icon="CURVE_PATH")
        col.operator("s3.add_collision", icon="CUBE")
        self.layout.menu("S3_MT_add_challenge", icon="OUTLINER_OB_EMPTY")


classes = (S3_UL_problems, S3_PT_map, S3_PT_check_results, S3_PT_object, S3_PT_material, S3_PT_material_props, S3_PT_grinds, S3_PT_add)
