"""Super Cat Bros. for PSP: installer window. Run it beside the release's PSP folder.
Based on the Xbox preparation tool of RampageRE by GTTeancum (https://github.com/GTTeancum/RampageRE), GPL-3.0. This file is GPL-3.0 too."""
from pathlib import Path
import argparse, json, os, queue, sys, tempfile, threading, time, traceback, zipfile
import tkinter as tk
from tkinter import filedialog, messagebox, ttk
import engine
from engine import Cancelled, PrepError
VERSION = engine.info()['version']
def package_root(): return Path(sys.executable if getattr(sys, 'frozen', False) else __file__).resolve().parent

class App:
    def __init__(self, root, package=None):
        self.root = root; self.package = Path(package) if package else package_root()
        self.events = queue.Queue(); self.cancel = threading.Event(); self.running = self.closing = False
        self.apk = tk.StringVar(); self.card = tk.StringVar(); self.with_card = tk.BooleanVar(value=False)
        self.status = tk.StringVar(value='Choose your APK to begin.')
        root.title('Super Cat Bros. for PSP - Installer ' + VERSION); root.minsize(680, 0)
        try: root.iconbitmap(default=str(engine.HERE / 'icon.ico'))
        except tk.TclError: pass
        style = ttk.Style()
        if 'vista' in style.theme_names(): style.theme_use('vista')
        style.configure('Title.TLabel', font=('Segoe UI', 21, 'bold')); style.configure('Sub.TLabel', font=('Segoe UI', 11)); style.configure('Go.TButton', font=('Segoe UI', 10, 'bold'))
        frame = ttk.Frame(root, padding=24); frame.pack(fill='both', expand=True); say = lambda parent, text, **k: ttk.Label(parent, text=text, wraplength=640, justify='left').pack(anchor='w', **k)
        ttk.Label(frame, text='Install Super Cat Bros. on your PSP', style='Title.TLabel').pack(anchor='w')
        ttk.Label(frame, text='Super Cat Tales  /  PlayStation Portable', style='Sub.TLabel').pack(anchor='w', pady=(4, 14))
        say(frame, 'The graphics, levels and music are not included. This program makes them from your own copy of the Android game.', pady=(0, 16))
        self.inputs = []
        box = ttk.LabelFrame(frame, text='1. Your Android game (required)', padding=12); box.pack(fill='x')
        say(box, 'Choose the APK of Super Cat Bros. version 1.0.13 (about 33 MB).')
        row = ttk.Frame(box); row.pack(fill='x', pady=(8, 0))
        e = ttk.Entry(row, textvariable=self.apk); e.pack(side='left', fill='x', expand=True)
        b = ttk.Button(row, text='Browse...', command=self.pick_apk); b.pack(side='left', padx=(6, 0)); self.inputs += [e, b]
        box = ttk.LabelFrame(frame, text='2. Copy to the PSP (optional)', padding=12); box.pack(fill='x', pady=(14, 0))
        t = ttk.Checkbutton(box, text='Also copy the finished game to my Memory Stick or PPSSPP', variable=self.with_card, command=self.toggle_card); t.pack(anchor='w'); self.inputs.append(t)
        say(box, 'Connect the PSP with USB and choose its drive. For PPSSPP, choose its memstick folder. Your saved progress there is kept.', pady=(4, 0))
        row = ttk.Frame(box); row.pack(fill='x', pady=(8, 0))
        self.card_box = ttk.Combobox(row, textvariable=self.card, postcommand=self.list_cards); self.card_box.pack(side='left', fill='x', expand=True)
        b = ttk.Button(row, text='Browse...', command=self.pick_card); b.pack(side='left', padx=(6, 0)); self.card_inputs = [self.card_box, b]; self.inputs += self.card_inputs
        say(frame, 'The game is also kept here, ready to copy by hand:\n' + str(self.package / engine.GAME), pady=(16, 0))
        self.bar = ttk.Progressbar(frame, mode='determinate', maximum=100); self.bar.pack(fill='x', pady=(16, 8))
        ttk.Label(frame, textvariable=self.status, wraplength=640).pack(anchor='w')
        row = ttk.Frame(frame); row.pack(side='bottom', fill='x', pady=(16, 0))
        self.open_button = ttk.Button(row, text='Open folder', command=self.open_folder); self.open_button.pack(side='left')
        self.cancel_button = ttk.Button(row, text='Close', command=self.close); self.cancel_button.pack(side='right')
        self.start_button = ttk.Button(row, text='Install', style='Go.TButton', command=self.start); self.start_button.pack(side='right', padx=8)
        self.toggle_card(); self.open_button.configure(state='normal' if engine.has_data(self.package) else 'disabled')
        root.protocol('WM_DELETE_WINDOW', self.close); self.after_id = root.after(100, self.poll)

    def list_cards(self): self.card_box.configure(values=engine.find_cards())
    def toggle_card(self):
        on = self.with_card.get() and not self.running
        for w in self.card_inputs: w.configure(state='normal' if on else 'disabled')
        if on and not self.card.get():
            found = engine.find_cards()
            if len(found) == 1: self.card.set(found[0])
    def pick_apk(self):
        f = filedialog.askopenfilename(parent=self.root, title='Choose the Super Cat Bros. 1.0.13 APK', filetypes=[('Android app', '*.apk *.xapk *.apks *.zip'), ('All files', '*.*')])
        if f: self.apk.set(os.path.normpath(f))
    def pick_card(self):
        d = filedialog.askdirectory(parent=self.root, title='Choose the PSP drive or the PPSSPP memstick folder', mustexist=True)
        if d: self.card.set(os.path.normpath(d))
    def open_folder(self):
        try: os.startfile(self.package / engine.GAME)
        except (AttributeError, OSError) as e: messagebox.showerror('Open folder', str(e), parent=self.root)

    def set_busy(self, busy):
        self.running = busy
        for w in self.inputs + [self.start_button]: w.configure(state='disabled' if busy else 'normal')
        self.cancel_button.configure(text='Cancel' if busy else 'Close', state='normal'); self.open_button.configure(state='normal' if not busy and engine.has_data(self.package) else 'disabled'); self.toggle_card()
    def start(self):
        if self.running: return
        apk = self.apk.get().strip().strip('"'); card = self.card.get().strip().strip('"') if self.with_card.get() else None
        if not apk: messagebox.showwarning('Choose your APK', 'Choose the Super Cat Bros. 1.0.13 APK first.', parent=self.root); return
        if self.with_card.get():
            if not card: messagebox.showwarning('Choose the PSP', 'Choose the PSP drive or the PPSSPP memstick folder, or untick step 2.', parent=self.root); return
            if not os.path.isdir(card): messagebox.showwarning('Choose the PSP', 'This drive or folder was not found:\n%s\n\nIs the PSP connected and in USB mode?' % card, parent=self.root); return
            if not engine.looks_like_card(card) and not messagebox.askyesno('No PSP folder here', 'There is no PSP folder in:\n%s\n\nCopy the game there anyway? A new PSP folder will be made.' % card, parent=self.root, default='no'): return
        if engine.has_data(self.package) and not messagebox.askyesno('Install again?', 'The game files were already made. Make them again?\n\nThe old files are kept if anything goes wrong.', parent=self.root, default='yes'): return
        self.cancel.clear(); self.bar['value'] = 0; self.status.set('Checking the APK...'); self.set_busy(True); share = 0.45 if card else 1
        def worker():
            put = lambda base, part: lambda pct, text: self.events.put(('progress', (base + pct * part, text)))
            try:
                r = engine.prepare(self.package, apk, self.cancel, put(0, share))
                if card: r['card'] = engine.copy_to_card(self.package, card, self.cancel, put(45, 0.55))
                self.events.put(('done', r))
            except Cancelled as e: self.events.put(('cancelled', str(e)))
            except (PrepError, OSError) as e: self.events.put(('error', str(e)))
            except Exception as e: self.events.put(('error', 'Unexpected error (%s): %s' % (type(e).__name__, e)))
        threading.Thread(target=worker, daemon=False).start()
    def poll(self):
        latest = None
        try:
            while True:
                kind, x = self.events.get_nowait()
                if kind == 'progress': latest = x; continue
                latest = None; self.set_busy(False)
                if self.closing: self.root.destroy(); return
                if kind == 'done':
                    self.bar['value'] = 100; self.status.set('Finished.')
                    messagebox.showinfo('Finished', ('The game is on your Memory Stick:\n%s\n\nLeave USB mode and start it from Game > Memory Stick.' % x['card']) if x.get('card') else 'The game is ready.\n\nCopy the folder "PSP" to the root of your Memory Stick, or open EBOOT.PBP in PPSSPP.\n\nPlease do not share the finished folder: it now contains the game\'s own files.', parent=self.root)
                elif kind == 'cancelled': self.bar['value'] = 0; self.status.set(x)
                else: self.bar['value'] = 0; self.status.set('Not finished.'); messagebox.showerror('Could not install', x, parent=self.root)
        except queue.Empty: pass
        if latest: self.bar['value'] = min(99, latest[0]); self.status.set(latest[1])
        self.after_id = self.root.after(60, self.poll)
    def close(self):
        if not self.running: self.root.destroy(); return
        if messagebox.askyesno('Stop?', 'Stop installing?', parent=self.root, default='no'):
            if not self.running: self.root.destroy(); return
            self.closing = True; self.cancel.set(); self.cancel_button.configure(state='disabled'); self.status.set('Stopping...')

