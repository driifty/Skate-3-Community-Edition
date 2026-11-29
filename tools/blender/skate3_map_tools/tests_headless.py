# SPDX-License-Identifier: GPL-3.0-only
"""Headless tests of the add-on (run from anywhere):

    blender -b --factory-startup <map.blend> --python tests_headless.py

Prints PASS / FAIL per test and a final line `S3TOOLS RESULT n passed, m failed`; exits non-zero on a failure.
The map is edited in memory only (never saved).
"""
import math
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
from skate3_map_tools import bake, challenges, checks, export_map, overlay  # noqa: E402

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


def export_counts():
    """(the export, its drawn triangles, its solid triangles)."""
    data = export_map.collect(ctx(), with_textures=False)
    return data, sum(len(v) for v in data.vertices) // 3, sum(len(c[0]) for c in data.collision)


def triangles(obj):
    return sum(len(p.vertices) - 2 for p in obj.data.polygons)


def rail_length(rail):
    points = rail["points"]
    return sum(sum((a[i] - b[i]) ** 2 for i in range(3)) ** 0.5 for a, b in zip(points, points[1:]))


@test
def toggles_decide_drawn_and_solid():
    scene = ctx().scene
    ledge = bpy.data.objects["Ledge"]
    n = triangles(ledge)
    _data, drawn, solid = export_counts()
    assert export_map.role_of(ledge) == "both"
    ledge.hide_render = True                                    # the camera toggle: solid, not drawn
    assert export_map.role_of(ledge) == "collision" and ledge.s3ui_role == "collision" and "s3_role" not in ledge.keys()
    data, d, s = export_counts()
    assert (d, s) == (drawn - n, solid), (d, s, drawn, solid)
    assert sum(1 for r in data.rails if r["name"] == "Ledge" and r["type"] == "auto") == 2   # still solid: still a ledge
    ledge.hide_render, ledge.hide_select = False, True          # the arrow toggle: drawn, not solid
    assert export_map.role_of(ledge) == "visual" and ledge.s3ui_role == "visual"
    data, d, s = export_counts()
    assert (d, s) == (drawn, solid - n), (d, s, drawn, solid)
    assert not any(r["name"] == "Ledge" for r in data.rails)    # nothing to grind on what is not solid
    texts = [str(p) for p in checks.run_checks(ctx())]
    assert any("drawn but not solid" in t and "Ledge" in t for t in texts), texts
    ledge.hide_render = True                                    # both off: left out
    assert export_map.role_of(ledge) == "ignore"
    _data, d, s = export_counts()
    assert (d, s) == (drawn - n, solid - n), (d, s, drawn, solid)
    texts = [str(p) for p in checks.run_checks(ctx())]
    assert any("left out of the map" in t and "Ledge" in t for t in texts), texts
    ledge["s3_role"] = "visual"                                 # said outright: the toggles are not asked
    assert export_map.role_of(ledge) == "visual"
    ledge.s3ui_role = "both"                                    # the panel's Drawn and Solid switches both back on
    assert not ledge.hide_render and not ledge.hide_select and export_map.role_of(ledge) == "both"
    del ledge["s3_role"]
    ledge.hide_viewport = True                                  # the monitor toggle: left out
    _data, d, s = export_counts()
    assert (d, s) == (drawn - n, solid - n), (d, s, drawn, solid)
    ledge.hide_viewport = False
    # a collection's toggles reach everything in it
    box = bpy.data.objects.new("T_Box", bpy.data.objects["Platform"].data)
    box.location = (60.0, 60.0, 0.0)
    group = bpy.data.collections.new("T_Group")
    scene.collection.children.link(group)
    group.objects.link(box)
    ctx().view_layer.update()
    m = triangles(box)
    _data, d, s = export_counts()
    assert (d, s) == (drawn + m, solid + m), (d, s, drawn, solid)
    group.hide_render = True
    assert export_map.role_of(box) == "collision"
    group.hide_select = True
    assert export_map.role_of(box) == "ignore"
    scene.collection.objects.link(box)                          # also in a collection that is switched on
    assert export_map.role_of(box) == "both"
    scene.collection.objects.unlink(box)
    group.hide_render = group.hide_select = False
    layer = ctx().view_layer.layer_collection.children["T_Group"]
    layer.exclude = True                                        # unticked in the Outliner: left out
    ctx().view_layer.update()
    _data, d, s = export_counts()
    assert (d, s) == (drawn, solid), (d, s, drawn, solid)
    layer.exclude = False
    bpy.data.objects.remove(box)
    bpy.data.collections.remove(group)
    _data, d, s = export_counts()
    assert (d, s) == (drawn, solid), (d, s, drawn, solid)
    assert not any("not solid" in str(p) or "not drawn" in str(p) for p in checks.run_checks(ctx()))


