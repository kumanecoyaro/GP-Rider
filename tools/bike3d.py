"""Bike + rider: racer.c ray-marches the model, this quantises it straight to Mega Drive palette indices."""
import hashlib, os, subprocess, tempfile
import numpy as np

BAYER = np.array([[0, 2], [3, 1]]) / 4.0 + 0.125
BLK, TYR, GRY, LGT, WHT = range(1, 6)            # the same in both palettes

# part of the model -> ramp of palette indices from shadow to highlight, one table per livery
BASE = dict(TYRE=[BLK, BLK, TYR, TYR, TYR, GRY, GRY], RIM=[TYR, GRY, GRY, LGT], ALU=[TYR, GRY, LGT, WHT], DARK=[BLK, BLK, TYR, TYR], PIPE=[TYR, GRY, LGT, WHT], BOOT=[GRY, LGT, WHT, WHT, WHT])
W_ = [GRY, LGT, WHT, WHT, WHT]
# palette 2: blue machine; leathers navy / white with a gold and a red band (late 80s Rothmans colours, no lettering)
NVD, NVY, BL1, BL2, SKY, GO1, GO2, RHI, RED, RDK = range(6, 16)
NAVY, BLUE, GOLD, RED_ = [NVD, NVD, NVY, NVY, BL1], [NVY, NVY, BL1, BL2, BL2, SKY], [GO1, GO2, GO2, GO2], [RDK, RED, RED, RHI]
LIV = dict(P=dict(BASE, FAIR=BLUE, PANEL=W_, STRIPE=GOLD, STRIPE2=RED_, SCREEN=[NVD, NVY, BL1, SKY, WHT], LAMP=[RED, RHI], WHITE=W_, BAND1=GOLD, BAND2=RED_, NAVY=NAVY, KNEE=RED_, GLOVE=W_,
                  HELMET=W_, HELMET2=GOLD, VISOR=[BLK, NVD, NVY, SKY]))
# palette 3: red, yellow and green teams share one palette
for n_, d_, m_ in (('RR', 6, 7), ('RY', 8, 9), ('RG', 10, 11)):
    C = [d_, d_, m_, m_, m_]; K = [BLK, TYR, TYR, GRY]
    LIV[n_] = dict(BASE, FAIR=C, PANEL=W_, STRIPE=W_, STRIPE2=K, SCREEN=[BLK, TYR, GRY, WHT], LAMP=[6, 7], WHITE=W_, BAND1=C, BAND2=C, NAVY=K, KNEE=W_, GLOVE=K, HELMET=C, HELMET2=W_, VISOR=[BLK, TYR])
MATS = 'NONE TYRE RIM ALU DARK PIPE FAIR PANEL STRIPE STRIPE2 SCREEN LAMP WHITE BAND1 BAND2 NAVY KNEE BOOT GLOVE HELMET HELMET2 VISOR'.split()      # as in racer.c


def tool():
    """compile racer.c once per version of its source"""
    src = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'racer.c'); exe = os.path.join(tempfile.gettempdir(), 'gprider_racer_' + hashlib.sha1(open(src, 'rb').read()).hexdigest()[:12])
    if not os.path.exists(exe):
        tmp = '%s.%d' % (exe, os.getpid()); subprocess.run(['gcc', '-O2', '-ffast-math', '-fopenmp', src, '-lm', '-o', tmp], check=True); os.replace(tmp, exe)
    return exe


def render(w, h, scale, lean=0.0, hang=0.0, ss=3, foot=5, shadow=True, yaw=0.0, cx=None, liv=('P',)):
    """-> one uint8 (h, w) of palette indices per livery; yaw > 0 points the nose at -x (into the lean); the tyre contact is at (cx, h-foot)"""
    cx = w / 2 if cx is None else cx; W, H = w * ss, h * ss
    raw = subprocess.run([tool()] + ['%g' % q for q in (W, H, scale * ss, cx * ss, foot * ss, lean, yaw, hang)], check=True, capture_output=True, env=dict(os.environ, OMP_NUM_THREADS='1')).stdout
    r_ = np.frombuffer(raw, np.uint8).reshape(H, W, 4); matg = r_[..., 0]; hitg = matg > 0; lum = r_[..., 1] / 256.; dep = np.where(hitg, r_[..., 2] + r_[..., 3] * 256., 9e4)
    # to output pixels: majority material, mean luminance, small bayer dither
    cov = hitg.reshape(h, ss, w, ss).mean((1, 3))
    cnt = np.stack([(matg == i).reshape(h, ss, w, ss).sum((1, 3)) for i in range(len(MATS))]); cnt[0] = 0
    best = cnt.argmax(0); lb = np.where(matg == np.repeat(np.repeat(best, ss, 0), ss, 1), lum, 0).reshape(h, ss, w, ss).sum((1, 3)) / np.maximum(cnt.max(0), 1)
    yy, xx = np.mgrid[0:h, 0:w]; dep = dep.reshape(h, ss, w, ss).min((1, 3)); res = []
    grain = np.random.default_rng(3).random((h, w)) - .5; leather = np.isin(best, [MATS.index(q) for q in ('WHITE', 'BAND1', 'BAND2', 'NAVY', 'BOOT')])
    for name in liv:
        out = np.zeros((h, w), np.uint8)
        for i, m in enumerate(MATS):
            if not i: continue
            r = LIV[name][m]; sel = (best == i) & (cov >= .45); lv = lb * len(r) + (BAYER[yy % 2, xx % 2] - .5) * .5 + np.where(leather, grain * .9, 0)
            out[sel] = np.array(r)[np.clip(lv.astype(int), 0, len(r) - 1)][sel]
        if scale > 24:                                                          # dark crease where the depth jumps
            inside = out > 0; crease = np.zeros_like(inside)
            for ax, sh in ((0, 1), (0, -1), (1, 1), (1, -1)): crease |= inside & np.roll(inside, sh, ax) & (dep - np.roll(dep, sh, ax) > 160)
            out[crease] = BLK
        if shadow:
            s = abs(np.sin(lean)); x0 = cx - scale * (.04 + .95 * s ** 2); rx = scale * (.32 + .42 * s ** 2); ry = scale * .125; gy = h - foot - scale * .03
            out[(((xx - x0) / rx) ** 2 + ((yy - gy) / ry) ** 2 <= 1) & (out == 0)] = BLK
        res.append(out)
    return res


PAL_PLAYER = ['000', '000', '222', '666', 'AAA', 'EEE', '400', '822', 'C40', 'E82', 'EC6', '08A', '2CE', '44E', '00E', '008']
PAL_RIVAL = ['000', '000', '222', '666', 'AAA', 'EEE', '008', '02E', '08C', '0EE', '060', '0C2', '622', '48E', 'EEE', '888']


def rgb(p):  # MD "BGR" hex strings
    return np.array([[int(c[2], 16) * 17, int(c[1], 16) * 17, int(c[0], 16) * 17] for c in p], np.uint8)
