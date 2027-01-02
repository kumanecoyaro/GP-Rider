"""What stands beside the track, seen from the saddle: guard rails, fences, barriers, stands, pits, gantries, the bridge.
Everything is ray-cast from a texture in metres, for a number of distances and camera rolls; the game picks the nearest one."""
import numpy as np
F, CAMH = 256.0, 2.3
ROLLS = [-24, -12, 0, 12, 24]                    # degrees; the picture leans at most 23.6
SS = 3

from font57 import G as GL


# letters: the pictures show the right hand side, where a line runs towards the camera; ADS and PITS stand there, BOARDS and SEATS (mirrored) on the left
def _hash(*a):
    h = 17
    for v in a: h = (h * 1000003) ^ (np.asarray(v).astype(np.int64) * 2654435761 + 0x9E37)
    return ((h >> 7) & 0xFFFF) / 65536.0


def text(u, v, s, h):
    """is (u, v) on a letter?  s runs along u, h = letter height; u, v from the lower left corner"""
    c = h / 7; i = np.floor(u / c).astype(int); j = 6 - np.floor(v / c).astype(int); k = i // 6; r = np.zeros(u.shape, bool)
    for n, ch in enumerate(s):
        if ch not in GL: continue
        g = np.array([[b == '1' for b in row] for row in GL[ch].split()]); m = (k == n) & (i % 6 < 5) & (j >= 0) & (j < 7) & (u >= 0)
        r[m] = g[np.clip(j[m], 0, len(g) - 1), np.clip(i[m] % 6, 0, g.shape[1] - 1)]
    return r


# ---- textures: u = metres along, v = height, d = metres per pixel there -> colour index (0 = nothing)
def rail(u, v, d, c, w=6, s=7, dk=3):
    """three corrugated white beams"""
    m = (v >= 0) & (v < 1.05); f = (v % .35) / .35
    c[m] = w; c[m & (f < .30)] = s; c[m & (u % 8 > 8 - np.maximum(.25, d * 2.0 * SQUEEZE))] = s; c[m & (f < .12) & (d < .12)] = dk; c[(v >= 0) & (v < .05)] = dk


SQUEEZE = 1.0                                    # how much shorter than high a metre along the road looks, there


def fence(u, v, d, c, top, col, lo=1.0, step=4.0):
    c[(v > lo) & (v < top) & (u % step < np.maximum(.14, d * 1.1 * SQUEEZE))] = col
    n = 3 if d.min() < .06 else 2
    for k in range(1, n + 1):
        h = lo + (top - lo) * k / n; c[(abs(v - h) < np.maximum(.03, d * .28)) & (c == 0)] = col


def barrier(u, v, d, c):
    m = (v >= 0) & (v < 1.1); k = np.floor(u / 2).astype(int) % 4
    for i, q in enumerate((13, 6, 4, 6)): c[m & (k == i)] = q
    c[m & (v < .1)] = 12


TREE = (12, 5, 3, 8)                             # shadow, leaves, in the light, trunk


def tree(x, v, d, c, r, h, fir, n):
    """one whole tree that faces the rider.  x from its middle, v height"""
    x = x / r; g = np.maximum(d, .22); e = (_hash(np.floor(x * r / g), np.floor(v / g), 7 + n) - .5) * .22; t = np.clip(v / h, 0, 1.2)
    if fir: q = abs(x) - np.where(t < .12, 0, (1 - t) * (.72 + .42 * ((-t * 4.5) % 1))) + e * .3
    else: a = h - r * .95; y = np.where(v > a, (v - a) / (r * .95), (v - a) / max(a - .9, .5)); q = x * x + y * y - 1 + e * 1.6
    k = (v > .6) & (q < 0) & (abs(x) <= 1); s = _hash(np.floor(x * r / g), np.floor(v / g), 31 + n) * .5 + t * .55 - x * .22
    c[(v >= 0) & (v <= .5 * h) & (abs(x * r) < np.maximum(.16, d * .6)) & (q >= 0)] = TREE[3]
    c[k] = TREE[1]; c[k & (s > .58)] = TREE[2]; c[k & (s > .86)] = 4; c[k & (s < .34)] = TREE[0]


