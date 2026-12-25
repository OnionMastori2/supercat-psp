"""What the installer window does: check the APK, convert it, and put the result in place. No GUI code here.
Part of the Super Cat Bros. PSP installer, GPL-3.0. Staging and safety rules follow RampageRE's Xbox preparation tool."""
from pathlib import Path
import hashlib, io, json, os, shutil, struct, sys, tempfile, zipfile
HERE = Path(getattr(sys, '_MEIPASS', Path(__file__).resolve().parent))
if not getattr(sys, 'frozen', False): sys.path.insert(0, str(HERE.parent / 'tools'))
import convert

GAME = Path('PSP') / 'GAME' / 'SuperCat'
SWF = 'assets/CatGame_android.swf'
ICON = 'assets/AppIconsForPublish/Icon-60@3x.png'
STAGE, BACKUP, NEED = '._supercat-new', '._supercat-old', 80 * 1024 * 1024
class PrepError(Exception): pass
class Cancelled(Exception): pass
def info(): return json.loads((HERE / 'build_info.json').read_text(encoding='utf-8'))
def sha(b): return hashlib.sha256(b).hexdigest()

# ---- the APK
def _names(z): return {n.replace('\\', '/') for n in z.namelist()}
def open_apk(path):
    """the zip that holds the game, also when it is packed inside an .xapk / .apks / .zip"""
    path = Path(path)
    if path.is_dir(): raise PrepError('That is a folder. Choose the APK file itself.')
    if not path.is_file(): raise PrepError('File not found:\n%s' % path)
    try: z = zipfile.ZipFile(path)
    except (zipfile.BadZipFile, OSError): raise PrepError('%s is not an APK file, or it is damaged. Try downloading it again.' % path.name) from None
    names = _names(z)
    if SWF in names: return z
    for n in sorted(names):
        if n.lower().endswith('.apk'):
            try: inner = zipfile.ZipFile(io.BytesIO(z.read(n)))
            except zipfile.BadZipFile: continue
            if SWF in _names(inner): z.close(); return inner
            inner.close()
    man = z.read('AndroidManifest.xml') if 'AndroidManifest.xml' in names else b''; z.close()
    if 'com.uptodown'.encode('utf-16le') in man or b'com.uptodown' in man:
        raise PrepError('This is the Uptodown store app, not the game.\n\nUptodown sometimes hands out its own app under the game\'s name. You need the real APK: Super Cat Bros. 1.0.13 (about 33 MB).')
    if not man: raise PrepError('%s is not an Android app.' % path.name)
    raise PrepError('%s is a different app, or a newer Super Cat Tales that was built another way.\n\nThis port needs Super Cat Bros. 1.0.13 (about 33 MB).' % path.name)
def check_apk(path):
    """returns (swf bytes, icon bytes or None)"""
    with open_apk(path) as z:
        try: swf = z.read(SWF); icon = z.read(ICON) if ICON in _names(z) else None
        except (zipfile.BadZipFile, zipfile.LargeZipFile, OSError, RuntimeError, __import__('zlib').error): raise PrepError('The APK is damaged. Try downloading it again.') from None
    if sha(swf) != info()['swf_sha256']: raise PrepError('This is Super Cat Bros., but not version 1.0.13.\n\nThe PSP program was made from 1.0.13 and only works with that version\'s files.')
    return swf, icon

# ---- the EBOOT
def pbp_parts(b):
    if b[:4] != b'\0PBP' or len(b) < 40: raise PrepError('EBOOT.PBP is damaged. Extract the download again.')
    o = list(struct.unpack_from('<8I', b, 8)) + [len(b)]
    if sorted(o) != o: raise PrepError('EBOOT.PBP is damaged. Extract the download again.')
    return [b[o[i]:o[i + 1]] for i in range(8)]
def pbp_join(parts):
    o = 40; off = []
    for p in parts: off.append(o); o += len(p)
    return b'\0PBP' + struct.pack('<I8I', 0x10000, *off) + b''.join(parts)
def check_eboot(package):
    f = Path(package) / GAME / 'EBOOT.PBP'
    if not f.is_file(): raise PrepError('EBOOT.PBP was not found.\n\nExtract the whole download first and run this program from the extracted folder. It should be beside the folder "PSP".')
    p = pbp_parts(f.read_bytes())
    if sha(p[6]) != info()['program_sha256']: raise PrepError('EBOOT.PBP does not belong to this version of the installer. Extract the whole download again into a new folder.')
    return p

# ---- preparing
def has_data(package): return (Path(package) / GAME / 'data').is_dir()
def recover(package):
    """finish or undo what an interrupted run left behind"""
    g = Path(package) / GAME; old = g / BACKUP
    if old.is_dir() and not (g / 'data').exists(): old.rename(g / 'data')
    for p in (g / STAGE, old):
        if p.is_dir(): shutil.rmtree(p, ignore_errors=True)
