# SPDX-License-Identifier: GPL-3.0-only
"""RNA wrappers over the contract's plain custom properties.

Every `s3ui_*` property reads and writes an ordinary ID property (`obj["s3_role"]`), because the exporter runs in a plain
Blender with no add-on. An unset property shows the contract's default and nothing is written until the user changes it.
"""
import bpy
from bpy.props import BoolProperty, CollectionProperty, EnumProperty, FloatProperty, IntProperty, StringProperty

from . import challenges, export_map

ROLE_INFO = {
    "both": ("Drawn and Solid", "Drawn and solid: the default for a mesh (the two toggles below switch either off)"),
    "visual": ("Drawn Only", "Drawn, but the skater passes through it"),
    "collision": ("Solid Only", "Solid but not drawn: a simpler collision shape for a detailed mesh"),
    "out_of_bounds": ("Out Of Bounds", "Not drawn; touching it puts the skater back on the map"),
    "grind": ("Grind Rail", "Every spline or edge of it is a grind rail (every curve is one)"),
    "spawn": ("Spawn Point", "A spawn point; its local +Y is the way the skater faces"),
    "challenge": ("Challenge Box", "A challenge box (its type and settings are below)"),
    "challenge_part": ("Challenge Part", "A child of a challenge box: a boundary, start, gate, camera..."),
    "picture": ("Map Picture Camera", "A camera: when the game packs the map (Pack for Sharing) it draws the map's picture, its "
                                      "thumbnail in the map lists, from here"),
    "ignore": ("Ignore", "Not exported at all"),
}
ROLE_ITEMS = [(r, ROLE_INFO[r][0], ROLE_INFO[r][1]) for r in export_map.ROLES]
ROLE_INDEX = {r: i for i, r in enumerate(export_map.ROLES)}

SURFACE_INFO = {
    "concrete": "Smooth concrete", "concrete_rough": "Rough concrete", "asphalt": "Smooth asphalt",
    "asphalt_rough": "Rough asphalt", "brick": "Bricks", "tile": "Tiles", "wood": "Wood", "wood_ramp": "Wooden ramp surface",
    "metal": "Metal", "metal_grate": "Metal grate", "glass": "Glass", "plastic": "Plastic", "grass": "Grass", "dirt": "Dirt",
    "sand": "Sand", "gravel": "Gravel", "water": "Water", "stairs": "Stairs (rattling steps)", "slippery": "Slippery (no grip)",
}
SURFACE_ITEMS = [(s, s.replace("_", " ").title(), SURFACE_INFO.get(s, s)) for s in export_map.SURFACES]
SURFACE_INDEX = {s: i for i, s in enumerate(export_map.SURFACES)}
ALPHA_ITEMS = [("auto", "Automatic", "From the material's alpha"), ("opaque", "Opaque", "No transparency"),
               ("clip", "Cut-out", "Pixels are either there or not (fences, leaves)"), ("blend", "Blend", "Smooth transparency")]
ALPHA_INDEX = {k[0]: i for i, k in enumerate(ALPHA_ITEMS)}
GRIND_ITEMS = [("rail", "Rail", "A bar: wheels and trucks grind it"), ("ledge", "Ledge", "A ledge edge"),
               ("coping", "Coping", "The lip of a ramp or bowl")]
GRIND_INDEX = {k[0]: i for i, k in enumerate(GRIND_ITEMS)}
AUTO_ITEMS = [("default", "Automatic", "Find the grind lines of this mesh, unless it has edges marked by hand"),
              ("on", "Always", "Find the grind lines of this mesh, beside any edges marked by hand"),
              ("off", "Never", "Find no grind lines on this mesh")]
SKY_ITEMS = [("University", "University", "The University world's sky and sun"), ("DownTown", "DownTown", "The DownTown world's sky and sun"),
             ("Industrial", "Industrial", "The Industrial world's sky and sun"), ("Other", "Other...", "Any other world name the game knows")]
SKY_NAMES = ("University", "DownTown", "Industrial")
CHALLENGE_ITEMS = [("none", "(none)", "Not a challenge type")] + [(t["key"], t["label"], t["desc"]) for t in challenges.TYPES]
CHALLENGE_INDEX = {t[0]: i for i, t in enumerate(CHALLENGE_ITEMS)}
PART_ITEMS = [("none", "(none)", "Unknown part")] + [(k, challenges.PARTS[k]["label"], challenges.PARTS[k]["desc"]) for k in challenges.ALL_PART_KEYS]
PART_INDEX = {t[0]: i for i, t in enumerate(PART_ITEMS)}


def _set_key(idblock, key, value):
    idblock[key] = value


def _clear_key(idblock, key):
    if key in idblock.keys():
        del idblock[key]


def _enum(name, desc, items, getter, setter):
    return EnumProperty(name=name, description=desc, items=items, get=getter, set=setter)


