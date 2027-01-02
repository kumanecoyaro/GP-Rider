#!/usr/bin/env python3
"""The motorcycles from drawn sheets -> player.png, rival.png and riders.json, which gen_gfx.py reads.

  python3 tools/import_riders.py player.jpg rival.jpg start.jpg

Player: two rows (hair down / hair up) of seven leans on plain grey.  The right half mirrors the left one and the machine is the same
in both rows, so four leans are kept, the machine once, the second row only where the hair is.  With that one the grooves of the
rear tyre are moved on by half a step, so that it seems to turn.
Rival: one row of seven on light grey, kept in every size it is shown in.  The blue and red of its machine become green
as well; the game repaints the green in red and yellow.
Start: one picture on light grey, one foot on the ground, waiting for the lights."""
import json, os, sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as N

HERE = os.path.dirname(os.path.abspath(__file__))
TOP, H, ROW = 186, 198, 300                                    # first row; the second one is ROW further down
CELLS = [(614, 730, 672), (438, 574, 506), (238, 402, 320), (10, 224, 117)]     # upright .. full lean: from, to, middle
SCALE = 76 / 180.                                              # upright 76 pixels tall
PAL = ['000', '222', '444', '888', 'AAA', 'EEE', '66C', '8EE', '4CE', '08C', 'E62', 'C40', '820', '22E', '00A']      # BGR: greys, hair, blue, red

# rival
TOP_R, H_R = 212, 240; CELLS_R = [(686, 807, 746), (488, 636, 562), (267, 445, 356), (1, 235, 117)]
LAMPS = [(724, 324, 767, 350), (534, 324, 586, 363), (336, 326, 388, 364), (156, 328, 196, 368)]          # tail lights: left, top, right, bottom
SCALE_R = .4; SIZES = [round(50 * (6 / 50) ** (i / 9)) for i in range(10)]     # the first is as large as the player, for machines right beside him
PAL_R = ['000', '222', '444', 'AAA', 'EEE', '008', '02E', '062', '0E8', '666', '888', 'E62', '820']      # the blue is only there to be found and changed
# 4 to 7 are the kerbs' as well, 8 and 9 (yellow) come in between
IS_HAIR = np.array([p in ('8EE', '4CE', '08C') for p in PAL])


def tone(c):
    """for comparing colours: what colour it is counts for more than how bright it is"""
    l = c @ np.array([.3, .59, .11]); return np.stack([l, 1.3 * (c[..., 0] - l), 1.0 * (c[..., 2] - l)], -1)


def cut(a, grey):
    """-> how much of each pixel is not background"""
    far = np.abs(a - grey).max(2); bg = far < 22; l, n = N.label(bg); edge = np.unique(np.r_[l[0], l[-1], l[:, 0], l[:, -1]])
    out = np.isin(l, edge[edge > 0])
    for i in range(1, n + 1):                                  # holes between arm and machine
        if (l == i).sum() > 30 and far[l == i].mean() < 9: out |= l == i
    if grey > 200: out |= N.binary_dilation(out, iterations=2) & (a.min(2) > 110)      # light fringe
    return ~out


def small(a, on, scale=SCALE):
    h, w = max(1, round(a.shape[0] * scale)), max(1, round(a.shape[1] * scale)); k = 8; ys = ((np.arange(h * k) + .5) / (h * k) * a.shape[0]).astype(int); xs = ((np.arange(w * k) + .5) / (w * k) * a.shape[1]).astype(int)
    f = lambda q: q[ys][:, xs].reshape(h, k, w, k, -1).mean((1, 3)); c = f(on[..., None].astype(float)); q = f(a * on[..., None]) / np.maximum(c, 1e-6)
    b = np.stack([N.gaussian_filter(q[..., i] * c[..., 0], .9) for i in range(3)], 2) / np.maximum(N.gaussian_filter(c[..., 0], .9), 1e-6)[..., None]
    return np.clip(q + .45 * (q - b), 0, 255), c[..., 0] > .5  # a little sharper


