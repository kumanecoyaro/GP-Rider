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
    c[m] = w; c[m & (f < .30)] = s; c[m & (f < .12) & (d < .12)] = dk; c[(v >= 0) & (v < .05)] = dk


def fence(u, v, d, c, top, col, lo=1.0, step=4.0):
    c[(v > lo) & (v < top) & (u % step < np.maximum(.14, d * 1.2))] = col
    n = 3 if d.min() < .06 else 2
    for k in range(1, n + 1):
        h = lo + (top - lo) * k / n; c[(abs(v - h) < np.maximum(.03, d * .28)) & (c == 0)] = col


def barrier(u, v, d, c):
    m = (v >= 0) & (v < 1.1); k = np.floor(u / 2).astype(int) % 4
    for i, q in enumerate((13, 6, 4, 6)): c[m & (k == i)] = q
    c[m & (v < .1)] = 12


def bushes(u, v, d, c, h, base=0, seed=1):
    x = u; top = h * (.72 + .14 * np.sin(x * 2 * np.pi / 8 + seed) + .10 * np.sin(x * 2 * np.pi * 3 / 8 + 2 * seed) + .05 * np.sin(x * 2 * np.pi * 5 / 8))
    m = (v >= base) & (v < top) & (c == 0); g = np.maximum(d, .28); r = _hash(np.floor(u / g) % 40, np.floor(v / g), seed); l = v / h + (r - .5) * .8
    c[m] = 5; c[m & (l > .62)] = 3; c[m & (l > .85)] = 4; c[m & (l < .22)] = 12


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
def t_hill(u, v, d, c): rail(u, v, d, c, 6, 7, 5); bushes(u, v, d, c, 4.6)
def t_bank(u, v, d, c):
    rail(u, v, d, c, 6, 7, 5); m = (v >= 0) & (v < 2.4) & (c == 0); r = _hash(np.floor(u / np.maximum(d, .3)) % 40, np.floor(v / np.maximum(d, .2)), 5)
    c[m] = 4; c[m & (r > .72)] = 14; c[m & (r < .22)] = 3; c[m & (v > 2.25)] = 3
def t_boards(u, v, d, c):
    barrier(u, v, d, c); m = (v > 1.9) & (v < 4.6) & (u % 4 > .25); k = np.floor(u / 4).astype(int) % 2; uu = u % 4
    for i, (bg, fg, s) in enumerate(((6, 11, 'GO!'), (13, 6, 'OIL'))): q = m & (k == i); c[q] = bg; c[q & text(uu - .8, v - 2.5, s, 1.5) & (d < .4)] = fg
    c[(v > 1.0) & (v < 1.95) & ((u % 4 - .8) % 2.4 < np.maximum(.15, d))] = 12; bushes(u, v, d, c, 2.6, 1.1, 3)
def t_woods(u, v, d, c): barrier(u, v, d, c); bushes(u, v, d, c, 5.5, 0, 2)
def t_stand(u, v, d, c):
    rail(u, v, d, c); m = (v >= 1.05) & (v < 1.5); c[m] = 3
    m = (v >= 1.5) & (v < 4.6); g = np.maximum(d, .42); r = _hash(np.floor(u / g), np.floor(v / np.maximum(d, .5)), 3); row = ((v - 1.5) % .5) < .16
    c[m] = 7; c[m & (r > .42)] = 6; c[m & (r > .80)] = 12; c[m & (r > .88)] = 10; c[m & (r > .95)] = 13; c[m & row & (d < .3)] = 3; c[m & (u % 8 < .5)] = 5
    m = (v >= 4.6) & (v < 5.6); c[m] = 13; c[m & (u % 8 < .4)] = 3
    m = (v >= 5.6) & (v < 6.3); c[m] = 7; c[m & (v > 6.05)] = 6; c[m & (v < 5.75)] = 5
def t_pits(u, v, d, c):
    ads(u, v, d, c, ((12, 6, 'TURBO'), (13, 8, 'RIDE'))); m = (v >= 1.15) & (v < 2.4); c[m] = 6; q = m & (u % 4 > .5) & (v < 2.2); c[q] = 13
    m = (v >= 2.4) & (v < 3.5); c[m] = 10; c[m & text(7.3 - u % 8, v - 2.6, 'SUZUKA', .75) & (d < .3)] = 6
    m = (v >= 3.5) & (v < 5.0); c[m] = 5; c[m & (u % 2 < .3)] = 3; c[m & (v < 3.8)] = 7; r = _hash(np.floor(u / .5), 9); c[m & (v < 4.4) & (v > 3.8) & (r > .6)] = 11
    m = (v >= 5.0) & (v < 5.9); c[m] = 3; c[m & (v > 5.6)] = 6; c[m & (v < 5.2)] = 13