def t_rail(u, v, d, c): rail(u, v, d, c)
def t_railf(u, v, d, c): rail(u, v, d, c); fence(u, v, d, c, 3.0, 5)
def ads(u, v, d, c, l):
    m = (v >= 0) & (v < 1.15); k = np.floor(u / 4).astype(int) % 2; uu = u % 4
    for i, (bg, fg, s) in enumerate(l):
        q = m & (k == i); c[q] = bg; c[q & text(3.65 - uu, v - .22, s, .72 if len(s) < 5 else .7) & (d < .3)] = fg
    c[m & (v > 1.07)] = 6; c[m & (uu < d)] = 13
def t_ads(u, v, d, c): ads(u, v, d, c, ((13, 6, 'MEGA'), (6, 10, 'APEX')))
def t_barrier(u, v, d, c): barrier(u, v, d, c)
def t_barrierf(u, v, d, c): barrier(u, v, d, c); fence(u, v, d, c, 3.2, 12)
def t_green(u, v, d, c): rail(u, v, d, c, 6, 7, 5)
def t_pits(u, v, d, c):
    ads(u, v, d, c, ((12, 6, 'TURBO'), (13, 8, 'RIDE'))); m = (v >= 1.15) & (v < 2.4); c[m] = 6; q = m & (u % 4 > .5) & (v < 2.2); c[q] = 13
    m = (v >= 2.4) & (v < 3.5); c[m] = 10; c[m & text(7.3 - u % 8, v - 2.6, 'SUZUKA', .75) & (d < .3)] = 6
    m = (v >= 3.5) & (v < 5.0); c[m] = 5; c[m & (u % 2 < .3)] = 3; c[m & (v < 3.8)] = 7; r = _hash(np.floor(u / .5), 9); c[m & (v < 4.4) & (v > 3.8) & (r > .6)] = 11
    m = (v >= 5.0) & (v < 5.9); c[m] = 3; c[m & (v > 5.6)] = 6; c[m & (v < 5.2)] = 13


# They stand along the road, so they are drawn that way: a strip running away towards the vanishing point, anchored at its FAR end.  What is
# nearer than that leaves the picture at the side within a moment, so there are no big drawings: the largest one is simply moved on.
# The strips are cut across and joined: each is a little longer than needed, the nearer one covers the rest.  What tells the drawings of
# one size apart is only how steeply the foot runs on the screen, whatever the reason (the camera leans, we are close to it, a bend).
# Upright things stay nearly upright then: a building turned by the whole 24 degrees seems to fall over.
SLOPES = [-.28, -.12, .03, .18, .34, .52, .74, 1.05]; LEAN = .22
LEN = [50, 44, 42, 32]                                     # pixels
#        name       texture    from the centre line (m), height, palette, the largest drawing is the one for this distance
WALLS = [('RAIL', t_rail, 10.5, 1.1, 0, 17), ('RAILF', t_railf, 10.5, 2.9, 0, 33), ('ADS', t_ads, 10.5, 1.2, 0, 17), ('BARRIER', t_barrier, 12, 1.1, 1, 17),
         ('BARRIERF', t_barrierf, 12, 2.9, 1, 33), ('HILL', t_green, 11, 4.3, 1, 33), ('BANK', t_green, 11, 2.5, 1, 33), ('BOARDS', t_barrier, 12, 4.5, 1, 33), ('WOODS', t_barrier, 12, 5.0, 1, 33),
         ('BOARDS2', t_barrier, 12, 4.5, 1, 33), ('STAND', None, 14.5, 6.4, 0, 33), ('PITS', None, 15, 6.0, 0, 33), ('SEATS', None, 14, 5.9, 0, 33)]