# the rear tyre in each lean: where the crop starts, outline in sevenths of a pixel from there, which way the tread runs at some heights
TYRES = [((632, 265), [(165, 200), (200, 165), (350, 165), (392, 220), (395, 600), (370, 690), (280, 715), (190, 690), (165, 610)], [(0, 0, 1), (700, 0, 1)]),
         ((488, 275), [(90, 190), (215, 165), (300, 190), (340, 260), (400, 380), (440, 470), (468, 570), (440, 620), (360, 640), (290, 610), (240, 540), (200, 440), (140, 330), (95, 260)], [(200, .45, .89), (400, .42, .9), (600, .25, .97)]),
         ((325, 275), [(10, 200), (100, 170), (210, 180), (280, 260), (350, 370), (410, 450), (450, 530), (430, 600), (370, 640), (300, 640), (250, 590), (190, 500), (130, 420), (50, 320), (10, 280)], [(200, .62, .78), (400, .62, .78), (600, .45, .89)]),
         ((110, 275), [(400, 230), (480, 225), (560, 270), (630, 350), (680, 430), (705, 520), (690, 600), (640, 650), (560, 640), (590, 590), (575, 520), (520, 440), (450, 380), (380, 330), (330, 300)], [(250, .7, .7), (400, .66, .75), (500, .4, .92), (620, 0, 1)])]
GAIN, LIFT = 2.6, 1.35                                         # the grooves are thinner than a pixel in the end, and the foot of the tyre is black: make more of them


def tread(a, n):
    """-> the picture with its tyre, and with the grooves half a step further round.  Light and outline stay where they are"""
    (x0, y0), poly, way = TYRES[n]; k = 7; im = Image.new('L', (a.shape[1] * 2, a.shape[0] * 2)); ImageDraw.Draw(im).polygon([((x0 + x / k) * 2, (y0 + y / k) * 2) for x, y in poly], fill=255)
    m = np.array(im)[::2, ::2] > 0; l = a.mean(2) + 6; m &= (l < 125) & (a.max(2) - a.min(2) < 45); soft = N.gaussian_filter(m.astype(float), 1)
    base = np.exp(N.gaussian_filter(np.where(m, np.log(l), 0), 4) / np.maximum(N.gaussian_filter(m.astype(float), 4), 1e-3)); g = np.where(m, np.log(l / base), 0)
    yy, xx = np.mgrid[0:a.shape[0], 0:a.shape[1]].astype(float); h = (yy - y0) * k; w = np.array(way); dx = np.interp(h, w[:, 0], w[:, 1]); dy = np.interp(h, w[:, 0], w[:, 2])
    at = lambda q, d: N.map_coordinates(q.astype(float), [yy + d * dy, xx + d * dx], order=1)
    def same(d): o = m & (at(m, d) > .9); return (g[o] * at(g, d)[o]).sum() / (((g[o] ** 2).sum() * (at(g, d)[o] ** 2).sum()) ** .5)
    r = np.arange(6, 15, .25); c = [same(d) for d in r]; step = r[int(np.argmax(c))]; print('tread: a groove every %.2f pixels, alike %.2f, half way %.2f' % (step, max(c), same(step / 2)))
    f, b = at(g, step / 2), at(g, -step / 2); mf, mb = at(m, step / 2) > .9, at(m, -step / 2) > .9; far = np.where(mb, b, np.where(mf, f, 0)); out = []
    for q in (g, far): t = np.clip(base * LIFT * np.exp(np.clip(q * GAIN, -1.6, .35)) - 6, 0, 255)[..., None]; out.append(a * (1 - soft[..., None]) + np.where(m[..., None], t, a) * soft[..., None])
    return out


def clean(z):
    """lone pixels inside one colour"""
    o = z.copy()
    for y in range(1, z.shape[0] - 1):
        for x in range(1, z.shape[1] - 1):
            q = np.delete(z[y - 1:y + 2, x - 1:x + 2].ravel(), 4); m = np.bincount(q).argmax()
            if (q == m).sum() >= 7: o[y, x] = m
    return o


def bgr(pal): return np.array([[int(v, 16) * 17 for v in w[::-1]] for w in pal], float)


def save(sheet, c, name):
    im = Image.fromarray(sheet, 'P'); im.putpalette([128, 128, 128] + [int(v) for v in c.ravel()] + [0] * (768 - 48)); im.info['transparency'] = 0; im.save(HERE + name, optimize=True)


