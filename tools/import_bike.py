#!/usr/bin/env python3
"""python3 import_bike.py VIDEO  -> local_art/bike.pkl

Takes the rider's drawings out of a recording of the arcade game which you supply (1440x1080, the whole
320x224 picture) and repaints them in our livery.  bike_frames.json only says which frames show the same drawing:
laid on top of each other, the median removes the scenery and the noise of the video.
The result goes to local_art/, which git ignores: the drawings are not ours to publish, and nor is a ROM that has
them.  Delete that folder to go back to our own drawings."""
import json, os, pickle, subprocess, sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd

HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, '..', 'local_art')
W, H = 150, 126                                                 # one drawing, leaning left
ANCHOR = [(76, 120), (80, 120), (75, 120), (74, 120)]           # middle of the shadow, lower edge of the tyre
BLK, D1, D2, G1, G2, WHT, NV1, NV2, BL1, BL2, SKY, GOL, GO2, RED, RE2 = range(1, 16)
PAL_P = ['000', '000', '222', '444', '888', 'CCC', 'EEE', '422', '844', 'A20', 'E62', 'EA4', '0CE', '08C', '00E', '008']
PAL_R = ['000', '000', '222', '666', 'AAA', 'EEE', '008', '02E', '08C', '0EE', '060', '0C2', '444', '888', 'EEE', '888']