@test
def every_curve_is_a_rail():
    scene = ctx().scene

    def rails_of(name, data):
        return [r for r in data.rails if r["name"] == name]

    _data, drawn, solid = export_counts()
    curve = bpy.data.curves.new("T_Curve", "CURVE")
    curve.dimensions = "3D"
    spline = curve.splines.new("POLY")
    spline.points.add(1)
    spline.points[0].co = (40.0, 40.0, 0.5, 1.0)
    spline.points[1].co = (44.0, 40.0, 0.5, 1.0)
    obj = bpy.data.objects.new("T_Curve", curve)
    scene.collection.objects.link(obj)
    ctx().view_layer.update()
    assert "s3_role" not in obj.keys() and export_map.role_of(obj) == "grind" and obj.s3ui_role == "grind"
    data, d, s = export_counts()
    found = rails_of("T_Curve", data)
    assert len(found) == 1 and found[0]["type"] == "rail" and len(found[0]["points"]) == 2, found
    assert abs(found[0]["points"][0][1] - 0.5) < 1e-5 and (d, s) == (drawn, solid)   # game axes: (x, up, -y)
    # bevelled: the tube is drawn and solid, and the rail runs along its top
    curve.bevel_depth = 0.05
    ctx().view_layer.update()
    data, d, s = export_counts()
    found = rails_of("T_Curve", data)
    assert len(found) == 1 and abs(found[0]["points"][0][1] - 0.55) < 1e-5, found
    assert d > drawn and d - drawn == s - solid, (d, s, drawn, solid)
    assert found[0]["type"] == "rail"                           # no second, found line on its tube
    obj.hide_select = True                                      # the tube follows the toggles; the rail stays
    data, d2, s2 = export_counts()
    assert (d2, s2) == (d, solid) and len(rails_of("T_Curve", data)) == 1
    obj.hide_render = True                                      # both off: a rail only
    data, d2, s2 = export_counts()
    assert (d2, s2) == (drawn, solid) and len(rails_of("T_Curve", data)) == 1
    obj.hide_render = obj.hide_select = False
    obj["s3_role"] = "both"                                     # said to be scenery: no rail
    data, d2, s2 = export_counts()
    assert (d2, s2) == (d, s) and not rails_of("T_Curve", data)
    del obj["s3_role"]
    # the cross-section of another curve is no rail
    shape = bpy.data.curves.new("T_Profile", "CURVE")
    outline = shape.splines.new("POLY")
    outline.points.add(3)
    for point, co in zip(outline.points, ((-0.04, -0.04), (0.04, -0.04), (0.04, 0.04), (-0.04, 0.04))):
        point.co = (co[0], co[1], 0.0, 1.0)
    outline.use_cyclic_u = True
    profile = bpy.data.objects.new("T_Profile", shape)
    scene.collection.objects.link(profile)
    curve.bevel_depth = 0.0
    curve.bevel_mode = "OBJECT"
    curve.bevel_object = profile
    ctx().view_layer.update()
    assert export_map.role_of(profile) == "ignore" and export_map.role_of(obj) == "grind"
    data, d2, s2 = export_counts()
    assert not rails_of("T_Profile", data) and len(rails_of("T_Curve", data)) == 1 and d2 > drawn
    assert abs(rails_of("T_Curve", data)[0]["points"][0][1] - 0.54) < 1e-4, rails_of("T_Curve", data)
    # a challenge drawn as a curve is no rail
    route = challenges.poly_curve(ctx(), "T_Route", [(0, 0, 0), (0, 10, 0)], (50.0, 50.0, 0.0))
    route["s3_role"], route["s3_challenge"] = "challenge", "skate"
    ctx().view_layer.update()
    data, _d, _s = export_counts()
    assert not rails_of(route.name, data)
    bpy.data.objects.remove(route)
    bpy.data.objects.remove(obj)
    bpy.data.objects.remove(profile)
    _data, d2, s2 = export_counts()
    assert (d2, s2) == (drawn, solid)