def t_seats(u, v, d, c):
    """open stand with coloured seats and a hoarding in front"""
    m = (v >= 0) & (v < 1.2); c[m] = 13; c[m & text(u % 8 - 1.2, v - .3, 'SPEED', .7) & (d < .3)] = 6; c[m & (u % 8 > 5.5)] = 10
    m = (v >= 1.2) & (v < 4.6); g = np.maximum(d, .45); r = _hash(np.floor(u / g), np.floor(v / np.maximum(d, .5)), 8); red = np.floor(u / 4).astype(int) % 2 == 0
    c[m] = 6; c[m & red] = 10; c[m & (r > .72)] = 3; c[m & (r > .9)] = 12; c[m & (((v - 1.2) % .5) < .14) & (d < .3)] = 3; c[m & (u % 4 < .35)] = 7
    fence(u, v, d, c, 5.8, 5, 4.6, 4.0)


#        name       texture     from the centre line (m), height, palette, seen from the front too (outside of corners)
WALLS = [('RAIL', t_rail, 10.5, 1.1, 0, 1), ('RAILF', t_railf, 10.5, 3.1, 0, 1), ('ADS', t_ads, 10.5, 1.2, 0, 0), ('BARRIER', t_barrier, 12, 1.1, 1, 1),
         ('BARRIERF', t_barrierf, 12, 3.3, 1, 1), ('HILL', t_hill, 11, 5.1, 1, 1), ('BANK', t_bank, 11, 2.5, 1, 1), ('BOARDS', t_boards, 12, 4.7, 1, 1), ('WOODS', t_woods, 12, 6.1, 1, 1),
         ('STAND', t_stand, 14.5, 6.4, 0, 0), ('PITS', t_pits, 15, 6.0, 0, 0), ('SEATS', t_seats, 14, 5.9, 0, 1)]
# a piece is 8 m long, from 24 m on also 16 m.  Side view for three distances from the camera sideways, and one for a wall coming across
Z0 = [8 * 1.26 ** i for i in range(10)]
SLOTS = [(z, 8.) for z in Z0[:7]] + [(z, 16.) for z in Z0[5:]]
SIDE = [(5., 0.), (10., 0.), (16., 0.), (0., -.6)]        # (X at the near end, dX/dz)


def width(slot, k):
    """how far the piece reaches towards the middle of the screen"""
    z, L = SLOTS[slot]; X, m = SIDE[k]; return F * (X / z - (X + m * L) / (z + L))


def down(a):
    """SS x SS samples -> the colour most of them have, nothing if fewer than half are covered"""
    H, W = a.shape[0] // SS, a.shape[1] // SS; q = a.reshape(H, SS, W, SS).transpose(0, 2, 1, 3).reshape(H, W, -1)
    n = np.stack([(q == c).sum(-1) for c in range(16)], -1); o = n[..., 1:].argmax(-1) + 1; o[n[..., 0] * 2 > SS * SS] = 0
    return o.astype(np.uint8)


def crop(o, ax, ay):
    if not o.any(): o[int(ay), int(ax)] = 6
    ys, xs = np.nonzero(o); y0, x0 = ys.min(), xs.min(); return o[y0:ys.max() + 1, x0:xs.max() + 1], ax - x0, ay - y0


def wall(n, slot, j, k):
    """piece of wall n on the right hand side; anchor = foot of its near end.  A little longer than it is, so that the next
    one always starts behind it.  None = never on the screen"""
    name, tex, lat, top, pal, front = WALLS[n]; z, L = SLOTS[slot]; X0, m = SIDE[k]; t = np.tan(np.radians(ROLLS[j]))
    if (k == 3 and not front) or (k == 0 and lat >= 14): return None
    e = L * 1.05 + z * .03; pr = lambda X, y, zz: (X * F / zz + (CAMH - y) * F / zz * t, (CAMH - y) * F / zz - X * F / zz * t)
    q = np.array([pr(X0 + m * l, y, z + l) for l in (0, e) for y in (0, top)]); x0, y0 = np.floor(q.min(0)) - 1; x1, y1 = np.ceil(q.max(0)) + 1; sx, sy = pr(X0, 0, z)
    x1 = min(x1, 190 + (sx if k == 3 else 0)); y0 = max(y0, -100); y1 = min(y1, 130)
    if x1 - x0 < 3 or y1 - y0 < 2: return None
    W, H = int(x1 - x0), int(y1 - y0); y, x = np.mgrid[0:H * SS, 0:W * SS]; x = (x + .5) / SS + x0; y = (y + .5) / SS + y0
    X = (x - y * t) / (1 + t * t) / F; Y = (y + x * t) / (1 + t * t) / F; den = np.where(abs(X - m) < 1e-3, 1e-3, X - m); zz = (X0 - m * z) / den; u = zz - z; ok = (u >= 0) & (u < e)
    zz = np.where(ok, zz, z); v = CAMH - Y * zz; d = np.maximum(zz / F, np.minimum(9., abs(zz / den) / F) * .5)
    c = np.zeros(x.shape, np.uint8); tex(np.where(ok, u, 0.), np.where(ok, v, -9.), d, c); c[~ok] = 0; o = down(c)
    if not o.any(): return None
    return crop(o, sx - x0, sy - y0)


