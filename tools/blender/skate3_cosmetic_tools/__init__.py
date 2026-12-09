# SPDX-License-Identifier: GPL-3.0-only
"""Skate 3 Cosmetic Tools: make Custom Cosmetics for Skate 3 Community Edition in Blender (docs/COSMETIC_KIT.md).

Spawn the game's default female or male skater (with the game's skeleton), model your item around them, mark it as an item and pick its
Edit Skater category and who wears it (women, men or both: the other skater's version is fitted for you), then Export makes the
cosmetics pack (.sce) the launcher imports. The skaters come inside the kit (data/skaters.blend, made when the kit is packaged)."""
bl_info = {
    "name": "Skate 3 Cosmetic Tools",
    "author": "Skate 3 Community Edition",
    "version": (1, 0, 0),
    "blender": (4, 2, 0),
    "location": "3D Viewport > Sidebar (N) > S3 Cosmetics",
    "description": "Make Custom Cosmetics for Skate 3 Community Edition: the game's skaters to model on, categories, one-click pack export",
    "category": "Import-Export",
}

import bpy

from . import categories, character, export, kit, operators, panels, props, skaters  # noqa: F401

_registered = False


def register():
    global _registered
    if _registered:
        return
    props.register()
    for cls in operators.classes + panels.classes:
        bpy.utils.register_class(cls)
    _registered = True


def unregister():
    global _registered
    if not _registered:
        return
    for cls in reversed(operators.classes + panels.classes):
        bpy.utils.unregister_class(cls)
    props.unregister()
    _registered = False