N_LOW = 5; STAND = 10                                      # the first ones come every 8 m, the others 16 m long; stands and buildings from here on
WALLS += [('END',) + WALLS[q][1:] for q in (10, 11, 12)]
ENDS = {10: 13, 11: 14, 12: 15}                            # the first block of a row, with its end wall
ALT = [9 if q == 7 else q for q in range(len(WALLS))]      # what stands between two of them
Z0 = [21 * 1.58 ** (i / 2) for i in range(7)] + [120, 190]; FAR_LOW = 3        # low ones, from this size on: 16 m as well
#          along the road (m), half width, height, 1 = fir
TREES = {'HILL': ((1.6, 1.4, 3.6, 0), (4.6, 1.6, 4.3, 0), (7.8, 1.4, 3.5, 0), (10.6, 1.6, 4.2, 0), (13.8, 1.4, 3.7, 0)), 'BANK': ((1.8, 1.6, 2.1, 0), (5.2, 1.7, 2.4, 0), (8.8, 1.6, 2.1, 0), (12.4, 1.8, 2.4, 0)),
         'WOODS': ((1.3, 1.0, 4.4, 1), (4.0, 1.4, 4.0, 0), (6.6, 1.0, 5.0, 1), (10.0, 1.5, 4.2, 0), (13.4, 1.0, 4.7, 1))}
SIGN = {'BOARDS': (6, 11, 'GO!'), 'BOARDS2': (13, 6, 'OIL')}


def down(a):
    """SS x SS samples -> the colour most of them have, nothing if fewer than half are covered"""
    H, W = a.shape[0] // SS, a.shape[1] // SS; q = a.reshape(H, SS, W, SS).transpose(0, 2, 1, 3).reshape(H, W, -1)
    n = np.stack([(q == c).sum(-1) for c in range(16)], -1); o = n[..., 1:].argmax(-1) + 1; o[n[..., 0] * 2 > SS * SS] = 0
    return o.astype(np.uint8)


def crop(o, ax, ay):
    if not o.any(): o[int(ay), int(ax)] = 6
    ys, xs = np.nonzero(o); y0, x0 = ys.min(), xs.min(); return o[y0:ys.max() + 1, x0:xs.max() + 1], ax - x0, ay - y0


# Stands are not panels: the seats climb away from the track.  A block 16 m long, seen from the middle of the road: a hoarding along
# the front, the slope full of people, the wall at the near end.  The pits are a box in the same way
#         height of the front, how steep, width, texture of the front, of the slope, of the end
def crowd(u, w, d, c, seats):
    g = np.maximum(d, .5); r = _hash(np.floor(u / g), np.floor(w / np.maximum(d, .55)), 3)
    if seats: c[:] = 6; c[np.floor(u / 4).astype(int) % 2 == 0] = 10; c[r > .70] = 3; c[r > .90] = 12
    else: c[:] = 7; c[r > .40] = 6; c[r > .66] = 10; c[r > .78] = 12; c[r > .86] = 13; c[r > .93] = 3
    c[(w % 1.1 < .22) & (d < .22)] = 3; c[abs(u % 8 - 4) < .35] = 7                        # steps between the rows, gangways


def hoarding(u, v, d, c, l):
    c[:] = 6
    for i, (bg, t) in enumerate(l): m = (np.floor(u / 4).astype(int) % len(l) == i) & (v > .15) & (v < 1.45); c[m] = bg; c[m & text(u % 4 - .3, v - .4, t, .8) & (d < .3)] = 6        # on the left hand side only, so mirrored


BLOCK = {'STAND': (1.6, .85, 4.2, lambda *a: hoarding(*a, ((13, 'MEGA'), (10, 'APEX'))), lambda *a: crowd(*a, 0)), 'SEATS': (1.6, .75, 4., lambda *a: hoarding(*a, ((13, ''), (12, ''))), lambda *a: crowd(*a, 1)),
         'PITS': (5.2, 0, 6., lambda u, v, d, c: t_pits(u, v, d, c), None)}


def size(n, i):
    """the drawing really used for distance i"""
    low = n < N_LOW or i < 7 and n >= STAND                  # trees and boards have all the sizes, so that they grow evenly; the last two are for things just coming up
    i = max(i, min(range(7), key=lambda k: abs(Z0[k] - WALLS[n][5])))
    return min(i + i % 2, 6) if low else i


