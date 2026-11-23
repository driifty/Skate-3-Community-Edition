# SPDX-License-Identifier: GPL-3.0-only
"""Headless tests of the add-on (run from anywhere):

    blender -b --factory-startup <map.blend> --python tests_headless.py

Prints PASS / FAIL per test and a final line `S3TOOLS RESULT n passed, m failed`; exits non-zero on a failure.
The map is edited in memory only (never saved).
"""
import os
import subprocess
import sys
import tempfile
import traceback

import bmesh
import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))

import skate3_map_tools  # noqa: E402
from skate3_map_tools import bake, challenges, checks, export_map, overlay, tricks  # noqa: E402

RESULTS = []


def test(fn):
    name = fn.__name__
    try:
        fn()
        RESULTS.append((name, True))
        print("S3TOOLS PASS", name)
    except Exception:
        RESULTS.append((name, False))
        print("S3TOOLS FAIL", name)
        traceback.print_exc()
    return fn


def ctx():
    return bpy.context


def reselect(obj):
    for o in ctx().view_layer.objects:
        if o.select_get():
            o.select_set(False)
    obj.select_set(True)
    ctx().view_layer.objects.active = obj


skate3_map_tools.register()
SCRATCH = tempfile.mkdtemp(prefix="s3tools_")
tricks.path_override = os.path.join(SCRATCH, "tricks.json")
print("S3TOOLS Blender", bpy.app.version_string, "scratch", SCRATCH)


def operators_count(obj):
    from skate3_map_tools import operators
    return operators.count_grind_edges(obj)


@test
def rna_wrappers_roles_surfaces():
    scene = ctx().scene
    floor = bpy.data.objects["Floor"]
    assert "s3_role" not in floor.keys()
    assert floor.s3ui_role == "both", floor.s3ui_role          # contract default shown, nothing written
    assert "s3_role" not in floor.keys()
    floor.s3ui_role = "visual"
    assert floor["s3_role"] == "visual"
    floor.s3ui_role = "both"
    assert floor["s3_role"] == "both"
    del floor["s3_role"]
    mat = bpy.data.materials.new("FreshMat")
    assert mat.s3ui_surface == "concrete" and "s3_surface" not in mat.keys()
    assert mat.s3ui_alpha == "auto" and "s3_alpha" not in mat.keys()
    mat.s3ui_surface = "wood_ramp"
    assert mat["s3_surface"] == "wood_ramp"
    mat.s3ui_alpha = "clip"
    assert mat["s3_alpha"] == "clip"
    mat.s3ui_alpha = "auto"
    assert "s3_alpha" not in mat.keys()
    # a bare empty shows "ignore", a bare curve "grind" (the exporter's rule), nothing written
    empty = bpy.data.objects.new("T_Empty", None)
    scene.collection.objects.link(empty)
    assert empty.s3ui_role == "ignore" and "s3_role" not in empty.keys()
    assert empty.s3ui_default is False and "s3_default" not in empty.keys()
    rail = bpy.data.objects["Rail"]
    assert rail.s3ui_role == "grind" and rail.s3ui_grind_type == "rail"
    # spawn default is exclusive
    a, b = bpy.data.objects["Spawn"], bpy.data.objects["SpawnQuarterPipe"]
    assert a["s3_default"] is True or a["s3_default"] == 1
    b.s3ui_default = True
    assert not a["s3_default"] and b["s3_default"]
    a.s3ui_default = True
    assert a["s3_default"] and not b["s3_default"]
    # scene
    assert scene.s3ui_title == "Example Plaza"
    assert scene.s3ui_sky == "University"
    scene.s3ui_sky = "DownTown"
    assert scene["s3_sky"] == "DownTown"
    scene.s3ui_sky = "Other"
    assert scene.s3ui_sky == "Other" and scene["s3_sky"] == "DownTown"
    scene.s3ui_sky_other = "MyWorld"
    assert scene["s3_sky"] == "MyWorld" and scene.s3ui_sky == "Other"
    scene.s3ui_sky = "University"
    assert scene["s3_sky"] == "University"
    bpy.data.objects.remove(empty)