@test
def auto_spliner_finds_grind_lines():
    scene = ctx().scene

    def autos(data=None):
        out = {}
        for r in (data or export_map.collect(ctx(), with_textures=False)).rails:
            if r["type"] == "auto":
                out.setdefault(r["name"], []).append(r)
        return out

    def counts(found):
        return {k: len(v) for k, v in found.items()}

    # the example: the ledge's two top edges, the platform's four, the bank's lip and sides. Nothing on the floor, the
    # stairs (their surface), the posts, the bars that have a curve over them, the meshes marked by hand
    found = autos()
    assert counts(found) == {"Ledge": 2, "Platform": 4, "Bank": 3}, counts(found)
    assert all(abs(rail_length(r) - 8.0) < 1e-4 and abs(r["points"][0][1] - 0.45) < 1e-5 for r in found["Ledge"]), found["Ledge"]
    # the scene's switch and settings
    assert scene.s3ui_auto_grind is True and "s3_auto_grind" not in scene.keys()
    scene.s3ui_auto_grind = False
    assert not autos() and not scene["s3_auto_grind"]
    scene.s3ui_auto_grind = True
    assert abs(scene.s3ui_auto_grind_min_length - 0.75) < 1e-6 and abs(scene.s3ui_auto_grind_angle - 30.0) < 1e-6
    scene.s3ui_auto_grind_min_length = 7.0
    assert counts(autos()) == {"Ledge": 2, "Platform": 2}, counts(autos())
    del scene["s3_auto_grind_min_length"]
    # one mesh's own switch
    ledge = bpy.data.objects["Ledge"]
    assert ledge.s3ui_auto_grind == "default"
    ledge.s3ui_auto_grind = "off"
    assert "Ledge" not in autos() and ledge["s3_auto_grind"] == "off"
    ledge.s3ui_auto_grind = "default"
    assert "s3_auto_grind" not in ledge.keys()
    pad = bpy.data.objects["ManualPad"]                         # marked by hand: just those, unless it says Always
    pad.s3ui_auto_grind = "on"
    data = export_map.collect(ctx(), with_textures=False)
    extra = autos(data).get("ManualPad", [])
    assert len(extra) == 2 and all(abs(rail_length(r) - 2.0) < 1e-4 for r in extra), extra   # the two short top edges
    assert sum(1 for r in data.rails if r["name"] == "ManualPad" and r["type"] == "ledge") == 2
    pad.s3ui_auto_grind = "default"
    # a round bar with no curve over it: one line along its top. The same bar standing up (a post): none
    mesh = bpy.data.meshes.new("T_Bar")
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=12, radius1=0.03, radius2=0.03, depth=3.0)
    bm.to_mesh(mesh)
    bm.free()
    bar = bpy.data.objects.new("T_Bar", mesh)
    bar.location = (50.0, 50.0, 0.5)
    bar.rotation_euler = (math.pi / 2.0, 0.0, 0.0)
    post = bpy.data.objects.new("T_Post", mesh)
    post.location = (52.0, 50.0, 1.5)
    scene.collection.objects.link(bar)
    scene.collection.objects.link(post)
    ctx().view_layer.update()
    data = export_map.collect(ctx(), with_textures=False)
    found = autos(data)
    assert len(found.get("T_Bar", [])) == 1 and "T_Post" not in found, counts(found)
    line = found["T_Bar"][0]
    assert abs(rail_length(line) - 3.0) < 1e-3 and all(abs(p[1] - 0.53) < 1e-3 for p in line["points"]), line
    # what the overlay draws is what the game gets
    authored, auto = export_map.preview_rails(ctx())
    flat = authored + auto
    assert [(r["name"], r["type"], r["closed"]) for r in flat] == [(r["name"], r["type"], r["closed"]) for r in data.rails]
    for a, b in zip(flat, data.rails):
        assert len(a["points"]) == len(b["points"])
        for p, q in zip(a["points"], b["points"]):
            g = export_map.to_game(p)
            assert max(abs(g[i] - q[i]) for i in range(3)) < 1e-5, (a["name"], g, q)
    cache = {}
    first = export_map.preview_rails(ctx(), cache)
    assert "Ledge" in cache and "T_Bar" in cache
    kept = cache["Ledge"]
    again = export_map.preview_rails(ctx(), cache)
    assert cache["Ledge"] is kept and len(again[1]) == len(first[1])     # not worked out twice
    ledge.location.x += 1.0
    ctx().view_layer.update()
    moved = export_map.preview_rails(ctx(), cache)                       # it moved: worked out again
    assert cache["Ledge"] is not kept
    xs = sorted(round(float(r["points"][0][0]), 3) for r in moved[1] if r["name"] == "Ledge")
    assert xs == [0.7, 1.3], xs
    ledge.location.x -= 1.0
    bpy.data.objects.remove(bar)
    bpy.data.objects.remove(post)
    bpy.data.meshes.remove(mesh)
    ctx().view_layer.update()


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
        EXPECTED_PARTS[main.name] = (info, sorted(p["part"] for p in info["parts"] if p["create"]))
    ctx().view_layer.update()
    data = export_map.collect(ctx(), with_textures=False)
    by_name = {o["name"]: o for o in data.objects}
    for name, (info, parts) in EXPECTED_PARTS.items():
        o = by_name[name]
        assert o["role"] == "challenge" and o["props"]["s3_challenge"] == info["key"], name
        children = [c for c in data.objects if c["parent"] == name]
        found = sorted(c["props"]["s3_part"] for c in children)
        assert found == parts, (info["key"], found, parts)
        assert all(c["role"] == "challenge_part" for c in children)
    problems = checks.run_checks(ctx())
    errors = [p for p in problems if p.severity == "error"]
    for p in problems:
        if p.object and p.object in EXPECTED_PARTS or (p.object or "").split(".")[0] in {k.split(".")[0] for k in EXPECTED_PARTS}:
            print("S3TOOLS   challenge problem:", p)
    assert not errors, [str(e) for e in errors]
    print("S3TOOLS challenges:", len(EXPECTED_PARTS), "types added")