# ---- kerbs as in the arcade game: bars lying across, red and white in turn every 4 m, a pair in one drawing, far away two
KERB = [(4.9 * 1.24 ** i, 'w') for i in range(4)] + [(5.2 * 1.25 ** i, 'rw') for i in range(8)] + [(16.5 * 1.25 ** i, 'rwrw') for i in range(8)]
KERB_C = [-6., 0., 5., 10., 16.]                          # how far from the camera sideways, that is how much the others are set in


def kerb_w(i, k):
    """from the first bar to where the next drawing starts"""
    z, s = KERB[i]; return F * KERB_C[k] * (1 / z - 1 / (z + 4 * len(s)))


def kerb(i, j, k):
    """right hand side; anchor = inner foot of the first bar, at the edge of the road"""
    z, s = KERB[i]; t = np.tan(np.radians(ROLLS[j])); W, H = 560, 260; ax, ay = 280, 190; y, x = np.mgrid[0:H * SS, 0:W * SS]; x = (x + .5) / SS - ax; y = (y + .5) / SS - ay
    if s == 'w' and k: return None
    Y0 = CAMH * F / z; c = np.zeros(x.shape, np.uint8)
    for n in range(len(s) - 1, -1, -1):
        zz = z + 4 * n; hi, lo = (7, 6) if s[n] == 'r' else (5, 4); dx = F * KERB_C[k] * (1 / zz - 1 / z)
        Y1 = CAMH * F / zz; px = x - dx - (Y1 - Y0) * t; py = y - (Y1 - Y0) + dx * t; u = (px - py * t) / (1 + t * t); v = -(py + px * t) / (1 + t * t)
        top = Y1 - (CAMH - .26) * F / (zz + 1.0); w = 1.6 * F / zz; r = min(top * .45, .3 * F / zz)
        a = np.clip(np.minimum(u, w - u), -9, r); b = np.clip(np.minimum(v, top - v), -9, r); m = (a >= 0) & (b >= 0) & ((r - a) ** 2 + (r - b) ** 2 <= r * r)
        c[m] = hi; c[m & (v < .2 * F / zz)] = lo
    if KERB_C[k] > 0: c[x > 330 - KERB_C[k] * F / z] = 0      # out of the picture
    return crop(down(c), ax, ay) if c.any() else None


# ---- across the road.  drawn whole from 26 m on, nearer as a row of plain slices 32 pixels wide
OVER = [('GATE', 6, 13, 'SUZUKA CIRCUIT', 5.6, 1.9, 11), ('ARCH', 13, 6, 'SUZUKA', 5.4, 2.0, 11), ('BLUE', 12, 6, 'BLUE SKY', 5.4, 1.7, 11), ('YELLOW', 8, 13, 'TURBO', 5.4, 1.5, 11)]        # bridge = the next number
OVER_Z = [26 * 1.17 ** i for i in range(9)]


def gantry(k, i, deg):
    name, bg, fg, s, lo, h, half = OVER[k]; z = OVER_Z[i]; t = np.tan(np.radians(deg)); W, H = 320, 224; ax, ay = 160, 150; Y0 = CAMH * F / z
    y, x = np.mgrid[0:H * SS, 0:W * SS]; x = (x + .5) / SS - ax + Y0 * t; y = (y + .5) / SS - ay + Y0; X = (x - y * t) / (1 + t * t) * z / F; v = CAMH - (y + x * t) / (1 + t * t) * z / F
    c = np.zeros(x.shape, np.uint8); d = z / F; p = np.maximum(.35, d * .8)
    c[(abs(abs(X) - half) < p) & (v >= 0) & (v < lo + h)] = 3 if bg != 13 else 13
    m = (abs(X) < half + p) & (v >= lo) & (v < lo + h); c[m] = bg; c[m & ((v < lo + d) | (v > lo + h - d))] = 5 if bg != 13 else 3
    th = h * .62; w = len(s) * 6 * th / 7; c[m & text(X + w / 2, v - lo - h * .2, s, th)] = fg
    return crop(down(c), ax, ay)


SLICE_Z = [12, 14, 17, 21]                               # nearer than the whole pictures; the bridge uses slices at any distance
BRIDGE_Z = [12, 14, 17, 21, 26, 32, 40, 50, 64, 82]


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
