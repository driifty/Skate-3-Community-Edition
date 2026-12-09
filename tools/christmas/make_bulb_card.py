# SPDX-License-Identifier: GPL-3.0-only
"""The Christmas pack's light bulb card (assets/mods/christmas/mod/textures/bulb_card.png): one bulb and its glow, drawn here.

    python -I tools/christmas/make_bulb_card.py assets/mods/christmas/mod/textures/bulb_card.png

The game draws every bulb as this card facing the camera, tinted by the bulb's colour and ADDED to the picture (white = the most
light, black = none; alpha the same): a C9 glass a little below the middle (where the card hangs from the wire), in a soft halo that
fades out before the card's edge. The same picture as the game's own card (tools/deck_viewer/christmas_pack.hpp default_card), which
is used when a pack has none. Paint your own on top of it: keep it white or grey (the bulb's colour tints it) and black outside.
"""
import math
import struct
import sys
import zlib
from pathlib import Path


def card(size=128):
    rows = []
    for py in range(size):
        row = bytearray()
        for px in range(size):
            x = (px + 0.5) / size * 2 - 1
            y = 1 - (py + 0.5) / size * 2
            bx, by = x / 0.13, (y + 0.05) / 0.22
            bulb = min(max((1 - math.sqrt(bx * bx + by * by)) / 0.25, 0.0), 1.0)
            r = math.sqrt(x * x + y * y)
            halo = (0.5 * math.exp(-(r / 0.25) ** 2) + 0.12 * math.exp(-(r / 0.6) ** 2)) * min(max((1 - r) / 0.15, 0.0), 1.0)
            v = int(round(min(max(bulb + halo, 0.0), 1.0) * 255))
            row += bytes((v, v, v, v))
        rows.append(bytes(row))
    return rows


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("bulb_card.png")
    size = 128
    raw = b"".join(b"\x00" + r for r in card(size))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(png)
    print(f"{out}: {size} x {size}, {len(png)} bytes")


if __name__ == "__main__":
    main()
