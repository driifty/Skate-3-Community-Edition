"""Locate the helper tools that turn retail Skate 3 files into prepared inputs.

The preparation scripts used to hard-code one developer build folder. An installer
build can live anywhere, so resolve tools here instead:

  SKATE3_BIG_EXTRACT  explicit path to skate3_big_extract.exe (wins when set)
  otherwise           the newest skate3_big_extract.exe under any build folder of
                      this checkout (build*/, work/*/)

Nothing here downloads or runs anything.
"""
from __future__ import annotations

import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
_PATTERNS = ("build*/**/skate3_big_extract.exe", "work/*/**/skate3_big_extract.exe")


def big_extract() -> Path:
    explicit = os.environ.get("SKATE3_BIG_EXTRACT")
    if explicit:
        path = Path(explicit)
        if not path.is_file():
            raise SystemExit(f"SKATE3_BIG_EXTRACT does not name a file: {path}")
        return path
    found = [p for pattern in _PATTERNS for p in ROOT.glob(pattern) if p.is_file()]
    if not found:
        # Keep the old default so error messages still name an expected location.
        return ROOT / "build-vulkan-debug/viewer/assets/Release/skate3_big_extract.exe"
    return max(found, key=lambda p: p.stat().st_mtime)


def game_data_dir(selected: Path) -> Path:
    """Accept default.xex, the extracted game folder, or its data/ folder."""
    selected = selected.resolve()
    if selected.is_file() and selected.name.lower() == "default.xex":
        selected = selected.parent
    for candidate in (selected / "data", selected):
        if (candidate / "audio" / "audiofiles.big").is_file() and (candidate / "big" / "db.big").is_file():
            return candidate
    raise SystemExit(f"Not an extracted Skate 3 game (missing data/audio/audiofiles.big or data/big/db.big): {selected}")