# ---- scene
def _title_get(self):
    return str(self.get("s3_title", "") or "")


def _title_set(self, value):
    _set_key(self, "s3_title", value) if value else _clear_key(self, "s3_title")


def _sky_get(self):
    sky = str(self.get("s3_sky", "University") or "University")
    if sky in SKY_NAMES and not self.get("s3ui_sky_custom", False):
        return SKY_NAMES.index(sky)
    return 3


def _sky_set(self, value):
    if value < 3:
        self["s3ui_sky_custom"] = False
        self["s3_sky"] = SKY_NAMES[value]
    else:
        self["s3ui_sky_custom"] = True


def _sky_other_get(self):
    sky = str(self.get("s3_sky", "") or "")
    return "" if sky in SKY_NAMES else sky


def _sky_other_set(self, value):
    value = value.strip()
    if value:
        self["s3_sky"] = value


def _auto_scene_get(self):
    return export_map.auto_settings(self)[0]


def _auto_scene_set(self, value):
    self["s3_auto_grind"] = bool(value)
    _touch_overlay()


def _auto_angle_get(self):
    return export_map.auto_settings(self)[1]


def _auto_angle_set(self, value):
    self["s3_auto_grind_angle"] = float(value)
    _touch_overlay()


def _auto_length_get(self):
    return export_map.auto_settings(self)[2]


def _auto_length_set(self, value):
    self["s3_auto_grind_min_length"] = float(value)
    _touch_overlay()


def _touch_overlay():
    from . import overlay
    overlay.touch()


# ---- object
def _role_get(self):
    return ROLE_INDEX.get(export_map.role_of(self), 0)


def _role_set(self, value):
    role = ROLE_ITEMS[value][0]
    self["s3_role"] = role
    if role == "both":  # "drawn and solid" also means the object's own two toggles are on
        self.hide_render = False
        self.hide_select = False
    _touch_overlay()


def _auto_get(self):
    switch = export_map.switch_of(self.get("s3_auto_grind"))
    return 0 if switch is None else (1 if switch else 2)


def _auto_set(self, value):
    key = AUTO_ITEMS[value][0]
    _clear_key(self, "s3_auto_grind") if key == "default" else _set_key(self, "s3_auto_grind", key)
    _touch_overlay()


def _grind_type_get(self):
    default = "rail" if (export_map.role_of(self) == "grind" and self.type != "MESH") else "ledge"
    return GRIND_INDEX.get(str(self.get("s3_grind_type", default) or default).strip().lower(), 0)


def _grind_type_set(self, value):
    self["s3_grind_type"] = GRIND_ITEMS[value][0]


def _default_get(self):
    return bool(self.get("s3_default", False))


def _default_set(self, value):
    if value:
        for other in bpy.data.objects:
            if other is not self and other.get("s3_default"):
                other["s3_default"] = False
    self["s3_default"] = bool(value)


def _night_only_get(self):
    return export_map.switch_of(self.get("s3_night_only")) is True


def _night_only_set(self, value):
    self["s3_night_only"] = bool(value)


def _challenge_get(self):
    return CHALLENGE_INDEX.get(str(self.get("s3_challenge", "") or "").strip().lower(), 0)


def _challenge_set(self, value):
    key = CHALLENGE_ITEMS[value][0]
    _clear_key(self, "s3_challenge") if key == "none" else _set_key(self, "s3_challenge", key)


def _part_get(self):
    return PART_INDEX.get(str(self.get("s3_part", "") or "").strip().lower(), 0)


def _part_set(self, value):
    key = PART_ITEMS[value][0]
    _clear_key(self, "s3_part") if key == "none" else _set_key(self, "s3_part", key)


# ---- material
def _surface_get(self):
    return SURFACE_INDEX.get(str(self.get("s3_surface", "concrete") or "concrete").strip().lower(), 0)


def _surface_set(self, value):
    self["s3_surface"] = SURFACE_ITEMS[value][0]


def _alpha_get(self):
    return ALPHA_INDEX.get(str(self.get("s3_alpha", "") or "").strip().lower(), 0)


def _alpha_set(self, value):
    key = ALPHA_ITEMS[value][0]
    _clear_key(self, "s3_alpha") if key == "auto" else _set_key(self, "s3_alpha", key)


