# SPDX-License-Identifier: GPL-3.0-only
"""Fetch the controller pictures of the Replay Editor's controller cam from GamePad Viewer (https://gamepadviewer.com/).

The user asked for this ("pull your images from gamepad viewer", 2026-11-26): the Xbox and PlayStation 4 skins of its classic
overlay (overlay.gamepadviewer.com/loader/, style.css .controller.xbox / .controller.ds4). They are GamePad Viewer's art and are
NOT part of this repository: this script downloads them onto your own PC and turns each SVG into a PNG with Microsoft Edge
(headless, transparent background), because the game draws pictures, not SVG. GamePad Viewer's terms keep all rights to its
content; the pictures stay where this script puts them (git ignores local/).

    python tools/fetch_controller_images.py                # into local/controller (the dev game)
    python tools/fetch_controller_images.py --out DIR      # e.g. <test folder>/controller (beside skate 3.exe)

Writes DIR/xbox/*.png, DIR/ps4/*.png and DIR/controller.txt (the scale the PNGs were made at, read by the game:
replay/editor controller_cam.hpp). Run it again to fetch them anew (--force), else files already there are kept.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
import time
import urllib.request
from pathlib import Path

BASE = "https://overlay.gamepadviewer.com/loader/"
SKINS = {
    "xbox": ["base", "trigger", "bumper", "start-select", "abxy", "stick", "dpad"],
    "ps4": ["base", "triggers", "bumper", "start", "face", "sticks", "dpad"],
}
ASSET_DIR = {"xbox": "xbox-assets", "ps4": "ps4-assets"}
EDGE = [
    Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Microsoft/Edge/Application/msedge.exe",
    Path(os.environ.get("ProgramFiles", r"C:\Program Files")) / "Microsoft/Edge/Application/msedge.exe",
]


def fetch(url: str) -> bytes:
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0 (Windows NT 10.0; Win64; x64)"})
    with urllib.request.urlopen(req, timeout=30) as r:
        return r.read()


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


def rasterize(edge: Path, svg_file: Path, png: Path, w: float, h: float, scale: float, work: Path) -> None:
    # The page is exactly the picture's size (rounded up) at `scale` device pixels per CSS pixel; the picture sits at the top left.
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
           f"--user-data-dir={profile}", f"--force-device-scale-factor={scale}", f"--window-size={cw},{ch}",
           "--default-background-color=00000000", f"--screenshot={png}", page.as_uri()]
    subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
    for _ in range(50):
        if png.exists() and png.stat().st_size > 0:
            return
        time.sleep(0.1)
    raise RuntimeError(f"Edge made no picture of {svg_file.name}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    root = Path(__file__).resolve().parent.parent
    ap.add_argument("--out", type=Path, default=root / "local" / "controller")
    ap.add_argument("--scale", type=float, default=2.0, help="device pixels per CSS pixel of the skins (default 2)")
    ap.add_argument("--force", action="store_true", help="fetch and convert again even if the PNGs are there")
    a = ap.parse_args()
    edge = next((p for p in EDGE if p.is_file()), None)
    if not edge:
        print("Microsoft Edge (msedge.exe) not found: it turns the SVGs into pictures.", file=sys.stderr)
        return 1
    out = a.out.resolve()
    manifest = out / "controller.txt"
    if not a.force and manifest.is_file() and all((out / s / f"{n}.png").is_file() for s, ns in SKINS.items() for n in ns):
        print(f"controller pictures already in {out} (--force fetches them again)")
        return 0
    with tempfile.TemporaryDirectory(prefix="skate3-controller-") as tmp:
        work = Path(tmp)
        total = 0
        for skin, names in SKINS.items():
            (out / skin).mkdir(parents=True, exist_ok=True)
            for name in names:
                url = BASE + ASSET_DIR[skin] + "/" + name + ".svg"
                data = fetch(url)
                total += len(data)
                svg = work / f"{skin}-{name}.svg"
                svg.write_bytes(data)
                w, h = svg_size(data.decode("utf-8", "replace"))
                png = out / skin / f"{name}.png"
                rasterize(edge, svg, png, w, h, a.scale, work)
                print(f"  {skin}/{name}.png  ({w:g} x {h:g} css px, {len(data)} bytes from {url})")
    manifest.write_text(f"# GamePad Viewer's controller skins (https://gamepadviewer.com/), fetched by tools/fetch_controller_images.py\n"
                        f"scale {a.scale:g}\n", encoding="utf-8")
    print(f"done: {out} ({total} bytes of SVG fetched)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
