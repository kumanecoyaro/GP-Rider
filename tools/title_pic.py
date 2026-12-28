"""Title screen: art/title_photo.jpg (a real race photograph, CC BY 2.0, credit in README) -> 320x224 in three 15-colour palettes.
Names, sponsors and numbers are painted out and the machine and leathers get the game's colours."""
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
D = os.path.dirname(os.path.abspath(__file__)) + '/../art/title_photo.jpg'
OX, OY, K = 150, 30, .5                                # the polygons below are in 2x crop coordinates


def picture():
    im = Image.open(D).convert('RGB'); a = np.asarray(im).astype(float); H, W = a.shape[:2]
    def mask(poly, soft=1.2):
        m = Image.new('L', (W, H), 0); ImageDraw.Draw(m).polygon([(OX + x * K, OY + y * K) for x, y in poly], fill=255)
        return np.asarray(m.filter(ImageFilter.GaussianBlur(soft))).astype(float)[..., None] / 255
    def blur(q, r): return np.stack([np.asarray(Image.fromarray(q[..., i].clip(0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r))) for i in range(3)], -1).astype(float)
    # leathers: white, gold, red bands across the back, following the folds with the light of the photo
    def paint(poly, col, lo, hi, tex=.45):
        """flat colour, lit from lo (shadow side) to hi along the polygon, with a little of the photo's own shading left"""
        nonlocal a
        m = mask(poly); l = blur(a, 14).mean(-1, keepdims=True); fine = a.mean(-1, keepdims=True) - blur(a, 5).mean(-1, keepdims=True)
        q = l[m[..., 0] > .5]; g = np.clip((l - q.min()) / (np.ptp(q) + 1), 0, 1) * (hi - lo) + lo
        a = a * (1 - m) + (np.array(col, float) * g + fine * tex * .3) * m
    WHT, GLD, RED, NAV = (245, 246, 250), (250, 176, 30), (214, 26, 24), (30, 44, 140)
    # across the back from the seat to the shoulders
    P0, P1 = [(560, 565), (820, 400)], [(300, 330), (560, 180)]              # line at the belt, line at the shoulders (left edge, right edge)
    def strip(s, e):
        lerp = lambda t, i: tuple(P0[i][j] + (P1[i][j] - P0[i][j]) * t for j in (0, 1))
        return [lerp(s, 0), lerp(e, 0), lerp(e, 1), lerp(s, 1)]
    paint([(560, 565), (640, 590), (740, 560), (800, 500), (825, 410), (770, 380), (600, 500)], NAV, .55, 1.25)
    paint([(355, 385), (520, 318), (650, 262), (745, 350), (775, 385), (600, 522), (530, 440), (440, 396)], WHT, .62, 1.0)
    paint([(355, 385), (520, 318), (650, 262), (690, 300), (560, 372), (470, 410), (440, 396)], GLD, .70, 1.05)
    paint([(355, 385), (357, 330), (420, 318), (520, 318), (600, 262), (640, 250), (668, 278), (540, 346), (440, 392)], RED, .70, 1.05)
    paint([(350, 250), (455, 155), (520, 200), (550, 285), (510, 328)], NAV, .45, 1.05)                    # hump
    paint([(445, 625), (520, 612), (640, 612), (665, 640), (640, 665), (540, 680), (455, 690)], NAV, .5, 1.0)     # thigh
    paint([(455, 625), (520, 612), (512, 684), (455, 690)], GLD, .7, 1.0); paint([(520, 612), (575, 612), (565, 678), (512, 684)], RED, .7, 1.0)
    paint([(890, 445), (1010, 432), (1010, 500), (930, 545), (885, 548)], (34, 62, 190), .55, .95)           # number on the tail
    paint([(965, 345), (1000, 305), (1080, 318), (1090, 345), (1020, 362)], (90, 130, 235), .9, 1.1)
    paint([(855, 735), (945, 765), (940, 800), (850, 770)], (60, 60, 66), .7, 1.0); paint([(950, 775), (1060, 790), (1050, 808), (950, 795)], (70, 70, 76), .7, 1.0)
    paint([(300, 525), (355, 530), (352, 590), (300, 590)], WHT, .45, .95)                                   # glove
    paint([(425, 465), (475, 478), (470, 500), (425, 490)], NAV, .5, .8)
    # helmet: white with a gold stripe, dark visor
    he = [(205, 140), (225, 90), (275, 58), (335, 48), (385, 68), (420, 120), (425, 175), (405, 210), (350, 255), (318, 290), (290, 290), (262, 262), (290, 190), (225, 172)]
    paint(he, WHT, .60, 1.0, .1)
    paint([(262, 66), (300, 52), (352, 95), (392, 150), (412, 205), (385, 226), (350, 170), (310, 115)], GLD, .75, 1.05, .1)
    paint([(212, 170), (292, 185), (285, 215), (262, 262), (240, 250), (215, 205)], (26, 34, 62), .5, 1.3)
    # more contrast and colour; scale and place
    a = np.clip((a / 255 - .5) * 1.12 + .5, 0, 1) * 255; g = a.mean(-1, keepdims=True); a = np.clip(g + (a - g) * 1.25, 0, 255)
    g = a.mean(-1, keepdims=True); flat = np.clip((np.ptp(a, axis=-1, keepdims=True) - 45) / 25, 0, 1); a = g + (a - g) * flat     # asphalt and tyres pure grey
    s = .32; w, h = round(W * s), round(H * s); q = np.asarray(Image.fromarray(a.astype(np.uint8)).resize((w, h), Image.LANCZOS)).astype(float)
    bx, by = 32, 60                                                      # where the photo's top left corner goes
    # the photo is a little small for the screen: carry the asphalt on by mirroring it
    ys = np.arange(224) - by; xs = np.arange(320) - bx; top = 13
    ys = np.where(ys < top, 2 * top - ys, ys); xs = np.where(xs < 0, -xs, xs); xs = np.where(xs >= w, 2 * w - 2 - xs, xs)
    road = q[12 + (np.arange(224) * 7 % 5)][:, xs]                    # rows without the machine
    out = q[np.minimum(ys, h - 1)][:, xs]; m = np.arange(224) < by + top; out[m] = road[m]
    yy = np.arange(224)[:, None, None]
    out *= np.clip(.30 + .70 * yy / 96., 0, 1); out *= np.clip((221 - yy) / 34., 0, 1)       # dark behind the logo and the menu
    return np.asarray(Image.fromarray(out.clip(0, 255).astype(np.uint8)).filter(ImageFilter.UnsharpMask(1, 90, 2)))


