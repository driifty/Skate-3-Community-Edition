# SPDX-License-Identifier: GPL-3.0-only
import os

import bpy
from bpy.props import StringProperty

from . import tricks

fallback_exe = ""   # used when the add-on is registered by hand (tests) and has no preferences entry


def exe_path(context=None):
    try:
        prefs = (context or bpy.context).preferences.addons[__package__].preferences
        if prefs.exe_path:
            return bpy.path.abspath(prefs.exe_path)
    except (KeyError, AttributeError):
        pass
    return fallback_exe or os.environ.get("SKATE3_EXE", "")


class S3_Preferences(bpy.types.AddonPreferences):
    bl_idname = __package__

    exe_path: StringProperty(name="Game", subtype="FILE_PATH",
                             description="skate3_deck_viewer.exe or skate 3.exe: used by Play in Game and Refresh Trick List")

    def draw(self, context):
        self.layout.prop(self, "exe_path")
        self.layout.label(text="Trick list: %s" % tricks.tricks_path())


def register():
    bpy.utils.register_class(S3_Preferences)


def unregister():
    bpy.utils.unregister_class(S3_Preferences)