def smoke_test(status_path):
    """checks a built EXE without any game files: window, messages, wrong APKs, sound decoder"""
    st = dict(ok=False, version=VERSION, checks=[]); saved = {n: getattr(messagebox, n) for n in ('showinfo', 'showwarning', 'showerror', 'askyesno')}; root = None; said = []
    def check(name, ok):
        if not ok: raise RuntimeError('failed: ' + name + ' ' + repr(said[-1:]))
        st['checks'].append(name)
    try:
        import io, wave, miniaudio
        w = io.BytesIO(); f = wave.open(w, 'wb'); f.setnchannels(1); f.setsampwidth(2); f.setframerate(44100); f.writeframes(b'\0\x10' * 4410); f.close()
        check('sound decoder works', abs(len(miniaudio.decode(w.getvalue(), miniaudio.SampleFormat.SIGNED16, 1, 22050).samples) - 2205) < 8)
        for n in ('showinfo', 'showwarning', 'showerror'): setattr(messagebox, n, lambda t, x, kind=n, **k: said.append((kind, x)))
        messagebox.askyesno = lambda *a, **k: False
        with tempfile.TemporaryDirectory(prefix='supercat-smoke-') as t:
            t = Path(t); pk = t / 'release'; (pk / engine.GAME).mkdir(parents=True); root = tk.Tk(); app = App(root, pk); root.update(); check('window opens', root.winfo_width() > 400)
            def run(path):
                app.apk.set(str(path)); app.start(); end = time.monotonic() + 20
                while app.running and time.monotonic() < end: root.update(); time.sleep(0.02)
                return said[-1]
            app.start(); check('missing APK is reported', said[-1][0] == 'showwarning')
            check('missing EBOOT is reported', 'EBOOT.PBP was not found' in run(t / 'none.apk')[1])
            engine.check_eboot = lambda p: [b''] * 8
            (t / 'bad.apk').write_bytes(b'not a zip'); check('damaged APK is reported', 'not an APK' in run(t / 'bad.apk')[1])
            for n, man, want in (('store.apk', 'com.uptodown.x'.encode('utf-16le'), 'Uptodown'), ('other.apk', b'xx', 'different app')):
                with zipfile.ZipFile(t / n, 'w') as z: z.writestr('AndroidManifest.xml', man)
                check(n + ' is reported', want in run(t / n)[1])
            with zipfile.ZipFile(t / 'ver.apk', 'w') as z: z.writestr(engine.SWF, b'x')
            check('other version is reported', 'not version 1.0.13' in run(t / 'ver.apk')[1]); check('nothing left behind', not list((pk / engine.GAME).iterdir()))
            root.after_cancel(app.after_id); root.destroy(); root = None; st['ok'] = True
    except Exception as e: st['error'] = str(e); st['traceback'] = traceback.format_exc()
    finally:
        if root is not None: root.destroy()
        for n, f in saved.items(): setattr(messagebox, n, f)
        Path(status_path).write_text(json.dumps(st, indent=2) + '\n', encoding='utf-8')
    return 0 if st['ok'] else 1

