#!/usr/bin/env python3
"""Pack the RAIN road surface the Low camera graph's `Road` state tests (TU3 Camera condition SkaterIsOnRoad) from
private/livingworld/<District>.rain.json (rain_data.py: the retail tRAINData arena records) into
private/livingworld/<District>.s3roads, read by tools/deck_viewer/camera_road.hpp. Read-only on the JSON; additive
(the living world's <District>.s3rain is left alone).

TU3 (research/CAMERA.md "Road camera"): RAINMan::GetRoadData 826B3B18 tests the point in XZ against two triangles per
road segment, built from the tRAINSegment +0x50 edge points E0..E3 = [left p0, right p0, left p1, right p1]: item 2k is
(E0, E1, E2), item 2k+1 is (E1, E2, E3) (the indices (k & 1) + 5..7 in 16-byte units). 826B3280 keys each triangle in a
KD tree at its centroid (sum x 1/3, 822F87B8); GetRoadData first takes the keys within 10 m (821963E4) of the point.

<District>.s3roads (whitespace separated):
  S3ROADS1 <segment_count>
  <E0 x z> <E1 x z> <E2 x z> <E3 x z>       (one line per road segment, every road of every record, roads deduplicated by id)

Usage: pack_road_edges.py [District ...]   (default: every private/livingworld/*.rain.json)
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2] / 'private' / 'livingworld'


def pack(district: str) -> int:
    data = json.loads((ROOT / f'{district}.rain.json').read_text())
    seen, lines = set(), []
    for record in data['records']:
        for road in record.get('roads', []):
            if road['id'] in seen:
                continue
            seen.add(road['id'])
            for seg in road['segments']:
                e = seg['edges']
                lines.append(' '.join(f'{p[0]:.4f} {p[2]:.4f}' for p in e))
    (ROOT / f'{district}.s3roads').write_text(f'S3ROADS1 {len(lines)}\n' + '\n'.join(lines) + '\n')
    return len(lines)


if __name__ == '__main__':
    names = sys.argv[1:] or sorted(p.name[:-len('.rain.json')] for p in ROOT.glob('*.rain.json'))
    for n in names:
        print(n, pack(n), 'segments')
