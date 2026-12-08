# SPDX-License-Identifier: GPL-3.0-only
"""The kit's own check, headless: both skaters spawned, a few items made the way a modder makes them, the pack exported, and what it
holds checked. With the game's cosmetics tool given, the game itself reads the pack (skate3_cosmetics_tool check).

    blender -b --factory-startup --python tests_headless.py -- OUT_DIR [skate3_cosmetics_tool.exe]
"""
import json
import os
import struct
import subprocess
import sys
import zipfile

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import skate3_cosmetic_tools as kit_addon  # noqa: E402
from skate3_cosmetic_tools import character, export, skaters  # noqa: E402

failures = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        failures.append(what)


def glb_json(data):
    length = struct.unpack_from("<I", data, 12)[0]
    return json.loads(data[20:20 + length])


def material(obj, rgb, metallic=0.0, roughness=0.5):
    mat = bpy.data.materials.new(obj.name)
    if mat.node_tree is None:
        mat.use_nodes = True
    bsdf = mat.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (rgb[0], rgb[1], rgb[2], 1)
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    obj.data.materials.append(mat)


def bone_head(arm, name):
    return arm.matrix_world @ arm.data.bones[name].head_local


def character_test(out_dir):
    """A full character: New Character, a leg bone moved, an added bone with a mesh, Check, Export, and the pack read back."""
    import re
    bpy.ops.wm.read_factory_settings(use_empty=True)  # (the item test above changed the spawned skater)
    scene = bpy.context.scene
    bpy.ops.s3cos.new_character(gender="female")
    arm = character.find(bpy.context)
    check(arm is not None and arm[character.TAG] == "female", "New Character makes a female character")
    check(len(character.meshes_of(arm)) >= 5 and all(not o.hide_select for o in character.meshes_of(arm)), "its body meshes are editable")
    orig_arm, orig_parts = skaters.skater("female")
    check(all(m.object is orig_arm for p in orig_parts for m in p.modifiers if m.type == "ARMATURE"), "the spawned skater is untouched")
    errors, warnings, info = character.check(arm)
    check(not errors, "a fresh character passes Check (%s)" % "; ".join(errors))
    n_game = len(arm.data.bones)
    # the leg bone down 5 cm, a tail bone under the hips with a small mesh on it
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    leg = arm.data.edit_bones["LeftUpLeg"]
    leg.head.z -= 0.05
    hips = arm.data.edit_bones["Hips"]
    tail = arm.data.edit_bones.new("TailBase")
    tail.head = hips.head + Vector((0, 0.1, -0.05))
    tail.tail = tail.head + Vector((0, 0.15, -0.05))
    tail.parent = hips
    bpy.ops.object.mode_set(mode="OBJECT")
    head = arm.data.bones["TailBase"].head_local.copy()
    bpy.ops.mesh.primitive_cube_add(location=head, size=0.06)
    cube = bpy.context.object
    cube.name = "tail mesh"
    material(cube, (0.9, 0.3, 0.1))
    bpy.ops.object.transform_apply(location=True)
    cube.vertex_groups.new(name="TailBase").add(list(range(len(cube.data.vertices))), 1.0, "REPLACE")
    cube.parent = arm
    mod = cube.modifiers.new("Skeleton", "ARMATURE")
    mod.object = arm
    errors, warnings, info = character.check(arm)
    print("     ", info, warnings)
    check(not errors, "Check: no errors after the edits (%s)" % "; ".join(errors))
    check("1 moved" in info[0] and "1 added" in info[0], "Check counts 1 moved and 1 added (%s)" % info[0])
    # a bad name is reported, and Fix Bone Names renames it
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    hips = arm.data.edit_bones["Hips"]
    bad = arm.data.edit_bones.new("Bone.001")
    bad.head, bad.tail = hips.head + Vector((0.1, 0, 0)), hips.head + Vector((0.1, 0, 0.1))
    bad.parent = hips
    bpy.ops.object.mode_set(mode="OBJECT")
    errors, _, _ = character.check(arm)
    check(any("Bone.001" in e for e in errors), "a bone named Bone.001 is reported")
    bpy.ops.s3cos.fix_character_names()
    errors, _, _ = character.check(arm)
    check(not errors and "Bone_001" in arm.data.bones, "Fix Bone Names renames it (%s)" % "; ".join(errors))
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    arm.data.edit_bones.remove(arm.data.edit_bones["Bone_001"])
    bpy.ops.object.mode_set(mode="OBJECT")
    # an unweighted mesh is reported
    cube.vertex_groups.clear()
    check(any("no bone weight" in e for e in character.check(arm)[0]), "points with no bone weight are reported")
    cube.vertex_groups.new(name="TailBase").add(list(range(len(cube.data.vertices))), 1.0, "REPLACE")
    # export
    scene.s3_char.name = "Test Robot"
    sce = os.path.join(out_dir, "test_robot.sce")
    lines = []
    entry = character.export_character(arm, "Test Robot", "test_robot", sce, author="kit test", report=lines.append)
    for line in lines:
        print("     ", line)
    z = zipfile.ZipFile(sce)
    names = set(z.namelist())
    info = json.loads(z.read("info.json"))
    e = info["cosmetic_data"][0]
    check(info["type"] == "cosmetics_texture" and info["name"] == "Test Robot" and len(info["cosmetic_data"]) == 1, "info.json is a one-entry cosmetics pack")
    check(e == {"id": "test_robot", "name": "Test Robot", "character": True, "gender": "female", "mesh_file": "test_robot.glb",
                "thumbnail": "test_robot_thumb.png"}, "the entry is the game's format (%s)" % e)
    check({"info.json", "mod/test_robot.glb", "mod/test_robot_thumb.png"} <= names, "the pack holds the glb and its picture (%s)" % sorted(names))
    data = z.read("mod/test_robot.glb")
    g = glb_json(data)
    check(len(g.get("skins", [])) == 1, "exactly one skin")
    skin = g["skins"][0]
    joint_names = [g["nodes"][j]["name"] for j in skin["joints"]]
    check(all(re.match(r"^[A-Za-z0-9_]{1,48}$", n) for n in joint_names) and len({n.lower() for n in joint_names}) == len(joint_names),
          "bone names are valid and unique (%d joints)" % len(joint_names))
    check(len(joint_names) == n_game + 1, "every game bone plus TailBase is a joint (%d)" % len(joint_names))
    check("inverseBindMatrices" in skin, "inverseBindMatrices are there")
    parent = {c: i for i, n in enumerate(g["nodes"]) for c in n.get("children", [])}
    game = set(json.loads(arm["s3_game_bones"]))
    node = joint_names.index("TailBase") and next(i for i, n in enumerate(g["nodes"]) if n.get("name") == "TailBase")
    chain = []
    while node in parent:
        node = parent[node]
        chain.append(g["nodes"][node]["name"])
    check(chain and chain[0] == "Hips" and chain[0] in game, "TailBase hangs under the game's Hips (%s)" % chain[:3])
    points = 0
    for m in g["meshes"]:
        for p in m["primitives"]:
            a = p["attributes"]
            check(all(k in a for k in ("POSITION", "TEXCOORD_0", "JOINTS_0", "WEIGHTS_0")), "a primitive has UVs, joints and weights")
            points += g["accessors"][a["POSITION"]]["count"]
    moved_head = [n for n in g["nodes"] if n.get("name") == "LeftUpLeg"][0]
    print("      glb: %d joints (%d added), %d points, %d materials, LeftUpLeg node %s" % (len(joint_names), len(joint_names) - len(game & set(joint_names)),
                                                                                       points, len(g.get("materials", [])), moved_head.get("translation")))
    check(len(g.get("materials", [])) >= 1 and "images" in g, "materials and embedded images are in the glb")
    # a moved skeleton is reported
    arm.location.x = 1
    check(any("moved" in e for e in character.check(arm)[0]), "a moved skeleton is reported")
    bpy.ops.s3cos.fix_character_transforms()
    check(not character.check(arm)[0], "Apply Transforms fixes it")
    return True


