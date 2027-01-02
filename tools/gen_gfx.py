#!/usr/bin/env python3
"""Generates every graphic of the game -> res/*.bin, inc/gfx_data.h, src/gfx_data.c"""
import os
os.environ.setdefault("OMP_NUM_THREADS", "1"); os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")   # Pool does the threading
import sys, json, hashlib, pickle, tempfile
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
from multiprocessing import Pool
import bike3d as B
import title_pic
from font57 import G as GLYPH
import trackside as T

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); RES = ROOT + '/res/'
# drawings taken from a recording (import_bike.py) go into a tree of their own that git ignores; without them: ours
LOCAL = pickle.load(open(ROOT + '/local_art/bike.pkl', 'rb')) if '--local' in sys.argv else None
GEN = ROOT + '/local_art/gen' if LOCAL else ROOT
if LOCAL:
    sys.argv.remove('--local'); RES = GEN + '/res/'; B.PAL_PLAYER, B.PAL_RIVAL = LOCAL['pal_p'], LOCAL['pal_r']
    for d_ in ('res', 'inc', 'src'): os.makedirs(GEN + '/' + d_, exist_ok=True)
rng = np.random.default_rng(1990)

# camera constants, shared with src/road.c -------------------------------
F, CAMH, HALFW = 256.0, 2.3, 8.5
SIZE = float(os.environ.get('BIKE_SIZE', .72))         # of all motorcycles; 1 = 105 px upright, .72 fits the 12 m wide road

PAL0 = ['000', '000', '666', '888', '666', '444', 'EEE', 'AAA', '0EE', '08E', '00E', 'EC0', 'E60', '222', 'A88', '444']
PAL1 = ['000', '000', 'EA2', '262', '282', '242', 'EEE', 'ECA', '024', 'ACE', '68A', 'E40', '020', '04E', '484', 'EC8']
PALS = [PAL0, PAL1, B.PAL_PLAYER, B.PAL_RIVAL]


