"""Bike + rider modelled with signed distance functions, ray-marched and
quantised straight to Mega Drive palette indices.  All art is original."""
import numpy as np

# shared palette indices (PAL2 = player / red, PAL3 = rival / purple)
BLK, TYR, GRY, LGT, WHT, SDK, SUT, ORG, YDK, YEL, NVY, BLU, SKY, STL = range(1, 15)
BAYER = np.array([[0, 2], [3, 1]]) / 4.0 + 0.125

# material -> ramp of palette indices from shadow to highlight
RAMP = dict(
    tyre=[BLK, BLK, BLK, TYR, GRY], metal=[TYR, GRY, LGT, WHT], dark=[BLK, TYR, TYR],
    white=[GRY, LGT, WHT, WHT, WHT], red=[SDK, SDK, SUT, SUT, ORG], yellow=[YDK, YEL, YEL, YEL],
    navy=[BLK, NVY, NVY, BLU], blue=[NVY, BLU, BLU, SKY], visor=[BLK, NVY], lamp=[SUT, ORG])
MATS = list(RAMP)


def cap(p, a, b, r0, r1=None):
    a, b = np.array(a, float), np.array(b, float)
    r1 = r0 if r1 is None else r1
    pa, ba = p - a, b - a
    h = np.clip((pa @ ba) / (ba @ ba), 0, 1)
    return np.linalg.norm(pa - h[..., None] * ba, axis=-1) - (r0 + (r1 - r0) * h)


def box(p, c, s, r, pitch=0.0):
    q = p - np.array(c, float)
    if pitch:
        cs, sn = np.cos(pitch), np.sin(pitch)
        q = np.stack([q[..., 0], q[..., 1] * cs - q[..., 2] * sn, q[..., 1] * sn + q[..., 2] * cs], -1)
    q = np.abs(q) - (np.array(s, float) - r)
    return np.linalg.norm(np.maximum(q, 0), axis=-1) + np.minimum(q.max(-1), 0) - r


def ell(p, c, s):
    q = (p - np.array(c, float)) / np.array(s, float)
    k = np.linalg.norm(q, axis=-1)
    return (k - 1) * min(s)


def wheel(p, c, R, w, r):
    q = p - np.array(c, float)
    d = np.stack([np.hypot(q[..., 1], q[..., 2]) - (R - r), np.abs(q[..., 0]) - (w - r)], -1)
    return np.linalg.norm(np.maximum(d, 0), axis=-1) + np.minimum(d.max(-1), 0) - r


