"""Bike + rider modelled with signed distance functions, ray-marched and
quantised straight to Mega Drive palette indices.  All art is original."""
import numpy as np

BAYER = np.array([[0, 2], [3, 1]]) / 4.0 + 0.125
BLK, TYR, GRY, LGT, WHT = range(1, 6)            # the same in both palettes

# part of the model -> ramp of palette indices from shadow to highlight, one table per livery
BASE = dict(tyre=[BLK, BLK, TYR, TYR, TYR, TYR, TYR, GRY], metal=[TYR, GRY, LGT, WHT], dark=[BLK, TYR, TYR])
W_ = [GRY, LGT, WHT, WHT, WHT]
# palette 2: blue machine; leathers navy / white with a gold and a red band (late 80s Rothmans colours, no lettering)
NVD, NVY, BL1, BL2, SKY, GO1, GO2, RHI, RED, RDK = range(6, 16)
NAVY, BLUE, GOLD, RED_ = [NVD, NVD, NVY, NVY, BL1], [NVY, BL1, BL1, BL2, SKY], [GO1, GO2, GO2, GO2], [RDK, RED, RED, RHI]
LIV = dict(P=dict(BASE, lamp=[RED, RHI], visor=[BLK, NVY], fair=BLUE, fair2=W_, tank=BLUE, stripe=GOLD, hump=NAVY, torso=W_, yoke=NAVY,
                  band1=GOLD, band2=RED_, helmet=W_, helmet2=GOLD, leg=NAVY, seat=NAVY, knee=RED_, shin=NAVY, arm=W_, sleeve=NAVY, glove=NAVY))
# palette 3: red, yellow and green teams share one palette
for n_, d_, m_ in (('RR', 6, 7), ('RY', 8, 9), ('RG', 10, 11)):
    C = [d_, d_, m_, m_, m_]; K = [BLK, TYR, TYR, GRY]
    LIV[n_] = dict(BASE, lamp=[6, 7], visor=[BLK, TYR], fair=C, fair2=W_, tank=C, stripe=W_, hump=K, torso=C, yoke=C, band1=W_, band2=W_,
                   helmet=C, helmet2=W_, leg=K, seat=K, knee=W_, shin=C, arm=C, sleeve=C, glove=K)
MATS = list(LIV['P'])
STEER = -.15                                       # the front wheel turns into the corner with the machine
BIKE, RIDER = 1.14, 1.06
COUNTER = .8                                     # how much of the lean the rider's back makes up for
WIDE = 1.2                                       # everything is this much wider than life: arcade proportions
CAMZ, CAMY = 2.1, 1.1                            # close behind the rear tyre: strong perspective, big wheel, small rider


def cap(p, a, b, r0, r1=None):
    a, b = np.array(a, float), np.array(b, float)
    r1 = r0 if r1 is None else r1
    pa, ba = p - a, b - a
    h = np.clip((pa @ ba) / (ba @ ba), 0, 1)
    return np.linalg.norm(pa - h[..., None] * ba, axis=-1) - (r0 + (r1 - r0) * h)


def band(p, a, b, r0, r1, h0, h1, fat=.007):
    """the part h0..h1 of a capsule as a slightly raised ring: stripes and colour splits"""
    a, b = np.array(a, float), np.array(b, float); n = np.linalg.norm(b - a); t = (p - a) @ (b - a) / n
    return np.maximum(cap(p, a, b, r0, r1) - fat, np.abs(t - (h0 + h1) / 2 * n) - (h1 - h0) / 2 * n)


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