def length(n, i):
    k = size(n, i); return LEN[k // 2] if n < N_LOW else ((56, 56, 56, 55, 54, 34, 32, 24, 16) if n >= STAND else (50, 50, 50, 48, 48, 32, 32, 24, 16))[k]


def wall(n, i, j):
    """right hand side, slope j; anchor = foot of the far end"""
    global SQUEEZE
    name, tex, X0, top, pal, zmin = WALLS[n]; z = Z0[size(n, i)]; closed = name == 'END'; xf, yf, S0 = X0 * F / z, CAMH * F / z, CAMH / X0
    zn = X0 * F / (xf + length(n, i))                                                                        # where it ends this side
    if closed: zn = max(zn, z - 16.5); name = WALLS[{v: k for k, v in ENDS.items()}[n]][0]
    xn = X0 * F / zn; x0, y0, W, H = -60, -130, 330, 300; S = SLOPES[j]; l = LEAN * (S - S0)                   # big enough for everything
    y, x = np.mgrid[0:H * SS, 0:W * SS]; x = (x + .5) / SS + x0; y = (y + .5) / SS + y0
    q = (x - xf - l * (yf - y)) / (1 + l * S); px = xf + q; py = y - q * (S - S0); dx = px / F; dy = py / F; c = np.zeros(x.shape, np.uint8)
    def put(m, tx, u, v, d):
        if m.any(): b = np.zeros(int(m.sum()), np.uint8); tx(u[m], v[m], d[m], b); c[m] = np.where(b, b, c[m])
    zz = X0 / np.maximum(dx, 1e-4); along = (zz >= zn) & (zz < z)
    if name in BLOCK:
        h, sl, wd, ft, st = BLOCK[name]; un = z - 16.5 if closed else 0
        if st:
            den = dy + sl * dx; den = np.where(abs(den) < 1e-5, 1e-5, den); zs = (CAMH - h + sl * X0) / den; w = dx * zs - X0
            put((zs >= zn) & (zs < z) & (w >= 0) & (w < wd) & (px < xn + 10), st, zs - un, w, np.clip(zs, 1, z) / F * 1.5)
        v = CAMH - dy * zz; put(along & (v >= 0) & (v < h), ft, zz - un, v, zz / F * 1.3)
        if closed and zn <= un + 2:
            w = dx * zn - X0; v = CAMH - dy * zn; hh = h + sl * w; m = (w >= 0) & (w < min(wd, 3.4)) & (v >= 0) & (v < hh); c[m] = 7; c[m & (v > hh - .3)] = 6; c[m & (v < hh - .3) & (v % 1.2 < .15)] = 3
    else:
        for k, (u, r, h, fir) in enumerate(TREES.get(name, ())):                                             # the far ones first
            zt = z - u - .3; X = X0 + 1.2
            if (X + r) * F / zt > xn + 4: continue                                                           # whole trees only
            x_, v = px * zt / F - X, CAMH - dy * zt; m = (abs(x_) <= r) & (v >= 0) & (v < h * 1.05); put(m, lambda a, b, d, o: tree(a, b, d, o, r, h, fir, k), x_, v, np.full(x.shape, zt / F))
        if name in SIGN:                                                                                     # turned half way towards the rider
            bg, fg, txt = SIGN[name]; C_, S_, wd = .80, .60, 3.7; zb = z - 2.5; q = (dx * zb - X0 - .3) / (C_ + dx * S_); zs = zb - q * S_; v = CAMH - dy * zs; m = (q >= 0) & (q < wd) & (zs > 1)
            a = m & (v > 1.0) & (v < 1.95) & (abs(abs(q - wd / 2) - 1.1) < np.maximum(.12, zs / F * .7)); c[a] = 12
            a = m & (v >= 1.9) & (v < 4.4); c[a] = bg; c[a & text(wd - q - .55, v - 2.45, txt, 1.35)] = fg
        v = CAMH - dy * zz; SQUEEZE = (z + zn) / 2 / X0; put(along & (v >= 0) & (v < top), tex, zz - z + 32, v, zz / F)
    return crop(down(c), xf - x0, yf - y0)


# ---- kerbs as in the arcade game: bars lying across, red and white in turn every 4 m, a pair in one drawing, far away two
# Never wider than the machine: nearer than that the same ones are moved on, one by one
# Close by each bar is a drawing and goes exactly where it belongs; further away two or four of them are one drawing, set back from each
# other as perspective wants it.  The size depends on the distance and on nothing else, so none is larger than the one in front of it;
# which way and how steeply they are set back has drawings of its own, for bends, hills and crests
KERB_NEAR = [6.6, 8.6, 11.2, 14.6]
KERB = [(z, c) for c in ('r', 'w') for z in KERB_NEAR] + [(13. * 1.28 ** i, 'rw') for i in range(3)] + [(26. * 1.36 ** i, 'rwrw') for i in range(4)]
KERB_Z = [0] * (2 * len(KERB_NEAR))                 # which of the single ones
KERB_W = 1.25
KERB_C = [-6., -3., -1., 1., 3., 5., 7., 9.5, 12.5, 17., 24., 34.]     # how far from the camera sideways
KERB_UP = [.2, 1., 1.8]                         # how much they climb, 1 = on the level


def kerb_step(i, j):
    """where the next drawing starts is this times (-sideways, height of the camera) on the screen, with the camera upright"""
    z, s = KERB[i]; return F * (1 / z - 1 / (z + 4 * len(s))) * (1 + np.tan(np.radians(ROLLS[j])) ** 2)


def kerb(i, j, k, up):
    """right hand side; anchor = inner foot of the first bar, at the edge of the road"""
    z, s = KERB[i]; t = np.tan(np.radians(ROLLS[j])); W, H, ax, ay = (560, 260, 280, 190) if z < 20 else (320, 170, 160, 120)
    if len(s) == 1 and (k or up != KERB_UP[0]): return None
    y, x = np.mgrid[0:H * SS, 0:W * SS]; x = (x + .5) / SS - ax; y = (y + .5) / SS - ay; Y0 = CAMH * F / z; c = np.zeros(x.shape, np.uint8)
    for n in range(len(s) - 1, -1, -1):
        zz = z + 4 * n; hi, lo = (7, 6) if s[n] == 'r' else (5, 4); dx = F * KERB_C[k] * (1 / zz - 1 / z)
        Y1 = CAMH * F / zz; dy = (Y1 - Y0) * up; px = x - dx - dy * t; py = y - dy + dx * t; u = (px - py * t) / (1 + t * t); v = -(py + px * t) / (1 + t * t)
        top = Y1 - (CAMH - .26) * F / (zz + 1.0); w = KERB_W * F / zz; r = min(top * .45, .3 * F / zz)
        a = np.clip(np.minimum(u, w - u), -9, r); b = np.clip(np.minimum(v, top - v), -9, r); m = (a >= 0) & (b >= 0) & ((r - a) ** 2 + (r - b) ** 2 <= r * r)
        c[m] = hi; c[m & (v < .2 * F / zz)] = lo
    return crop(down(c), ax, ay) if c.any() else None


# ---- across the road.  drawn whole from 26 m on, nearer as a row of plain slices 32 pixels wide
OVER = [('GATE', 6, 13, 'SUZUKA CIRCUIT', 5.6, 1.9, 11), ('ARCH', 13, 6, 'SUZUKA', 5.4, 2.0, 11), ('BLUE', 12, 6, 'BLUE SKY', 5.4, 1.7, 11), ('YELLOW', 8, 13, 'TURBO', 5.4, 1.5, 11)]        # bridge = the next number
OVER_Z = [27 * 1.3 ** i for i in range(9)]


def gantry(k, i, deg):
    name, bg, fg, s, lo, h, half = OVER[k]; z = OVER_Z[i]; t = np.tan(np.radians(deg)); W, H = 320, 224; ax, ay = 160, 150; Y0 = CAMH * F / z
    y, x = np.mgrid[0:H * SS, 0:W * SS]; x = (x + .5) / SS - ax + Y0 * t; y = (y + .5) / SS - ay + Y0; X = (x - y * t) / (1 + t * t) * z / F; v = CAMH - (y + x * t) / (1 + t * t) * z / F
    c = np.zeros(x.shape, np.uint8); d = z / F; p = np.maximum(.35, d * .8)
    c[(abs(abs(X) - half) < p) & (v >= 0) & (v < lo + h)] = 3 if bg != 13 else 13
    m = (abs(X) < half + p) & (v >= lo) & (v < lo + h); c[m] = bg; c[m & ((v < lo + d) | (v > lo + h - d))] = 5 if bg != 13 else 3
    th = h * .62; w = len(s) * 6 * th / 7; c[m & text(X + w / 2, v - lo - h * .2, s, th)] = fg
    return crop(down(c), ax, ay)


SLICE_Z = [12, 14, 17, 21]                               # nearer than the whole pictures; the bridge uses slices at any distance
BRIDGE_Z = [13, 17, 22, 29, 38, 50, 66, 86]


def slice_(kind, z, deg):
    """32 pixels of a beam, sloping with the roll; anchor = (left, height of the eye there)"""
    if kind < len(OVER): name, bg, fg, s, lo, h, half = OVER[kind]
    else: bg, lo, h = 13, 5.0, 2.4
    t = np.tan(np.radians(deg)); W, H = 32, 224; ay = 180
    y, x = np.mgrid[0:H * SS, 0:W * SS]; x = (x + .5) / SS; y = (y + .5) / SS - ay; v = -(y + x * t) * z / F + CAMH; c = np.zeros(x.shape, np.uint8); m = (v >= lo) & (v < lo + h); c[m] = bg
    c[m & (v < lo + .25)] = 3 if bg == 13 else 5; c[m & (v > lo + h - .2)] = 5 if bg != 13 else 7
    if kind == len(OVER): c[m & (v > lo + 1.3)] = 3; c[m & (v > lo + 2.2)] = 7
    o = down(c); return o, 0, ay


def wheel(r=30):
    """the ferris wheel of the amusement park"""
    S_ = 4; n = 2 * r + 4; y, x = np.mgrid[0:(n + 8) * S_, 0:n * S_]; x = (x + .5) / S_ - n / 2; y = (y + .5) / S_ - n / 2; q = np.hypot(x, y); a = np.arctan2(y, x)
    c = np.zeros(x.shape, np.uint8); c[(abs(q - r + 2) < .75) | (abs(q - r + 6) < .5)] = 6; k = (a / (2 * np.pi) * 12) % 1; c[(q < r - 2) & (np.minimum(k, 1 - k) * 2 * np.pi / 12 * q < .45)] = 7
    k = (a / (2 * np.pi) * 24) % 1; g = (np.hypot((np.minimum(k, 1 - k)) * 2 * np.pi / 24 * q, q - r) < 1.5); c[g] = 13; c[(y > 0) & (abs(abs(x) - y * .42) < 1.0)] = 13; c[q < 4] = 13
    H, W = c.shape[0] // S_, c.shape[1] // S_; b = c.reshape(H, S_, W, S_).transpose(0, 2, 1, 3).reshape(H, W, -1); cnt = np.stack([(b == i).sum(-1) for i in range(16)], -1); o = cnt[..., 1:].argmax(-1) + 1; o[cnt[..., 0] > 9] = 0
    return o.astype(np.uint8), n / 2, H - 1


def pole(h):
    """light mast"""
    w = max(4, h // 5); o = np.zeros((h, w), np.uint8); o[:, w // 2:w // 2 + max(1, h // 40)] = 12; o[0:max(1, h // 40), :w // 2 + 1] = 5; return o


def tower():
    """scoring tower"""
    o = np.zeros((160, 48), np.uint8); o[:, 18:30] = 1; o[::8, 14:34] = 12; o[6:60, 4:44] = 1; o[10:56, 8:40] = 12
    for k in range(5): o[13 + k * 9:18 + k * 9, 12:36] = 13 if k == 0 else 6; o[13 + k * 9:18 + k * 9, 18::7] = 12
    return o


def hut():
    """marshals' post"""
    o = np.zeros((48, 56), np.uint8); o[6:48, 4:52] = 6; o[0:7, 0:56] = 7; o[14:28, 10:46] = 12; o[14:28, 27:29] = 6; o[40:48, 4:52] = 15; o[0:2] = 15; return o


def marker():
    """100 m to the corner"""
    o = np.zeros((72, 60), np.uint8); o[36:, 8:12] = 12; o[36:, 48:52] = 12; o[0:38] = 1; o[2:36, 2:58] = 6; y, x = np.mgrid[0:72, 0:60]; o[text(x - 4, 31 - y, '100', 23)] = 1; return o
