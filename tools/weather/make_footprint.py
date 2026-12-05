"""The Weather pack's shoe print (assets/mods/weather/footprint.png; research/modding/WEATHER.md "Footprints").

    python tools/weather/make_footprint.py [OUT.png]      (needs Pillow)

A skate shoe's sole pressed into snow, as a height map for the LEFT foot seen from above, heel at the top row, toe at the bottom, the
inner (medial) side on the right: 128 x 320 pixels over 11 x 29 cm (about 0.9 mm a pixel). Red: the print with its tread (a vulcanised
sole's waffle: diamond lugs about 7 mm apart pressed deepest, the grooves between them less, a 4 mm rim round the edge); green: the same
sole without tread, softened over about 5 mm (the dent's shape the shader marches: smooth walls; the tread is shading on its floor).
255 = pressed full depth.
The game mirrors it for the right foot. Drawn here, no outside art: replace the PNG in the pack to change the print.
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

from PIL import Image, ImageFilter

W, H = 128, 320                 # pixels: across, along
WIDTH_M, LENGTH_M = 0.11, 0.29  # metres the image covers
SOLE_LENGTH = 0.28


def half_width(t: float) -> float:
    """The sole's half width (m) at t = 0 heel .. 1 toe: a rounded heel 8 cm wide, the forefoot 10.5 cm at 70 %, a rounded toe."""
    base = 0.040 + 0.0125 * math.sin(math.pi * min(1.0, t / 0.72) * 0.5) ** 2  # 8 cm at the heel, 10.5 cm at the ball
    if t < 0.12:                      # the heel's round
        base *= math.sqrt(max(0.0, 1.0 - ((0.12 - t) / 0.12) ** 2))
    if t > 0.80:                      # the toe's round
        base *= math.sqrt(max(0.0, 1.0 - ((t - 0.80) / 0.20) ** 2))
    return base


def medial_shift(t: float) -> float:
    """The sole's centre line moves toward the inside at the ball and back at the toe (a left shoe's curve), metres."""
    return 0.006 * math.sin(math.pi * t) - 0.004 * max(0.0, t - 0.75) / 0.25


def main() -> int:
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2] / "assets" / "mods" / "weather" / "footprint.png"
    detail = Image.new("L", (W, H))
    mask = Image.new("L", (W, H))
    dp, mp = detail.load(), mask.load()
    px_x, px_y = WIDTH_M / W, LENGTH_M / H
    margin = (LENGTH_M - SOLE_LENGTH) / 2
    lug = 0.007  # the waffle's period (m), turned 45 degrees
    for y in range(H):
        for x in range(W):
            along = (y + 0.5) * px_y - margin        # 0 heel .. SOLE_LENGTH toe
            across = (x + 0.5) * px_x - WIDTH_M / 2  # right = inside
            t = along / SOLE_LENGTH
            if t < 0.0 or t > 1.0:
                continue
            hw = half_width(t)
            d = abs(across - medial_shift(t))
            inside = hw - d                          # m inside the edge
            # a 1.2 mm soft edge
            edge = max(0.0, min(1.0, inside / 0.0012 + 0.5))
            if edge <= 0.0:
                continue
            mp[x, y] = int(round(255 * edge))
            # tread: diamond lugs in a 45 degree grid; the 4 mm rim and the heel / toe bands pressed full
            u = (along + across) / lug
            v = (along - across) / lug
            fu, fv = abs(u - round(u)), abs(v - round(v))  # 0 in a groove .. 0.5 in a lug's middle
            lug_core = min(fu, fv)
            tread = 0.72 + 0.28 * max(0.0, min(1.0, (lug_core - 0.12) / 0.08))
            if inside < 0.004:
                tread = 1.0
            dp[x, y] = int(round(255 * edge * tread))
    soft = mask.filter(ImageFilter.GaussianBlur(5.0))
    image = Image.merge("RGB", (detail, soft, Image.new("L", (W, H))))
    out.parent.mkdir(parents=True, exist_ok=True)
    image.save(out, optimize=True)
    print(f"footprint written: {out} ({W} x {H})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