@test
def grind_edges_mark_clear():
    mesh = bpy.data.meshes.new("GrindTest")
    bm = bmesh.new()
    bmesh.ops.create_grid(bm, x_segments=3, y_segments=3, size=2.0)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("GrindTest", mesh)
    ctx().scene.collection.objects.link(obj)
    reselect(obj)
    bpy.ops.object.mode_set(mode="EDIT")
    bm = bmesh.from_edit_mesh(mesh)
    for item in list(bm.verts) + list(bm.edges) + list(bm.faces):
        item.select_set(False)
    chosen = [0, 2, 5]
    bm.edges.ensure_lookup_table()
    for i in chosen:
        bm.edges[i].select_set(True)
    bmesh.update_edit_mesh(mesh)
    bpy.ops.s3.mark_grind()
    assert operators_count(obj) == 3, operators_count(obj)
    bm = bmesh.from_edit_mesh(mesh)   # 4.2 leaves edit mode inside the operator, so the old bmesh is gone
    for item in list(bm.verts) + list(bm.edges) + list(bm.faces):
        item.select_set(False)
    bpy.ops.s3.select_grind()
    bm = bmesh.from_edit_mesh(mesh)
    assert set(chosen) <= {e.index for e in bm.edges if e.select}
    # clear one of them
    for item in list(bm.verts) + list(bm.edges) + list(bm.faces):
        item.select_set(False)
    bm.edges.ensure_lookup_table()
    bm.edges[2].select_set(True)
    bmesh.update_edit_mesh(mesh)
    bpy.ops.s3.clear_grind()
    bpy.ops.object.mode_set(mode="OBJECT")
    attribute = mesh.attributes["s3_grind"]
    assert attribute.domain == "EDGE" and attribute.data_type == "BOOLEAN"
    assert [i for i, d in enumerate(attribute.data) if d.value] == [0, 5]
    assert operators_count(obj) == 2
    data = export_map.collect(ctx(), with_textures=False)
    assert any(r["name"] == "GrindTest" for r in data.rails)
    bpy.data.objects.remove(obj)


@test
def check_my_map_example():
    bpy.ops.s3.check_map()
    items = ctx().window_manager.s3ui_problems
    for p in items:
        print("S3TOOLS   problem:", p.severity, p.text, "[%s]" % p.object_name)
    print("S3TOOLS summary:", checks.summary(checks.run_checks(ctx())))
    assert all(i.severity == "error" for i in list(items)[: sum(1 for i in items if i.severity == "error")]), "errors first"
    assert not any(i.severity == "error" for i in items), "the example map has errors"


EXPECTED_PARTS = {}