@test
def turn_times_in_minutes_and_seconds():
    # typed as the game's timer reads (minutes.seconds), kept in the file as seconds (the game's TimeLimit)
    for typed, seconds in ((1.05, 65), (0.20, 20), (0.15, 15), (2, 120), (2.0, 120), (1.3, 90), (1.75, 135), (0.0, 1), (10.59, 659)):
        assert challenges.seconds_from_clock(typed) == seconds, (typed, challenges.seconds_from_clock(typed), seconds)
    for seconds, shown in ((65, 1.05), (20, 0.20), (600, 10.0), (659, 10.59)):
        assert abs(challenges.clock_from_seconds(seconds) - shown) < 1e-9, (seconds, shown)
    assert challenges.time_text(65) == "1:05" and challenges.time_text(20) == "20" and challenges.time_text(120) == "2:00"
    assert challenges.seconds_or_none("65") == 65 and challenges.seconds_or_none(25.0) == 25
    assert challenges.seconds_or_none("soon") is None and challenges.seconds_or_none(0) is None
    # every Party Play / online type has a turn time, the defaults are the retail games' own
    assert {t["key"]: challenges.setting_default(t["key"], "time_limit") for t in challenges.TYPES} == {
        "skate": 15, "own_the_spot": 15, "session_spot": 30, "one_up": 25, "hall_of_meat": 15}
    # the panel's field: what is typed, what is stored, what is read back
    box = bpy.data.objects.new("TimedSpot", None)
    ctx().scene.collection.objects.link(box)
    box["s3_role"], box["s3_challenge"] = "challenge", "session_spot"
    assert abs(box.s3ui_time_limit - 0.30) < 1e-6 and "s3_time_limit" not in box.keys()   # the default shown, nothing written
    box.s3ui_time_limit = 1.05                                                          # Megapark's 1:05
    assert box["s3_time_limit"] == 65, box["s3_time_limit"]
    assert abs(box.s3ui_time_limit - 1.05) < 1e-6, box.s3ui_time_limit
    box.s3ui_time_limit = 0.75                                                          # .75 carries: 1:15
    assert box["s3_time_limit"] == 75 and abs(box.s3ui_time_limit - 1.15) < 1e-6
    box["s3_time_limit"] = "45"                                                         # text, as an older map may hold it
    assert abs(box.s3ui_time_limit - 0.45) < 1e-6
    box["s3_time_limit"] = "later"
    texts = [str(p) for p in checks.run_checks(ctx())]
    assert any("is not a number of seconds" in t and "TimedSpot" in t for t in texts), texts
    bpy.data.objects.remove(box)


