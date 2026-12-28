#!/usr/bin/env python3
"""Take two tunes out of an SGDK "XGM ROM builder" image that you own and use them instead of the original music:

    GDK=/path/to/sgdk python3 tools/import_xgm.py XGM_ROM.bin [title tune] [race tune]     (default: Opening, Sprinter)
    make                                                                  -> super_hang_off_local.bin

Needs a JDK: SGDK's converter allows a single sample channel; a copy with that limit removed is compiled on the fly.

The result goes to local_music/, which git ignores: the tunes are not ours to publish.  Delete that folder to
get the original music back.

A compiled XGM tune is: 252 bytes sample table, sample size / 256, version, flags, samples, music size, music, tags.
The music is a list of blocks, one per frame: size, then commands (opcode * 2, operands).  PCM starts are three
frames early, to make up for the driver's buffer."""
import glob, os, struct, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def find(d, name):
    p = -1
    while (p := d.find(name.encode() + b'\0', p + 1)) >= 0:
        g = p - 4                                           # the size of the tags comes first
        for s in range(max(0, g - 0x80000) & ~255, g, 256):
            ns = struct.unpack_from('<H', d, s + 0xfc)[0] * 256; m = s + 0x100 + ns
            if ns and d[s + 0xfe] <= 1 and m + 4 < g and m + 4 + struct.unpack_from('<I', d, m)[0] == g and d[s:s + 2] == b'\0\0':
                return d[s:s + 0x100 + ns], d[m + 4:g]
    sys.exit('"%s" not found' % name)


def convert(head, mus):
    frames, pcm, at, loop, i, f = [bytearray()], {}, {}, None, 0, 0
    pcm_raw = []
    while i < len(mus):
        at[i] = f; n = mus[i]; j = i + 1; e = i + max(1, n); wait = True; out = frames[f]
        while j < e:
            c = mus[j] >> 1; k = c & 15; h = c >> 4
            if c == 0x7d: wait = False; j += 1
            elif c == 0x7e: loop = int.from_bytes(mus[j + 1:j + 4], 'little'); j = len(mus)
            elif c == 0x7f: j = len(mus)
            elif h == 1:
                n_ = (k & 3 if k & 8 else k & 7) + 1; out += b''.join(bytes((0x50, v)) for v in mus[j + 1:j + 1 + n_]); j += 1 + n_
            elif h in (2, 3):
                for q in range(k + 1): out += bytes((0x50 + h, mus[j + 1 + 2 * q], mus[j + 2 + 2 * q]))
                j += 3 + 2 * k
            elif h == 4:
                for v in mus[j + 1:j + 2 + k]: out += bytes((0x52, 0x28, v))
                j += 2 + k
            elif h == 5: pcm_raw.append((f, k & 3, mus[j + 1])); j += 2
            elif h == 6: j += 3 + 2 * k                       # bookkeeping for the old driver
            else: sys.exit('bad command %02X at %d' % (c, j))
        if j >= len(mus): break
        if wait: f += 1; frames.append(bytearray())
        i = e
    total = f; lf = at[loop] if loop is not None else None
    bank, samples = b'', {}
    for k in range(63):
        a, n = struct.unpack_from('<HH', head, k * 4)
        if a != 0xffff and n and (a + n) * 256 <= len(head) - 0x100:
            smp = head[0x100 + a * 256:0x100 + (a + n) * 256].rstrip(b'\0'); samples[k + 1] = (len(bank), len(smp)); bank += bytes((v + 128) & 255 for v in smp)
    for f, ch, s in pcm_raw:
        if f + 3 >= total: continue                         # copies of the first ones after the loop point
        if s in samples: a, n = samples[s]; frames[f + 3] += struct.pack('<BBIBI', 0x93, ch, a, 1, n)
        elif f > 3: frames[f + 3] += bytes((0x94, ch))
    used = sorted({c for _, c, s in pcm_raw if s in samples})
    body = bytearray(b'\x67\x66\0' + struct.pack('<I', len(bank)) + bank)
    for ch in used: body += bytes((0x90, ch, 2, 0, 0x2a, 0x91, ch, 0, 1, 0)) + struct.pack('<BBI', 0x92, ch, 14000)
    pos = 0
    for k in range(total):
        if k == lf: pos = len(body)
        body += frames[k] + b'\x62'
    body += b'\x66'
    h = bytearray(0x80); h[0:4] = b'Vgm '
    for o, v in ((4, 0x80 + len(body) - 4), (8, 0x160), (0xc, 3579545), (0x18, total * 735), (0x24, 60), (0x2c, 7670453), (0x34, 0x80 - 0x34)): struct.pack_into('<I', h, o, v)
    if lf is not None: struct.pack_into('<II', h, 0x1c, 0x80 + pos - 0x1c, (total - lf) * 735)
    struct.pack_into('<HB', h, 0x28, 9, 16)
    print('%.1f s, loop from %s, %d samples, PCM channels %s' % (total / 60, 'none' if lf is None else '%.1f s' % (lf / 60), len(samples), used))
    return bytes(h + body)


def compiler(tmp):
    sd = os.environ.get('GDK', os.path.expanduser('~/sgdk')); src = sd + '/tools/xgm2tool/src/sgdk/xgm2tool/format/'; jar = sd + '/bin/xgm2tool.jar'
    for f, subst in (('XGMFMCommand', [('createPCMCommand(xgm, command, 0)', 'createPCMCommand(xgm, command, Math.min(2, command.getStreamId()))')]),
                     ('VGM', [('if (hasStreamStart)', 'if (false)'), ('if (hasStreamRate)', 'if (false)')])):
        t = open(src + f + '.java', encoding='utf8').read()
        for x, y in subst: assert x in t; t = t.replace(x, y)
        open(tmp + '/%s.java' % f, 'w', encoding='utf8').write(t)
    subprocess.check_call(['javac', '-nowarn', '-encoding', 'utf8', '-cp', jar, '-d', tmp] + glob.glob(tmp + '/*.java'))
    return ['java', '-cp', tmp + os.pathsep + jar, 'sgdk.xgm2tool.Launcher']


if __name__ == '__main__':
    d = open(sys.argv[1], 'rb').read(); names = (sys.argv[2:4] + ['Opening', 'Sprinter'][len(sys.argv[2:4]):])
    out = ROOT + '/local_music'; os.makedirs(out, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        cmd = compiler(tmp)
        for n, o in zip(names, ('title', 'race')):
            print(n, end=': ', flush=True); v = convert(*find(d, n)); open(tmp + '/a.vgm', 'wb').write(v)
            subprocess.check_call(cmd + [tmp + '/a.vgm', out + '/%s.xgc' % o] + sys.argv[4:])
    open(out + '/songs.res', 'w').write('BIN bgm_race   "../local_music/race.xgc"   256 256 0 NONE TRUE\nBIN bgm_title  "../local_music/title.xgc"  256 256 0 NONE TRUE\n')