def main():
    p = argparse.ArgumentParser(description='Install Super Cat Bros. for PSP from your own APK.'); p.add_argument('--package', type=Path, help='folder that holds PSP/GAME/SuperCat (default: beside this program)')
    p.add_argument('--smoke-test', type=Path, metavar='RESULT.json', help='self-test without game files'); p.add_argument('--headless', type=Path, metavar='APK', help='install without the window'); p.add_argument('--card', type=Path, help='with --headless: also copy to this Memory Stick'); p.add_argument('--log', type=Path)
    a = p.parse_args()
    if a.smoke_test: return smoke_test(a.smoke_test)
    if a.headless:
        try: r = engine.prepare(a.package or package_root(), a.headless); r.update(card=engine.copy_to_card(a.package or package_root(), a.card)) if a.card else None; code = 0
        except PrepError as e: r = dict(error=str(e)); code = 1
        if a.log: a.log.write_text(json.dumps(r, indent=2), encoding='utf-8')
        if sys.stdout: print(json.dumps(r, indent=2))
        return code
    if os.name == 'nt':
        try: import ctypes; ctypes.windll.shcore.SetProcessDpiAwareness(1)
        except (AttributeError, OSError): pass
    root = tk.Tk(); App(root, a.package); root.mainloop(); return 0
if __name__ == '__main__': raise SystemExit(main())
