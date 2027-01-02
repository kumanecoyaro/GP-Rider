#!/usr/bin/env python3
"""Suzuka centre line (lon/lat) -> per-segment curvature/height tables.
Coordinates: github.com/bacinger/f1-circuits (MIT), tools/suzuka.json"""
import json, os
import numpy as np
D = os.path.dirname(os.path.abspath(__file__)) + '/'
LOOK = 2.2                                            # hills are drawn this much steeper than they are, or a 7.8 % climb hardly shows
SEG = 8.0                                             # metres per segment
LENGTH = 5807.0
g = np.array(json.load(open(D + 'suzuka.json')))
lat0 = np.radians(g[:, 1].mean()); xy = np.stack([(g[:, 0] - g[:, 0].mean()) * 111320 * np.cos(lat0), (g[:, 1] - g[:, 1].mean()) * 110950], 1)
if np.allclose(xy[0], xy[-1]): xy = xy[:-1]
# resample + smooth closed line
q = np.vstack([xy, xy[:1]]); s = np.r_[0, np.cumsum(np.hypot(*np.diff(q, axis=0).T))]; print('raw length', s[-1])
N = round(LENGTH / SEG); u = np.linspace(0, s[-1], N * 4, endpoint=False)
p = np.stack([np.interp(u, s, q[:, k]) for k in (0, 1)], 1); k = np.exp(-.5 * (np.arange(-24, 25) / 5.5) ** 2); k /= k.sum()
p = np.stack([np.convolve(np.r_[p[-24:, i], p[:, i], p[:24, i]], k, 'valid') for i in (0, 1)], 1)
d = np.diff(np.vstack([p, p[:1]]), axis=0); a = np.unwrap(np.arctan2(d[:, 1], d[:, 0]))
da = -np.diff(np.r_[a, a[0] + round((a[-1] - a[0]) / (2 * np.pi)) * 2 * np.pi]); da = da.reshape(N, 4).sum(1)   # + = right hander
# start line 0 of data is on the main straight; direction = clockwise start (right hand first corner)
print('turn sum', np.degrees(da.sum()), 'first corner', np.degrees(da[:N // 6].sum()))
curv = np.convolve(np.r_[da[-2:], da, da[:2]], [.1, .22, .36, .22, .1], 'valid') / SEG      # rad/m
print('min radius', 1 / abs(curv).max()); lim = 1 / 38.0; curv = np.clip(curv, -lim, lim)
# elevation: ground heights under the centre line every 8 m (tools/get_elevation.py).  The raw model is noisy (trees, stands, bridge),
# so spikes go with a median, the rest with a 200 m window, and no gradient is steeper than the real maximum of 7.8 %
el = np.array(json.load(open(D + 'suzuka_elev.json'))); el = np.interp(np.arange(N) / N, np.arange(len(el)) / len(el), el, period=1)
def around(v, n): return np.stack([np.roll(v, q) for q in range(-n, n + 1)])
el = np.median(around(el, 7), 0); k2 = np.hanning(27); k2 /= k2.sum(); el = (around(el, 13) * k2[:, None]).sum(0)
slope = np.clip(np.diff(np.r_[el, el[0]]) / SEG, -.078, .078); slope -= slope.mean(); h_ = np.cumsum(slope) * SEG
print('elevation range %.1f m, gradient %.1f .. %.1f %%' % (np.ptp(h_), slope.min() * 100, slope.max() * 100)); print('height every 5 %:', *(h_ - h_.min())[::N // 20].round().astype(int))
rot = xy.copy(); m = p[::4]                                             # map: north up, scaled into 58x66
# rotate so that the course is upright like the arcade map
def fit(deg):
    an = np.radians(deg); q_ = m @ np.array([[np.cos(an), -np.sin(an)], [np.sin(an), np.cos(an)]]).T
    q_[:, 1] *= -1; q_ -= q_.min(0); k_ = min(58 / q_[:, 0].max(), 68 / q_[:, 1].max()); return k_, q_ * k_
best = max(range(40, 140, 2), key=lambda a_: fit(a_)[0]); print('map rotation', best, 'scale', fit(best)[0])
m = fit(best)[1]; m += np.array([3, 2])
json.dump(dict(map=m.round(2).tolist()), open(D + 'track.json', 'w'))
# units: curvature -> lateral 1/32 m per (8 m)^2 step, 8.8 fixed ; slope -> 1/32 m per 8 m step, 8.8 fixed
cv = np.round(curv * SEG * SEG * 32 * 16).astype(int); sl = np.round(slope * SEG * 32 * 16 * LOOK).astype(int); print('curv', abs(cv).max(), 'slope', abs(sl).max())
# ---- what stands beside the track, as seen in an onboard lap (first segment, wall on the left, wall on the right)
import trackside as T
W = {q[0]: i + 1 for i, q in enumerate(T.WALLS)}; W['-'] = 0
PLAN = """0 STAND PITS|6 RAILF ADS|14 RAILF RAIL|46 RAILF -|56 BARRIERF -|63 SEATS -|72 WOODS -|82 RAIL BARRIERF|96 - RAILF|104 - WOODS|111 WOODS BARRIER|116 WOODS -|122 RAIL BARRIERF|128 - RAILF
143 BOARDS RAIL|150 BOARDS -|157 HILL -|164 BARRIERF -|171 BARRIER BARRIERF|178 - RAILF|186 RAIL BANK|195 RAIL HILL|211 RAILF RAIL|232 RAILF BARRIER|243 WOODS -|252 WOODS RAIL|259 WOODS -
268 WOODS BANK|278 RAIL BANK|285 RAILF RAIL|295 WOODS RAIL|311 - ADS|318 - BARRIER|324 - WOODS|337 BARRIER BANK|344 RAILF RAIL|351 WOODS RAIL|360 - HILL|368 RAIL HILL|377 WOODS RAIL|388 RAIL RAILF|396 RAIL HILL|410 RAIL RAIL
420 WOODS -|433 BARRIER BARRIERF|440 - WOODS|482 BARRIER WOODS|497 HILL RAIL|506 RAIL HILL|514 BANK RAIL|536 HILL RAIL|550 HILL RAIL|568 RAIL RAILF|582 RAIL BARRIERF|604 BARRIERF RAIL|616 BARRIERF BARRIER|630 SEATS RAIL|640 RAILF -
647 - ADS|653 - SEATS|658 SEATS -|668 RAILF RAIL|680 STAND RAIL|692 STAND PITS"""
L = np.zeros(N, int); Rr = np.zeros(N, int); plan = [q.split() for l in PLAN.split('\n') for q in l.split('|')]
for (a_, l_, r_), nx in zip(plan, plan[1:] + [[N]]): a4, b4 = [N if int(q) == N else (int(q) + 2) // 4 * 4 for q in (a_, nx[0])]; L[a4:b4] = W[l_]; Rr[a4:b4] = W[r_]      # in steps of 32 m
# single things: bits 0-2 on the left, 3-5 on the right (kind + 1: tree, lamp, marshals' post, tower, 100 m board)
SC = dict(tree=1, lamp=2, hut=3, tower=4, m100=5); obj = np.zeros(N, int)
def put(side, kind, *at):
    for i in at: obj[i % N] = (obj[i % N] & (0o07 if side else 0o70)) | SC[kind] << (3 * side)
put(0, 'tower', 1); put(1, 'tower', 20, 178); put(0, 'lamp', *range(30, 56, 9), 160, 340, *range(540, 566, 8)); put(1, 'lamp', *range(88, 104, 5), 136, 280, 289, 299, 398, *range(586, 630, 7))
put(1, 'hut', 281, 371, 520); put(0, 'hut', 279, 640); put(1, 'm100', 46, 578, 634); put(0, 'm100', 322)
put(0, 'tree', *range(97, 104, 3), *range(130, 140, 3), 183, *range(286, 295, 4), 312, 315, 346, 349, 362, 365, 370, 374, 412, 416, 436, *range(441, 480, 6), 516, 522, 528)
put(1, 'tree', *range(115, 122, 3), *range(152, 165, 4), 246, 250, 260, 264, 292, 302, 354, 380, 385, 390, 394, *range(422, 432, 4), *range(518, 534, 5), 572, 577)
# across the track (1 white gate, 2 black arch, 3 blue, 4 yellow, 5 the other half of the eight)
over = np.zeros(N, int)
for i, k_ in ((4, 1), (392, 1), (526, 3), (541, 4), (628, 2), (700, 2), (276, 5)): over[i] = k_
# the ferris wheel: (520, 190) m is where nine sightings along the lap cross.  -> where it is on the screen, and how large
# The direction is smoothed over 7 segments, and the game goes evenly from one segment's place to the next one's.
# It stays from one side of the screen to the other: where it gets nearer than 700 m, all the way, else not at all
pd = np.roll(m_ := p[::4], -1, 0) - m_; hd = np.angle(sum((4 - abs(q)) * np.roll(np.exp(1j * np.arctan2(pd[:, 1], pd[:, 0])), q) for q in range(-3, 4)))
wv = np.array([520., 190.]) - m_; dist = np.hypot(*wv.T); be = (hd - np.arctan2(wv[:, 1], wv[:, 0]) + np.pi) % (2 * np.pi) - np.pi
wx = np.where(abs(be) < 1.2, np.round(256 * np.tan(np.clip(be, -1.2, 1.2))), 999).astype(int); ws = np.digitize(6400 / dist, [9, 11, 13, 15.5, 18.5, 22.5])
on = np.flatnonzero(abs(wx) < 200)
for run in np.split(on, np.flatnonzero(np.diff(on) > 1) + 1):
    if dist[run].min() > 700: wx[run[0] - 1:run[-1] + 2] = 999
wrapv = lambda v: np.r_[v, v[:40]]                      # look-ahead may run past the lap end
arr = lambda t_, n, v: ['const %s %s[%s] = {' % (t_, n, 'N_SEG' if len(v) == N else 'N_SEG + 40')] + ['  ' + ', '.join(map(str, v[i:i + 24])) + ',' for i in range(0, len(v), 24)] + ['};']
vmax = np.minimum(292, 3.6 * np.sqrt(9.8 * 2.05 / np.maximum(abs(curv), 1e-4)) * 1.0)
for _ in range(3):                                   # braking zone, km/h per 8 m segment
    for i in range(2 * N - 1, -1, -1): vmax[i % N] = min(vmax[i % N], vmax[(i + 1) % N] + 9)
# what the drawing needs, a long for each segment: left, right (kind + 1 of the panel really standing there), over the road, single things
import trackside as T
def panel(k, i):
    k = int(k)
    if k > 100: return 1 + T.ENDS[k - 101]
    return 0 if not k or (i & 1 and k > T.N_LOW) else 1 + (T.ALT[k - 1] if i & 2 else k - 1)
for q in (L, Rr): q[[i for i in range(0, N, 2) if q[i] - 1 in T.ENDS and q[i - 2] != q[i]]] += 100
side4 = [panel(L[i % N], i % N) << 24 | panel(Rr[i % N], i % N) << 16 | int(over[i % N]) << 8 | int(obj[i % N]) for i in range(N + 16)]
L %= 100; Rr %= 100
o = ['/* generated by tools/gen_track.py - do not edit */', '#include "game.h"'] + arr('s16', 'trk_curve', wrapv(cv)) + arr('s16', 'trk_slope', wrapv(sl)) + arr('u8', 'trk_left', L) + arr('u8', 'trk_right', Rr) + arr('u8', 'trk_obj', obj) + arr('s16', 'trk_wheel', wx) + arr('u8', 'trk_wsize', ws)
o += ['const u32 trk_side[N_SEG + 16] = {'] + ['  ' + ', '.join('0x%08X' % q for q in side4[i:i + 12]) + ',' for i in range(0, N + 16, 12)] + ['};']
o += arr('u16', 'trk_vmax', vmax.astype(int)) + arr('u8', 'trk_mapx', m[:, 0].round().astype(int)) + arr('u8', 'trk_mapy', m[:, 1].round().astype(int))
o += ['const u16 recip[7681] = {'] + ['  ' + ', '.join(str(min(32767, (1 << 24) // max(1, i * 8 + 4))) for i in range(j, min(j + 16, 7681))) + ',' for j in range(0, 7681, 16)] + ['};']
open(D + '../src/track.c', 'w').write('\n'.join(o) + '\n')
open(D + '../inc/track.h', 'w').write('''/* generated by tools/gen_track.py - do not edit */
#ifndef TRACK_H
#define TRACK_H
#include <genesis.h>
#define N_SEG %d              /* 8 m each */
extern const s16 trk_curve[N_SEG + 40], trk_slope[N_SEG + 40];   /* first 40 repeated */
/* walls 0 = none, else kind + 1; single things: 3 bits left, 3 bits right; things across; ferris wheel: x on the screen, size */
extern const u8 trk_left[N_SEG], trk_right[N_SEG], trk_obj[N_SEG], trk_wsize[N_SEG]; extern const s16 trk_wheel[N_SEG];
extern const u8 trk_mapx[N_SEG], trk_mapy[N_SEG];
extern const u16 trk_vmax[N_SEG];
extern const u32 trk_side[N_SEG + 16];             /* a byte each: panel to the left, to the right (kind + 1), things across, single things */
#endif
''' % N)
print(N, 'segments, vmax range', vmax.min(), vmax.max(), 'ideal lap s', (SEG / (vmax / 3.6 * 1.34)).sum())