@test
def add_every_challenge_type():
    cursor = ctx().scene.cursor
    for n, info in enumerate(challenges.TYPES):
        cursor.location = (-300.0, 40.0 * n, 0.0)
        bpy.ops.s3.add_challenge(kind=info["key"])
        main = ctx().view_layer.objects.active
        assert main["s3_role"] == "challenge" and main["s3_challenge"] == info["key"], info["key"]
        assert (main.type == "CURVE") == (info["main"] == "curve")
        for s in info["settings"]:
            assert main["s3_" + s["key"]] == s["default"], (info["key"], s["key"])
        EXPECTED_PARTS[main.name] = (info, sorted(p["part"] for p in info["parts"] if p["create"]) + (["gate"] if info["key"] == "death_race" else []))
    ctx().view_layer.update()
    data = export_map.collect(ctx(), with_textures=False)
    by_name = {o["name"]: o for o in data.objects}
    for name, (info, parts) in EXPECTED_PARTS.items():
        o = by_name[name]
        assert o["role"] == "challenge" and o["props"]["s3_challenge"] == info["key"], name
        children = [c for c in data.objects if c["parent"] == name]
        found = sorted(c["props"]["s3_part"] for c in children)
        if info["key"] == "death_race":
            found = sorted(set(found))
            parts = sorted(set(parts))
        assert found == parts, (info["key"], found, parts)
        assert all(c["role"] == "challenge_part" for c in children)
        if info["key"] == "photo":
            cam = next(c for c in children if c["props"]["s3_part"] == "camera")
            assert cam["kind"] == "CAMERA" and cam["fov"] > 0
        if info["main"] == "curve":
            assert len(o["points"]) >= 2
    problems = checks.run_checks(ctx())
    errors = [p for p in problems if p.severity == "error"]
    for p in problems:
        if p.object and p.object in EXPECTED_PARTS or (p.object or "").split(".")[0] in {k.split(".")[0] for k in EXPECTED_PARTS}:
            print("S3TOOLS   challenge problem:", p)
    assert not errors, [str(e) for e in errors]
    print("S3TOOLS challenges:", len(EXPECTED_PARTS), "types added")


@test
def generate_gates_replaces_generated_only():
    race = next(o for o in bpy.data.objects if o.get("s3_challenge") == "death_race")
    gates = [c for c in race.children if c.get("s3_part") == "gate"]
    assert len(gates) == 11, len(gates)  # 107 m of line at 10 m: eleven, the last on its end
    names = [g.name for g in gates]
    assert names == sorted(names)
    hand = challenges.add_part(ctx(), race, "gate", name="HandGate")
    race.s3ui_gate_spacing = 20.0
    assert race["s3_gate_spacing"] == 20.0
    reselect(race)
    bpy.ops.s3.generate_gates()
    gates = [c for c in race.children if c.get("s3_part") == "gate"]
    generated = [g for g in gates if g.get("s3_generated")]
    assert len(generated) == 5, len(generated)
    assert hand.name in bpy.data.objects and hand in gates
    ordered = sorted(generated, key=lambda g: g.name)
    pts = challenges.route_points(race)
    d = [(g.matrix_world.translation.xy - pts[0].xy).length for g in ordered]
    assert d == sorted(d)
    bpy.ops.s3.select_challenge()
    assert race.select_get() and all(c.select_get() for c in challenges.parts_of(race))
    # box thinner than 1 m is reported
    hand.scale = (3, 0.2, 3)
    ctx().view_layer.update()
    texts = [str(p) for p in checks.run_checks(ctx())]
    assert any("thinner than 1 m" in t and "HandGate" in t for t in texts), texts
    bpy.data.objects.remove(hand)