def scene(p, hang, tuck, steer=0.0, side=0.0, up=0.0):
    """hang: 0..1 how far the rider hangs off to -x (left), steer: front wheel angle,
    side: 0..1 how far the machine is seen from the side,
    up: angle by which the rider sits up against the lean"""
    L = []
    add = lambda m, d: L.append((MATS.index(m), d))
    # --- machine, BIKE times life size
    world = p; p = p / BIKE
    add('tyre', wheel(p, (0, .36, 0), .36, .15, .125))
    add('metal', wheel(p, (0, .36, 0), .17, .155, .02))
    q = p - np.array([0, .31, 1.40 + .18 * side])
    c, s_ = np.cos(steer), np.sin(steer)
    q = np.stack([q[..., 0] * c - q[..., 2] * s_, q[..., 1], q[..., 0] * s_ + q[..., 2] * c], -1)
    add('tyre', wheel(q, (0, 0, 0), .31, .07, .06)); add('metal', wheel(q, (0, 0, 0), .20, .085, .02))
    for s in (-1, 1):
        add('metal', cap(p, (s * .165, .36, .0), (s * .15, .48, .55), .035))
        add('metal', cap(p, (s * .215, .62, -.12), (s * .16, .42, .55), .062, .05))
        add('dark', cap(p, (s * .215, .625, -.19), (s * .215, .625, -.13), .045))
        add('metal', cap(p, (s * .12, .95, .95), (s * .27, .97, .92), .022))
    add('dark', box(p, (0, .62, .30), (.11, .16, .2), .04))
    add('fair', box(p, (0, .66, .95), (.25, .27, .42), .12))
    add('stripe', box(p, (0, .53, .95), (.252, .022, .40), .02))
    add('fair2', box(p, (0, .40, .9), (.23, .11, .38), .07))
    add('tank', box(p, (0, .86, .72), (.20, .09, .28), .07))
    add('fair', box(p, (0, 1.02, .16), (.165, .08, .34), .06, -.30))
    add('stripe', box(p, (0, .955, .15), (.171, .020, .32), .012, -.30))
    add('fair', box(p, (0, 1.11, .08), (.12, .045, .22), .04, -.30))
    add('fair2', box(p, (0, 1.045, -.17), (.14, .07, .035), .03, -.2))
    for s in (-1, 1):
        add('metal', wheel(np.stack([p[..., 2] + .20, p[..., 1] - 1.025, p[..., 0] - s * .068], -1), (0, 0, 0), .045, .035, .015))
        add('dark', ell(p, (s * .068, 1.025, -.225), (.032, .032, .02)))
    add('dark', box(p, (0, .86, .20), (.14, .09, .26), .04)); add('dark', box(p, (0, .62, .55), (.17, .20, .2), .05))
    add('lamp', box(p, (0, 1.095, -.20), (.05, .018, .03), .01, -.2))
    add('fair', box(p, (0, 1.02, 1.30), (.20, .14, .18), .09))
    L = [(a, d * BIKE) for a, d in L]
    # --- rider, RIDER times life size, sitting at the same spot of the bigger machine
    seat = np.array([0, 1.05, .15]); p = (world - seat * BIKE) / RIDER + seat; n0 = len(L)
    at = lambda *q_: (np.array(q_) - seat) * BIKE / RIDER + seat              # a point of the machine in the rider's units
    hx = -.30 * hang
    hip = np.array([hx, 1.13 - .05 * hang, .24]); sh = np.array([hx * 1.45, 1.45 - .02 * hang - .06 * tuck, .66])
    lift_ = lambda q_: hip + np.array([(q_ - hip)[0] * np.cos(up) + (q_ - hip)[1] * np.sin(up), (q_ - hip)[1] * np.cos(up) - (q_ - hip)[0] * np.sin(up), (q_ - hip)[2]])
    sh = lift_(sh)
    ta, tb = hip + [0, .03, .02], sh + [0, -.02, 0]
    add('torso', cap(p, ta, tb, .215, .23))
    add('band1', band(p, ta, tb, .215, .23, .30, .42)); add('band2', band(p, ta, tb, .215, .23, .42, .56)); add('yoke', band(p, ta, tb, .215, .23, .56, 1.6))
    add('seat', cap(p, hip + [0, -.01, -.03], hip + [0, .02, .06], .205))
    add('hump', ell(p, sh + [0, .06, -.10], (.10, .13, .12)))
    head = sh + [-.05 * hang + .10 * np.sin(up), .25, .10]
    add('helmet', ell(p, head, (.15, .175, .17)))
    add('helmet2', ell(p, head + [0, .035, -.012], (.04, .16, .175)))
    add('visor', ell(p, head + [0, -.02, .06], (.157, .06, .13)))
    for s in (-1, 1):
        inn = hang if s < 0 else 0.0
        knee = np.array([s * (.29 + .20 * inn) + hx * .4, .86 - .12 * inn, .56 - .10 * inn])
        foot = at(s * .235, .50, .16)
        add('leg', cap(p, hip + [s * .11, -.05, .02], knee, .135, .10))
        add('knee', ell(p, knee + [s * .035, 0, -.005], (.07, .085, .085)))
        add('shin', cap(p, knee, foot + [0, .06, 0], .09, .07))
        add('band2', band(p, knee, foot + [0, .06, 0], .09, .07, .45, .62)); add('band1', band(p, knee, foot + [0, .06, 0], .09, .07, .62, .75))
        add('dark', cap(p, foot + [0, .02, -.05], foot + [0, -.04, .16], .06))
        a0 = sh + [s * .17, .02, 0]; hand = at(s * .25, 1.0, .88); el = (a0 + hand) / 2 + [s * (.11 if s < 0 else .11 - .06 * hang), -.10, -.06]
        add('arm', cap(p, a0, el, .11, .085))
        add('sleeve', band(p, a0, el, .11, .085, -1, .45)); add('band2', band(p, a0, el, .11, .085, .45, .62)); add('band1', band(p, a0, el, .11, .085, .62, .76))
        add('arm', cap(p, el, hand, .08, .06))
        add('glove', ell(p, hand, (.055, .05, .06)))
    L = L[:n0] + [(a, d * RIDER) for a, d in L[n0:]]
    m = np.array([a for a, _ in L]); d = np.stack([b for _, b in L], -1)
    return d, m


