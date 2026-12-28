#!/usr/bin/env python3
"""Ground height under the Suzuka centre line, every 8 m -> tools/suzuka_elev.json
Source: Terrain Tiles on AWS (Mapzen / Tilezen "terrarium" tiles, zoom 15)"""
import io, json, os, urllib.request
import numpy as np
from PIL import Image
D = os.path.dirname(os.path.abspath(__file__)) + '/'; Z = 15; URL = 'https://s3.amazonaws.com/elevation-tiles-prod/terrarium/%d/%d/%d.png'
g = np.array(json.load(open(D + 'suzuka.json'))); g = g if np.allclose(g[0], g[-1]) else np.vstack([g, g[:1]])
s = np.r_[0, np.cumsum(np.hypot(np.diff(g[:, 0]) * 111320 * np.cos(np.radians(34.84)), np.diff(g[:, 1]) * 110950))]; u = np.arange(0, s[-1], 8)
lon, lat = (np.interp(u, s, g[:, k]) for k in (0, 1)); n = 2 ** Z
x = (lon + 180) / 360 * n * 256 - .5; y = (1 - np.arcsinh(np.tan(np.radians(lat))) / np.pi) / 2 * n * 256 - .5; tiles = {}


def height(px, py):
    t = (int(px) // 256, int(py) // 256)
    if t not in tiles:
        a = np.asarray(Image.open(io.BytesIO(urllib.request.urlopen(URL % (Z, *t), timeout=30).read())).convert('RGB')).astype(float); tiles[t] = a[..., 0] * 256 + a[..., 1] + a[..., 2] / 256 - 32768
    return tiles[t][int(py) % 256, int(px) % 256]


h = [sum(height(i + a, j + b) * (fx if a else 1 - fx) * (fy if b else 1 - fy) for a in (0, 1) for b in (0, 1)) for i, j, fx, fy in zip(np.floor(x), np.floor(y), x % 1, y % 1)]
json.dump([round(float(v), 1) for v in h], open(D + 'suzuka_elev.json', 'w')); print('%d points, %.1f .. %.1f m' % (len(h), min(h), max(h)))