def palettes(im, npal=3, it=14, seed=5):
    H, W = im.shape[:2]; f = im.astype(float) / 255 * 7; T = f.reshape(H // 8, 8, W // 8, 8, 3).transpose(0, 2, 1, 3, 4).reshape(-1, 64, 3)
    wgt = np.array([.9, 1.2, .7]); r = np.random.default_rng(seed)
    def fit(px, n, cen=None):
        px = px[r.permutation(len(px))[:6000]]
        if cen is None: cen = px[r.permutation(len(px))[:1]]; 
        while len(cen) < n: d = (((px[:, None] - cen[None]) * wgt) ** 2).sum(-1).min(1); cen = np.vstack([cen, px[r.choice(len(px), p=d / d.sum())] if d.sum() > 0 else px[:1]])
        for _ in range(6):
            k = (((px[:, None] - cen[None]) * wgt) ** 2).sum(-1).argmin(1)
            for i in range(n):
                if (k == i).any(): cen[i] = px[k == i].mean(0)
        return cen
    sat = T.max(-1) - T.min(-1); key = (T[..., 2] - T[..., 0]).mean(1); lab = np.where(key > 1.0, 1, np.where((T[..., 0] - T[..., 2]).max(1) > 2.5, 2, 0)) % npal
    cen = [None] * npal; err = lambda P: (((T[:, :, None] - P[None, None]) * wgt) ** 2).sum(-1).min(-1).sum(-1)
    for _ in range(it):
        cen = [fit(T[lab == i].reshape(-1, 3) if (lab == i).any() else T.reshape(-1, 3), 15, cen[i]) for i in range(npal)]
        lab = np.stack([err(np.round(c)) for c in cen]).argmin(0)
    P = [np.clip(np.round(c), 0, 7) for c in cen]
    P = [np.vstack([p[np.sort(np.unique(p, axis=0, return_index=True)[1])], np.zeros((15, 3))])[:15] for p in P]
    B = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16 + 1 / 32 - .5
    idx = np.zeros((H, W), np.uint8); lab = lab.reshape(H // 8, W // 8)
    for y in range(H // 8):
        for x in range(W // 8):
            c = f[y * 8:y * 8 + 8, x * 8:x * 8 + 8] + np.tile(B, (2, 2))[..., None] * .55
            idx[y * 8:y * 8 + 8, x * 8:x * 8 + 8] = 1 + (((c[:, :, None] - P[lab[y, x]][None, None]) * wgt) ** 2).sum(-1).argmin(-1)
    return idx, lab, P


if __name__ == '__main__':
    import sys
    im = picture(); idx, lab, P = palettes(im); o = np.stack([np.vstack([[[0, 0, 0]], p]) for p in P])[np.repeat(np.repeat(lab, 8, 0), 8, 1), idx] / 7 * 255
    Image.fromarray(np.vstack([im, o.astype(np.uint8)])).resize((960, 1344), 0).save(sys.argv[1])
