#!/usr/bin/env python3
"""Turn the game's SWF into the PSP data folder.
usage: convert.py <CatGame_android.swf> <embed.json from transpile.py> <output data dir>
Needs only the standard library, plus the miniaudio package to decode the MP3 sound effects. The Windows installer uses this same file."""
import sys, os, re, struct, zlib, json, html
from array import array
class ConvertError(Exception): pass

class Bits:
    def __init__(s, b, p): s.b, s.p, s.n = b, p, 0
    def u(s, n):
        v = 0
        for _ in range(n):
            v = v << 1 | (s.b[s.p] >> (7 - s.n)) & 1; s.n += 1
            if s.n == 8: s.n = 0; s.p += 1
        return v
    def s_(s, n): v = s.u(n); return v - (1 << n) if n and v >> (n - 1) else v
    def end(s): return s.p + (s.n > 0)
def rect(b, p): r = Bits(b, p); n = r.u(5); x0, x1, y0, y1 = (r.s_(n) for _ in range(4)); return (x0, y0, x1, y1), r.end()
def matrix(b, p):
    r = Bits(b, p); a = d = 1.0; m = n = 0.0
    if r.u(1): k = r.u(5); a = r.s_(k) / 65536; d = r.s_(k) / 65536
    if r.u(1): k = r.u(5); m = r.s_(k) / 65536; n = r.s_(k) / 65536
    k = r.u(5); x = r.s_(k); y = r.s_(k); return (a, m, n, d, x, y), r.end()      # a b c d tx ty (twips)
def cstr(b, p): e = b.index(0, p); return b[p:e].decode('utf8'), e + 1
def tags(b, p, end):
    while p < end:
        h, = struct.unpack_from('<H', b, p); p += 2; t, n = h >> 6, h & 63
        if n == 63: n, = struct.unpack_from('<I', b, p); p += 4
        yield t, p, n; p += n
        if t == 0: return

