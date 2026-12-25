#!/usr/bin/env python3
"""package.py info <embed.json> <EBOOT.PBP> <CatGame_android.swf> <data dir>   writes build_info.json (run by build.sh)
package.py release <installer.exe> <EBOOT.PBP> <licenses dir> <out dir>      makes the download ZIP, without any game files
package.py icons                                                             redraws icon.ico and icon0.png"""
import sys, json, struct, zipfile, zlib, hashlib, shutil
from pathlib import Path
H = Path(__file__).resolve().parent; sys.path.insert(0, str(H.parent / 'tools')); import convert
VERSION = '1.0.0'
def draw(w, h, s):
    """our own icon: a paw print on pink. returns rows of RGB"""
    cx, cy = w / 2, h / 2; el = [(0, .16, .25, .20)] + [(x, y, .095, .125) for x, y in ((-.31, -.05), (-.115, -.24), (.115, -.24), (.31, -.05))]; rows = []
    for y in range(h):
        r = bytearray()
        for x in range(w):
            c = [0, 0, 0]
            for sy in (.17, .5, .83):
                for sx in (.17, .5, .83):
                    X, Y = (x + sx - cx) / s, (y + sy - cy) / s; e = 1.6 / 32 if s > 24 else 0; inn = any(((X - a) / p) ** 2 + ((Y - b) / q) ** 2 < 1 for a, b, p, q in el); out = any(((X - a) / (p + e)) ** 2 + ((Y - b) / (q + e)) ** 2 < 1 for a, b, p, q in el); k = (255, 240, 232) if inn else (122, 38, 78) if out else (255, 119, 168)
                    for i in range(3): c[i] += k[i]
            r += bytes(v // 9 for v in c)
        rows.append(r)
    return rows
def icons():
    convert.write(H / 'icon0.png', convert.png_write(144, 80, draw(144, 80, 80))); im = [(n, convert.png_write(n, n, draw(n, n, n))) for n in (16, 32, 48, 256)]; o = 6 + 16 * len(im); d = struct.pack('<HHH', 0, 1, len(im))
    for n, b in im: d += struct.pack('<BBBBHHII', n % 256, n % 256, 0, 0, 1, 24, len(b), o); o += len(b)
    convert.write(H / 'icon.ico', d + b''.join(b for _, b in im))
def parts(b): o = list(struct.unpack_from('<8I', b, 8)) + [len(b)]; return [b[o[i]:o[i + 1]] for i in range(8)]
def join(p): o = 40; f = []; [f.append(o) or (o := o + len(x)) for x in p]; return b'\0PBP' + struct.pack('<I8I', 0x10000, *f) + b''.join(p)
sha = lambda b: hashlib.sha256(b).hexdigest()
def info(embed, eboot, swf, data):
    d = Path(data); files = {p.relative_to(d).as_posix(): (None if p.name == 'sfx.bin' else sha(p.read_bytes())) for p in sorted(d.rglob('*')) if p.is_file() and not p.name.startswith('.')}       # sfx.bin may differ in the last bit between decoder versions
    e = {k: dict(cid=v['cid'], base=v['base']) for k, v in json.load(open(embed))['embed'].items()}
    (H / 'build_info.json').write_text(json.dumps(dict(version=VERSION, program_sha256=sha(parts(Path(eboot).read_bytes())[6]), swf_sha256=sha(Path(swf).read_bytes()), files=files, embed=e), separators=(',', ':')))
def release(exe, eboot, lic, out):
    name = 'SuperCat-PSP-' + VERSION; r = Path(out) / name; g = r / 'PSP/GAME/SuperCat'; g.mkdir(parents=True, exist_ok=True); (r / 'LICENSES').mkdir(exist_ok=True)
    p = parts(Path(eboot).read_bytes()); p[1] = (H / 'icon0.png').read_bytes(); eb = join(p); want = json.loads((H / 'build_info.json').read_text())['program_sha256']
    if sha(p[6]) != want: raise SystemExit('build_info.json is for another EBOOT')
    (g / 'EBOOT.PBP').write_bytes(eb); shutil.copy(exe, r / 'Install Super Cat PSP.exe'); shutil.copy(H / 'README-release.txt', r / 'README.txt')
    for f in sorted(Path(lic).iterdir()): shutil.copy(f, r / 'LICENSES' / f.name)
    fs = sorted(x for x in r.rglob('*') if x.is_file() and x.name != 'SHA256SUMS.txt'); (r / 'SHA256SUMS.txt').write_text(''.join('%s  %s\n' % (sha(x.read_bytes()), x.relative_to(r).as_posix()) for x in fs))
    z = Path(out) / (name + '.zip')
    with zipfile.ZipFile(z, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as f:
        for x in sorted(r.rglob('*')):
            if x.is_file(): f.write(x, name + '/' + x.relative_to(r).as_posix())
    print(z, z.stat().st_size)
if __name__ == '__main__':
    a = sys.argv[1:]
    if a[:1] == ['icons']: icons()
    elif a[:1] == ['info'] and len(a) == 5: info(*a[1:])
    elif a[:1] == ['release'] and len(a) == 5: release(*a[1:])
    else: print(__doc__)
