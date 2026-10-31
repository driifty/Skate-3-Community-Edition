#!/usr/bin/env python3
"""Contact sheet of .s3skater bundles with a tiny orthographic z-buffer rasterizer (numpy + Pillow, no GPU).

Bind pose, nearest-neighbour albedo (alpha mask honoured, blend materials drawn 50%), Lambert shading from the authored
tangent frame (N = cross(T, B), |N.L| so a flipped handedness cannot blacken a model). Meant for eyeballing conversions.

  contact_sheet.py OUT.png BUNDLE_OR_DIR [BUNDLE_OR_DIR ...] [--cols 8] [--tile 200x300] [--yaw 25] [--view front|side] [--limit N]
"""
from __future__ import annotations

import argparse
import math
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
import validate_bundles as vb  # noqa: E402


def render(bundle: dict, size, yaw_deg=0.0, view='front', bg=(34, 38, 46)) -> Image.Image:
    W, H = size
    v = np.asarray(bundle['vertices'], dtype=np.float64)
    pos, tan, uv, mat = v[:, 0:3], v[:, 3:6], v[:, 6:8], v[:, 10].astype(int)
    bin_ = v[:, 11:14]
    nrm = np.cross(tan, bin_) if bundle['native_frames'] else tan
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-9)
    yaw = math.radians(yaw_deg + (90.0 if view == 'side' else 0.0))
    c, s = math.cos(yaw), math.sin(yaw)
    # camera at +Z looking toward -Z (front); 'side' first turns the model a quarter turn so its +Z (vehicle front) faces screen right
    rot = np.array([[c, 0, -s], [0, 1, 0], [s, 0, c]])
    if view == 'side':
        rot = np.array([[c, 0, -s], [0, 1, 0], [s, 0, c]])
    p = pos @ rot.T
    n = nrm @ rot.T
    lo, hi = p.min(0), p.max(0)
    ext = np.maximum(hi - lo, 1e-6)
    scale = min(W * 0.86 / ext[0], H * 0.86 / ext[1])
    sx = (p[:, 0] - (lo[0] + hi[0]) / 2) * scale + W / 2
    sy = H / 2 - (p[:, 1] - (lo[1] + hi[1]) / 2) * scale
    sz = p[:, 2]
    light = np.array([0.35, 0.55, 0.75]); light /= np.linalg.norm(light)
    shade = 0.38 + 0.62 * np.abs(n @ light)
    textures = []
    for t in bundle['textures']:
        textures.append(np.frombuffer(t['rgba'], np.uint8).reshape(t['height'], t['width'], 4))
    mats = bundle['materials']
    img = np.zeros((H, W, 3), np.float32)
    img[:] = bg
    depth = np.full((H, W), -1e9, np.float32)
    idx = np.asarray(bundle['indices'], dtype=np.int64).reshape(-1, 3)
    # draw opaque/mask first, blend last
    order = sorted(range(len(idx)), key=lambda t: mats[mat[idx[t, 0]] - 1]['alpha_mode'] == 2)
    for t in order:
        a, b, cc = idx[t]
        x0, x1, x2 = sx[a], sx[b], sx[cc]
        y0, y1, y2 = sy[a], sy[b], sy[cc]
        den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        if abs(den) < 1e-9:
            continue
        minx, maxx = max(int(math.floor(min(x0, x1, x2))), 0), min(int(math.ceil(max(x0, x1, x2))), W - 1)
        miny, maxy = max(int(math.floor(min(y0, y1, y2))), 0), min(int(math.ceil(max(y0, y1, y2))), H - 1)
        if minx > maxx or miny > maxy:
            continue
        gx, gy = np.meshgrid(np.arange(minx, maxx + 1) + 0.5, np.arange(miny, maxy + 1) + 0.5)
        l0 = ((y1 - y2) * (gx - x2) + (x2 - x1) * (gy - y2)) / den
        l1 = ((y2 - y0) * (gx - x2) + (x0 - x2) * (gy - y2)) / den
        l2 = 1.0 - l0 - l1
        inside = (l0 >= -1e-4) & (l1 >= -1e-4) & (l2 >= -1e-4)
        if not inside.any():
            continue
        z = l0 * sz[a] + l1 * sz[b] + l2 * sz[cc]
        m = mats[mat[a] - 1]
        sub = depth[miny:maxy + 1, minx:maxx + 1]
        vis = inside & (z > sub)
        if not vis.any():
            continue
        if m['albedo']:
            tex = textures[m['albedo'] - 1]
            u = l0 * uv[a, 0] + l1 * uv[b, 0] + l2 * uv[cc, 0]
            w_ = l0 * uv[a, 1] + l1 * uv[b, 1] + l2 * uv[cc, 1]
            th, tw = tex.shape[:2]
            px = tex[(np.floor(w_ * th).astype(int) % th), (np.floor(u * tw).astype(int) % tw)]
            col = px[..., :3].astype(np.float32)
            alpha = px[..., 3].astype(np.float32) / 255.0
        else:
            col = np.full(gx.shape + (3,), 200, np.float32)
            alpha = np.ones(gx.shape, np.float32)
        if m['alpha_mode'] == 1:
            vis &= alpha >= m['alpha_cutoff']
        sh = l0 * shade[a] + l1 * shade[b] + l2 * shade[cc]
        col = col * sh[..., None]
        region = img[miny:maxy + 1, minx:maxx + 1]
        if m['alpha_mode'] == 2:
            region[vis] = region[vis] * 0.5 + col[vis] * 0.5
        else:
            region[vis] = col[vis]
            sub[vis] = z[vis]
    return Image.fromarray(np.clip(img, 0, 255).astype(np.uint8), 'RGB')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('out', type=Path)
    ap.add_argument('paths', nargs='+')
    ap.add_argument('--cols', type=int, default=8)
    ap.add_argument('--tile', default='200x300')
    ap.add_argument('--yaw', type=float, default=0.0)
    ap.add_argument('--view', choices=('front', 'side'), default='front')
    ap.add_argument('--limit', type=int, default=0)
    ap.add_argument('--skip-lod2', action='store_true')
    a = ap.parse_args()
    tw, th = (int(x) for x in a.tile.split('x'))
    files = vb.collect(a.paths)
    if a.skip_lod2:
        files = [f for f in files if '.lod2.' not in f.name]
    if a.limit:
        files = files[:a.limit]
    rows = (len(files) + a.cols - 1) // a.cols
    label_h = 14
    sheet = Image.new('RGB', (a.cols * tw, rows * (th + label_h)), (20, 22, 28))
    draw = ImageDraw.Draw(sheet)
    for i, f in enumerate(files):
        try:
            tile = render(vb.load(f), (tw, th), a.yaw, a.view)
        except Exception as e:  # noqa: BLE001
            tile = Image.new('RGB', (tw, th), (90, 20, 20))
            print('FAIL', f, e)
        x, y = (i % a.cols) * tw, (i // a.cols) * (th + label_h)
        sheet.paste(tile, (x, y + label_h))
        draw.text((x + 3, y + 2), f.name.replace('.s3skater', '')[:int(tw / 6)], fill=(230, 230, 230))
    a.out.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(a.out)
    print('wrote', a.out, sheet.size, len(files), 'models')


if __name__ == '__main__':
    main()
