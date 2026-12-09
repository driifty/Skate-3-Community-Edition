# SPDX-License-Identifier: GPL-3.0-only
"""The kit's settings: the pack (on the scene), each item (on its object) and the full character (on the scene)."""
import bpy
from bpy.props import BoolProperty, EnumProperty, FloatProperty, PointerProperty, StringProperty

from . import categories

GENDERS = [("FEMALE", "Female", "Only women can wear it"), ("MALE", "Male", "Only men can wear it"),
           ("BOTH", "Both", "Women and men: the other skater's version is fitted to their body for you")]
MODELLED_ON = [("FEMALE", "Female skater", "You modelled it around the female skater"),
               ("MALE", "Male skater", "You modelled it around the male skater")]
WEIGHTS = [("AUTO", "Automatic", "Each point follows the skater's body under it (the kind of item picks how: see Movement)"),
           ("OWN", "My own", "The weights you painted to the skater's skeleton. Bones you added follow the game's bone they hang from")]
MOVEMENT = [("SKIN", "Bends with the body", "Each point follows the body under it (clothes)"),
            ("PIECES", "Each piece as one", "Every loose piece moves as one (studs, links, a pair of earrings)"),
            ("RIGID", "All as one", "The whole item moves as one with the body part it sits on (a hat, headphones)")]
PHYSICS = [("NONE", "None", "It does not sway"),
           ("CLOTH", "Cloth", "Sways like the game's cloth (a hem, a skirt)"),
           ("ROPE", "Chain / wire", "Each point swings as a chain or a wire, its pieces held together")]


def _on_category(self, context):
    self.movement = categories.default_weights(self.category)


class S3_PackSettings(bpy.types.PropertyGroup):
    name: StringProperty(name="Pack name", default="My Cosmetics", description="The pack's name in the launcher")
    author: StringProperty(name="Author", default="", description="Your name")
    version: StringProperty(name="Version", default="1.0.0")
    description: StringProperty(name="Description", default="", description="What the pack has, for the launcher")
    pictures: BoolProperty(name="Make Edit Skater pictures", default=True,
                           description="Render each item's grid picture on its skater (the launcher's Cosmetic Builder can make the game's own later)")


class S3_ItemSettings(bpy.types.PropertyGroup):
    enabled: BoolProperty(name="Cosmetic item", default=False, description="This object is an item of the pack")
    name: StringProperty(name="Name", default="", description="The item's name in Edit Skater")
    category: EnumProperty(name="Category", items=categories.enum_items(), default="TSHIRT", update=_on_category,
                           description="Where it goes in Edit Skater, and the game item it stands in for")
    gender: EnumProperty(name="For", items=GENDERS, default="BOTH")
    modelled_on: EnumProperty(name="Modelled on", items=MODELLED_ON, default="FEMALE")
    location: EnumProperty(name="Place", items=categories.PIERCING_LOCATIONS, default="ear_left", description="Where the piercing goes")
    weights: EnumProperty(name="Weights", items=WEIGHTS, default="AUTO")
    movement: EnumProperty(name="Movement", items=MOVEMENT, default="SKIN")
    physics: EnumProperty(name="Physics", items=PHYSICS, default="NONE")
    sway: FloatProperty(name="Sway", default=0.03, min=0.005, max=0.5, unit="LENGTH",
                        description="How far it may swing from its place, at its lowest point")
    over_clothes: BoolProperty(name="Over the clothes", default=False,
                               description="Moved out over whatever top and trousers are worn (a wire, a chain, a strap)")
    fit: FloatProperty(name="Fit spread", default=0.04, min=0.0, max=0.3, unit="LENGTH",
                       description="For the other skater's version: how far each body difference spreads over the item (0: each piece moves whole)")


class S3_CharacterSettings(bpy.types.PropertyGroup):
    name: StringProperty(name="Name", default="My Character", description="The character's name in the launcher and the game")
    cid: StringProperty(name="Id", default="", description="The character's id, letters and digits (empty: made from the name)")
    report: StringProperty(default="", options={"HIDDEN"})  # the last Check, one line each: "E:" error, "W:" warning, "I:" fact


classes = (S3_PackSettings, S3_ItemSettings, S3_CharacterSettings)


def register():
    for c in classes:
        bpy.utils.register_class(c)
    bpy.types.Scene.s3_pack = PointerProperty(type=S3_PackSettings)
    bpy.types.Object.s3_item = PointerProperty(type=S3_ItemSettings)
    bpy.types.Scene.s3_char = PointerProperty(type=S3_CharacterSettings)


def unregister():
    del bpy.types.Scene.s3_char
    del bpy.types.Object.s3_item
    del bpy.types.Scene.s3_pack
    for c in reversed(classes):
        bpy.utils.unregister_class(c)
