# SPDX-License-Identifier: GPL-3.0-only
"""Packaging (not part of the add-on's UI): the kit's skaters, data/skaters.blend, from the game's two default skaters exported by
the game (skate3_cosmetics_tool skater: skater.json + textures/ each). tools/blender/build_cosmetic_kit.ps1 runs it:

    blender -b --factory-startup --python build_skaters.py -- FEMALE_DIR MALE_DIR OUT.blend

Each skater is a collection ("S3 Female Skater", "S3 Male Skater") of its skeleton (the game's joints, named as the game names them;
"s3_game_bones" lists them) and its parts (one mesh per part, "s3_part" the game slot), skinned and textured, the textures packed."""
import os
import sys

import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit  # noqa: E402

PART_NAMES = {"Rostral": "Head", "Hair": "Hair", "Arm": "Arms", "OuterTorso": "Top", "InnerTorso": "Undershirt", "Pants": "Trousers",
              "Leg": "Legs", "Feet": "Shoes", "Sock": "Socks", "Organ": "Eyes", "Hat": "Hat", "Torso": "Torso", "Beard": "Beard",
              "Underwear": "Underwear"}


def build(female_dir, male_dir, out_blend):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    for gender, folder in (("Female", female_dir), ("Male", male_dir)):
        coll = bpy.data.collections.new("S3 %s Skater" % gender)
        bpy.context.scene.collection.children.link(coll)
        arm, parts = kit.import_skater(os.path.join(folder, "skater.json"), "S3 %s Skeleton" % gender, coll)
        arm.data.display_type = "STICK"
        arm.show_in_front = True
        for slot, obj in parts.items():
            obj.name = "%s %s" % (gender, PART_NAMES.get(slot, slot))
            obj.data.name = obj.name
        print("SKATERS %s: %d bones, %d parts (%s)" % (gender.lower(), len(arm.data.bones), len(parts), ", ".join(sorted(parts))))
    bpy.ops.file.pack_all()
    os.makedirs(os.path.dirname(os.path.abspath(out_blend)), exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(out_blend), compress=True)
    print("SKATERS ->", out_blend)


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if len(argv) < 3:
        raise SystemExit("blender -b --factory-startup --python build_skaters.py -- FEMALE_DIR MALE_DIR OUT.blend")
    build(*argv[:3])