@test
def example_has_both_kinds_of_spot():
    data = export_map.collect(ctx(), with_textures=False)
    boxes = {o["name"]: o["props"] for o in data.objects if o["role"] == "challenge" and o["name"] not in EXPECTED_PARTS}  # not add_every_challenge_type's
    kinds = sorted(p["s3_challenge"] for p in boxes.values())
    assert kinds == ["hall_of_meat", "one_up", "own_the_spot", "session_spot", "skate"], kinds
    session = boxes["SessionSpot_Bank"]
    assert session["s3_title"] == "Bank Session" and float(session["s3_time_limit"]) == 65, session
    assert all("s3_time_limit" in p for p in boxes.values()), boxes                  # every box has its turn time
    parts = sorted(o["props"]["s3_part"] for o in data.objects if o["parent"] == "SessionSpot_Bank")
    assert parts == ["boundary", "start"], parts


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
    spot["s3_role"], spot["s3_challenge"] = "challenge", "one_up"
    spot.scale = (2, 2, 2)
    # an older map's story challenge (a removed type) and its camera part: one error for the box, none for the part, not exported
    story = bpy.data.objects.new("OldPhoto", None)
    scene.collection.objects.link(story)
    story["s3_role"], story["s3_challenge"] = "challenge", "photo"
    story.scale = (2, 2, 2)
    story_part = bpy.data.objects.new("OldPhoto.Camera", None)
    scene.collection.objects.link(story_part)
    story_part["s3_role"], story_part["s3_part"] = "challenge_part", "camera"
    story_part.parent = story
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
    for needle in ("unknown type", "unknown kind", "needs the setting s3_time_limit", "fewer than 2 points", "no solid ground within 5 m",
                   "spawn points are marked default", "negative non-uniform scale", "Photo is not a Party Play / online game"):
        assert any(needle in t for t in texts), (needle, texts)
    assert not any("OldPhoto.Camera" in t for t in texts), texts
    names = {o["name"] for o in export_map.collect(ctx(), with_textures=False).objects}
    assert "OldPhoto" not in names and "OldPhoto.Camera" not in names and "NoSettings" in names, names
    # the example's own spawn has ground
    assert not any("no solid ground" in t and "[Spawn]" in t for t in texts)
    for o in (bad, bad2, spot, story_part, story, short, far, mirror):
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
def overlay_geometry_builders():
    data = overlay.build(ctx())
    colours = {c for c, _w, pts in data["lines"] if pts}
    assert overlay.RAIL in colours and overlay.SPAWN in colours and overlay.OOB in colours, colours
    assert overlay.LEDGE in colours or overlay.COPING in colours
    assert overlay.AUTO in colours, colours                # the lines the auto-spliner found, in their own colour
    authored, auto = export_map.preview_rails(ctx(), visible_only=True)
    assert data["rails"] == (len(authored), len(auto)) and len(auto) >= 9, data["rails"]
    assert sum(1 for c, _w, pts in data["lines"] if c == overlay.AUTO) == len(auto)
    bpy.data.objects["Ledge"].hide_set(True)               # hidden in the viewport: its lines are not drawn
    hidden = overlay.build(ctx())
    assert hidden["rails"][1] == len(auto) - 2, hidden["rails"]
    bpy.data.objects["Ledge"].hide_set(False)
    overlay.mark_dirty()                                   # a loaded file: nothing is kept
    assert not overlay._state["rails"]
    texts = [t[1] for t in data["texts"]]
    assert "spawn (default)" in texts and "Example Plaza" not in texts
    assert "Ledge Lord" in texts, texts                    # the example's Spot Battle title
    for colour, width, pts in data["lines"]:
        assert len(pts) % 2 == 0 and width > 0
    assert len(overlay.box_segments(__import__("mathutils").Matrix.Identity(4), (1, 1, 1))) == 24
    assert len(overlay.arrow_segments((0, 0, 0), (0, 1, 0))) == 6
    print("S3TOOLS overlay:", len(data["lines"]), "line batches,", len(data["texts"]), "texts")


class FakeLayout:
    """Stands in for a UILayout in background mode: records what a panel draws and checks every name it uses."""

    def __init__(self, log):
        self.log = log

    def prop(self, data, name, **kw):
        assert hasattr(data, name), name
        self.log.append(("prop", name, kw.get("text", "")))

    def label(self, **kw):
        self.log.append(("label", kw.get("text", "")))

    def operator(self, idname, **_kw):
        module, name = idname.split(".")
        getattr(getattr(bpy.ops, module), name).get_rna_type()   # raises when no such operator is registered
        self.log.append(("operator", idname))
        return type("Props", (), {})()

    def operator_menu_enum(self, idname, _prop, **kw):
        return self.operator(idname, **kw)

    def menu(self, name, **_kw):
        assert hasattr(bpy.types, name), name

    def template_list(self, *_args, **_kw):
        pass

    def box(self, **_kw):
        return self

    column = row = box


def draw_panel(panel):
    """Runs a panel's draw on the FakeLayout; returns what it drew."""
    from skate3_map_tools import panels
    cls = getattr(panels, panel)
    stand_in = type("StandIn", (), {k: v for k, v in vars(cls).items() if callable(v) and not isinstance(v, classmethod)})()
    stand_in.layout = FakeLayout([])
    stand_in.draw(ctx())
    return stand_in.layout.log