# ---- one wrapper per challenge setting
def _setting_prop(key):
    spec = challenges.SETTINGS[key]
    full = "s3_" + key
    kind = spec["type"]

    def get(self):
        default = challenges.setting_default(self.get("s3_challenge", ""), key)
        value = self.get(full, default)
        if kind == "time":  # seconds in the file (a number, or its text), minutes.seconds in the panel
            seconds = challenges.seconds_or_none(value)
            return challenges.clock_from_seconds(seconds if seconds is not None else default)
        try:
            if kind == "int":
                return int(round(float(value)))
            if kind == "float":
                return float(value)
            if kind == "bool":
                return bool(value)
        except (TypeError, ValueError, OverflowError):
            return default
        return str(value)

    def set_(self, value):
        self[full] = challenges.seconds_from_clock(value) if kind == "time" else value

    common = {"name": spec["label"], "description": spec["desc"], "get": get, "set": set_}
    if kind == "time":
        # step 1 = 0.01 (one second); the setter carries a seconds part of .60 or more into the minutes
        return FloatProperty(default=challenges.clock_from_seconds(spec["default"]), min=0.01,
                             max=challenges.clock_from_seconds(spec["max"]), precision=2, step=1, **common)
    if kind == "int":
        return IntProperty(default=spec["default"], min=spec["min"], max=spec["max"], **common)
    if kind == "float":
        return FloatProperty(default=spec["default"], min=spec["min"], max=spec["max"], precision=1, **common)
    if kind == "bool":
        return BoolProperty(default=spec["default"], **common)
    return StringProperty(default=spec["default"], **common)


class S3_Problem(bpy.types.PropertyGroup):
    severity: StringProperty()
    text: StringProperty()
    object_name: StringProperty()


_registered = []   # (type, name)


def _add(cls, name, prop):
    setattr(cls, name, prop)
    _registered.append((cls, name))


def register():
    bpy.utils.register_class(S3_Problem)
    S, O, M, W = bpy.types.Scene, bpy.types.Object, bpy.types.Material, bpy.types.WindowManager
    _add(S, "s3ui_title", StringProperty(name="Title", description="The map's name in the game's lists (empty: the file name)", get=_title_get, set=_title_set))
    _add(S, "s3ui_sky", _enum("Sky World", "The retail world whose sky, sun and exposure the map borrows", SKY_ITEMS, _sky_get, _sky_set))
    _add(S, "s3ui_sky_other", StringProperty(name="World Name", description="Any world name the game knows", get=_sky_other_get, set=_sky_other_set))
    _add(S, "s3ui_auto_grind", BoolProperty(name="Find Grind Lines", description="The auto-spliner: the game finds the grind lines of the solid geometry itself (ledge and kerb edges, ramp lips, rails), so nothing has to be marked by hand", get=_auto_scene_get, set=_auto_scene_set))
    _add(S, "s3ui_auto_grind_angle", FloatProperty(name="Edge Angle", description="How sharply the surface must turn at an edge for it to be a grind line (degrees)", min=5.0, max=89.0, precision=0, get=_auto_angle_get, set=_auto_angle_set))
    _add(S, "s3ui_auto_grind_min_length", FloatProperty(name="Shortest Line", description="Grind lines shorter than this are left out (metres)", min=0.1, max=100.0, precision=2, get=_auto_length_get, set=_auto_length_set))
    _add(O, "s3ui_role", _enum("Role", "What the object is in the map", ROLE_ITEMS, _role_get, _role_set))
    _add(O, "s3ui_auto_grind", _enum("Find Grind Lines", "The auto-spliner on this mesh", AUTO_ITEMS, _auto_get, _auto_set))
    _add(O, "s3ui_grind_type", _enum("Grind Type", "For the checks and the editor's colours", GRIND_ITEMS, _grind_type_get, _grind_type_set))
    _add(O, "s3ui_default", BoolProperty(name="Default Spawn", description="The spawn point the map starts at", get=_default_get, set=_default_set))
    _add(O, "s3ui_night_only", BoolProperty(name="Night Only", description="Lit only at night, with the game's street lamps (Graphics Overhaul > Street Lamps). Off: lit day and night, as Blender shows it", get=_night_only_get, set=_night_only_set))
    _add(O, "s3ui_challenge", _enum("Type", "The challenge type", CHALLENGE_ITEMS, _challenge_get, _challenge_set))
    _add(O, "s3ui_part", _enum("Part", "What this child of a challenge is", PART_ITEMS, _part_get, _part_set))
    for key in challenges.SETTINGS:
        _add(O, "s3ui_" + key, _setting_prop(key))
    _add(M, "s3ui_surface", _enum("Surface", "What the ground is: decides physics and sounds", SURFACE_ITEMS, _surface_get, _surface_set))
    _add(M, "s3ui_alpha", _enum("Alpha", "How the material's transparency is drawn", ALPHA_ITEMS, _alpha_get, _alpha_set))
    _add(W, "s3ui_overlay", BoolProperty(name="Show Overlay", description="Draw rails, spawns, bounds and challenges in the 3D view", default=True))
    _add(W, "s3ui_problems", CollectionProperty(type=S3_Problem))
    _add(W, "s3ui_problem_index", IntProperty())
    _add(W, "s3ui_pack_result", StringProperty(name="Last Pack", description="What the last Pack for Sharing made"))


def unregister():
    for cls, name in reversed(_registered):
        try:
            delattr(cls, name)
        except AttributeError:
            pass
    _registered.clear()
    bpy.utils.unregister_class(S3_Problem)