def rival():
    a = np.array(Image.open(sys.argv[2]).convert('RGB')).astype(float); c = bgr(PAL_R); lime = np.array([p in ('062', '0E8') for p in PAL_R]); rows = []; box = []; y_ = 0
    for s in SIZES:
        x_ = 0; row = []
        for i, (x0, x1, mid) in enumerate(CELLS_R):
            p = a[TOP_R:TOP_R + H_R, x0:x1]; k = SCALE_R * s / SIZES[0]; q, on = small(p, cut(p, 225), k)
            d = ((tone(q)[:, :, None] - tone(c)) ** 2).sum(3); g = (q[..., 1] - q[..., 2] > 34) & (q[..., 1] - q[..., 0] > 8); d[g[..., None] != lime] += 1e6
            z = d.argmin(2) + 1; yy, xx = np.mgrid[0:z.shape[0], 0:z.shape[1]] / k; l, t, r, b = LAMPS[i]; lamp = (xx + x0 > l) & (xx + x0 < r) & (yy + TOP_R > t) & (yy + TOP_R < b)
            z[z == 12] = 9; z[z == 13] = 8; z[(z == 7) & ~lamp] = 9; z[(z == 6) & ~lamp] = 8       # the machine is trimmed in the colour of the leathers, only the lamps stay red
            z[z > 7] += 2; z[~on] = 0              # room for the yellow
            row.append(z); box.append([x_, y_, z.shape[1], z.shape[0], round((mid - x0) * k, 2), int(on.any(1).nonzero()[0][-1]) + 1 - round(4 * k)]); x_ += z.shape[1]
        h = max(z.shape[0] for z in row); rows.append([np.pad(z, ((0, h - z.shape[0]), (0, 0))) for z in row]); y_ += h
    W = max(sum(z.shape[1] for z in r) for r in rows); rows = [np.concatenate(r, 1) for r in rows]
    pal = PAL_R[:7] + ['08A', '0EE'] + PAL_R[7:]; save(np.concatenate([np.pad(r, ((0, 0), (0, W - r.shape[1]))) for r in rows]).astype(np.uint8), bgr(pal), '/rival.png')
    return {'sizes': SIZES, 'box': box, 'pal': ['000'] + pal}


START, START_MID, START_SCALE = (480, 120, 820, 690), 680, .165        # from x, y to x, y; the middle of the tyre


def paint(q, c):
    """the player's colours; those of the hair only for hair"""
    d = ((tone(q)[:, :, None] - tone(c)) ** 2).sum(3); h_ = (q[..., 0] - q[..., 2] > 55) & (q[..., 1] - q[..., 2] > 18); h_[q.shape[0] // 2:] = False
    d[h_[..., None] != IS_HAIR] += 1e6; return clean(d.argmin(2) + 1)


def start():
    x0, y0, x1, y1 = START; a = np.array(Image.open(sys.argv[3]).convert('RGB')).astype(float)[y0:y1, x0:x1]; c = bgr(PAL)
    q, on = small(a, cut(a, 225), START_SCALE); z = paint(q, c); z[~on] = 0; save(z.astype(np.uint8), c, '/start.png')
    return [round((START_MID - x0) * START_SCALE), int(on.any(1).nonzero()[0][-1]) - 1]


def main():
    a = np.array(Image.open(sys.argv[1]).convert('RGB')).astype(float); pics = []
    for n, (x0, x1, mid) in enumerate(CELLS):
        a1, a2 = tread(a, n); p, p2, q = a1[TOP:TOP + H, x0:x1], a2[TOP:TOP + H, x0:x1], a[TOP + ROW:TOP + ROW + H, x0:x1]
        hair = lambda c: (c[..., 0] > 150) & (c[..., 0] - c[..., 2] > 75) & (c[..., 1] - c[..., 2] > 35)
        m = hair(p) | hair(q); m[H // 2:] = False; l, k = N.label(N.binary_dilation(m, iterations=3)); m = l == 1 + np.argmax([(l == i).sum() for i in range(1, k + 1)])
        m = N.binary_dilation(N.binary_closing(m, iterations=3), iterations=2)
        pics.append([small(p, cut(p, 128)), small(np.where(m[..., None], q, p2), np.where(m, cut(q, 128), cut(p, 128)))])
    c = bgr(PAL)
    W_ = max(o.shape[1] for l in pics for _, o in l) + 2; H_ = pics[0][0][1].shape[0]
    sheet = np.zeros((H_ * 2, W_ * 4), np.uint8); at = []
    for i, l in enumerate(pics):
        for j, (q, on) in enumerate(l): z = paint(q, c); z[~on] = 0; sheet[j * H_:(j + 1) * H_, i * W_:i * W_ + z.shape[1]] = z
        x0, x1, mid = CELLS[i]; foot = l[0][1].any(1).nonzero()[0][-1]
        at.append([round((mid - x0) * SCALE), int(foot) - 1])
    save(sheet, c, '/player.png')
    json.dump({'player': {'cell': [W_, H_], 'anchor': at, 'pal': ['000'] + PAL, 'start': start()}, 'rival': rival()}, open(HERE + '/riders.json', 'w'))


main()
