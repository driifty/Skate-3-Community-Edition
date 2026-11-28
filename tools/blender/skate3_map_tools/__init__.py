# SPDX-License-Identifier: GPL-3.0-only
"""Skate 3 Map Tools: a friendly UI for authoring custom Skate 3 maps (research/CUSTOM_MAPS.md).

All map data stays in plain custom properties and attributes, because the game's exporter (export_map.py) runs in a plain
background Blender with no add-on registered. This add-on only makes them pleasant to edit.
"""
bl_info = {
    "name": "Skate 3 Map Tools",
    "author": "Skate 3 Community Edition",
    "version": (0, 4, 0),
    "blender": (4, 2, 0),
    "location": "3D Viewport > Sidebar (N) > Skate 3",
    "description": "Author custom Skate 3 maps: surfaces, grinds (found or drawn), challenges, lightmap baking, checks",
    "category": "Import-Export",
}

import bpy

from . import bake, challenges, checks, export_map, operators, overlay, panels, prefs, props  # noqa: F401

_registered = False


def register():
    global _registered
    if _registered:
        return
    prefs.register()
    props.register()
    for cls in operators.classes + panels.classes:
        bpy.utils.register_class(cls)
    operators.register_menus()
    overlay.register()
    _registered = True


def unregister():
    global _registered
    if not _registered:
        return
    overlay.unregister()
    operators.unregister_menus()
    for cls in reversed(operators.classes + panels.classes):
        bpy.utils.unregister_class(cls)
    props.unregister()
    prefs.unregister()
    _registered = False
