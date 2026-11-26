# SPDX-License-Identifier: GPL-3.0-only
"""Make the PNGs of the Replay Editor's controller cam from its SVGs (replay/editor/art/controller).

The game draws pictures, not SVG: each <skin>/<sheet>.svg becomes <skin>/<sheet>.png beside it, drawn by Microsoft Edge
(headless, transparent background) at 2 device pixels per SVG pixel. The build puts the PNGs inside the game
(cmake/embed_files.cmake), so run this after changing an SVG, then build. The art is GamePad Viewer's classic overlay
(https://gamepadviewer.com/); see replay/editor/art/controller/README.md.

    python tools/make_controller_art.py              # the repository's PNGs (then build)
    python tools/make_controller_art.py --out DIR    # a folder of pictures instead, e.g. <test folder>/controller beside
                                                     # skate 3.exe: the game uses them in place of its own, no build needed

--out writes DIR/xbox/*.png, DIR/ps4/*.png and DIR/controller.txt (the scale, read by the game: controller_cam.hpp).
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ART = ROOT / "replay" / "editor" / "art" / "controller"
# The sheets the layout uses (controller_cam.cpp kXbox / kPs4), by skin folder.
SKINS = {
    "xbox": ["base", "trigger", "bumper", "start-select", "abxy", "stick", "dpad"],
    "ps4": ["base", "triggers", "bumper", "start", "face", "sticks", "dpad"],
}
SCALE = 2  # device pixels per SVG pixel: controller_cam.cpp kBuiltInScale
EDGE = [
    Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Microsoft/Edge/Application/msedge.exe",
    Path(os.environ.get("ProgramFiles", r"C:\Program Files")) / "Microsoft/Edge/Application/msedge.exe",
]


def svg_size(svg: str) -> tuple[float, float]:
    root = re.search(r"<svg[^>]*>", svg)
    if not root:
        raise ValueError("no <svg> root")
    w = re.search(r'\swidth="([\d.]+)', root.group(0))
    h = re.search(r'\sheight="([\d.]+)', root.group(0))
    if w and h:
        return float(w.group(1)), float(h.group(1))
    vb = re.search(r'viewBox="[\d.\-]+\s+[\d.\-]+\s+([\d.]+)\s+([\d.]+)"', root.group(0))
    if not vb:
        raise ValueError("no size")
    return float(vb.group(1)), float(vb.group(2))


def rasterize(edge: Path, svg_file: Path, png: Path, w: float, h: float, work: Path) -> None:
    # The page is exactly the picture's size (rounded up) at SCALE device pixels per CSS pixel; the picture sits at the top left.
    cw, ch = int(-(-w // 1)), int(-(-h // 1))
    page = work / (svg_file.stem + ".html")
    page.write_text(
        "<!DOCTYPE html><html><head><style>html,body{margin:0;padding:0;background:transparent;overflow:hidden}"
        f"img{{display:block;width:{w}px;height:{h}px}}</style></head><body><img src=\"{svg_file.name}\"></body></html>",
        encoding="utf-8",
    )
    if png.exists():
        png.unlink()
    profile = work / "edge-profile"
    cmd = [str(edge), "--headless=new", "--disable-gpu", "--hide-scrollbars", "--no-first-run", "--no-default-browser-check",
           f"--user-data-dir={profile}", f"--force-device-scale-factor={SCALE}", f"--window-size={cw},{ch}",
           "--default-background-color=00000000", f"--screenshot={png}", page.as_uri()]
    subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
    for _ in range(50):
        if png.exists() and png.stat().st_size > 0:
            return
        time.sleep(0.1)
    raise RuntimeError(f"Edge made no picture of {svg_file.name}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", type=Path, help="write a folder of pictures (with controller.txt) instead of the repository's PNGs")
    a = ap.parse_args()
    edge = next((p for p in EDGE if p.is_file()), None)
    if not edge:
        print("Microsoft Edge (msedge.exe) not found: it turns the SVGs into pictures.", file=sys.stderr)
        return 1
    out = a.out.resolve() if a.out else ART
    with tempfile.TemporaryDirectory(prefix="skate3-controller-") as tmp:
        work = Path(tmp)
        for skin, names in SKINS.items():
            (out / skin).mkdir(parents=True, exist_ok=True)
            for name in names:
                source = ART / skin / f"{name}.svg"
                svg = work / f"{skin}-{name}.svg"
                shutil.copyfile(source, svg)
                w, h = svg_size(svg.read_text(encoding="utf-8", errors="replace"))
                png = out / skin / f"{name}.png"
                rasterize(edge, svg, png, w, h, work)
                print(f"  {skin}/{name}.png  ({w:g} x {h:g} SVG px -> {png.stat().st_size} bytes)")
    if a.out:
        (out / "controller.txt").write_text(f"# the controller cam's pictures, made by tools/make_controller_art.py\nscale {SCALE}\n",
                                            encoding="utf-8")
        print(f"done: {out} (the game beside it uses these in place of its own)")
    else:
        print(f"done: {out} (build to put them in the game)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
