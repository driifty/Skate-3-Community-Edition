# SPDX-License-Identifier: GPL-3.0-only
"""The Christmas pack's launcher picture (assets/mods/christmas/thumb.png): a tree under a string of lights, drawn here (no image tools).

    python -I tools/christmas/make_thumb.py assets/mods/christmas/thumb.png
"""
import math
import struct
import sys
import zlib
from pathlib import Path

W = H = 256


def png(path, pixels):
    rows = b"".join(b"\x00" + bytes(c for px in pixels[y * W:(y + 1) * W] for c in px) for y in range(H))
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 6, 0, 0, 0))
    data += chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    Path(path).write_bytes(data)


def blend(dst, src, a):
    return tuple(int(round(d * (1 - a) + s * a)) for d, s in zip(dst, src))


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "thumb.png"
    px = []
    for y in range(H):
        t = y / (H - 1)
        sky = (int(10 + 18 * t), int(16 + 26 * t), int(46 + 40 * t))
        px += [sky + (255,)] * W
    def put(x, y, colour, a=1.0):
        if 0 <= x < W and 0 <= y < H:
            i = y * W + x
            px[i] = blend(px[i][:3], colour, a) + (255,)
    def disc(cx, cy, r, colour, glow=0.0):
        rr = r + glow
        for y in range(int(cy - rr) - 1, int(cy + rr) + 2):
            for x in range(int(cx - rr) - 1, int(cx + rr) + 2):
                d = math.hypot(x - cx, y - cy)
                if d <= r:
                    put(x, y, colour, 1.0)
                elif glow and d <= rr:
                    put(x, y, colour, 0.45 * (1 - (d - r) / glow) ** 2)
    # snowy ground
    for y in range(214, H):
        for x in range(W):
            put(x, y, (225, 232, 245))
    # the tree: three tiers and a trunk
    for x in range(120, 137):
        for y in range(196, 220):
            put(x, y, (86, 52, 30))
    for top, bottom, half in ((40, 110, 46), (78, 160, 70), (120, 204, 92)):
        for y in range(top, bottom):
            w = half * (y - top) / (bottom - top)
            for x in range(int(128 - w), int(128 + w) + 1):
                shade = 0.75 + 0.25 * ((x + y) % 9 < 4)
                put(x, y, (int(18 * shade), int(110 * shade), int(42 * shade)))
    # the star and the tree's lights
    for k in range(10):
        a = math.pi * k / 5 - math.pi / 2
        r = 15 if k % 2 == 0 else 6
        disc(128 + r * math.cos(a), 36 + r * math.sin(a), 3, (255, 214, 64))
    disc(128, 36, 6, (255, 214, 64), 10)
    colours = [(255, 40, 30), (40, 255, 70), (60, 120, 255), (255, 170, 30), (220, 60, 255)]
    for i, (x, y) in enumerate([(116, 90), (142, 100), (104, 140), (130, 132), (156, 148), (96, 186), (122, 178), (150, 190), (172, 192)]):
        disc(x, y, 3.2, colours[i % len(colours)], 5)
    # a string of lights hanging across the top
    for i in range(0, 13):
        x = 6 + i * 20.5
        y = 16 + 26 * (1 - ((x - 128) / 128) ** 2)
        disc(x, y + 7, 4, colours[i % len(colours)], 7)
    for x in range(W):
        y = 16 + 26 * (1 - ((x - 128) / 128) ** 2)
        put(x, int(y), (20, 40, 22))
        put(x, int(y) + 1, (20, 40, 22))
    png(out, px)
    print(out)


if __name__ == "__main__":
    main()