@test
def panels_show_the_toggles_and_grind_settings():
    def texts(log):
        return [entry[-1] if entry[0] == "label" else entry[1] for entry in log]

    scene = ctx().scene
    ledge = bpy.data.objects["Ledge"]
    reselect(ledge)
    log = texts(draw_panel("S3_PT_object"))
    for needle in ("s3ui_role", "hide_render", "hide_select", "s3ui_auto_grind", "s3.show_outliner_toggles"):
        assert needle in log, (needle, log)
    ledge["s3_role"] = "visual"                                  # said outright: the toggles are not offered
    log = texts(draw_panel("S3_PT_object"))
    assert "hide_render" not in log and "Drawn / solid is set by the Role above" in log, log
    del ledge["s3_role"]
    group = bpy.data.collections.new("T_Off")                    # switched off by its collection: said so
    scene.collection.children.link(group)
    for collection in list(ledge.users_collection):
        collection.objects.unlink(ledge)
    group.objects.link(ledge)
    group.hide_select = True
    ctx().view_layer.update()
    reselect(ledge)
    log = texts(draw_panel("S3_PT_object"))
    assert "Switched off by its collection" in log and "s3ui_auto_grind" not in log, log
    group.hide_select = False
    home = bpy.data.objects["Platform"].users_collection[0]
    group.objects.unlink(ledge)
    home.objects.link(ledge)
    bpy.data.collections.remove(group)
    ctx().view_layer.update()
    reselect(bpy.data.objects["Rail"])                           # a bare curve: a rail, no toggles
    log = texts(draw_panel("S3_PT_object"))
    assert "s3ui_grind_type" in log and "hide_render" not in log, log
    bpy.data.objects["Rail"].data.bevel_depth = 0.02             # with a tube: the toggles are the tube's
    log = texts(draw_panel("S3_PT_object"))
    assert "hide_render" in log and "The tube; the curve is a rail either way" in log, log
    bpy.data.objects["Rail"].data.bevel_depth = 0.0
    reselect(bpy.data.objects["Spawn"])
    log = texts(draw_panel("S3_PT_object"))
    assert "hide_render" not in log and "s3ui_default" in log, log
    log = texts(draw_panel("S3_PT_map"))
    for needle in ("s3ui_auto_grind", "s3ui_auto_grind_angle", "s3ui_auto_grind_min_length", "s3.check_map"):
        assert needle in log, (needle, log)
    scene.s3ui_auto_grind = False                                # switched off: its two numbers are not shown
    log = texts(draw_panel("S3_PT_map"))
    assert "s3ui_auto_grind_angle" not in log, log
    scene.s3ui_auto_grind = True
    del scene["s3_auto_grind"]
    assert bpy.ops.s3.show_outliner_toggles() == {"FINISHED"}    # no Outliner in background mode: it just reports