def run(out_dir, tool=None):
    os.makedirs(out_dir, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    kit_addon.register()
    check(skaters.available(), "the kit has its skaters (data/skaters.blend)")
    arm_f, parts_f = skaters.spawn("female")
    arm_m, parts_m = skaters.spawn("male")
    check(arm_f is not None and len(parts_f) >= 5, "the female skater spawns (%d parts)" % len(parts_f))
    check(arm_m is not None and len(parts_m) >= 5, "the male skater spawns (%d parts)" % len(parts_m))
    check(all(p.hide_select for p in parts_f), "the body cannot be clicked")
    check(set(json.loads(arm_f["s3_game_bones"])) == set(json.loads(arm_m["s3_game_bones"])), "both skaters have the game's skeleton (the same bones)")
    skaters.spawn("female")  # a second spawn is the same skater
    check(len([c for c in bpy.data.collections if c.name.startswith("S3 Female Skater")]) == 1, "spawning twice keeps one skater")
    skaters.show("male", False)  # the modder looks at one skater at a time
    scene = bpy.context.scene
    scene.s3_pack.name = "Kit Test"
    scene.s3_pack.author = "kit test"
    # a wristband on the left wrist, for both (modelled on the woman)
    wrist = bone_head(arm_f, "LeftHand")
    bpy.ops.mesh.primitive_torus_add(location=wrist, major_radius=0.045, minor_radius=0.012, rotation=(0, 1.5708, 0))
    band = bpy.context.object
    band.name = "wristband"
    material(band, (0.8, 0.1, 0.1))
    # a cap on the head, women only
    head = bone_head(arm_f, "Head")
    bpy.ops.mesh.primitive_uv_sphere_add(location=head + Vector((0, 0, 0.11)), radius=0.11)
    cap = bpy.context.object
    cap.name = "dome cap"
    material(cap, (0.1, 0.2, 0.8))
    # a septum ring, both
    bpy.ops.mesh.primitive_torus_add(location=head + Vector((0, -0.1, 0.0)), major_radius=0.008, minor_radius=0.0015)
    ring = bpy.context.object
    ring.name = "septum ring"
    material(ring, (0.9, 0.9, 0.9), metallic=1.0, roughness=0.2)
    # an extra bone under the head, and a tassel weighted to it (my own weights)
    bpy.context.view_layer.objects.active = arm_f
    bpy.ops.object.mode_set(mode="EDIT")
    eb = arm_f.data.edit_bones.new("TasselBone")
    eb.head = arm_f.data.edit_bones["Head"].head + Vector((0.1, 0, 0.1))
    eb.tail = eb.head + Vector((0, 0, -0.08))
    eb.parent = arm_f.data.edit_bones["Head"]
    bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.mesh.primitive_cylinder_add(location=head + Vector((0.1, 0, 0.06)), radius=0.01, depth=0.08)
    tassel = bpy.context.object
    tassel.name = "tassel"
    material(tassel, (0.9, 0.8, 0.1))
    g = tassel.vertex_groups.new(name="TasselBone")
    g.add(list(range(len(tassel.data.vertices))), 1.0, "REPLACE")
    for o in (band, cap, ring, tassel):
        o.select_set(True)
    bpy.context.view_layer.objects.active = band
    bpy.ops.s3cos.make_item()
    band.s3_item.category, band.s3_item.gender = "WRIST", "BOTH"
    cap.s3_item.category, cap.s3_item.gender = "HAT", "FEMALE"
    ring.s3_item.category, ring.s3_item.gender, ring.s3_item.location = "PIERCING", "BOTH", "nose_middle"
    tassel.s3_item.category, tassel.s3_item.gender, tassel.s3_item.weights = "HEAD_PROP", "FEMALE", "OWN"
    tassel.s3_item.physics, tassel.s3_item.sway = "ROPE", 0.02
    errors, warnings = export.check(scene)
    check(not errors, "the items pass the checks (%s)" % "; ".join(errors))
    sce = os.path.join(out_dir, "kit_test.sce")
    lines = []
    entries = export.export_pack(scene, sce, report=lines.append)
    for line in lines:
        print("     ", line)
    check(len(entries) == 6, "6 entries: wristband x2, cap, ring x2, tassel (%d)" % len(entries))
    check(skaters.shown("male") is False, "the male skater is hidden again after the export")
    check(bpy.data.collections.get("S3 Male Skater") is not None, "the male skater stays")
    z = zipfile.ZipFile(sce)
    names = set(z.namelist())
    info = json.loads(z.read("info.json"))
    check(info["type"] == "cosmetics_texture" and info["name"] == "Kit Test", "info.json is a cosmetics pack")
    check("thumb.png" in names, "the pack has its picture")
    game = set(json.loads(arm_f["s3_game_bones"]))
    by_id = {e["id"]: e for e in info["cosmetic_data"]}
    for e in info["cosmetic_data"]:
        for key in ("mesh_file", "image_file", "roughness_file", "metallic_file"):
            check("mod/" + e[key] in names, "%s: its %s is in the pack" % (e["id"], key))
        if "thumbnail" in e:
            check("mod/" + e["thumbnail"] in names, "%s: its picture is in the pack" % e["id"])
        g = glb_json(z.read("mod/" + e["mesh_file"]))
        skin = g.get("skins", [{}])[0]
        joints = [g["nodes"][j]["name"] for j in skin.get("joints", [])]
        check(bool(joints), "%s: skinned to the skeleton" % e["id"])
    check(by_id["wristband_f"]["model"] == "watch_female" and by_id["wristband_m"]["model"] == "watch_male", "the wristband stands on each gender's watch")
    check(by_id["dome_cap_f"]["cosmetic_category"] == "hat" and "dome_cap_m" not in by_id, "the cap is for women only, in Hats")
    check(by_id["septum_ring_f"]["slot"] == "piercing" and by_id["septum_ring_m"]["location"] == "nose_middle", "the ring is a septum piercing")
    check(by_id["tassel_f"].get("rope") is True and by_id["tassel_f"]["slot"] == "props", "the tassel is a prop on a wire")
    # the tassel's weights: its own bone folded into the game's Head
    tz = glb_json(z.read("mod/" + by_id["tassel_f"]["mesh_file"]))
    data = z.read("mod/" + by_id["tassel_f"]["mesh_file"])
    jl = struct.unpack_from("<I", data, 12)[0]
    binary = data[20 + jl + 8:]
    prim = tz["meshes"][0]["primitives"][0]
    acc_j, acc_w = tz["accessors"][prim["attributes"]["JOINTS_0"]], tz["accessors"][prim["attributes"]["WEIGHTS_0"]]

    def read(acc, fmt, size):
        view = tz["bufferViews"][acc["bufferView"]]
        off = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
        n = acc["count"] * 4
        return struct.unpack_from("<%d%s" % (n, fmt), binary, off)
    jfmt = {5121: "B", 5123: "H"}[acc_j["componentType"]]
    js, ws = read(acc_j, jfmt, 1), read(acc_w, "f", 4)
    skin_joints = [tz["nodes"][j]["name"] for j in tz["skins"][0]["joints"]]
    used = {skin_joints[js[i]] for i in range(len(js)) if ws[i] > 0}
    check(used == {"Head"}, "the tassel's own bone became the game's Head bone (%s)" % sorted(used))
    # the male wristband: fitted to his wrist (not where hers is)
    wf = glb_json(z.read("mod/wristband_female.glb"))
    wm = glb_json(z.read("mod/wristband_male.glb"))
    pf = wf["accessors"][wf["meshes"][0]["primitives"][0]["attributes"]["POSITION"]]
    pm = wm["accessors"][wm["meshes"][0]["primitives"][0]["attributes"]["POSITION"]]
    check(pf["max"] != pm["max"], "the man's wristband is fitted to his body (bounds %s vs %s)" % (pm["max"], pf["max"]))
    # a bone of my own not under the game's skeleton is refused, naming it
    bpy.context.view_layer.objects.active = arm_f
    bpy.ops.object.mode_set(mode="EDIT")
    loose = arm_f.data.edit_bones.new("LooseBone")
    loose.head, loose.tail = (0, 0, 2), (0, 0, 2.1)
    bpy.ops.object.mode_set(mode="OBJECT")
    tassel.vertex_groups.new(name="LooseBone").add([0], 0.5, "REPLACE")
    try:
        export.export_pack(scene, os.path.join(out_dir, "loose.sce"), report=lambda s: None)
        check(False, "a bone not linked to the skeleton is refused")
    except ValueError as e:
        check("LooseBone" in str(e), "a bone not linked to the skeleton is refused, named (%s)" % e)
    if tool:
        folder = os.path.join(out_dir, "kit_test")
        if os.path.isdir(folder):
            import shutil
            shutil.rmtree(folder)
        z.extractall(folder)
        run_tool = subprocess.run([os.path.abspath(tool), "check", folder], capture_output=True, text=True, timeout=600)
        print(run_tool.stdout[-3000:])
        check(run_tool.returncode == 0 and "CUSTOM_COSMETICS 6 items in Edit Skater" in run_tool.stdout, "the game reads the pack: 6 items in Edit Skater")
    character_test(out_dir)
    print("KIT TESTS: %d failed" % len(failures))
    return not failures


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ok = run(argv[0] if argv else os.path.join(HERE, "..", "..", "..", "local", "kit_test"), argv[1] if len(argv) > 1 else None)
    sys.exit(0 if ok else 1)