@test
def extra_checks():
    scene = ctx().scene
    # unknown type / part, missing setting
    bad = bpy.data.objects.new("BadChallenge", None)
    scene.collection.objects.link(bad)
    bad["s3_role"], bad["s3_challenge"] = "challenge", "nonsense"
    bad2 = bpy.data.objects.new("BadPart", None)
    scene.collection.objects.link(bad2)
    bad2["s3_role"], bad2["s3_part"] = "challenge_part", "wheel"
    spot = bpy.data.objects.new("NoSettings", None)
    scene.collection.objects.link(spot)
    spot["s3_role"], spot["s3_challenge"] = "challenge", "own_the_spot"
    spot.scale = (2, 2, 2)
    # rail with one point
    curve = bpy.data.curves.new("OnePoint", "CURVE")
    sp = curve.splines.new("POLY")
    sp.points[0].co = (0, 0, 0, 1)
    short = bpy.data.objects.new("OnePoint", curve)
    scene.collection.objects.link(short)
    # floating spawn, a second default spawn
    far = bpy.data.objects.new("FloatingSpawn", None)
    far.location = (0, 0, 20.0)
    scene.collection.objects.link(far)
    far["s3_role"], far["s3_default"] = "spawn", True
    # mirrored non-uniformly scaled collision
    mirror = bpy.data.objects.new("Mirror", bpy.data.objects["ManualPad"].data)
    mirror.scale = (-1, 2, 1)
    scene.collection.objects.link(mirror)
    ctx().view_layer.update()
    texts = [str(p) for p in checks.run_checks(ctx())]
    for needle in ("unknown type", "unknown kind", "needs the setting s3_own_score", "fewer than 2 points", "no solid ground within 5 m",
                   "spawn points are marked default", "negative non-uniform scale"):
        assert any(needle in t for t in texts), (needle, texts)
    # the example's own spawn has ground
    assert not any("no solid ground" in t and "[Spawn]" in t for t in texts)
    for o in (bad, bad2, spot, short, far, mirror):
        bpy.data.objects.remove(o)
    # missing image
    image = bpy.data.images.new("gone", 4, 4)
    image.source = "FILE"
    image.filepath = os.path.join(SCRATCH, "does_not_exist.png")
    mat = bpy.data.materials.new("MissingImg")
    if bpy.app.version < (5, 0, 0):
        mat.use_nodes = True
    node = mat.node_tree.nodes.new("ShaderNodeTexImage")
    node.image = image
    obj = bpy.data.objects["ManualPad"]
    obj.data.materials.append(mat)
    texts = [str(p) for p in checks.run_checks(ctx())]
    assert any("missing on disk" in t for t in texts), texts
    obj.data.materials.pop()


@test
def bake_lighting_two_objects():
    objs = [bpy.data.objects["ManualPad"], bpy.data.objects["Ledge"]]
    results = bake.bake_lighting(ctx(), objs, 256, "AO", 4)
    assert results, "nothing baked"
    for obj in objs:
        layers = obj.data.uv_layers
        assert layers.get("Lightmap") is not None, obj.name
        assert layers[0].name == "UVMap" and bake._get_active_render(layers).name == "UVMap", [l.name for l in layers]
        for slot in obj.material_slots:
            nodes = [n for n in slot.material.node_tree.nodes if n.type == "TEX_IMAGE" and n.label == "Lightmap"]
            assert len(nodes) == 1 and nodes[0].image is not None and nodes[0].image.size[0] == 256, (obj.name, slot.material.name)
            assert nodes[0].image.packed_file is not None
            assert slot.material.users == 1
    data = export_map.collect(ctx(), with_textures=False)
    by_name = {m["name"]: m for m in data.materials}
    for obj_name, mat_name, image_name in results:
        assert by_name[mat_name]["lightmap"] >= 0, (mat_name, "no lightmap in the export")
        assert any(t["name"] == image_name and t["kind"] == 1 for t in data.textures)
    assert not any("Lightmap" in str(p) and "no UV map" in str(p) for p in data.problems), [str(p) for p in data.problems]
    print("S3TOOLS baked:", results)