def render(w, h, scale, lean=0.0, hang=0.0, ss=3, foot=5, shadow=True, yaw=0.0, cx=None, liv=('P',)):
    """-> one uint8 (h, w) of palette indices per livery; yaw > 0 points the nose at -x (into the lean); the tyre contact is at (cx, h-foot)"""
    cx = w / 2 if cx is None else cx
    W, H = w * ss, h * ss
    cam = np.array([0, CAMY, -CAMZ]); f = scale * ss * CAMZ
    ys, xs = np.mgrid[0:H, 0:W]
    dx = (xs + .5 - cx * ss) / f
    dy = -(ys + .5 - (H - foot * ss)) / f - CAMY / CAMZ
    D = np.stack([dx, dy, np.ones_like(dx)], -1)
    D /= np.linalg.norm(D, axis=-1, keepdims=True)
    c, s = np.cos(lean), np.sin(lean)           # positive lean = falls to -x
    cy, sy = np.cos(yaw), -np.sin(yaw)

    def tobike(P):
        x, y, z = P[..., 0], P[..., 1], P[..., 2]
        x, z = x * cy - z * sy, x * sy + z * cy
        # roll around the tyre edge so that the bike rests on the ground
        px = -.10 * np.sin(lean)
        x = x - px * 0
        # stand on the lowest point of the leaning tyre (rounded section, half width a, radius b)
        a, b = .125 * BIKE * WIDE, .125 * BIKE; y = y + b * c - .025 * BIKE * WIDE * abs(s) - np.hypot(a * s, b * c)
        return np.stack([(x * c + y * s) / WIDE, -x * s + y * c, z], -1)

    def dist(P):
        d, m = scene(tobike(P), hang, hang, STEER * yaw, abs(np.sin(yaw)), lean * COUNTER)
        return d, m

    O = np.broadcast_to(cam, D.shape).reshape(-1, 3); DD = D.reshape(-1, 3)
    t = np.full(len(DD), CAMZ - 1.2); alive = np.arange(len(DD)); hit = np.zeros(len(DD), bool); mat = np.zeros(len(DD), int)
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
    cov = hitg.reshape(h, ss, w, ss).mean((1, 3))
    cnt = np.stack([((matg == i) & hitg).reshape(h, ss, w, ss).sum((1, 3)) for i in range(len(MATS))])
    best = cnt.argmax(0)
    lb = np.where((matg == np.repeat(np.repeat(best, ss, 0), ss, 1)) & hitg, lum, 0).reshape(h, ss, w, ss).sum((1, 3)) / np.maximum(cnt.max(0), 1)
    yy, xx = np.mgrid[0:h, 0:w]
    res = []
    for name in liv:
        out = np.zeros((h, w), np.uint8)
        for i, mname in enumerate(MATS):
            r = LIV[name][mname]; sel = (best == i) & (cov >= .45)
            lv = lb * len(r) + (BAYER[yy % 2, xx % 2] - .5) * .55
            out[sel] = np.array(r)[np.clip(lv.astype(int), 0, len(r) - 1)][sel]
        # dark crease where depth jumps
        dep = np.where(hitg, tg, 9).reshape(h, ss, w, ss).min((1, 3)); inside = out > 0
        if scale > 24:
            for ax, sh in ((0, 1), (0, -1), (1, 1), (1, -1)):
                nb = np.roll(dep, sh, ax); jump = inside & np.roll(inside, sh, ax) & (dep - nb > .13)
                out[jump] = np.where(np.isin(out[jump], (TYR, BLK)), BLK, BLK)
        if shadow:
            gy = h - foot + max(1, scale * .015) + (xx - cx) * np.tan(lean) * .22; sd = abs(s); rx = scale * (.36 + .40 * abs(s)); ry = max(1.0, scale * .055)
            cxs = cx - s * scale * .45
            e2 = ((xx - cxs) / rx) ** 2 + ((yy - gy) / ry) ** 2 <= 1
            out[e2 & (out == 0)] = BLK
        res.append(out)
    return res


PAL_PLAYER = ['000', '000', '222', '666', 'AAA', 'EEE', '400', '822', 'C40', 'E82', 'EC6', '08A', '2CE', '44E', '00E', '008']
PAL_RIVAL = ['000', '000', '222', '666', 'AAA', 'EEE', '008', '02E', '08C', '0EE', '060', '0C2', '622', '48E', 'EEE', '888']


def rgb(p):  # MD "BGR" hex strings
    return np.array([[int(c[2], 16) * 17, int(c[1], 16) * 17, int(c[0], 16) * 17] for c in p], np.uint8)