def scene(p, hang, tuck):
    """hang: 0..1 how far the rider hangs off to -x (left)"""
    L = []
    add = lambda m, d: L.append((MATS.index(m), d))
    # --- machine
    add('tyre', wheel(p, (0, .33, 0), .33, .125, .10))
    add('metal', wheel(p, (0, .33, 0), .17, .14, .02))
    add('tyre', wheel(p, (0, .31, 1.40), .31, .07, .06))
    for s in (-1, 1):
        add('metal', cap(p, (s * .165, .36, .0), (s * .15, .48, .55), .035))
        add('metal', cap(p, (s * .215, .62, -.12), (s * .16, .42, .55), .062, .05))
        add('dark', cap(p, (s * .215, .625, -.19), (s * .215, .625, -.13), .045))
        add('metal', cap(p, (s * .12, .95, .95), (s * .37, .98, .92), .022))
    add('dark', box(p, (0, .62, .30), (.11, .16, .2), .04))
    add('red', box(p, (0, .62, .95), (.25, .30, .42), .12))
    add('white', box(p, (0, .40, .9), (.22, .10, .36), .07))
    add('yellow', box(p, (0, .86, .72), (.20, .09, .28), .07))
    add('red', box(p, (0, .90, .16), (.145, .075, .30), .05, -.22))
    add('yellow', box(p, (0, .985, .08), (.125, .045, .20), .035, -.22))
    add('white', box(p, (0, .885, -.115), (.10, .055, .03), .02, -.2))
    add('lamp', box(p, (0, .80, -.05), (.055, .022, .05), .015))
    add('red', box(p, (0, 1.02, 1.30), (.20, .14, .18), .09))
    # --- rider
    hx = -.21 * hang
    hip = np.array([hx, 1.04, .22]); sh = np.array([hx * 1.45, 1.36 - .06 * tuck, .66])
    add('white', cap(p, hip + [0, .03, .02], sh + [0, -.02, 0], .185, .20))
    add('red', cap(p, hip + [0, -.01, -.03], hip + [0, .02, .06], .175))
    add('blue', ell(p, sh + [0, .06, -.10], (.10, .13, .12)))          # hump
    head = sh + [hx * .25, .16, .17]
    add('white', ell(p, head, (.135, .15, .155)))
    add('red', ell(p, head + [0, .035, -.012], (.05, .135, .16)))
    add('visor', ell(p, head + [0, -.02, .06], (.142, .055, .12)))
    for s in (-1, 1):
        inn = hang if s < 0 else 0.0
        knee = np.array([s * (.29 + .30 * inn) + hx * .5, .84 - .20 * inn, .56 - .05 * inn])
        foot = np.array([s * .235, .50, .16])
        add('navy' if s < 0 else 'navy', cap(p, hip + [s * .11, -.05, .02], knee, .115, .085))
        add('red', ell(p, knee + [s * .035, 0, -.005], (.07, .085, .085)))
        add('white', cap(p, knee, foot + [0, .06, 0], .075, .06))
        add('dark', cap(p, foot + [0, .02, -.05], foot + [0, -.04, .16], .06))
        el = sh + np.array([s * .32 + hx * .15, -.23, .12]); hand = np.array([s * .32, 1.0, .90])
        add('white', cap(p, sh + [s * .16, .02, 0], el, .092, .07))
        add('red', cap(p, sh + [s * .17, .05, 0], sh + [s * .23, -.05, .03], .098, .09))
        add('white', cap(p, el, hand, .065, .05))
        add('dark', ell(p, hand, (.055, .05, .06)))
    m = np.array([a for a, _ in L]); d = np.stack([b for _, b in L], -1)
    return d, m


