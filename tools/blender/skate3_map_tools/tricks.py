# SPDX-License-Identifier: GPL-3.0-only
"""The trick list: trick groups read by `<exe> --dump-tricks <json>` and kept in Blender's user config folder."""
import json
import os
import subprocess
import sys

import bpy

FALLBACK_GROUPS = ["grinds", "flips", "grabs", "manuals", "lip_tricks", "airs", "slides"]
path_override = None   # tests (and SKATE3_TRICKS_JSON) point the list somewhere else
last_error = ""
_cache = {"path": None, "mtime": None, "data": None}
_items_keepalive = []


def tricks_path():
    if path_override:
        return path_override
    env = os.environ.get("SKATE3_TRICKS_JSON")
    if env:
        return env
    folder = bpy.utils.user_resource("CONFIG", path="skate3_map_tools", create=True)
    return os.path.join(folder, "tricks.json")


def load(force=False):
    """The parsed list ({"groups": [...], "tricks": [...]}) or None when there is no usable file."""
    global last_error
    path = tricks_path()
    try:
        mtime = os.path.getmtime(path)
    except OSError:
        _cache.update(path=path, mtime=None, data=None)
        return None
    if not force and _cache["path"] == path and _cache["mtime"] == mtime:
        return _cache["data"]
    data = None
    try:
        with open(path, "r", encoding="utf-8") as f:
            raw = json.load(f)
        groups = []
        for g in raw.get("groups", []):
            name = str(g.get("name", "")).strip()
            if name:
                groups.append({"name": name, "members": [str(m) for m in g.get("members", [])]})
        tricks = [{"id": str(t.get("id", "")), "label": str(t.get("label", t.get("id", "")))} for t in raw.get("tricks", []) if t.get("id")]
        data = {"groups": groups, "tricks": tricks} if groups else None
        if data is None:
            last_error = "%s has no trick groups" % path
    except (OSError, ValueError, AttributeError) as error:
        last_error = "cannot read %s: %s" % (path, error)
    _cache.update(path=path, mtime=mtime, data=data)
    return data


def from_game():
    return load() is not None


def group_names():
    data = load()
    return [g["name"] for g in data["groups"]] if data else list(FALLBACK_GROUPS)


def group_items(_self=None, _context=None):
    """Enum items for the picker (kept alive: Blender reads the strings later)."""
    data = load()
    if data:
        items = [(g["name"], g["name"], "%d tricks" % len(g["members"]) if g["members"] else "") for g in data["groups"]]
    else:
        items = [(n, n, "Built-in fallback name (read the real list with Refresh Trick List)") for n in FALLBACK_GROUPS]
    _items_keepalive[:] = items
    return items


def refresh(exe):
    """Runs `<exe> --dump-tricks <json>`. Returns (ok, message)."""
    global last_error
    if not exe or not os.path.isfile(exe):
        return False, "Set the game's path in the add-on preferences first (skate3_deck_viewer.exe or skate 3.exe)."
    target = tricks_path()
    os.makedirs(os.path.dirname(target) or ".", exist_ok=True)
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0) if sys.platform == "win32" else 0
    try:
        done = subprocess.run([exe, "--dump-tricks", target], capture_output=True, text=True, timeout=120, creationflags=flags,
                              cwd=os.path.dirname(exe) or None)
    except subprocess.TimeoutExpired:
        return False, "The game did not finish writing the trick list within 120 seconds."
    except OSError as error:
        return False, "Could not start the game: %s" % error
    if done.returncode != 0:
        tail = ((done.stderr or "") + (done.stdout or "")).strip().splitlines()[-6:]
        return False, "--dump-tricks failed (exit %d): %s" % (done.returncode, " | ".join(tail) or "no output")
    data = load(force=True)
    if data is None:
        return False, "The game wrote no usable trick list. %s" % last_error
    return True, "Read %d trick groups, %d tricks." % (len(data["groups"]), len(data["tricks"]))


def append_group(current, group):
    """`s3_tricks` text with a group appended (comma separated, no duplicates)."""
    names = [n.strip() for n in str(current or "").split(",") if n.strip()]
    if group not in names:
        names.append(group)
    return ",".join(names)