def prepare(package, apk, cancel=None, progress=lambda pct, text: None):
    package = Path(package); g = package / GAME
    def step(pct, text):
        if cancel is not None and cancel.is_set(): raise Cancelled('Cancelled. Nothing was changed.')
        progress(pct, text)
    step(0, 'Checking the APK...'); parts = check_eboot(package); swf, icon = check_apk(apk); recover(package)
    if shutil.disk_usage(g).free < NEED: raise PrepError('Not enough free space. About 80 MB is needed in:\n%s' % g)
    stage = g / STAGE
    try:
        stage.mkdir()
        with tempfile.TemporaryDirectory(prefix='supercat-') as t:
            f = Path(t) / 'game.swf'; f.write_bytes(swf)
            try: convert.convert(str(f), info()['embed'], str(stage), lambda p, s: step(2 + p * 0.9, s))
            except convert.ConvertError as e: raise PrepError(str(e)) from e
        step(94, 'Checking the result...'); want = info()['files']; got = {p.relative_to(stage).as_posix(): p for p in stage.rglob('*') if p.is_file()}
        if set(got) != set(want): raise PrepError('Some files were not created. Please report this.')
        for n, h in want.items():
            if h and sha(got[n].read_bytes()) != h: raise PrepError('%s did not convert correctly. Please try again.' % n)
        if icon:
            try: parts[1] = convert.icon(icon)
            except Exception: pass                  # keep the plain icon
        step(98, 'Finishing...'); data, old = g / 'data', g / BACKUP
        if data.exists(): data.rename(old)
        try: stage.rename(data)
        except OSError:
            if old.exists(): old.rename(data)
            raise
        tmp = g / 'EBOOT.new'; tmp.write_bytes(pbp_join(parts)); os.replace(tmp, g / 'EBOOT.PBP'); shutil.rmtree(old, ignore_errors=True)
    except PermissionError as e: raise PrepError('Windows did not allow writing to:\n%s\n\nMove the extracted folder somewhere else, such as your Desktop.' % g) from e
    finally: shutil.rmtree(stage, ignore_errors=True)
    progress(100, 'Done.'); return dict(files=len(want), folder=str(g))

# ---- copying to the Memory Stick or PPSSPP
def card_root(path):
    """accept the card itself, or its PSP, GAME or SuperCat folder"""
    p = Path(path)
    for tail in (('psp', 'game', 'supercat'), ('psp', 'game'), ('psp',)):
        if tuple(x.lower() for x in p.parts[-len(tail):]) == tail: return Path(*p.parts[:-len(tail)])
    return p
def looks_like_card(path): return (card_root(path) / 'PSP').is_dir()
def find_cards():
    if os.name != 'nt': return []
    import ctypes; k = ctypes.windll.kernel32; mask = k.GetLogicalDrives(); old = k.SetErrorMode(1); r = []       # 1: no "insert a disk" boxes
    for i in range(2, 26):
        d = '%c:\\' % (65 + i)
        if mask >> i & 1 and k.GetDriveTypeW(ctypes.c_wchar_p(d)) in (2, 3) and os.path.isdir(d + 'PSP'): r.append(d)
    k.SetErrorMode(old); return r
def copy_to_card(package, dest, cancel=None, progress=lambda pct, text: None):
    src = Path(package) / GAME; root = card_root(dest); out = root / GAME
    if not root.is_dir(): raise PrepError('The Memory Stick folder was not found:\n%s' % root)
    if out.exists() and out.samefile(src): raise PrepError('That is the folder the game is already in.')
    files = sorted((p for p in src.rglob('*') if p.is_file() and p.name != 'EBOOT.PBP' and not any(x.startswith('._') for x in p.relative_to(src).parts) and not p.name.startswith('save.')), key=str) + [src / 'EBOOT.PBP']      # program last
    total = sum(p.stat().st_size for p in files); done = 0
    have = sum(q.stat().st_size for q in (out / p.relative_to(src) for p in files) if q.is_file())
    if shutil.disk_usage(root).free + have < total + 2 ** 20: raise PrepError('Not enough free space on the Memory Stick. %d MB is needed.' % (total // 2 ** 20 + 1))
    try:
        for p in files:
            if cancel is not None and cancel.is_set(): raise Cancelled('Cancelled. The copy on the Memory Stick is not complete.')
            q = out / p.relative_to(src); q.parent.mkdir(parents=True, exist_ok=True); b = p.read_bytes(); t = q.with_name(q.name + '.new')
            with open(t, 'wb') as f: f.write(b); f.flush(); os.fsync(f.fileno())
            os.replace(t, q); done += len(b); progress(done * 100 / total, 'Copying to %s (%d of %d MB)...' % (root, done // 2 ** 20, total // 2 ** 20))
        for p in files:
            if (out / p.relative_to(src)).stat().st_size != p.stat().st_size: raise PrepError('%s was not copied correctly. Try again.' % p.name)
    except OSError as e: raise PrepError('Could not write to the Memory Stick:\n%s' % e) from e
    return str(out)