def pack(img):
    """(h,w) indices, multiples of 8 -> tiles, row-major list of 32 byte strings"""
    h, w = img.shape
    t = img.reshape(h // 8, 8, w // 8, 8).transpose(0, 2, 1, 3)
    return (t[..., 0::2] << 4 | t[..., 1::2]).astype(np.uint8)          # ty,tx,8,4


# ------------------------------------------------------------ sprite frames
class Sheet:
    def __init__(s): s.tiles = []; s.frames = []

    PER_SPRITE = 8                                      # what a sprite is worth in tiles
    even = False                                        # start every frame at an even tile

    def add(s, img, ax, ay):
        """img indices; (ax,ay) = anchor pixel.  returns frame number"""
        ys, xs = np.nonzero(img)
        x0, y0, x1, y1 = xs.min(), ys.min(), xs.max() + 1, ys.max() + 1
        W, H = -(-(x1 - x0) // 8) * 8, -(-(y1 - y0) // 8) * 8
        c = np.zeros((H, W), np.uint8); c[:y1 - y0, :x1 - x0] = img[y0:y1, x0:x1]
        if s.even and len(s.tiles) & 1: s.tiles.append(bytes(32))
        pcs = []; first = len(s.tiles)
        # the grid, or upright strips cut wherever it takes the fewest sprites (up to 32 x 32) and tiles
        grid = [(py, px, 32) for py in range(0, H, 32) for px in range(0, W, 32)]; c = np.pad(c, ((0, 32), (0, 32)))
        def cost(l):
            n = 0
            for py, px, w in l:
                yy, xx = np.nonzero(c[py:py + 32, px:px + w])
                if len(yy): n += s.PER_SPRITE + (yy.max() // 8 + 1 - yy.min() // 8) * (xx.max() // 8 + 1 - xx.min() // 8)
            return n
        n_ = x1 - x0; best = [(0, None)] * (n_ + 33); on = c > 0; some = on.any(0)
        for x in range(n_ - 1, -1, -1):
            if not some[x]: best[x] = (best[x + 1][0], (1, None)); continue
            for w in (8, 16, 24, 32):
                yy = np.flatnonzero(on[:, x:x + w].any(1)); l = [(py, x, w) for py in range(yy[0], yy[-1] + 1, 32)]
                k = cost(l) + best[min(x + w, n_)][0]
                if w == 8 or k < best[x][0]: best[x] = (k, (w, l))
        cols = []; x = 0
        while x < n_: w, l = best[x][1]; cols += l or []; x += w
        seen = {}                                           # the same thing twice (posts, beams): stored once
        for py, px, w in min((grid, cols), key=cost):
                q = c[py:py + 32, px:px + w]
                if not q.any(): continue
                yy, xx = np.nonzero(q)
                a, b = yy.min() // 8 * 8, xx.min() // 8 * 8
                e, f = (yy.max() // 8 + 1) * 8, (xx.max() // 8 + 1) * 8
                q = q[a:e, b:f]; t = pack(q)
                at = seen.setdefault((q.shape, q.tobytes()), len(s.tiles) - first)
                pcs.append((px + b + x0 - ax, py + a + y0 - ay, q.shape[1] // 8, q.shape[0] // 8, at))
                if at != len(s.tiles) - first: continue
                for tx in range(t.shape[1]):
                    for ty in range(t.shape[0]): s.tiles.append(t[ty, tx].tobytes())
        s.frames.append((first, len(s.tiles) - first, pcs)); return len(s.frames) - 1

    def add_sym(s, half, ay):
        """half = the right half of a symmetric drawing, starting at its axis.  Only that is stored; the left one is the same tiles
        h-flipped.  Bit 11 in the tile number of the first piece tells the game not to flip such a frame as a whole."""
        n, k = s.add(np.concatenate([half[:, ::-1], half], 1), half.shape[1], ay), len(s.tiles); whole = s.frames.pop()
        t = s.tiles[whole[0]:]; del s.tiles[whole[0]:]
        s.add(half, 0, ay); f, c, pcs = s.frames.pop()
        if 2 * len(pcs) > len(whole[2]) and whole[1] - c < 8:       # small ones: not worth the additional sprites
            del s.tiles[f:]; s.tiles += t; s.frames.append(whole)
        else: s.frames.append((f, c, [(-x - w * 8, y, w, h, q | 0x800) for x, y, w, h, q in pcs] + pcs))
        return n


def poly(w, h, layers, ss=4):
    """layers: [(points, index)] anti-alias free majority downsample"""
    im = Image.new('L', (w * ss, h * ss)); d = ImageDraw.Draw(im)
    for pts, c in layers: d.polygon([(x * ss, y * ss) for x, y in pts], fill=c)
    a = np.array(im).reshape(h, ss, w, ss).transpose(0, 2, 1, 3).reshape(h, w, -1)
    o = np.zeros((h, w), np.uint8); best = np.zeros((h, w), int)
    for c in np.unique(a):
        n = (a == c).sum(-1); m = n > best; o[m] = c; best[m] = n[m]
    return o


def P(x, y, z, roll):
    """world (m) -> screen relative to horizon centre"""
    X, Y = x * F / z, (CAMH - y) * F / z
    t = np.tan(roll)                                 # same shear as src/road.c
    return X + Y * t, Y - X * t


PATCH_Z = [6, 8.5, 12, 17, 25, 38]


def patch(kind, z, tilt):
    """a piece of the road surface itself: only its grain, in the very colours of the road picture, on a transparent
    ground and thinning out towards the rim.  No outline and no fill, so it cannot be told from the road (and
    never looks like an obstacle); all one sees is the surface streaming by, like After Burner II's ground.
    kind 0 asphalt, 1 grass.  One hardware sprite each (32 px at most)."""
    w = max(8, min(32, round(3.4 * F / z))); h = CAMH * F * (1 / z - 1 / (z + min(3.2, z * .5)))
    top = 24 if tilt else 16; h = max(2, min(round(h), top - int(np.ceil(w * tilt))))
    H = h + int(np.ceil(w * tilt)); o = np.zeros((H, w), np.uint8); r = np.random.default_rng(int(z * 10) + kind * 7)
    k = road_shade(2 * HALFW * F / z / 4); c = min(4, int(k + 1.8))      # a step brighter than the road at that distance
    hi, lo = (4, 5) if kind == 1 else (GREY[c], GREY[max(0, c - 3)] if c < 4 else 2)
    gw, gh = (3 if z < 10 else 2 if z < 20 else 1), 1
    n = max(2, round(w * h * .20 / (gw * gh)))                                 # sparse enough not to form a shape
    for i in range(n):
        while True:
            u, v = r.uniform(-1, 1, 2)
            if u * u + v * v < 1 and r.random() > (u * u + v * v) * .5: break
        x = int((u + 1) / 2 * (w - gw + 1)); y = int((v + 1) / 2 * (h - gh + 1) + x * tilt)
        o[y:y + gh, x:x + int(r.integers(max(1, gw - 1), gw + 2))] = lo if r.random() < (.5 if kind == 1 else .15) else hi         # a touch brighter than the road
    return o, w / 2, H / 2


def soft(n, s, seed):
    """smooth noise, mean 0, deviation 1"""
    a = np.random.default_rng(seed).random((n, n)); a = np.pad(a, 8, mode='wrap')
    a = np.array(Image.fromarray((a * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(s))).astype(float)[8:-8, 8:-8]; return (a - a.mean()) / a.std()


def tree(h):
    """a dense dark conifer-like crown lit from the upper left, thick trunk, black shadow on the grass"""
    w = int(h * .8); o = np.zeros((h, w), np.uint8); big, fine = soft(96, 5, 7), soft(96, 1.3, 8)
    for y in range(h):
        for x in range(w):
            u, v = (x + .5) / w * 2 - 1, (y + .5) / h; i, j = int(v * 95), int((u + 1) / 2 * 95)
            half = .82 * min(1, (v / .34) ** .62) * (1 - max(0, v - .66) * 1.5) + .12 * big[i, j] + .05 * fine[i, j]
            if v < .82 + .03 * big[i, j] and abs(u) < half:
                l = -u * .55 - (v - .35) * 1.1 + big[i, j] * .55 + fine[i, j] * .45
                o[y, x] = 4 if l > 1.15 else 3 if l > .45 else 5 if l > -.25 else 12
            elif v > .78 and abs(u) < .09 + .10 * max(0, v - .93) * 14: o[y, x] = 8 if u < .02 else 1
            elif v > .965 and abs(u - .1) < .85: o[y, x] = 1
    return o, w / 2, h


def text_small(d, xy, s, c, k=1):
    x, y = xy
    for ch in s:
        if ch in GLYPH:
            for j, row in enumerate(GLYPH[ch].split()):
                for i, b in enumerate(row):
                    if b == '1': d.rectangle([x + i * k, y + j * k, x + i * k + k - 1, y + j * k + k - 1], fill=c)
        x += 6 * k


def scaled(big, w, h):
    """majority-ish nearest resample of an index image"""
    H, W = big.shape; ys = ((np.arange(h) + .5) * H / h).astype(int); xs = ((np.arange(w) + .5) * W / w).astype(int)
    return big[ys][:, xs]


def shrink(big, w, h, pal):
    """area average in RGB, then the nearest colour of the drawing: stays steady from one size to the next"""
    H, W = big.shape; rgb = np.array([[int(c, 16) for c in p_[::-1]] for p_ in pal], float); k = 8          # BGR nibbles -> RGB
    ys = ((np.arange(h * k) + .5) * H / (h * k)).astype(int); xs = ((np.arange(w * k) + .5) * W / (w * k)).astype(int)
    q = big[ys][:, xs].reshape(h, k, w, k).transpose(0, 2, 1, 3).reshape(h, w, -1); on = q > 0; n = on.sum(-1)
    m = (rgb[q] * on[..., None]).sum(2) / np.maximum(n, 1)[..., None]
    use = np.unique(big[big > 0]); o = use[((m[:, :, None] - rgb[use]) ** 2).sum(-1).argmin(-1)].astype(np.uint8); o[n * 2 < k * k] = 0
    if not o.any(): o[:, w // 2] = np.bincount(big[big > 0]).argmax()        # too thin
    return o


SCEN_PX = [6, 10, 17, 28, 46, 76]          # a few sizes are enough: it is the moving that counts
#        name     drawing             width / height, real height (m), largest size
SCEN = [('TREE', lambda: tree(160)[0], .8, 6.0, 46), ('POLE', lambda: T.pole(160), .2, 8.5, 76), ('HUT', T.hut, 56 / 48, 2.8, 28),
        ('TOWER', T.tower, .3, 13.0, 76), ('MARKER', T.marker, 60 / 72, 1.9, 28)]


def hill(seed):
    """a stretch of wood on the horizon, joins up with its neighbours: 1 low, 2 with taller trees"""
    w, h = 32, 32; o = np.zeros((h, w), np.uint8); a, b = soft(32, 1.6, 20 + seed), soft(32, .9, 30 + seed)
    for x in range(w):
        t = np.sin((x + .5) / w * np.pi); top = 15 - (2.5 if seed == 1 else 9) * t ** .8 - 1.6 * a[3, x] * min(1, t * 3) - .8 * (x & 1)
        for y in range(max(0, int(top)), h):
            l = 1.2 - (y - top) * .16 + a[y, x] * .55 + b[y, x] * .4
            o[y, x] = (4 if l > 1.4 else 3 if l > .5 else 5 if l > -.5 else 12) if y < 21 else (4 if b[y, x] > .8 else 5 if b[y, x] < -.8 else 3)
    return o


def cloud(kind=0):
    """0: a towering cumulus, 1: a flat streak"""
    w, h = ((56, 24), (40, 8))[kind]; o = np.zeros((h, w), np.uint8); a, b = soft(96, 3, 51 + kind), soft(96, 1.2, 61)
    lumps = [(9, 18, 8, 5), (18, 12, 9, 8), (28, 8, 9, 8), (37, 13, 9, 8), (46, 17, 9, 6), (28, 19, 27, 5)] if kind == 0 else [(10, 5, 9, 3), (20, 3.5, 8, 3.4), (29, 5, 10, 2.6)]
    for y in range(h):
        for x in range(w):
            k, sh = -9, 0
            for cx, cy, rx, ry in lumps:
                e = 1 - ((x - cx) / rx) ** 2 - ((y - cy) / ry) ** 2
                if e > k: k = e; sh = (x - cx) / rx * .5 + (y - cy) / ry * .9
            if k + .18 * a[y, x] + .10 * b[y, x] < .04: continue
            l = sh + .35 * a[y, x] + .2 * b[y, x] + (.4 if y > h - 5 and kind == 0 else 0)
            o[y, x] = 6 if l < .30 else 7 if l < .75 + (((x + y) & 1) * .25) else 15
    return o


def checker(w):
    h = max(2, w // 6); o = np.zeros((h, w), np.uint8)
    for y in range(h):
        for x in range(w): o[y, x] = 6 if ((x * 4 // w) + (y * 2 // h)) & 1 else 1
    return o


def smoke(n):
    w = [10, 16, 24][n]; o = np.zeros((w, w), np.uint8); r = np.random.default_rng(n)
    for y in range(w):
        for x in range(w):
            k = np.hypot(x - w / 2 + .5, y - w / 2 + .5) / (w / 2) + r.normal(0, .16)
            if k < .9 and (k < .45 or (x + y) & 1): o[y, x] = 6
    return o


# ------------------------------------------------------------- font / HUD
def bold(ch, w=8):
    a = np.zeros((8, 8), bool)
    if ch in GLYPH:
        for j, row in enumerate(GLYPH[ch].split()):
            for i, b in enumerate(row):
                if b == '1': a[j, i + 1:i + 3] = True
    return a


def glyph8(ch, col, bg=0):
    a = bold(ch); o = np.full((8, 8), bg, np.uint8)
    s = np.zeros_like(a); s[1:, 1:] = a[:-1, :-1]; o[s] = 1; o[a] = col
    return o


def glyph16(ch, ramp, bg=0):
    a = np.repeat(bold(ch), 2, 0); a = np.roll(a, 1, 0); o = np.full((16, 8), bg, np.uint8)
    s = np.zeros_like(a); s[1:, 1:] = a[:-1, :-1]; o[s] = 1
    for y in range(16): o[y][a[y]] = ramp[y]
    return o


CH8 = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!./-'\":>"
CH8Y = "0123456789'\":"
CH16 = "0123456789"
CH16W = "POSITNHDRAUEMGL"
CH16K = "0123456789/ "
CH16L = "TIMEPONSLARG"
CH8K = " 123456AUTOMICNL"
CH8H = "123456"


def tach():
    """round rev counter 64x56; needle is a separate animated sprite"""
    ss = 4; W, H = 64, 56; im = Image.new('L', (W * ss, H * ss), 0); d = ImageDraw.Draw(im); c = (32 * ss, 32 * ss)
    disc = lambda r, col: d.ellipse([c[0] - r * ss, c[1] - r * ss, c[0] + r * ss, c[1] + r * ss], fill=col)
    disc(31.5, 1); disc(30.5, 7); disc(28.5, 13); disc(27.5, 1)
    ang = lambda k: np.radians(215 - 250 * k / 14)          # k = rpm x1000
    for k in np.arange(0, 14.01, .5):
        a = ang(k); r0 = 24.5 if k == int(k) else 26
        d.line([(c[0] + np.cos(a) * r0 * ss, c[1] - np.sin(a) * r0 * ss), (c[0] + np.cos(a) * 27.5 * ss, c[1] - np.sin(a) * 27.5 * ss)], fill=10 if k >= 12 else 6, width=5)
    d.arc([c[0] - 27 * ss, c[1] - 27 * ss, c[0] + 27 * ss, c[1] + 27 * ss], -np.degrees(ang(12)), -np.degrees(ang(14)), fill=10, width=3 * ss)
    disc(4, 7)
    a = np.array(im)[::ss, ::ss].copy()
    s = Image.fromarray(a); d = ImageDraw.Draw(s)
    for k in (2, 4, 6, 8, 10, 12, 14):
        t = ang(k); x, y = 32 + np.cos(t) * 19, 32 - np.sin(t) * 19; tx = str(k); w = 4 * len(tx)
        for i, ch in enumerate(tx): tiny(d, (int(x - w / 2 + i * 4), int(y - 2)), ch, 10 if k >= 12 else 6)
    return np.array(s)


TINY = {'0': '757575757', '1': None}
T35 = dict(zip('0123456789', ['111101101101111', '010110010010111', '111001111100111', '111001011001111', '101101111001001',
                              '111100111001111', '111100111101111', '111001001010010', '111101111101111', '111101111001111']))


def tiny(d, xy, ch, c):
    for i, b in enumerate(T35[ch]):
        if b == '1': d.point((xy[0] + i % 3, xy[1] + i // 3), fill=c)


def needle(i):
    """32 positions, 40x40 centred on the hub"""
    ss = 4; im = Image.new('L', (40 * ss, 40 * ss), 0); d = ImageDraw.Draw(im); a = np.radians(215 - 250 * i / 31)
    c, s = np.cos(a), -np.sin(a); o = 20 * ss
    d.polygon([(o + c * 17 * ss, o + s * 17 * ss), (o - s * 1.6 * ss - c * 4 * ss, o + c * 1.6 * ss - s * 4 * ss), (o + s * 1.6 * ss - c * 4 * ss, o - c * 1.6 * ss - s * 4 * ss)], fill=9)
    a = np.array(im).reshape(40, ss, 40, ss); return ((a > 0).mean((1, 3)) > .35).astype(np.uint8) * 9


def course_map(track):
    pts = np.array(track['map']); ss = 4; W, H = 64, 72; im = Image.new('L', (W * ss, H * ss), 0); d = ImageDraw.Draw(im)
    q = [(x * ss, y * ss) for x, y in pts] + [(pts[0][0] * ss, pts[0][1] * ss)]
    for w, c in ((5.2, 1), (2.6, 11)):
        d.line(q, fill=c, width=int(w * ss), joint='curve')
        for x, y in q: r = w * ss / 2; d.ellipse([x - r, y - r, x + r, y + r], fill=c)
    a = np.array(im).reshape(H, ss, W, ss); cy = (a == 11).mean((1, 3)); bl = (a > 0).mean((1, 3))
    o = np.zeros((H, W), np.uint8); o[bl > .5] = 1; o[cy > .45] = 11
    x, y = int(pts[0][0]), int(pts[0][1]); o[y - 1:y + 2, x - 1:x + 2] = 6
    return o


# ----------------------------------------------------------------- planes
def dedupe(img, pal, prio, pool, index):
    """index image -> tilemap words; pool grows with unique tiles (h-flip aware)"""
    t = pack(img); H, W = t.shape[:2]; m = np.zeros((H, W), np.uint16); un = img.reshape(H, 8, W, 8).transpose(0, 2, 1, 3)
    for y in range(H):
        for x in range(W):
            k = t[y, x].tobytes(); f = pack(un[y, x][:, ::-1])[0, 0].tobytes()
            if k in index: v = index[k]
            elif f in index: v = index[f] | 0x800
            else: v = index[k] = len(pool); pool.append(k)
            m[y, x] = v ^ 0 | pal << 13 | prio << 15
    return m


GREY = [13, 15, 2, 14, 7]                   # palette 0: 222 444 666 888 AAA


def road_shade(s):
    """brightness of the asphalt where the road is 4*s px wide (= nearness): 1 = 444 far away ... 3 = 888 at the front"""
    return 1 + 2 * min(1.0, max(0.0, (s * 6 / HALFW - 24) / 118)) ** .8


def road_plane():
    """1024x256: line s holds a road 4*s pixels wide, centred on x=512, dark far away and bright close by"""
    W, H = 1024, 256; o = np.zeros((H, W), np.uint8); r = np.random.default_rng(41); FULL = 8 * round(18 * HALFW / 6)
    # two 8 px wide textures; thresholds are shuffled per line so that every line has exactly its share of each grey
    for s in range(H):
        k = road_shade(s) if s < FULL else 3.0
        rr = r if s < FULL else np.random.default_rng(900 + s % 8)
        lv = min(int(k), 2); f = k - lv; th = np.concatenate([(rr.permutation(8) + .5) / 8 for _ in range(2)]); row = np.where(th < f, GREY[lv + 1], GREY[lv]).astype(np.uint8)
        for v in (0, 8):                                                     # a little still grain on top
            if s >= 24 and rr.random() < .45: row[v + rr.integers(8)] = GREY[max(0, round(k) - 1)]
        o[s] = np.tile(row, 64)
    for s in range(H):
        o[s, :512 - 2 * s] = 0                                                 # no line at the edge: the kerbs stand there
    o[:, 512:] = o[:, :512][:, ::-1]
    return o


def back_plane():
    """1024x224: left half sky, right half ground (the After Burner II trick)"""
    o = np.full((224, 1024), 2, np.uint8); var = []
    for y in range(224):                                                     # paler towards the horizon
        k = np.clip((y - 48) / 60, 0, .999) * 4; f = k - int(k); a_, b_ = ((2, 2), (2, 15), (15, 15), (15, 7))[int(k)]
        o[y, :512] = np.tile(np.where(np.array([[0, 2], [3, 1]])[y % 2] / 4 + .125 < f, b_, a_), 256)
    for v in range(4):
        n = np.full((8, 8), 3, np.uint8); r = np.random.default_rng(80 + v)
        for c in (4,) * 6 + (5,) * 4: a_, b_ = r.integers(8), r.integers(8); n[a_, b_] = n[a_, (b_ + 1) % 8] = c
        var.append(n)
    p = np.random.default_rng(6).integers(0, 4, (28, 64))
    for y in range(28):
        for x in range(64): o[y * 8:y * 8 + 8, 512 + x * 8:520 + x * 8] = var[p[y, x]]
    return o


def title():
    """logo on PAL0 (plane A), photograph on the other three palettes (plane B)"""
    fp = '/usr/share/fonts/truetype/dejavu/DejaVuSans-BoldOblique.ttf'
    if not os.path.exists(fp): fp = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
    ss = 4; W, H = 320, 224; o = np.zeros((H, W), np.uint8)

    def word(txt, size, xy, ramp, shear=.22, squash=1.0, out=2):
        f = ImageFont.truetype(fp, size * ss); im = Image.new('L', (W * ss, H * ss), 0)
        ImageDraw.Draw(im).text((xy[0] * ss, xy[1] * ss), txt, font=f, fill=255)
        bb = im.getbbox(); cy = bb[3]
        im = im.transform(im.size, Image.AFFINE, (1, shear, -shear * cy, 0, 1 / squash, cy - cy / squash))
        a = np.array(im.resize((W, H), Image.BOX)) > 120
        big = np.array(Image.fromarray(a).filter(ImageFilter.MaxFilter(1 + 2 * out)))
        o[np.roll(big, (3, 3), (0, 1))] = 1; o[big] = 1
        rim = np.array(Image.fromarray(a).filter(ImageFilter.MaxFilter(3))); o[rim] = ramp[-1]
        ys = np.flatnonzero(a.any(1)); y0, y1 = ys[0], ys[-1] + 1
        for y in range(y0, y1):
            k = (y - y0) / (y1 - y0) * (len(ramp) - 1); i = int(k + BAY[y % 2]); o[y, a[y]] = ramp[min(i, len(ramp) - 2)]
            if (k % 1) > .55: xs = np.arange(W) % 2 == y % 2; o[y, a[y] & xs] = ramp[min(int(k) + 1, len(ramp) - 2)]
    BAY = [0, 0]
    word('SUPER', 30, (14, 0), [6, 6, 7, 12, 11, 6, 7, 13], squash=.95)
    word('HANG-OFF', 47, (12, 26), [8, 8, 9, 10, 10, 9, 8, 6], squash=.95)
    sc, lab, pal = title_pic.palettes(title_pic.picture())
    solid = (o.reshape(28, 8, 40, 8).min((1, 3)) > 0)                        # nothing shows behind the thick of the logo
    sc[np.repeat(np.repeat(solid, 8, 0), 8, 1)] = 0
    return o, sc, lab, pal


def main():
    track = json.load(open(ROOT + '/tools/track.json')); hdr = []; sheet = Sheet(); fr = {}
    WJ = [(n, s_, j) for n in range(len(T.WALLS)) for j in range(len(T.SLOPES)) for s_ in range(len(T.Z0))]
    OJ = [(k, i, d_) for k in range(len(T.OVER)) for d_ in T.ROLLS for i in range(len(T.OVER_Z))]
    BJ = [(k, z, d_) for k in range(len(T.OVER) + 1) for d_ in T.ROLLS for z in T.BRIDGE_Z]; nw, no = len(WJ), len(OJ)
    with Pool(4) as p:
        jk = p.starmap_async(T.kerb, [(i, j, k) for j in range(len(T.ROLLS)) for i in range(len(T.KERB)) for k in range(len(T.KERB_C))]); jw = p.starmap_async(T.wall, WJ, chunksize=16); jo = p.starmap_async(T.gantry, OJ); jl = p.starmap_async(T.slice_, BJ); jr = p.apply_async(road_plane); jb = p.apply_async(back_plane)
        # player: 9 lean steps streamed by DMA
        # lean, body offset, yaw.  The further it leans, the more it shows its side.  The camera rolls the other way on top of it
        pl = [(0, 0, 0), (7, .13, 0), (15, .29, 0), (24, .46, 0), (33, .62, 0), (42, .78, -1), (49, .91, -3), (54, 1, -9)]
        top = round(70 * SIZE); rv_px = [round(top * (6 / top) ** (i / 9)) for i in range(10)]; rv_l = [(0, 0, 0), (24, .46, 0), (48, .90, -3)]; teams = ('RR', 'RY', 'RG')
        jobs = [(176, 136, 62 * SIZE, np.radians(a), h, 3, 14, True, np.radians(y), 122) for a, h, y in pl]
        for s in rv_px:                                     # the first is as large as the player, for machines right beside him
            s *= 62 / 70
            for a, h, y in rv_l:
                w = int(s * 3.4) + 8; jobs.append((w, int(s * 2.5) + 8, s, np.radians(a), h, 3 if s > 12 else 5, max(1, round(s * .13)), True, np.radians(y), w * .62, teams))
        # ray-marching is the slow part: cache it on (model source, job list)
        key = hashlib.sha1(open(B.__file__, 'rb').read() + open(ROOT + '/tools/racer.c', 'rb').read() + repr(jobs).encode()).hexdigest()[:16]
        cf = os.path.join(tempfile.gettempdir(), 'gprider_%s.pkl' % key)
        if os.path.exists(cf): R = pickle.load(open(cf, 'rb'))
        else: B.tool(); R = p.starmap(B.render, jobs, chunksize=1); pickle.dump(R, open(cf, 'wb'))
        ttl = title(); side = jw.get() + jo.get() + jl.get(); krb, rp, bp = jk.get(), jr.get(), jb.get()
    bikes = Sheet(); bikes.even = True
    up = lambda img, ax, ay: bikes.add_sym(img[:, int(ax):], ay)         # upright: symmetric, so that flipping changes nothing
    fr['PLAYER'] = [(bikes.add if i else up)(R[i][0], 122 - round(43 * SIZE * np.sin(np.radians(pl[i][0]))), 122) for i in range(len(pl))]     # pivot near the middle: the tail goes wide
    fr['RIVAL'] = [(bikes.add if i % 3 else up)(R[len(pl) + i][t], int(jobs[len(pl) + i][9] - .74 * jobs[len(pl) + i][2] * np.sin(jobs[len(pl) + i][3])), jobs[len(pl) + i][1] - jobs[len(pl) + i][6]) for t in range(3) for i in range(len(rv_px) * 3)]
    if LOCAL:
        bikes = Sheet(); bikes.even = True; A = LOCAL['anchor']; half = lambda o: o[:, A[0][0] - 1:]          # with the exhaust; - 1 = the middle of the tyre
        O = [shrink(o, round(o.shape[1] * SIZE), round(o.shape[0] * SIZE), LOCAL['pal_p']) for o in LOCAL['player']]; R = [[o] for o in O]
        h_ = half(LOCAL['player'][0]); h_ = shrink(h_, round(h_.shape[1] * SIZE), O[0].shape[0], LOCAL['pal_p'])
        fr['PLAYER'] = [bikes.add_sym(h_, A[0][1] * SIZE)] + [bikes.add(o, a[0] * SIZE, a[1] * SIZE) for o, a in zip(O[1:], A[1:])]; fr['RIVAL'] = []
        R[0] = [np.concatenate([h_[:, ::-1], h_], 1)]
        for t in range(3):
            for s in rv_px:
                k = s / 70.; h_ = half(LOCAL['rivals'][t][0]); fr['RIVAL'].append(bikes.add_sym(shrink(h_, max(1, round(h_.shape[1] * k)), round(h_.shape[0] * k), LOCAL['pal_r']), A[0][1] * k))
                for o, a in zip(LOCAL['rivals'][t][1:], (A[1], A[3])):
                    h, w = o.shape; q = shrink(o, round(w * k), round(h * k), LOCAL['pal_r']); fr['RIVAL'].append(bikes.add(q, a[0] * k, a[1] * k))
    fr['NEEDLE'] = [bikes.add(needle(i), 20, 20) for i in range(32)]

    fr['PATCH'] = [sheet.add(*patch(k, z, t)) for k in range(2) for t in (0, .25) for z in PATCH_Z]
    assert all(len(sheet.frames[i][2]) == 1 for i in fr['PATCH'])      # game.c relies on it
    scen = []                                            # [kind][height] -> frame of the best size
    for nm, big, asp, ht, mx in SCEN:
        big = big(); px = [q for q in SCEN_PX if q <= mx]
        got = [bikes.add(shrink(big, max(2, round(q * asp)), q, PAL1), q * asp / 2, q) for q in px]
        scen.append([got[min(range(len(px)), key=lambda i: abs(px[i] - q))] for q in range(121)])
    f0 = len(bikes.frames); wt, ot, bt = [], [], []       # trackside.py
    memo = {}
    for (n, s_, j), o in zip(WJ, side[:nw]):
        k = (n, T.size(n, s_), j)
        if k not in memo: memo[k] = bikes.add(*o)
        wt.append(memo[k])
    big = [(T.WALLS[q[0]][0], q[1], q[2], bikes.frames[f][1], len(bikes.frames[f][2])) for q, f in zip(WJ, wt) if bikes.frames[f][1] > 133]; assert not big, big      # more than one frame may fetch
    for o in side[nw:nw + no]: ot.append(bikes.add(*o))
    for o in side[nw + no:]: bt.append(bikes.add(*o))
    kt = [bikes.add(*k_) if k_ else 0 for k_ in krb]
    wheel = [bikes.add(*T.wheel(r)) for r in (10, 14, 19, 25)]
    fr['HILL'] = [sheet.add(hill(s), 16, 16) for s in (1, 2)]
    fr['CLOUD'] = [sheet.add(cloud(0), 28, 24), sheet.add(cloud(1), 20, 4)]
    fr['CHECK'] = [sheet.add(checker(w), w / 2, max(2, w // 6)) for w in (32, 20, 12, 8)]
    fr['CHECK'].append(sheet.add(np.tile(np.kron(np.array([[1, 6], [6, 1]], np.uint8), np.ones((2, 4), np.uint8)), (1, 4)), 16, 3))          # far away: eight in one
    fr['SMOKE'] = [sheet.add(smoke(n), [5, 8, 12][n], [5, 8, 12][n]) for n in range(3)]
    fr['TACH'] = [sheet.add(tach(), 0, 0)]
    # the map is there on every line it covers: as narrow as can be, in bands
    m = course_map(track); bands = []; first = len(sheet.tiles); keep = sheet.PER_SPRITE; sheet.PER_SPRITE = 1
    for y in range(0, m.shape[0], 16):
        if m[y:y + 16].any(): b = np.zeros_like(m); b[y:y + 16] = m[y:y + 16]; sheet.add(b, 0, 0); f, c, q = sheet.frames.pop(); bands += [p[:4] + (p[4] + f - first,) for p in q]
    sheet.PER_SPRITE = keep; sheet.frames.append((first, len(sheet.tiles) - first, bands)); fr['MAP'] = [len(sheet.frames) - 1]; print('map', len(bands), 'sprites')
    dot = np.zeros((8, 8), np.uint8); dot[0:5, 0:5] = 1; dot[1:4, 1:4] = 10; fr['DOT'] = [sheet.add(dot, 2, 2)]
    dot = np.zeros((8, 8), np.uint8); dot[0:4, 0:4] = 1; dot[1:3, 1:3] = 8; fr['DOT'].append(sheet.add(dot, 2, 2))
    lamp = Image.new('L', (24, 24), 0); d = ImageDraw.Draw(lamp); d.rectangle([0, 0, 23, 23], fill=1); d.ellipse([3, 3, 20, 20], fill=13)
    off = np.array(lamp); red = off.copy(); red[red == 13] = 10; red[6:10, 7:11] = 9; grn = off.copy(); grn[grn == 13] = 14; grn[6:10, 7:11] = 6
    fr['LAMP'] = [sheet.add(off, 0, 0), sheet.add(red, 0, 0), sheet.add(grn, 0, 0)]

    # planes and fonts share one pool, tile 0 is blank
    pool = [bytes(32)]; ix = {bytes(32): 0}
    mA = dedupe(rp, 0, 0, pool, ix); mB = dedupe(bp, 1, 0, pool, ix); nplane = len(pool)
    mA = np.where(mA & 0x7FF, mA | 0x8000, mA); mB[:, 64:] |= 0x8000              # road and ground hide what is behind a crest
    font = []
    def tl(img): t = pack(img); [font.append(t[y, x].tobytes()) for x in range(t.shape[1]) for y in range(t.shape[0])]
    marks = {}
    for nm, chars, fn in (('FONT8', CH8, lambda c: glyph8(c, 6)), ('FONT8Y', CH8Y, lambda c: glyph8(c, 8)),
                          ('FONT16', CH16, lambda c: glyph16(c, [8] * 9 + [8, 9, 8, 9, 9, 9, 9])),
                          ('FONT16K', CH16K, lambda c: glyph16(c, [8] * 9 + [8, 9, 8, 9, 9, 9, 9], 1)),
                          ('FONT16W', CH16W, lambda c: glyph16(c, [6] * 9 + [6, 7, 6, 7, 7, 7, 7])),
                          ('FONT16L', CH16L, lambda c: glyph16(c, [12] * 3 + [11, 12, 11, 11, 11, 11, 6, 11, 6, 6, 6, 6, 6], 1)),
                          ('FONT8K', CH8K, lambda c: glyph8(c, 7, 1)), ('FONT8H', CH8H, lambda c: glyph8(c, 8, 1))):
        marks[nm] = len(font)
        for c in chars: tl(fn(c))
    marks['BLACK'] = len(font); font.append(b'\x11' * 32)
    marks['KMH'] = len(font); k = Image.new('L', (24, 8), 0); d = ImageDraw.Draw(k)
    for i, c in enumerate('KM/H'):
        for j, row in enumerate(GLYPH[c].split()):
            for q, b in enumerate(row):
                if b == '1': d.point((i * 6 + q, j), fill=6)
    tl(np.array(k))

    tA, tB, tL, tP = ttl; tp = [bytes(32)]; ti = {bytes(32): 0}
    tmB = dedupe(tB, 0, 0, tp, ti); tmB = np.where(tmB & 0x7FF, tmB + ((tL + 1) << 13), 0); tmA = dedupe(tA, 0, 1, tp, ti)
    big = lambda a: a.astype('>u2').tobytes()
    W = lambda n, b: open(RES + n, 'wb').write(b)
    W('plane_tiles.bin', b''.join(pool)); W('road_map.bin', big(mA)); W('back_map.bin', big(mB)); W('font_tiles.bin', b''.join(font))
    W('sheet_tiles.bin', b''.join(sheet.tiles)); W('bike_tiles.bin', b''.join(bikes.tiles))
    W('title_tiles.bin', b''.join(tp)); W('title_a.bin', big(tmA)); W('title_b.bin', big(tmB))

    c = ['/* generated by tools/gen_gfx.py - do not edit */', '#include "gfx_data.h"', '']
    h = ['/* generated by tools/gen_gfx.py - do not edit */', '#ifndef GFX_DATA_H', '#define GFX_DATA_H', '#include <genesis.h>', '',
         'typedef struct { s16 dy; u16 size, tile; s16 dx, dxf; } Piece;   /* SAT order; size is pre-shifted, dxf = dx when h-flipped */',
         'typedef struct { const Piece *p; u16 first, count, n; s16 r, up, dn; } Frame;   /* 16 bytes; r/up/dn = extent for culling */', 'extern const Frame frames[];', 'extern const u16 game_pal[64], title_pal[64];']
    fl = []; piece = []; base = 0
    names = {id(sheet): 'S', id(bikes): 'B'}
    for sh in (sheet, bikes):
        for first, cnt, pcs in sh.frames:
            xs = [int(np.floor(q[0])) for q in pcs]; r_ = max(max(abs(a_), abs(a_ + q[2] * 8)) for a_, q in zip(xs, pcs))
            up = min(int(np.floor(q[1])) for q in pcs); dn = max(int(np.floor(q[1])) + q[3] * 8 for q in pcs)
            fl.append('  { &pieces[%d], %d, %d, %d, %d, %d, %d },' % (len(piece), first >> (sh is bikes), cnt, len(pcs), r_, up, dn))
            for dx, dy, w, hh, t in pcs: piece.append('  { %d, 0x%04X, %d, %d, %d },' % (int(np.floor(dy)), ((w - 1) << 2 | (hh - 1)) << 8, t, int(np.floor(dx)), -int(np.floor(dx)) - w * 8))
    off = {}; bike_names = ('PLAYER', 'RIVAL', 'NEEDLE')
    for n, l in fr.items(): h.append('#define FR_%s %d' % (n, l[0] + (len(sheet.frames) if n in bike_names else 0)))
    base_ = {id(sheet): 0, id(bikes): len(sheet.frames)}
    nb = len(sheet.frames); tab = lambda n, dim, v: ['const %s%s = {' % (n, dim)] + ['  ' + ', '.join(map(str, v[i:i + 24])) + ',' for i in range(0, len(v), 24)] + ['};', '']
    nr, ns = len(T.ROLLS), len(T.Z0); fx = lambda v: [x + nb if x else 0 for x in v]
    c += tab('u16 scen_frame', '[%d]' % (len(SCEN) * 121), [x + nb for row in scen for x in row]) + tab('u16 scen_h', '[]', [round(q[3] * 256) for q in SCEN]) + tab('u8 scen_max', '[]', [q[4] for q in SCEN])
    c += tab('u16 wall_frame', '[%d]' % len(wt), fx(wt)) + tab('u8 wall_pal', '[]', [q[4] for q in T.WALLS]) + tab('u16 wall_lat', '[]', [round(q[2] * 256) for q in T.WALLS]) + tab('s16 wall_slim', '[]', [round(32 * (a_ + b_)) for a_, b_ in zip(T.SLOPES, T.SLOPES[1:])] + [32767]) + tab('u8 wall_len', '[]', [T.length(n, i) for n in range(len(T.WALLS)) for i in range(len(T.Z0))])
    lim = lambda z: [round(256 * (a_ * b_) ** .5) for a_, b_ in zip(z, z[1:])] + [65535]
    c += tab('u16 wall_z', '[]', lim(T.Z0)) + tab('u16 over_z', '[]', lim(T.OVER_Z)) + tab('u16 bridge_z', '[]', lim(T.BRIDGE_Z))
    c += tab('u16 over_frame', '[%d]' % len(ot), fx(ot)) + tab('u16 bridge_frame', '[%d]' % len(bt), fx(bt)) + tab('u16 kerb_frame', '[]', fx(kt)) + tab('u16 kerb_z', '[]', T.KERB_Z + lim([q[0] for q in T.KERB if q[1] == 'rw']) + lim([q[0] for q in T.KERB if q[1] == 'rwrw']))
    kw = lambda i, k: max(-999, round(T.kerb_w(i, k)))
    c += tab('s16 kerb_lim', '[]', [(kw(i, k) + kw(i, k + 1)) // 2 if k < 4 else 9999 for i in range(len(T.KERB)) for k in range(5)]) + tab('u16 wheel_frame', '[]', fx(wheel))
    h += ['#define FR_STREAM %d                    /* frames from here on live in ROM (bike_tiles), first counts pairs of tiles */' % nb, '#define N_STREAM %d' % len(bikes.frames),
          'extern const u16 scen_frame[], scen_h[]; extern const u8 scen_max[];      /* [kind * 121 + height in pixels] */'] + ['#define SC_%s %d' % (q[0], i) for i, q in enumerate(SCEN)]
    h += ['extern const u16 wall_frame[];            /* [kind][slope][size] */', 'extern const u16 wall_lat[], wall_z[]; extern const u8 wall_pal[], wall_len[]; extern const s16 wall_slim[];',
          'extern const u16 over_frame[], over_z[], bridge_frame[], bridge_z[], wheel_frame[], kerb_frame[], kerb_z[]; extern const s16 kerb_lim[];',
          '#define N_WROLL %d' % nr, '#define N_SLOPE %d' % len(T.SLOPES), '#define N_WLOW %d' % T.N_LOW, '#define N_KERB %d' % len(T.KERB), '#define KERB_PAIR %d' % sum(len(q[1]) == 1 for q in T.KERB), '#define KERB_FAR %d' % sum(q[1] != 'rwrw' for q in T.KERB), '#define N_WSIZE %d' % ns, '#define WALL_ODD %d                  /* 1/256 m: low walls 16 m long from here on */' % lim(T.Z0)[T.FAR_LOW - 1], '#define WALL_STAND %d' % (T.STAND + 1), '#define N_OVERZ %d' % len(T.OVER_Z), '#define N_BRIDGEZ %d' % len(T.BRIDGE_Z), '#define N_OVER %d' % len(T.OVER)]
    zz = [1346 * top / (a_ * b_) ** .5 for a_, b_ in zip(rv_px, rv_px[1:])]            # the player is 1346 / 256 m from the camera
    c += ['const u16 rival_z[N_RIVAL_SIZE] = { ' + ', '.join('%d' % z_ for z_ in zz) + ', 65535 };', '']
    h += ['#define N_RIVAL_SIZE %d' % len(rv_px), 'extern const u16 rival_z[N_RIVAL_SIZE];          /* up to what distance each size is used */']
    c += ['static const Piece pieces[] = {'] + piece + ['};', '', 'const Frame frames[] = {'] + fl + ['};', '']
    pal = [int(x, 16) for p_ in PALS for x in p_]
    c += ['const u16 game_pal[64] = { ' + ', '.join('0x%03X' % v for v in pal) + ' };']
    tp_ = pal[:16] + [int(b) << 9 | int(g) << 5 | int(r) << 1 for p_ in tP for r, g, b in [(0, 0, 0), *p_]]
    c += ['const u16 title_pal[64] = { ' + ', '.join('0x%03X' % v for v in tp_) + ' };']
    for n, v in marks.items(): h.append('#define TI_%s %d' % (n, v))
    h += ['#define CH16 "%s"' % CH16, '#define CH8 "%s"' % CH8.replace('"', '\\"'), '#define CH8Y "%s"' % CH8Y.replace('"', '\\"'), '#define CH16L "%s"' % CH16L, '#define CH16K "%s"' % CH16K, '#define CH16W "%s"' % CH16W, '#define CH8K "%s"' % CH8K, '#define CH8H "%s"' % CH8H]
    h += ['#define N_POSE %d                          /* drawings of the player from upright to full lean */' % len(fr['PLAYER'])]
    h += ['#define N_PLANE_TILES %d' % len(pool), '#define N_FONT_TILES %d' % len(font), '#define N_SHEET_TILES %d' % len(sheet.tiles), '#define N_TITLE_TILES %d' % len(tp),
          '#define PLAYER_TILES %d' % max(bikes.frames[i][1] for i in fr['PLAYER']), '#define RIVAL_TILES %d' % max(bikes.frames[i][1] for i in fr['RIVAL']),
          '#define NEEDLE_TILES %d' % max(bikes.frames[i][1] for i in fr['NEEDLE']), '#endif', '']
    open(GEN + '/inc/gfx_data.h', 'w').write('\n'.join(h)); open(GEN + '/src/gfx_data.c', 'w').write('\n'.join(c) + '\n')
    print('plane', nplane, 'font', len(font), 'sheet', len(sheet.tiles), 'title', len(tp), 'bikes', len(bikes.tiles))
    print({n: sum((sheet if n not in bike_names else bikes).frames[i][1] for i in l) for n, l in fr.items()}); print([x for x in h if '_TILES' in x])
    fixed = len(pool) + len(font) + len(sheet.tiles); print('resident', fixed)
    # preview for humans
    if len(sys.argv) > 1:
        pv = np.zeros((640, 1024, 3), np.uint8) + 70; R3 = [B.rgb(p_) for p_ in PALS]
        def blit(im, x, y, p_): v = pv[y:y + im.shape[0], x:x + im.shape[1]]; im = im[:v.shape[0], :v.shape[1]]; v[im > 0] = R3[p_][im][im > 0]
        x = 0
        for i in range(len(fr['PLAYER'])): blit(R[i][0][:, 24:152], x, 0, 2); x += 128
        x = 0
        for t in (0, .19):
            for z in PATCH_Z: im = patch(0, z, t)[0]; blit(im, x, 360, 0); blit(im, x, 390, 1); x += im.shape[1]
        x = 0
        for hh in (56, 40, 28, 20, 14, 8): im = tree(hh)[0]; blit(im, x, 430, 1); x += im.shape[1] + 4
        blit(hill(1), x, 430, 1); blit(hill(2), x + 34, 430, 1); blit(cloud(), x + 70, 430, 1); blit(tach(), x + 140, 430, 0); blit(needle(20), x + 152, 442, 0); blit(course_map(track), x + 210, 430, 0)
        blit(tA[:130, :310], 680, 0, 0); pv[500:640, 0:1024] = 20;  blit(road_plane()[100:200, 300:724], 0, 520, 0)
        Image.fromarray(pv).resize((2048, 1280), 0).save(sys.argv[1])


if __name__ == "__main__": main()
