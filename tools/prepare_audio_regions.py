#!/usr/bin/env python3
"""Pack an ordered private extract_regions.py layer for native audio-region lookup.
Usage: prepare_audio_regions.py REGIONS_JSON PRIVATE_OUTPUT [LAYER]
Output: little-endian S3ARGN01 pack, provenance JSON and independent lookup vectors.
"""
import hashlib
import json
import math
import struct
import sys
from pathlib import Path

def query(tiles, x, z):
    for tile in tiles:
        cx, cz, hx, hz = tile["box"]
        if not tile["nodes"] or abs(x-cx)>hx or abs(z-cz)>hz:
            continue
        index = 0
        for _ in range(64):
            if index >= len(tile["nodes"]):
                break
            node = tile["nodes"][index]
            if node[0] == 65535:
                if node[4] != 65535 and node[4] < len(tile["keys"]):
                    return int(tile["keys"][node[4]], 16)
                break
            hx *= .5
            hz *= .5
            for child, (sx, sz) in enumerate(((-1,-1),(-1,1),(1,-1),(1,1))):
                if abs(x-(cx+sx*hx))<=hx and abs(z-(cz+sz*hz))<=hz:
                    cx += sx*hx
                    cz += sz*hz
                    index = node[child]
                    break
            else:
                break
    return None

def main():
    source, output = map(Path, sys.argv[1:3])
    layer = sys.argv[3] if len(sys.argv)>3 else "audio_ambience"
    if "private" not in {p.lower() for p in output.resolve().parts}:
        raise SystemExit("Region data must remain private")
    tiles = json.loads(source.read_text(encoding="utf-8"))[layer]
    packed = bytearray(b"S3ARGN01") + struct.pack("<I",len(tiles))
    points = {(100000.,100000.)}
    for tile in tiles:
        box, nodes, keys = tile["box"], tile["nodes"], tile["keys"]
        if len(box)!=4 or not all(math.isfinite(v) for v in box) or min(box[2:])<0:
            raise ValueError("Invalid tile box")
        packed += struct.pack("<4fII",*box,len(nodes),len(keys))
        for node in nodes:
            packed += struct.pack("<5H",*node)
        for key in keys:
            packed += struct.pack("<Q",int(key,16))
        cx,cz,hx,hz=box
        for ix in range(-4,5):
            for iz in range(-4,5):
                points.add((cx+hx*ix/4,cz+hz*iz/4))
    output.parent.mkdir(parents=True,exist_ok=True)
    output.write_bytes(packed)
    vectors=output.with_suffix(".lookup.tsv")
    with vectors.open("w",encoding="ascii") as f:
        for x,z in sorted(points):
            key=query(tiles,x,z)
            f.write(f"{x:.9g} {z:.9g} {key:016X}\n" if key is not None else f"{x:.9g} {z:.9g} -\n")
    output.with_suffix(".provenance.json").write_text(json.dumps({
        "source_json_sha256":hashlib.sha256(source.read_bytes()).hexdigest(),
        "layer":layer,"tiles":len(tiles),"nodes":sum(len(t["nodes"]) for t in tiles),
        "pack_sha256":hashlib.sha256(packed).hexdigest(),
        "lookup_points":len(points),"lookup_sha256":hashlib.sha256(vectors.read_bytes()).hexdigest()
    },indent=2),encoding="utf-8")
    print(f"AUDIO_REGIONS {len(tiles)} ordered tiles, {len(points)} lookup vectors -> {output}")

if __name__=="__main__":
    main()
