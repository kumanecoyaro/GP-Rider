#!/usr/bin/env python3
"""Original soundtrack: writes music/*.vgm (YM2612 + DAC streams) and sfx/*.wav.
rescomp turns the .vgm files into XGM2 data.  The PSG is left free: the game drives it for the engine."""
import os, struct, wave
import numpy as np
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..') + '/res/'
M = R + '../music/'
for d in ('music', 'sfx'): os.makedirs(R + d, exist_ok=True)
SR = 13300; rng = np.random.default_rng(2)

# --------------------------------------------------------------- instruments
# alg, fb, then 4 operators (S1 S2 S3 S4 in register order 1,3,2,4): dt mul tl rs ar dr sr sl rr
INS = dict(
 bass=(2, 5, [(3, 0, 30, 1, 31, 12, 2, 3, 7), (0, 5, 38, 1, 31, 14, 2, 4, 7), (0, 1, 26, 1, 31, 11, 2, 3, 7), (0, 1, 4, 1, 31, 8, 3, 2, 9)]),
 lead=(4, 5, [(3, 1, 24, 1, 27, 8, 0, 2, 6), (7, 1, 26, 1, 27, 8, 0, 2, 6), (0, 1, 10, 1, 22, 6, 0, 1, 8), (0, 2, 14, 1, 24, 6, 0, 1, 8)]),
 gtr=(3, 6, [(1, 1, 22, 1, 31, 6, 0, 2, 5), (3, 3, 30, 1, 31, 8, 0, 3, 5), (0, 1, 22, 1, 31, 6, 0, 2, 5), (0, 1, 10, 1, 28, 6, 1, 1, 8)]),
 stab=(5, 4, [(0, 1, 26, 1, 31, 12, 4, 4, 6), (3, 2, 18, 1, 31, 11, 6, 4, 8), (7, 1, 18, 1, 31, 11, 6, 4, 8), (0, 4, 24, 1, 31, 13, 7, 5, 8)]),
 bell=(4, 4, [(0, 4, 34, 1, 31, 12, 5, 4, 5), (0, 7, 38, 1, 31, 14, 5, 5, 5), (0, 1, 14, 1, 31, 10, 6, 4, 6), (3, 1, 16, 1, 31, 10, 6, 4, 6)]))
CARR = {2: (3,), 3: (3,), 4: (2, 3), 5: (1, 2, 3)}      # carrier positions within the list order used below
FN = [644, 682, 723, 766, 811, 859, 910, 965, 1022, 1083, 1147, 1215]
NN = dict(c=0, d=2, e=4, f=5, g=7, a=9, b=11)


def note(t):
    n = NN[t[0]]; i = 1
    while t[i] in '#-': n += 1 if t[i] == '#' else -1; i += 1
    return n + 12 * int(t[i:])


# -------------------------------------------------------------------- drums
def drums():
    t = lambda s: np.arange(int(s * SR)) / SR
    k = t(.17); kick = np.sin(2 * np.pi * (46 * k + 11 * (1 - np.exp(-k * 38)))) * np.exp(-k * 17) + .25 * rng.normal(size=len(k)) * np.exp(-k * 260)
    s = t(.17); n = rng.normal(size=len(s)); hp = n - np.convolve(n, np.ones(5) / 5, 'same')
    snare = .62 * hp * np.exp(-s * 24) + .6 * np.sin(2 * np.pi * (188 * s + 3 * (1 - np.exp(-s * 60)))) * np.exp(-s * 26)
    h = t(.045); n = rng.normal(size=len(h)); hat = .5 * np.diff(n, prepend=0) * np.exp(-h * 90)
    o = t(.16); n = rng.normal(size=len(o)); oh = .42 * np.diff(n, prepend=0) * np.exp(-o * 20)
    c = t(.7); n = rng.normal(size=len(c)); crash = .5 * np.diff(n, prepend=0) * np.exp(-c * 5.5)
    m = t(.2); tom = np.sin(2 * np.pi * (95 * m + 4 * (1 - np.exp(-m * 25)))) * np.exp(-m * 14)
    kh = kick.copy(); kh[:len(hat)] += hat * .8
    return [(np.clip(x / max(1, abs(x).max()) * g, -1, 1) * 120 + 128).astype(np.uint8) for x, g in ((kick, 1), (snare, .95), (hat, .55), (oh, .55), (crash, .75), (tom, .95), (kh, 1))]


DR = dict(k=0, s=1, h=2, o=3, c=4, t=5, K=6)
SMP = drums()