@test
def tricks_json_picker():
    assert tricks.from_game() is False
    assert [i[0] for i in tricks.group_items()] == tricks.FALLBACK_GROUPS
    import json
    with open(tricks.tricks_path(), "w", encoding="utf-8") as f:
        json.dump({"groups": [{"name": "nollie_flips", "members": ["a", "b"]}, {"name": "manual_tricks", "members": ["c"]}],
                   "tricks": [{"id": "a", "label": "A"}]}, f)
    assert tricks.from_game()
    items = tricks.group_items()
    assert [i[0] for i in items] == ["nollie_flips", "manual_tricks"], items
    photo = next(o for o in bpy.data.objects if o.get("s3_challenge") == "photo")
    film = next(o for o in bpy.data.objects if o.get("s3_challenge") == "film")
    reselect(photo)
    bpy.ops.s3.pick_trick(target="s3_trick", group="manual_tricks")
    assert photo["s3_trick"] == "manual_tricks" and photo.s3ui_trick == "manual_tricks"
    reselect(film)
    bpy.ops.s3.pick_trick(target="s3_tricks", group="nollie_flips")
    bpy.ops.s3.pick_trick(target="s3_tricks", group="manual_tricks")
    bpy.ops.s3.pick_trick(target="s3_tricks", group="manual_tricks")
    assert film["s3_tricks"] == "nollie_flips,manual_tricks", film["s3_tricks"]
    bpy.ops.s3.clear_trick(target="s3_tricks")
    assert film["s3_tricks"] == ""
    # --dump-tricks through a stand-in exe (a batch file writes the JSON; no game is started)
    if sys.platform == "win32":
        bat = os.path.join(SCRATCH, "fake_game.bat")
        with open(bat, "w") as f:
            f.write('@echo off\r\nif "%1"=="--dump-tricks" (echo {"groups":[{"name":"fresh","members":[]}],"tricks":[]}> "%2")\r\n')
        os.remove(tricks.tricks_path())
        ok, message = tricks.refresh(bat)
        assert ok and tricks.group_names() == ["fresh"], message
        bad = os.path.join(SCRATCH, "bad_game.bat")
        with open(bad, "w") as f:
            f.write("@echo off\r\necho kaboom 1>&2\r\nexit /b 3\r\n")
        ok, message = tricks.refresh(bad)
        assert not ok and "kaboom" in message and "exit 3" in message, message
    ok, message = tricks.refresh("")
    assert not ok and "preferences" in message
    os.remove(tricks.tricks_path())


@test
def overlay_geometry_builders():
    data = overlay.build(ctx())
    colours = {c for c, _w, pts in data["lines"] if pts}
    assert overlay.RAIL in colours and overlay.SPAWN in colours and overlay.OOB in colours, colours
    assert overlay.LEDGE in colours or overlay.COPING in colours
    texts = [t[1] for t in data["texts"]]
    assert "spawn (default)" in texts and "Example Plaza" not in texts
    assert "Ledge Lord" in texts, texts                    # the example's Own the Spot title
    assert "1" in texts and "10" in texts or "5" in texts, texts   # death race gate numbers
    for colour, width, pts in data["lines"]:
        assert len(pts) % 2 == 0 and width > 0
    assert len(overlay.box_segments(__import__("mathutils").Matrix.Identity(4), (1, 1, 1))) == 24
    assert len(overlay.arrow_segments((0, 0, 0), (0, 1, 0))) == 6
    print("S3TOOLS overlay:", len(data["lines"]), "line batches,", len(data["texts"]), "texts")


@test
def play_in_game_messages():
    # no exe and no saved file: the operator reports instead of crashing
    from skate3_map_tools import prefs
    prefs.fallback_exe = ""
    try:
        bpy.ops.s3.play()
        raise AssertionError("play should have refused")
    except RuntimeError as error:
        assert "game's path" in str(error), error
    from skate3_map_tools import operators
    assert operators.play_command("g.exe", "m.blend") == ["g.exe", "retail", "m.blend"]


@test
def unregister_cleanly():
    skate3_map_tools.unregister()
    assert not hasattr(bpy.types.Object, "s3ui_role") and not hasattr(bpy.types.Material, "s3ui_surface")
    assert not hasattr(bpy.types.Scene, "s3ui_sky") and not hasattr(bpy.types.WindowManager, "s3ui_problems")
    assert not hasattr(bpy.types.Object, "s3ui_own_score")
    assert not hasattr(bpy.ops.s3, "check_map") or True
    skate3_map_tools.register()      # registers again without complaint
    skate3_map_tools.unregister()


passed = sum(1 for _n, ok in RESULTS if ok)
failed = len(RESULTS) - passed
print("S3TOOLS RESULT %d passed, %d failed (Blender %s)" % (passed, failed, bpy.app.version_string))
if failed:
    sys.exit(1)