def medians(video):
    J = json.load(open(HERE + '/bike_frames.json')); need = {}
    for k, l in enumerate(J):
        for i, m, x, y in l: need.setdefault(i, []).append((k, m, x, y))
    ff = subprocess.Popen(['ffmpeg', '-loglevel', 'error', '-i', video, '-vf', 'fps=30,scale=320:224:flags=area,crop=200:130:60:62', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'], stdout=subprocess.PIPE)
    st = [[] for _ in J]
    for i in range(max(need) + 1):
        a = np.frombuffer(ff.stdout.read(130 * 200 * 3), np.uint8).reshape(130, 200, 3)
        for k, m, x, y in need.get(i, ()):
            p = np.full((210, 360, 3), np.nan, np.float32); p[40:170, 80:280] = a[:, ::-1] if m else a; st[k].append(p[y + 40:y + 40 + H, x + 80:x + 80 + W])
    ff.kill(); out = []
    for k, s in enumerate(st):
        s = np.array(s); m = np.nan_to_num(np.nanmedian(s, 0)); d = np.nan_to_num(np.nanmedian(np.abs(s - m), 0)).mean(-1)
        out.append((m[:, ::-1], d[:, ::-1]) if k else (m, d))
    return out


def poly(pts, x0=18.0, y0=10.0, z=12.0):
    im = Image.new('L', (W * 4, H * 4)); ImageDraw.Draw(im).polygon([((x / z + x0) * 4, (y / z + y0) * 4) for x, y in pts], fill=1)
    return np.array(im).reshape(H, 4, W, 4).mean((1, 3)) >= .5


# corrections of the outline where the scenery has the colour of the drawing, read off a 12x enlargement
ADD = [[[(648, 35), (732, 35), (756, 60), (782, 90), (793, 110), (793, 165), (588, 165), (588, 95), (624, 60)]],
       [[(420, 168), (455, 143), (505, 143), (540, 168), (562, 205), (575, 245), (560, 260), (372, 280), (372, 215), (395, 180)], [(720, 262), (768, 262), (792, 300), (792, 343), (755, 365), (690, 335), (690, 288)]],
       [[(262, 215), (348, 215), (372, 237), (384, 262), (410, 292), (410, 330), (250, 400), (228, 408), (215, 395), (215, 290), (228, 245)], [(157, 480), (200, 440), (200, 630), (190, 600), (165, 575)]], []]
CUT = [[[(890, 130), (905, 185), (920, 200), (928, 262), (1320, 262), (1320, 130)], [(490, 130), (586, 130), (586, 165), (555, 170), (520, 190), (505, 215), (490, 235)], [(902, 130), (806, 130), (806, 165), (837, 170), (872, 190), (887, 215), (902, 235)]],
       [[(793, 190), (1320, 190), (1320, 420), (872, 420), (842, 345), (793, 345)]],
       [[(412, 180), (1320, 180), (1320, 400), (842, 400), (830, 415), (757, 372), (697, 360), (672, 346), (626, 336), (612, 324), (590, 324), (578, 312), (530, 300), (412, 300)], [(130, 260), (214, 260), (214, 385), (130, 385)]], []]
HOLE = [[], [[(440, 780), (470, 745), (530, 725), (560, 770), (556, 806), (480, 792)]], [], [[(440, 445), (490, 430), (570, 470), (540, 520), (430, 530)]]]


def outline(k, T, D):
    r, g, b = T[..., 0], T[..., 1], T[..., 2]; mx, mn = T.max(2), T.min(2); lum = T.mean(2); yy = np.arange(H)[:, None]
    grey = (mx - mn < 30) & (b >= r - 2) & (b - r < 26); road = grey & (lum > 70) & (np.abs(lum - 128) < 9 + np.clip(60 - yy, 0, 50))
    bg = road | (g > r + 16) & (g > b + 4) & (g > 60) | (b > r + 40) & (b > 130) & (yy < 45) | (D > (22 if k == 2 else 14)) & (yy < 50)
    bg[:12] = 1; bg[:, :20] = 1; bg[:, 126:] = 1; bg[121:] = 1
    if k == 2: bg[34:63, 30:36] &= road[34:63, 30:36]
    for q in ADD[k]: bg &= ~poly(q)
    for q in CUT[k]: bg |= poly(q)
    l, n = nd.label(bg); ids = (set(np.unique(l[0])) | set(np.unique(l[:, -1]))) - {0}; m = ~np.isin(l, list(ids))
    l, n = nd.label(nd.binary_opening(m, np.ones((2, 2)))); m = l == nd.sum(l > 0, l, range(1, n + 1)).argmax() + 1
    for q in HOLE[k]: m &= ~(poly(q) & grey & (np.abs(lum - 128) < 22))
    for _ in range(2):                                          # half covered pixels of the rim: road mixed with something dark
        rim = m & ~nd.binary_erosion(m); dark = nd.minimum_filter(np.where(m, lum, 255), 3) < 48
        m &= ~(rim & grey & (lum > 66) & (lum < 132) & dark & ((yy > 98) | (_ == 0)))
    return m


# stripes across the back: two points of the line, then (from, to, colour) in pixels towards the helmet
BACK = [((60, 27.5), (92, 27.5)), ((44, 41), (72, 34)), ((36, 46), (66, 39)), ((24.5, 67), (50, 58))]


def paint(k, T, m):
    """each pixel keeps its shade, only the hue is exchanged"""
    r, g, b = T[..., 0], T[..., 1], T[..., 2]; mx, mn = T.max(2), T.min(2); lum = T.mean(2); sat = (mx - mn) / np.maximum(mx, 1)
    yy, xx = np.mgrid[0:H, 0:W] + .5; o = np.zeros((H, W), np.uint8)
    pick = lambda v, th, ix: np.array(ix, np.uint8)[np.digitize(v, th)]
    o[:] = pick(lum, [13, 46, 92, 160, 212], [BLK, D1, D2, G1, G2, WHT])
    navy = (b > r + 7) & (lum < 160) & (lum > 33) & (sat > .16) & (yy < 88) & ~((yy > 70) & (np.abs(xx - {0: 76, 1: 100, 2: 104, 3: 104}[k]) < {0: 10}.get(k, 26))); o[navy] = pick(lum[navy], [30, 74], [D1, NV1, NV2]); o[navy & (lum > 112)] = G1
    yel = (r > 120) & (g > 85) & (b < g * .62); o[yel] = pick(lum[yel], [112, 138], [BL2, BL2, SKY])
    red = (r > 45) & (r > g * 1.75) & (r > b * 1.55) & ~yel
    (ax, ay), (bx, by) = BACK[k]; n = np.hypot(bx - ax, by - ay); d = -((bx - ax) * (yy - ay) - (by - ay) * (xx - ax)) / n      # > 0: towards the helmet
    head = (d > {0: 4.5, 1: 5.5, 2: 5, 3: 6}[k]) & (xx < {0: 90, 1: 64, 2: 52, 3: 40}[k]) if k else yy < 24
    cloth = {0: (yy < 40) & ((xx < 63) | (xx > 88)) | (yy < 30), 1: (xx < 59.5) & (yy < 56) | (xx > 72) & (yy < 40), 2: (xx < 48) & (yy < 64) | (xx > 62) & (yy < 45), 3: (xx < 43) & (yy < 86) | (xx > 47) & (xx < 57) & (yy < 63)}[k]
    o[red & ~cloth] = pick(r[red & ~cloth], [110], [BL1, BL2])
    plate = {0: (yy > 32) & (yy < 36.5) & (xx > 71) & (xx < 81), 1: (yy < 44.2) & (xx > 62) & (xx < 69), 2: (xx < 51) & (yy < 58), 3: (xx > 45) & (xx < 50) & (yy < 73)}[k]; o[red & plate] = RED
    o[red & cloth] = GOL; o[red & cloth & (r < 80)] = GO2; o[red & head] = GOL
    o[navy & head] = G1
    pale = (lum > 96) & (b >= r - 6) & ~head & cloth if k else (lum > 96) & (yy >= 24) & (yy < 32) & ((xx < 66) | (xx > 86) | (yy < 29.5))
    back = (lum > 96) & (b >= r - 6) & ~head & {0: yy < 32, 1: (xx < 59.5) & (yy < 53) | (yy < 39) & (xx < 74), 2: (xx < 48) & (yy < 63) | (xx < 65) & (yy < 45), 3: (xx < 43) & (yy < 84) | (xx < 51) & (yy < 62)}[k]
    if not k: back = pale
    w = {0: .5, 1: 1.7, 2: 2, 3: 2}[k]
    up = back & (d > w); o[up] = pick(lum[up], [165, 205], [BL1, BL2, BL2]); band = back & (xx < {0: 150, 1: 72, 2: 60, 3: 46}[k]); rs = band & (d <= w) & (d > 0); o[rs] = RED; gs = band & (d <= 0) & (d > -w); o[gs] = GOL
    o[(m) & (o == 0)] = BLK; o[~m] = 0
    return o


TEAM = [(6, 7), (8, 9), (10, 11)]


def team(o, t):
    """the player's indices -> palette of the others"""
    d, c = TEAM[t]; lut = np.zeros(16, np.uint8)
    for a, b in ((BLK, 1), (D1, 2), (D2, 12), (G1, 13), (G2, 4), (WHT, 5), (NV1, 2), (NV2, 12), (BL1, d), (BL2, c), (SKY, c), (GOL, 5), (GO2, 13), (RED, 5), (RE2, d)): lut[a] = b
    return lut[o]


def main():
    old = OUT + '/bike.pkl'; M = pickle.load(open(old, 'rb'))['raw'] if sys.argv[1] == '-' else medians(sys.argv[1]); P = []       # '-': only repaint
    for k, (T, D) in enumerate(M): P.append(paint(k, T, outline(k, T, D)))
    os.makedirs(OUT, exist_ok=True); pickle.dump(dict(player=P, anchor=ANCHOR, rivals=[[team(P[k], t) for k in (0, 1, 3)] for t in range(3)], pal_p=PAL_P, pal_r=PAL_R, raw=M), open(OUT + '/bike.pkl', 'wb'))
    if len(sys.argv) > 2:
        rgb = lambda p: np.array([[int(c, 16) * 17 for c in s[::-1]] for s in p], np.uint8); im = Image.new('RGB', (W * 4, H * 3)); bg = np.full((H, W, 3), (123, 123, 138), np.uint8)
        for k in range(4):
            im.paste(Image.fromarray(M[k][0].astype(np.uint8)), (k * W, 0)); a = bg.copy(); o = P[k]; a[o > 0] = rgb(PAL_P)[o][o > 0]; im.paste(Image.fromarray(a), (k * W, H))
            o = team(P[k], k % 3); a = bg.copy(); a[o > 0] = rgb(PAL_R)[o][o > 0]; im.paste(Image.fromarray(a), (k * W, H * 2))
        im.resize((W * 16, H * 12), 0).save(sys.argv[2])


if __name__ == '__main__': main()
