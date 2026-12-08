#!/usr/bin/env python3
"""Draws plugins/bhop/pack/thumb.png, the launcher's picture of First Person Bhop (256 x 256): a crosshair over a dark sky with the
arc of a bunny hop, and BHOP. Needs Pillow (the recomp package-venv python has it).

    python plugins/bhop/tools/make_thumb.py [OUT.png]
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

OUT = Path(__file__).resolve().parents[1] / "pack" / "thumb.png"


def font(size: int) -> ImageFont.ImageFont:
    for name in ("arialbd.ttf", "segoeuib.ttf", "DejaVuSans-Bold.ttf"):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            continue
    return ImageFont.load_default()


def main() -> None:
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else OUT
    size = 256
    image = Image.new("RGBA", (size, size))
    draw = ImageDraw.Draw(image)
    for y in range(size):  # dusk sky to a dark street
        t = y / (size - 1)
        draw.line([(0, y), (size, y)], fill=(int(24 + 40 * (1 - t)), int(28 + 30 * (1 - t)), int(46 + 70 * (1 - t)), 255))
    draw.rectangle([0, 196, size, size], fill=(30, 30, 34, 255))
    # three hops, each a little longer (the speed builds up)
    x, colour = 18.0, (255, 116, 0, 255)
    for i, length in enumerate((52, 66, 84)):
        points = [(x + length * k / 24, 196 - (34 + 10 * i) * math.sin(math.pi * k / 24)) for k in range(25)]
        draw.line(points, fill=colour, width=5, joint="curve")
        x += length
    # the crosshair
    c, gap, arm = 128, 10, 26
    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        draw.line([(c + dx * gap, 96 + dy * gap), (c + dx * (gap + arm), 96 + dy * (gap + arm))], fill=(120, 255, 120, 255), width=6)
    draw.ellipse([c - 3, 93, c + 3, 99], fill=(120, 255, 120, 255))
    big = font(58)
    text = "BHOP"
    w = draw.textlength(text, font=big)
    draw.text(((size - w) / 2 + 3, 203 + 3), text, font=big, fill=(0, 0, 0, 200))
    draw.text(((size - w) / 2, 203), text, font=big, fill=(244, 245, 246, 255))
    out.parent.mkdir(parents=True, exist_ok=True)
    image.save(out)
    print(f"wrote {out}")


if __name__ == "__main__":
    main()