class VGM:
    def __init__(s): s.b = bytearray(); s.n = 0; s.loop = None; s.reg = {}
    def fm(s, port, r, v, force=False):
        if not force and s.reg.get((port, r)) == v: return
        s.reg[port, r] = v; s.b += bytes([0x52 + port, r, v])
    def frame(s, k=1): s.b += b'\x62' * k; s.n += 735 * k
    def inst(s, ch, name, vol=0):
        alg, fb, ops = INS[name]; p, c = divmod(ch, 3)
        for i, (dt, mul, tl, rs, ar, dr, sr, sl, rr) in enumerate(ops):
            o = i * 4 + c
            if i in CARR[alg]: tl = min(127, tl + vol)
            for base, v in ((0x30, dt << 4 | mul), (0x40, tl), (0x50, rs << 6 | ar), (0x60, dr), (0x70, sr), (0x80, sl << 4 | rr), (0x90, 0)): s.fm(p, base + o, v)
        s.fm(p, 0xB0 + c, fb << 3 | alg)
    def pan(s, ch, v): p, c = divmod(ch, 3); s.fm(p, 0xB4 + c, v)
    def off(s, ch): s.fm(0, 0x28, ch + (ch > 2), True)
    def freq(s, ch, n, cents=0):
        p, c = divmod(ch, 3); f = int(FN[n % 12] * 2 ** (cents / 1200)); s.fm(p, 0xA4 + c, (n // 12) << 3 | f >> 8, True); s.fm(p, 0xA0 + c, f & 255, True)
    def on(s, ch, n, cents=0): s.freq(ch, n, cents); s.fm(0, 0x28, 0xF0 | (ch + (ch > 2)), True)
    def save(s, fn):
        h = bytearray(0x40); h[0:4] = b'Vgm '; body = bytearray(); pcm = b''.join(x.tobytes() for x in SMP); 
        for x in SMP: d = x.tobytes(); body += b'\x67\x66\x00' + struct.pack('<I', len(d)) + d
        body += bytes([0x90, 0, 2, 0, 0x2A, 0x91, 0, 0, 1, 0]) + b'\x92\0' + struct.pack('<I', SR) + b'\x52\x2B\x80'
        pre = len(body); body += s.b + b'\x66'
        struct.pack_into('<I', h, 4, 0x40 + len(body) - 4); struct.pack_into('<I', h, 8, 0x160); struct.pack_into('<I', h, 0x0C, 3579545); struct.pack_into('<I', h, 0x18, s.n)
        if s.loop: struct.pack_into('<I', h, 0x1C, 0x40 + pre + s.loop[0] - 0x1C); struct.pack_into('<I', h, 0x20, s.n - s.loop[1])
        struct.pack_into('<I', h, 0x24, 60); struct.pack_into('<I', h, 0x2C, 7670454); struct.pack_into('<I', h, 0x34, 0x0C)
        open(fn, 'wb').write(h + body)


def parse(txt):
    """'e5:4 .:2 ...' (lengths in 16ths) -> {step: (note, len)}"""
    o = {}; p = 0
    for tk in txt.split():
        if tk == '|': continue
        n, l = tk.split(':'); l = int(l)
        if n != '.': o[p] = (note(n), l)
        p += l
    return o, p


def play(song, fn, loop=True):
    """song: spd, start(loop step), tracks {ch: (ins, vol, pan, text, transpose, delay, cents)}, drums"""
    v = VGM(); spd = song['spd']; T = {}; end = 0
    for ch, (ins, vol, pan, txt, tr, dl, ct) in song['tracks'].items():
        e, n = parse(txt); T[ch] = {k * spd + dl: (a + tr, l) for k, (a, l) in e.items()}; end = max(end, n); print(fn.split('/')[-1], 'ch', ch, 'steps', n)
        v.inst(ch, ins, vol); v.pan(ch, pan)
    dr = song['drums'].replace(' ', '').replace('|', ''); print('  drums', len(dr)); tot = end * spd; off = {}; held = {}
    for f in range(tot):
        if loop and f == song['start'] * spd: v.loop = (len(v.b), v.n); v.reg.clear()
        for ch in T:
            if off.get(ch) == f: v.off(ch); held.pop(ch, None)
            if f in T[ch]:
                n, l = T[ch][f]; ct = song['tracks'][ch][6]
                if ch in held: v.off(ch)
                v.on(ch, n, ct); held[ch] = (n, f); off[ch] = f + max(1, l * spd - 1)
            elif ch in held and song['tracks'][ch][0] in ('lead', 'gtr') and f - held[ch][1] > 14:
                v.freq(ch, held[ch][0], ct + 14 * np.sin((f - held[ch][1]) * .75))
        if f % spd == 0:
            d = dr[(f // spd) % len(dr)]
            if d != '.': v.b += bytes([0x95, 0, DR[d], 0, 0])
        v.frame()
    if not loop:
        for ch in T: v.off(ch)
        v.frame(30)
    v.save(fn)


def bassline(roots, pat): return ' '.join(' '.join('%s%s:%d' % (r[:-1], int(r[-1]) + o, l) if o is not None else '.:%d' % l for o, l in pat) for r in roots)
def chords(cs, i, pat): return ' '.join(' '.join('%s:%d' % (c[i], l) if h else '.:%d' % l for h, l in pat) for c in cs)

CH = {'Em': ('g4', 'b4'), 'D': ('f#4', 'a4'), 'C': ('e4', 'g4'), 'G': ('g4', 'b4'), 'Am': ('e4', 'c5'), 'Bm': ('f#4', 'b4'), 'B': ('d#4', 'f#4'), 'A': ('e4', 'a4'), 'F#m': ('f#4', 'a4'), 'E': ('g#4', 'b4')}
RT = {'Em': 'e2', 'D': 'd2', 'C': 'c2', 'G': 'g1', 'Am': 'a1', 'Bm': 'b1', 'B': 'b1', 'A': 'a1', 'F#m': 'f#1', 'E': 'e2'}
GAL = [(0, 2), (0, 1), (0, 1), (1, 2), (0, 2), (0, 2), (0, 1), (0, 1), (1, 2), (0, 2)]
STB = [(0, 2), (1, 2), (0, 2), (1, 1), (0, 1), (0, 2), (1, 2), (0, 1), (1, 1), (0, 2)]
DB = 'K.h.s.hkK.K.s.hh'; DF = 'K.h.s.hkK.sst.ts'

# --- race: "Degner Dash" 180 bpm, E minor
prog = ['Em', 'Em', 'Em', 'D', 'C', 'D', 'Em', 'G', 'C', 'B', 'Am', 'Bm', 'C', 'D', 'Am', 'Bm', 'C', 'D', 'G', 'D', 'Em', 'C', 'Am', 'C', 'D', 'B']
mel = ('.:16 | .:8 b4:2 d5:2 e5:2 f#5:2 | '
 'g5:6 f#5:2 e5:4 b4:4 | a5:6 g5:2 f#5:4 d5:4 | e5:3 e5:3 g5:2 b5:6 a5:2 | f#5:12 e5:2 f#5:2 | g5:6 a5:2 b5:4 e5:4 | d6:6 b5:2 g5:4 b5:4 | c6:3 b5:3 a5:2 g5:4 e5:4 | f#5:8 d#5:4 f#5:4 | '
 'a5:4 e5:2 a5:2 c6:4 b5:4 | b5:4 f#5:2 b5:2 d6:4 c#6:4 | e6:6 d6:2 c6:4 g5:4 | a5:8 f#5:4 d5:4 | a5:4 e5:2 a5:2 c6:4 b5:4 | b5:4 f#5:2 b5:2 d6:4 f#6:4 | g6:6 f#6:2 e6:4 c6:4 | d6:12 b5:2 d6:2 | '
 'b5:6 d6:2 g6:8 | f#6:6 e6:2 d6:4 a5:4 | b5:6 g5:2 e6:8 | e6:4 d6:4 c6:4 b5:4 | c6:6 b5:2 a5:4 e5:4 | g5:6 a5:2 c6:8 | d6:4 c6:4 b5:4 a5:4 | b5:4 a5:4 f#5:4 d#5:4')
race = dict(spd=5, start=32, tracks={
 0: ('bass', 0, 0xC0, bassline([RT[c] for c in prog], GAL), 0, 0, 0), 1: ('lead', 0, 0xC0, mel, 0, 0, 0), 2: ('gtr', 12, 0x40, mel, -12, 0, 5),
 3: ('stab', 10, 0x80, chords([CH[c] for c in prog], 0, STB), 0, 0, 0), 4: ('stab', 10, 0x40, chords([CH[c] for c in prog], 1, STB), 0, 0, 0)},
 drums='k...k...k...k.ss' + 'k...k...ssttssss' + 'c.h.s.hkK.K.s.hh' + DB * 6 + DF + 'c.h.s.hkK.K.s.hh' + DB * 6 + DF + 'c.h.s.hkK.K.s.hh' + DB * 6 + 'K.sKs.sKs.ssttss')
# --- title: "Main Straight" 150 bpm, G major
tp = ['C', 'D', 'Bm', 'Em', 'C', 'D', 'G', 'G', 'C', 'D', 'Bm', 'Em', 'Am', 'D', 'E', 'E']
tm = ('e5:4 g5:4 b5:6 a5:2 | a5:4 f#5:4 d5:8 | d5:4 f#5:4 b5:6 a5:2 | g5:12 f#5:2 g5:2 | e5:4 g5:4 c6:6 b5:2 | a5:4 b5:4 d6:8 | b5:16 | .:8 d5:4 g5:4 | '
      'e5:4 g5:4 b5:6 a5:2 | a5:4 f#5:4 d6:8 | d6:4 c#6:4 b5:4 f#5:4 | g5:4 a5:4 b5:8 | c6:6 b5:2 a5:4 e5:4 | f#5:4 g5:4 a5:4 d6:4 | b5:16 | g#5:4 b5:4 e6:8')
ttl = dict(spd=6, start=0, tracks={0: ('bass', 2, 0xC0, bassline([RT[c] for c in tp], [(0, 3), (0, 1), (None, 2), (0, 2), (1, 2), (0, 2), (None, 2), (0, 2)]), 0, 0, 0),
 1: ('bell', 0, 0xC0, tm, 0, 0, 0), 2: ('lead', 10, 0x80, tm, 0, 3, 6), 3: ('stab', 8, 0x80, chords([CH[c] for c in tp], 0, STB), 0, 0, 0), 4: ('stab', 8, 0x40, chords([CH[c] for c in tp], 1, STB), 0, 0, 0)},
 drums=('c.h.s.h.h.k.s.h.' + 'k.h.s.h.h.k.s.hh' * 3) * 2 + ('c.h.s.h.h.k.s.h.' + 'k.h.s.h.h.k.s.hh' * 2 + 'k.h.s.hst.t.ssss') * 2)
# --- goal jingle
gj = dict(spd=6, start=0, tracks={0: ('bass', 0, 0xC0, 'c2:4 c3:2 c2:2 d2:4 d3:2 d2:2 e2:4 e3:4 e2:16', 0, 0, 0), 1: ('lead', 0, 0xC0, 'g5:2 a5:2 b5:2 c6:2 a5:2 b5:2 c6:2 d6:2 e6:8 b6:16', 0, 0, 0),
 2: ('gtr', 8, 0xC0, 'e5:2 f#5:2 g5:2 a5:2 f#5:2 g5:2 a5:2 b5:2 g#5:8 g#5:16', 0, 0, 4), 3: ('stab', 6, 0x80, 'e4:8 f#4:8 g#4:8 g#4:16', 0, 0, 0), 4: ('stab', 6, 0x40, 'g4:8 a4:8 b4:8 b4:16', 0, 0, 0)},
 drums='c...s...k...s...k.k.ssttc...............')

if __name__ == '__main__':
    play(race, M + 'race.vgm'); play(ttl, M + 'title.vgm'); play(gj, R + 'music/goal.vgm', loop=False)
    def wav(n, x, g=.9):
        x = np.r_[x, np.zeros(-len(x) % 256)]; w = wave.open(R + 'sfx/%s.wav' % n, 'wb'); w.setnchannels(1); w.setsampwidth(1); w.setframerate(SR)
        w.writeframes((np.clip(x / abs(x).max() * g, -1, 1) * 127 + 128).astype(np.uint8).tobytes()); w.close()
    t = lambda s: np.arange(int(s * SR)) / SR
    sq = lambda f, a: np.sign(np.sin(2 * np.pi * f * a)) * .6 + np.sin(2 * np.pi * f * a) * .4
    a = t(.22); wav('beep_lo', sq(440, a) * np.minimum(1, (0.22 - a) * 40), .6); a = t(.55); wav('beep_hi', sq(880, a) * np.minimum(1, (.55 - a) * 12), .6)
    a = t(.30); n = rng.normal(size=len(a)); wav('skid', (np.sin(2 * np.pi * (930 * a + 1.5 * np.sin(a * 90))) + .7 * np.sin(2 * np.pi * 1410 * a) + .45 * n) * np.exp(-a * 5), .55)
    a = t(.75); n = np.convolve(rng.normal(size=len(a)), np.ones(3) / 3, 'same'); wav('crash', n * np.exp(-a * 5) + .9 * np.sin(2 * np.pi * (60 * a + 8 * (1 - np.exp(-a * 9)))) * np.exp(-a * 7) + .4 * n * (np.sin(a * 60) > .4) * np.exp(-a * 3))
    a = t(.6); f = np.where(a < .12, 988, np.where(a < .24, 1319, 1976)); wav('check', sq(1, np.cumsum(f) / SR) * np.exp(-((a * 1000) % 120 if False else a) * 3), .6)
    a = t(.12); wav('bump', rng.normal(size=len(a)) * np.exp(-a * 40) + np.sin(2 * np.pi * 90 * a) * np.exp(-a * 25), .8)