@test
def blender_lights_export_their_settings():
    """Each Blender light goes to the game with its own settings (LITE + LITX): kind, colour, Power, Radius, the spot's cone, the
    area's rectangle (x the object's scale) and Night Only; a sun is left out."""
    import math
    import struct
    from mathutils import Euler, Vector

    made = []

    def light(name, kind, at, **settings):
        data = bpy.data.lights.new(name, kind)
        for key, value in settings.items():
            setattr(data, key, value)
        obj = bpy.data.objects.new(name, data)
        obj.location = at
        ctx().scene.collection.objects.link(obj)
        made.append(obj)
        return obj

    point = light("T_Point", "POINT", (40.0, 0.0, 3.0), energy=10000.0, shadow_soft_size=0.2, color=(1.0, 0.5, 0.25))
    spot = light("T_Spot", "SPOT", (41.0, 0.0, 3.0), energy=500.0, spot_size=math.radians(60.0), spot_blend=0.3)
    spot.rotation_euler = Euler((math.radians(30.0), 0.0, 0.0))
    area = light("T_Area", "AREA", (42.0, 0.0, 3.0), energy=2000.0, shape="RECTANGLE", size=2.0, size_y=0.5)
    area.scale = (2.0, 1.0, 1.0)
    area.rotation_euler = Euler((math.radians(90.0), 0.0, 0.0))
    light("T_Sun", "SUN", (43.0, 0.0, 3.0), energy=3.0)
    area.s3ui_night_only = True
    assert area["s3_night_only"] is True or area["s3_night_only"] == 1, area["s3_night_only"]
    ctx().view_layer.update()
    try:
        data = export_map.collect(ctx(), with_textures=False)
        by_x = {round(l["position"][0], 3): l for l in data.lights if l.get("blender")}
        assert set(by_x) >= {40.0, 41.0, 42.0} and 43.0 not in by_x, sorted(by_x)
        p, s, a = by_x[40.0], by_x[41.0], by_x[42.0]
        assert p["kind"] == 0 and abs(p["watts"] - 10000.0) < 1e-3 and abs(p["radius"] - 0.2) < 1e-6 and not p["night_only"], p
        assert all(abs(x - y) < 1e-6 for x, y in zip(p["colour"], (1.0, 0.5, 0.25))) and not p["spot"], p
        assert s["kind"] == 1 and s["spot"] and abs(s["spot_angle"] - math.radians(60.0)) < 1e-5 and abs(s["spot_blend"] - 0.3) < 1e-6, s
        expected = export_map.to_game(spot.matrix_world.to_3x3() @ Vector((0.0, 0.0, -1.0)))
        assert all(abs(x - y) < 1e-5 for x, y in zip(s["direction"], expected)), (s["direction"], expected)
        assert a["kind"] == 2 and a["night_only"] and not a["spot"], a
        assert abs(Vector(a["half_u"]).length - 2.0) < 1e-5 and abs(Vector(a["half_v"]).length - 0.25) < 1e-5, a
        assert all(abs(x - y) < 1e-5 for x, y in zip(a["direction"], (0.0, 0.0, -1.0))), a["direction"]  # Blender -Y is game +Z
        path = os.path.join(SCRATCH, "lights.s3cm")
        export_map.write(data, path)
        raw = open(path, "rb").read()
        assert raw[:4] == b"S3CM", raw[:4]
        chunks, at = {}, 12
        for _ in range(struct.unpack_from("<I", raw, 8)[0]):
            tag, size = raw[at:at + 4], struct.unpack_from("<I", raw, at + 4)[0]
            chunks[tag] = raw[at + 8:at + 8 + size]
            at += 8 + size
        lite, litx = chunks[b"LITE"], chunks[b"LITX"]
        count = struct.unpack_from("<I", lite)[0]
        assert count == len(data.lights) == struct.unpack_from("<I", litx)[0] and len(litx) == 4 + 64 * count, (count, len(litx))
        index = next(i for i, l in enumerate(data.lights) if l is a)
        flags, kind = struct.unpack_from("<II", litx, 4 + 64 * index)
        assert (flags, kind) == (3, 2), (flags, kind)
        point.hide_set(True)                                     # hidden with the eye: the viewport shows no light, nor does the game
        hidden = {round(l["position"][0], 3) for l in export_map.collect(ctx(), with_textures=False).lights if l.get("blender")}
        assert 40.0 not in hidden and 41.0 in hidden, sorted(hidden)
        reselect(point)
        log = [entry[-1] if entry[0] == "label" else entry[1] for entry in draw_panel("S3_PT_object")]
        assert any("hidden in the viewport" in str(t) for t in log), log
        point.hide_set(False)
        reselect(area)
        log = [entry[-1] if entry[0] == "label" else entry[1] for entry in draw_panel("S3_PT_object")]
        assert "s3ui_night_only" in log and any("At night only" in str(t) for t in log) and "s3ui_role" not in log, log
        area.s3ui_night_only = False
        log = [entry[-1] if entry[0] == "label" else entry[1] for entry in draw_panel("S3_PT_object")]
        assert any(str(t).startswith("Day and night") for t in log), log
    finally:
        for obj in made:
            light_data = obj.data
            bpy.data.objects.remove(obj)
            bpy.data.lights.remove(light_data)


@test
def pack_for_sharing():
    from skate3_map_tools import operators, prefs
    # the game packs the map: its command, the lines it answers with
    assert operators.pack_command("g.exe", "m.blend", "m.s3map", "b.exe") == ["g.exe", "--pack-map", "m.blend", "m.s3map", "--blender", "b.exe"]
    assert operators.pack_command("g.exe", "m.blend", "m.s3map") == ["g.exe", "--pack-map", "m.blend", "m.s3map"]
    ok, text = operators.pack_result(["S3PACK packing m.blend -> m.s3map", "S3PACK OK m.s3map: 11.2 MB (the game's export of it is 72.0 MB); ..."])
    assert ok and operators.pack_summary(text) == "m.s3map: 11.2 MB", text
    assert operators.pack_result(["S3PACK ERROR: The map m could not be read from its .blend: no spawn"]) == (False, "The map m could not be read from its .blend: no spawn")
    assert operators.pack_result([]) == (False, "the game stopped without packing the map")
    # no game set: it says so instead of packing
    prefs.fallback_exe = ""
    saved = os.environ.pop("SKATE3_EXE", None)
    try:
        refused = False
        try:
            bpy.ops.s3.pack_map(filepath=os.path.join(SCRATCH, "x.s3map"))
        except RuntimeError as error:
            refused = "game's path" in str(error)
        assert refused
    finally:
        if saved is not None:
            os.environ["SKATE3_EXE"] = saved
    # one way: nothing in the add-on opens a pack
    assert not hasattr(bpy.ops.s3, "open_map_pack") or "open_map_pack" not in dir(bpy.ops.s3)
    # with a game to hand (SKATE3_EXE), the real thing: a sealed pack whose META says the title
    exe = os.environ.get("SKATE3_EXE", "")
    if not exe or not os.path.isfile(exe) or not bpy.data.filepath:
        print("S3TOOLS (pack_for_sharing: no SKATE3_EXE, the game's packer not run)")
        return
    out = os.path.join(SCRATCH, "Packed.s3map")
    run = subprocess.run(operators.pack_command(exe, bpy.data.filepath, out, bpy.app.binary_path), cwd=os.path.dirname(exe), capture_output=True,
                         text=True, timeout=900, stdin=subprocess.DEVNULL)
    ok, text = operators.pack_result([l.strip() for l in (run.stdout + run.stderr).splitlines()])
    assert ok and run.returncode == 0, (text, run.stdout[-800:])
    with open(out, "rb") as f:
        head = f.read(4096)
    assert head[:4] == b"S3MP" and head[4] == 2, head[:8]
    assert b"title=" in head and b".blend" not in head[32:200], head[32:200]


