"""Export Assets (developer mode, user 2026-12-02: "when enabling dev mode add another tab in launcher, its called export assets it
takes either the aliased shi or these code 0x534db85e61ad51b2:0x000023f003e38817 and gives you the model as either a glb or obj let
them pick"): an Edit Skater item's model written out by the game itself, read from the player's own game data
(skate 3.exe --export-asset ITEM glb|obj OUT --export-report FILE; assets/asset_export.hpp). ITEM: an alias (MODEL_ALIASES), a model
name or the item code Edit Skater's Ctrl+C copies in developer mode, 0x<model>:0x<variant> (the variant optional)."""
from __future__ import annotations

import re
import uuid
from dataclasses import dataclass
from pathlib import Path

from backend.cosmetics import MODEL_ALIASES
from backend.errors import ValidationError

FORMATS: dict[str, str] = {
    "glb": "GLB (glTF binary, texture inside)",
    "obj": "OBJ (+ .mtl and the texture .png)",
}
CODE = re.compile(r"^0x[0-9a-f]{1,16}(:0x[0-9a-f]{1,16})?$")
TIMEOUT_MS = 180_000  # the game opens its part data (and Skate 1 / 2's when set up) and exits


def aliases() -> list[str]:
    return sorted(MODEL_ALIASES)


def normalise_item(text: str) -> str:
    """The item as the game takes it: lower case; a code without spaces. Raises ValidationError for nothing or a malformed code."""
    item = text.strip().casefold()
    if not item:
        raise ValidationError("Type an alias (skateboard, cigarette, backpack ...) or an item code 0x<model>:0x<variant>.")
    if item.startswith("0x"):
        item = "".join(item.split())
        if not CODE.match(item):
            raise ValidationError(f"\"{text.strip()}\" is not an item code: Edit Skater's Ctrl+C gives 0x<model>:0x<variant>.")
    return item


def file_name(item: str, fmt: str) -> str:
    """A default file name for the item: an alias / model name as it is, a code by its model id."""
    stem = item.split(":")[0]
    stem = re.sub(r"[^0-9A-Za-z_-]+", "_", stem).strip("_") or "model"
    return f"{stem}.{fmt}"


@dataclass
class ExportRun:
    command: list[str]
    cwd: Path
    out: Path      # the .glb / .obj
    report: Path   # the game's result line ("exported ..." / "failed: ...")


def export_run(executable: Path, item: str, fmt: str, out: Path, work: Path) -> ExportRun:
    if not executable.is_file():
        raise ValidationError("Set the game (skate 3.exe) on the Settings page first.")
    if fmt not in FORMATS:
        raise ValidationError(f"Pick a format: {', '.join(FORMATS)}.")
    item = normalise_item(item)
    out = out.with_suffix("." + fmt)
    work.mkdir(parents=True, exist_ok=True)
    report = work / f"export-{uuid.uuid4().hex[:10]}.txt"
    command = [str(executable), "--hidden", "--mute-audio", "--no-controller",
               "--export-asset", item, fmt, str(out), "--export-report", str(report)]
    return ExportRun(command, executable.parent, out, report)


def read_report(run: ExportRun, exit_code: int) -> tuple[bool, str]:
    """(exported, what to show): the game's own line, or why there is none. The report file is removed."""
    try:
        text = run.report.read_text(encoding="utf-8", errors="replace").strip()
    except OSError:
        text = ""
    try:
        run.report.unlink(missing_ok=True)
    except OSError:
        pass
    if text.startswith("exported "):
        return True, text[len("exported "):]
    if text.startswith("failed: "):
        return False, text[len("failed: "):]
    return False, f"The game closed (code {exit_code}) without exporting. Its log is gamedata\\last_run.log beside skate 3.exe."