class Swf:
    def __init__(s, path):
        
        with open(path, 'rb') as f: d = f.read()
        if d[:3] not in (b'CWS', b'FWS'): raise ConvertError('The game file inside the APK is damaged.')
        b = zlib.decompress(d[8:]) if d[:1] == b'C' else d[8:]; s.b = b; _, p = rect(b, 0); p += 4
        s.shape, s.sprite, s.sound, s.bin, s.img, s.sym = {}, {}, {}, {}, {}, {}
        for t, p, n in tags(b, p, len(b)):
            cid = struct.unpack_from('<H', b, p)[0] if n >= 2 else 0
            if t in (2, 22, 32, 83): s.shape[cid] = rect(b, p + 2)[0]
            elif t in (11, 33): s.shape[cid] = rect(b, p + 2)[0]
            elif t == 39: s.sprite[cid] = list(s.places(p + 4, p + n))
            elif t == 14: s.sound[cid] = b[p + 2:p + n]
            elif t == 87: s.bin[cid] = b[p + 6:p + n]
            elif t in (20, 36): s.img[cid] = (t, b[p + 2:p + n])
            elif t == 76:
                k, = struct.unpack_from('<H', b, p); q = p + 2
                for _ in range(k): c, = struct.unpack_from('<H', b, q); name, q = cstr(b, q + 2); s.sym[name] = c
        s.cache = {}
    def places(s, p, end):
        b = s.b; objs = {}
        for t, p, n in tags(b, p, end):
            if t == 1: break                         # first frame only
            if t not in (26, 70): continue
            f = b[p]; p += 1; f2 = 0
            if t == 70: f2 = b[p]; p += 1
            depth, = struct.unpack_from('<H', b, p); p += 2; cid = None; m = (1.0, 0.0, 0.0, 1.0, 0, 0); name = ''
            if f2 & 8: _, p = cstr(b, p)
            if f & 2: cid, = struct.unpack_from('<H', b, p); p += 2
            if f & 4: m, p = matrix(b, p)
            if f & 8:
                r = Bits(b, p); a, mu = r.u(1), r.u(1); k = r.u(4)
                for _ in range(4 * (a + mu)): r.u(k)
                p = r.end()
            if f & 16: p += 2
            if f & 32: name, p = cstr(b, p)
            if cid is not None: objs[depth] = (cid, m, name)
        for d in sorted(objs): yield objs[d]
    def bounds(s, cid):
        if cid in s.cache: return s.cache[cid]
        r = s.shape.get(cid)
        if r is None and cid in s.sprite:
            r = None
            for c, m, _ in s.sprite[cid]:
                q = xf(s.bounds(c), m)
                if q: r = q if r is None else (min(r[0], q[0]), min(r[1], q[1]), max(r[2], q[2]), max(r[3], q[3]))
        s.cache[cid] = r; return r
    def image(s, cid):
        """(width, height, palette of (r,g,b,a), one index byte per pixel); fully transparent pixels are all (0,0,0,0)"""
        t, d = s.img[cid]; fmt = d[0]; w, h = struct.unpack_from('<HH', d, 1); un = lambda c, al: min(255, (c * 255 + al // 2) // al)
        if fmt == 3:
            n = d[5] + 1; raw = zlib.decompress(d[6:]); e = 4 if t == 36 else 3; st = (w + 3) & ~3; body = raw[n * e:]
            px = b''.join(body[y * st:y * st + w] for y in range(h)); col = {i: (*raw[i * e:i * e + 3], raw[i * e + 3] if e == 4 else 255) for i in set(px)}
        else:
            px = memoryview(zlib.decompress(d[5:])[:w * h * 4]).cast('I'); col = {}
            for v in set(px): q = struct.pack('=I', v); col[v] = (q[1], q[2], q[3], q[0] if t == 36 else 255)
        if t == 36: col = {k: (0, 0, 0, 0) if not c[3] else (un(c[0], c[3]), un(c[1], c[3]), un(c[2], c[3]), c[3]) for k, c in col.items()}        # un-premultiply
        pal = sorted(set(col.values()))
        if len(pal) > 256: raise ConvertError('A texture has more colours than expected.')
        at = {c: i for i, c in enumerate(pal)}; ix = {k: at[c] for k, c in col.items()}; return w, h, pal, bytes(map(ix.__getitem__, px))
def xf(r, m):
    if r is None: return None
    a, b, c, d, x, y = m; P = [(a * u + c * v + x, b * u + d * v + y) for u in (r[0], r[2]) for v in (r[1], r[3])]
    return min(p[0] for p in P), min(p[1] for p in P), max(p[0] for p in P), max(p[1] for p in P)

def maps(swf, emb, out):
    """level layouts: every object placed on the timeline of a Map* symbol"""
    os.makedirs(out + '/maps', exist_ok=True); byid = {}
    for n, i in swf.sym.items():
        if n.split('.')[-1] in emb: byid[i] = emb[n.split('.')[-1]]['cid']
    base = emb['HeroScript']['cid']; n = tot = 0
    for name, e in emb.items():
        if 'FlMovieClip' not in e['base'] or not re.match(r'(Map\d|TestMap|LevelSelectionMap)', name): continue
        rec, names = b'', b'\0'; k = 0
        for cid, m, nm in swf.sprite.get(swf.sym[name], []):
            r = xf(swf.bounds(cid), m); w, h = ((r[2] - r[0]) / 20, (r[3] - r[1]) / 20) if r else (0, 0); off = 0
            if nm: off = len(names); names += nm.encode('latin1', 'replace') + b'\0'
            rec += struct.pack('<HH8f', byid.get(cid, 0), off, m[4] / 20, m[5] / 20, w, h, *m[:4]); k += 1
        write('%s/maps/%s.bin' % (out, name), struct.pack('<i', k) + rec + names); n += 1; tot += k
    print_('  %d level maps, %d placed objects' % (n, tot))

def pack(rects, W=512, H=512):
    """shelf packing into W x H pages, 1 px gap"""
    pages = []; pos = {}
    for i in sorted(range(len(rects)), key=lambda i: (-rects[i][1], -rects[i][0])):
        w, h = rects[i]
        for pi, (shelves, bottom) in enumerate(pages):
            for sh in shelves:
                if sh[1] >= h and sh[2] + w <= W: pos[i] = (pi, sh[2], sh[0]); sh[2] += w + 1; break
            else:
                if bottom + h <= H: shelves.append([bottom, h, w + 1]); pos[i] = (pi, 0, bottom); pages[pi][1] = bottom + h + 1
                else: continue
            break
        else: pages.append([[[0, h, w + 1]], h + 1]); pos[i] = (len(pages) - 1, 0, 0)
    return pos, pages
def atlas(swf, idx, sheet, xmln, out, swizzle=True):
    W, Hs, cols, ix = swf.image(swf.sym[sheet]); xml = swf.bin[swf.sym[xmln]].decode('utf8'); subs = []
    for s in re.findall(r'<SubTexture ([^>]*?)/?>', xml):
        d = dict(re.findall(r'(\w+)="([^"]*)"', s)); g = lambda k, z=0: int(float(d.get(k, z)))
        subs.append((d['name'], g('x'), g('y'), g('width'), g('height'), g('frameX'), g('frameY'), g('frameWidth'), g('frameHeight')))
    subs = list({s[0]: s for s in subs}.values())
    subs.sort(key=lambda s: (s[0].lower(), s[0])); uniq = {}; rl = []
    for s in subs:
        k = s[1:5]
        if k not in uniq: uniq[k] = len(rl); rl.append((s[3], s[4]))
    pos, pages = pack(rl); zero = cols.index((0, 0, 0, 0)) if (0, 0, 0, 0) in cols else 0
    hs = [min(512, 1 << (b - 1).bit_length()) for _, b in pages]; P = [bytearray([zero]) * (512 * h) for h in hs]
    for (x, y, w, h), i in uniq.items():
        p, u, v = pos[i]; w = min(w, W - x)
        for r in range(min(h, Hs - y)): o = (v + r) * 512 + u; q = (y + r) * W + x; P[p][o:o + w] = ix[q:q + w]
    names = b''; rec = b''
    for n, x, y, w, h, fx, fy, fw, fh in subs:
        p, u, v = pos[uniq[(x, y, w, h)]]
        if fw <= 0 or fh <= 0: fx = fy = 0; fw, fh = w, h
        rec += struct.pack('<i10h', len(names), p, u, v, w, h, -fx, -fy, fw, fh, 0); names += n.encode() + b'\0'
    write('%s/atlas%d.bin' % (out, idx), struct.pack('<ii', len(subs), len(P)) + b''.join(struct.pack('<hh', 512, h) for h in hs) + rec + names)
    clut = b''.join(map(bytes, cols)).ljust(1024, b'\0')
    for i, p in enumerate(P):
        if swizzle: p = b''.join(p[(by + r) * 512 + bx:(by + r) * 512 + bx + 16] for by in range(0, hs[i], 8) for bx in range(0, 512, 16) for r in range(8))     # PSP swizzle: 16 x 8 byte blocks
        write('%s/tex%d_%d.bin' % (out, idx, i), clut + bytes(p))
    print_('  %-28s %4d sprites, %3d colours, %d pages' % (sheet.split('_')[1], len(subs), len(cols), len(P)))

def strings(swf, out):
    for l in ('en', 'fr', 'it', 'de', 'es', 'pt'):
        n = 'StringsManager_StringXML' + ('' if l == 'en' else '_' + l); o = b''; k = 0
        x = re.sub(r'<!--.*?-->', '', swf.bin[swf.sym[n]].decode('utf-8-sig'), flags=re.S)      # some files are not valid XML, so no XML parser
        x = patch(x) if l == 'en' else x
        for m in re.finditer(r'<string\s+name="([^"]*)"\s+value="([^"]*)"', x):
            A, B = (html.unescape(g).encode('utf-16le') for g in m.groups()); o += struct.pack('<HH', len(A) // 2, len(B) // 2) + A + B; k += 1
        if k < 50: raise ConvertError('Could not read the game text (%s).' % l)
        write('%s/str_%s.bin' % (out, l), struct.pack('<H', k) + o)
PSPTEXT = {'tutorial_0': 'press left or right to walk.', 'tutorial_4': 'double press left or right and hold to run.', 'tutorial_5': 'press the opposite direction while climbing to do a wall-jump.',
           'tutorial_10': 'press left or right to ascend in the water.', 'tutorial_11': 'step on a pink spot and press triangle to change cat.', 'tutorial_15': 'you can adjust the double press speed from the pause menu.',
           'continue': 'press x to continue..', 'panel_tap_to_play': 'press x to play', 'sensitivity_1': 'press speed'}
def patch(x):
    """the phone version talks about tapping; say which PSP button instead"""
    for k, v in PSPTEXT.items(): x = re.sub(r'(<string\s+name="%s"\s+value=")[^"]*' % k, lambda m: m.group(1) + v, x)
    return x
def adpcm(d):
    """SWF ADPCM -> mono 16-bit samples, sample rate"""
    fl = d[0]; ch = 1 + (fl & 1); r = Bits(d, 5); n, = struct.unpack_from('<I', d, 1); bits = r.u(2) + 2; out = [array('h') for _ in range(ch)]
    adj = {2: [-1, 2], 3: [-1, -1, 2, 4], 4: [-1, -1, -1, -1, 2, 4, 6, 8], 5: [-1] * 8 + [1, 2, 4, 6, 8, 10, 13, 16]}[bits]; step = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]
    hi = 1 << (bits - 1)
    while len(out[-1]) < n:
        st = [[r.s_(16), r.u(6)] for _ in range(ch)]
        for c in range(ch): out[c].append(st[c][0])
        for _ in range(min(4095, n - len(out[-1]))):
            for c in range(ch):
                v = r.u(bits); s = step[st[c][1]]; m = v & (hi - 1); q = s >> (bits - 1)
                for b in range(bits - 1):
                    if m >> (bits - 2 - b) & 1: q += s >> b
                p = st[c][0] + (-q if v & hi else q); p = max(-32768, min(32767, p)); st[c] = [p, max(0, min(88, st[c][1] + adj[m]))]; out[c].append(p)
    return (out[0] if ch == 1 else array('h', ((a + b) // 2 for a, b in zip(*out)))), [5512, 11025, 22050, 44100][fl >> 2 & 3]
def pcm22k(name, d):
    """one sound effect as mono 16-bit samples at 22050 Hz"""
    fl = d[0]; fmt = fl >> 4
    if fmt == 2:
        import miniaudio
        return miniaudio.decode(d[7:], miniaudio.SampleFormat.SIGNED16, 1, 22050).samples
    if fmt == 1: a, rate = adpcm(d)
    elif fmt in (0, 3) and fl & 2: a = array('h', d[5:5 + (len(d) - 5) // 2 * 2]); rate = [5512, 11025, 22050, 44100][fl >> 2 & 3]; a = a[::2] if fl & 1 else a
    else: raise ConvertError('Unexpected sound format %d in %s.' % (fmt, name))
    if rate >= 22050: k = rate // 22050; return array('h', (sum(a[i:i + k]) // k for i in range(0, len(a) - k + 1, k)))
    k = 22050 // rate; b = list(a) + [a[-1]]; return array('h', ((b[i] * (k - j) + b[i + 1] * j) // k for i in range(len(a)) for j in range(k)))
def sounds(swf, emb, out, tick=lambda i, n: None):
    os.makedirs(out + '/music', exist_ok=True); idx = []; blob = []; pos = nm = 0; todo = [(n, e) for n, e in sorted(emb.items(), key=lambda x: x[1]['cid']) if 'Sound' in e['base']]
    for i, (name, e) in enumerate(todo):
        tick(i, len(todo)); d = swf.sound.get(swf.sym.get(name, -1))
        if d is None: raise ConvertError('The sound %s is missing.' % name)
        if name.startswith('Music') and d[0] >> 4 == 2: write('%s/music/%s.mp3' % (out, name), d[7:]); nm += 1; continue
        a = pcm22k(name, d); lo, hi = 0, len(a) - 1
        while lo < len(a) and abs(a[lo]) <= 40: lo += 1
        while hi > lo and abs(a[hi]) <= 40: hi -= 1
        if lo < len(a): a = a[max(0, lo - 32):hi + 64]           # drop the mp3 encoder's leading silence
        idx.append((e['cid'], pos, len(a))); blob.append(a.tobytes()); pos += len(a)
    write(out + '/sfx.bin', struct.pack('<i', len(idx)) + b''.join(struct.pack('<iii', *i) for i in idx) + b''.join(blob)); print_('  %d sound effects (%.1f MB), %d music tracks' % (len(idx), pos * 2 / 1e6, nm))

def png_read(b):
    """8-bit, non-interlaced RGB(A) PNG -> width, height, rows of RGB"""
    if b[:8] != b'\x89PNG\r\n\x1a\n': raise ConvertError('not a PNG')
    p = 8; dat = b''; plte = b''
    while p < len(b):
        n, k = struct.unpack_from('>I4s', b, p); c = b[p + 8:p + 8 + n]; p += n + 12
        if k == b'IHDR': w, h, bd, ct, _, _, il = struct.unpack('>IIBBBBB', c)
        elif k == b'IDAT': dat += c
        elif k == b'PLTE': plte = c
    if bd != 8 or il or ct not in (2, 3, 6): raise ConvertError('unsupported PNG')
    B = {2: 3, 3: 1, 6: 4}[ct]; raw = zlib.decompress(dat); st = w * B; prev = bytearray(st); rows = []
    for y in range(h):
        f = raw[y * (st + 1)]; l = bytearray(raw[y * (st + 1) + 1:(y + 1) * (st + 1)])
        for i in range(st if f else 0):
            a = l[i - B] if i >= B else 0; u = prev[i]; c = prev[i - B] if i >= B else 0
            if f == 1: v = a
            elif f == 2: v = u
            elif f == 3: v = (a + u) // 2
            else: q = a + u - c; pa, pb, pc = abs(q - a), abs(q - u), abs(q - c); v = a if pa <= pb and pa <= pc else u if pb <= pc else c
            l[i] = (l[i] + v) & 255
        prev = l; rows.append(l if B == 3 else bytearray(x for i in range(w) for x in (plte[l[i] * 3:l[i] * 3 + 3] if B == 1 else l[i * 4:i * 4 + 3])))
    return w, h, rows
def png_write(w, h, rows):
    ck = lambda k, c: struct.pack('>I', len(c)) + k + c + struct.pack('>I', zlib.crc32(k + c)); return b'\x89PNG\r\n\x1a\n' + ck(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + ck(b'IDAT', zlib.compress(b''.join(b'\0' + bytes(r) for r in rows), 9)) + ck(b'IEND', b'')
def icon(png):
    """the app's square icon cropped and scaled (area average) to the PSP's 144 x 80"""
    w, h, rows = png_read(png); kh = w * 80 // 144; y0 = (h - kh) // 2; W, H = 144, 80
    def spans(n, m): return [[(k, min(k + 1, (i + 1) * n / m) - max(k, i * n / m)) for k in range(int(i * n / m), min(n, int((i + 1) * n / m) + 1)) if min(k + 1, (i + 1) * n / m) > max(k, i * n / m)] for i in range(m)]
    sx, sy = spans(w, W), spans(kh, H); out = []
    for ys in sy:
        l = bytearray()
        for xs in sx:
            t = sum(a * b for _, a in ys for _, b in xs)
            for c in range(3): l.append(min(255, int(sum(rows[y0 + y][x * 3 + c] * a * b for y, a in ys for x, b in xs) / t + 0.5)))
        out.append(l)
    return png_write(W, H, out)

def write(p, b):
    with open(p, 'wb') as f: f.write(b)
print_ = lambda *a: None
SHEETS = (('SpriteSheet', 'SpriteSheetXML'), ('HudSpriteSheet', 'HudSpriteSheetXML'), ('Group1Sheet', 'Group1XML'), ('IntroSpriteSheet', 'IntroSpriteSheetXML'), ('Intro2SpriteSheet', 'Intro2SpriteSheetXML'))
def convert(swf_path, emb, out, progress=lambda pct, text: None, swizzle=True, sound=True):
    """write the whole data folder. progress(percent, text) may raise to stop."""
    os.makedirs(out, exist_ok=True); progress(0, 'Reading the game...'); s = Swf(swf_path)
    missing = [n for n in emb if n not in s.sym and n.split('.')[-1] not in {k.split('.')[-1] for k in s.sym}]
    if missing: raise ConvertError('This is a different version of the game: %d parts are missing (%s...).' % (len(missing), missing[0]))
    for i, (sh, x) in enumerate(SHEETS): progress(8 + i * 8, 'Converting graphics (%d of 5)...' % (i + 1)); atlas(s, i, 'TextureManager_' + sh, 'TextureManager_' + x, out, swizzle)
    progress(48, 'Converting levels...'); maps(s, emb, out); progress(60, 'Converting text...'); strings(s, out)
    if sound: sounds(s, emb, out, lambda i, n: progress(62 + i * 38 // n, 'Converting sound (%d of %d)...' % (i + 1, n)))
if __name__ == '__main__':
    print_ = print; a = [x for x in sys.argv[1:] if not x.startswith('--')]; print('reading', os.path.basename(a[0]))
    convert(a[0], json.load(open(a[1]))['embed'], a[2], swizzle='--linear' not in sys.argv, sound='--nosound' not in sys.argv)
    f = os.path.join(os.path.dirname(a[0]), 'AppIconsForPublish', 'Icon-60@3x.png')
    if os.path.exists(f): write(a[2] + '/../ICON0.PNG', icon(open(f, 'rb').read()))