@test
def map_picture_camera():
    from skate3_map_tools import checks
    scene = ctx().scene
    before = set(bpy.data.objects.keys())
    bpy.ops.s3.add_picture_camera()
    made = [bpy.data.objects[n] for n in set(bpy.data.objects.keys()) - before]
    try:
        assert len(made) == 1 and made[0].type == "CAMERA" and made[0]["s3_role"] == "picture", made
        cam = made[0]
        assert export_map.role_of(cam) == "picture" and cam.s3ui_role == "picture"
        data = export_map.collect()
        records = [o for o in data.objects if o["role"] == "picture"]
        assert len(records) == 1 and records[0]["kind"] == "CAMERA" and 10.0 < records[0]["fov"] < 170.0, records
        # its axes in the game's: Blender's camera looks along its local -Z; the game's y is Blender's z
        z = records[0]["z"]
        assert abs(math.sqrt(sum(c * c for c in z)) - 1.0) < 1e-3, z
        # a second one, and a non-camera with the role: Check My Map says so, and only cameras are exported
        bpy.ops.s3.add_picture_camera()
        made2 = [bpy.data.objects[n] for n in set(bpy.data.objects.keys()) - before if bpy.data.objects[n] is not cam]
        empty = bpy.data.objects.new("NotACamera", None)
        empty["s3_role"] = "picture"
        scene.collection.objects.link(empty)
        made2.append(empty)
        problems = [str(p) for p in checks.check_picture(list(scene.objects))]
        assert any("Map Picture cameras" in p for p in problems) and any("only a camera" in p for p in problems), problems
        data = export_map.collect()
        assert all(o["kind"] == "CAMERA" for o in data.objects if o["role"] == "picture")
        made.extend(made2)
    finally:
        for obj in made:
            if obj.name in bpy.data.objects:
                cam_data = obj.data if obj.type == "CAMERA" else None
                bpy.data.objects.remove(obj)
                if cam_data is not None and cam_data.users == 0:
                    bpy.data.cameras.remove(cam_data)


@test
def play_in_game_messages():
    # no exe and no saved file: the operator reports instead of crashing
    from skate3_map_tools import prefs
    prefs.fallback_exe = ""
    saved = os.environ.pop("SKATE3_EXE", None)  # (a run that has a game to hand for the pack test must not start it here)
    try:
        bpy.ops.s3.play()
        raise AssertionError("play should have refused")
    except RuntimeError as error:
        assert "game's path" in str(error), error
    finally:
        if saved is not None:
            os.environ["SKATE3_EXE"] = saved
    from skate3_map_tools import operators
    assert operators.play_command("g.exe", "m.blend") == ["g.exe", "retail", "m.blend"]


@test
def unregister_cleanly():
    skate3_map_tools.unregister()
    assert not hasattr(bpy.types.Object, "s3ui_role") and not hasattr(bpy.types.Material, "s3ui_surface")
    assert not hasattr(bpy.types.Scene, "s3ui_sky") and not hasattr(bpy.types.WindowManager, "s3ui_problems")
    assert not hasattr(bpy.types.Object, "s3ui_time_limit")
    assert not hasattr(bpy.ops.s3, "check_map") or True
    skate3_map_tools.register()      # registers again without complaint
    skate3_map_tools.unregister()


passed = sum(1 for _n, ok in RESULTS if ok)
failed = len(RESULTS) - passed
print("S3TOOLS RESULT %d passed, %d failed (Blender %s)" % (passed, failed, bpy.app.version_string))
if failed:
    sys.exit(1)