def render(w, h, scale, lean=0.0, hang=0.0, ss=3, foot=5, shadow=True, yaw=0.0, cx=None):
    """-> uint8 (h, w) of palette indices; the tyre contact is at (cx, h-foot)"""
    cx = w / 2 if cx is None else cx
    W, H = w * ss, h * ss
    cam = np.array([0, 1.45, -4.2]); f = scale * ss * 4.2
    ys, xs = np.mgrid[0:H, 0:W]
    dx = (xs + .5 - cx * ss) / f
    dy = -(ys + .5 - (H - foot * ss)) / f - 1.45 / 4.2
    D = np.stack([dx, dy, np.ones_like(dx)], -1)
    D /= np.linalg.norm(D, axis=-1, keepdims=True)
    c, s = np.cos(lean), np.sin(lean)           # positive lean = falls to -x
    cy, sy = np.cos(yaw), np.sin(yaw)

    def tobike(P):
        x, y, z = P[..., 0], P[..., 1], P[..., 2]
        x, z = x * cy - z * sy, x * sy + z * cy
        # roll around the tyre edge so that the bike rests on the ground
        px = -.10 * np.sin(lean)
        x = x - px * 0
        return np.stack([x * c + y * s, -x * s + y * c + .02 * abs(s), z], -1)

    def dist(P):
        d, m = scene(tobike(P), hang, hang)
        return d, m

    O = np.broadcast_to(cam, D.shape).reshape(-1, 3); DD = D.reshape(-1, 3)
    t = np.full(len(DD), 2.4); alive = np.arange(len(DD)); hit = np.zeros(len(DD), bool); mat = np.zeros(len(DD), int)
    for _ in range(70):
        P = O[alive] + DD[alive] * t[alive, None]
        d, m = dist(P); k = d.argmin(-1); dm = d[np.arange(len(k)), k]
        t[alive] += dm * .85
        done = dm < .002
        hit[alive[done]] = True; mat[alive[done]] = m[k[done]]
        alive = alive[~done & (t[alive] < 7)]
        if not len(alive): break
    P = O + DD * t[:, None]; idx = np.flatnonzero(hit)
    N = np.zeros((len(DD), 3)); e = .004
    for a in range(3):
        o = np.zeros(3); o[a] = e
        N[idx, a] = dist(P[idx] + o)[0].min(-1) - dist(P[idx] - o)[0].min(-1)
    N[idx] /= np.linalg.norm(N[idx], axis=-1, keepdims=True) + 1e-9
    Ldir = np.array([-.38, .72, -.58]); Ldir /= np.linalg.norm(Ldir)
    lam = np.clip(N @ Ldir, 0, 1); hv = Ldir + [0, 0, -1]; hv /= np.linalg.norm(hv)
    lum = .10 + .78 * lam + .35 * np.clip(N @ hv, 0, 1) ** 18
    # cheap occlusion
    ao = np.ones(len(DD)); q = dist(P[idx] + N[idx] * .07)[0].min(-1); ao[idx] = np.clip(.45 + q / .07 * .55, .3, 1)
    lum = np.clip(lum * ao, 0, .999).reshape(H, W); matg = mat.reshape(H, W); hitg = hit.reshape(H, W); tg = t.reshape(H, W)
    # to output pixels: majority material, mean luminance, small bayer dither
    out = np.zeros((h, w), np.uint8)
    cov = hitg.reshape(h, ss, w, ss).mean((1, 3))
    cnt = np.stack([((matg == i) & hitg).reshape(h, ss, w, ss).sum((1, 3)) for i in range(len(MATS))])
    best = cnt.argmax(0)
    lb = np.where((matg == np.repeat(np.repeat(best, ss, 0), ss, 1)) & hitg, lum, 0).reshape(h, ss, w, ss).sum((1, 3)) / np.maximum(cnt.max(0), 1)
    yy, xx = np.mgrid[0:h, 0:w]
    for i, mname in enumerate(MATS):
        r = RAMP[mname]; sel = (best == i) & (cov >= .45)
        lv = lb * len(r) + (BAYER[yy % 2, xx % 2] - .5) * .55
        out[sel] = np.array(r)[np.clip(lv.astype(int), 0, len(r) - 1)][sel]
    # dark crease where depth jumps
    dep = np.where(hitg, tg, 9).reshape(h, ss, w, ss).min((1, 3)); inside = out > 0
    if scale > 24:
        for ax, sh in ((0, 1), (0, -1), (1, 1), (1, -1)):
            nb = np.roll(dep, sh, ax); jump = inside & np.roll(inside, sh, ax) & (dep - nb > .13)
            out[jump] = np.where(np.isin(out[jump], (TYR, BLK)), BLK, NVY if False else BLK)
    if shadow:
        gy = h - foot + max(1, scale * .015); rx = scale * (.36 + .30 * abs(s)); ry = max(1.0, scale * .055)
        cxs = cx - s * scale * .38
        e2 = ((xx - cxs) / rx) ** 2 + ((yy - gy) / ry) ** 2 <= 1
        out[e2 & (out == 0)] = BLK
    return out


PAL_PLAYER = ['000', '000', '222', '666', 'AAA', 'EEE', '008', '00E', '04E', '08A', '0CE', '600', 'C20', 'EA4', '00E', '008']
PAL_RIVAL = ['000', '000', '222', '666', 'AAA', 'EEE', '406', '80A', 'A4C', '08A', '0CE', '204', '60C', 'A6E', 'EEE', '888']


def rgb(p):  # MD "BGR" hex strings
    return np.array([[int(c[2], 16) * 17, int(c[1], 16) * 17, int(c[0], 16) * 17] for c in p], np.uint8)
