# PyInstaller recipe: one windowed EXE
a = Analysis(['gui.py'], pathex=['.', '../tools'], datas=[('build_info.json', '.'), ('icon.ico', '.')], hiddenimports=['convert', 'miniaudio', '_miniaudio', '_cffi_backend'], excludes=['numpy', 'PIL', 'ssl', '_ssl', '_hashlib', '_bz2', '_lzma', 'unittest', 'pydoc', 'setuptools'])
exe = EXE(PYZ(a.pure), a.scripts, a.binaries, a.datas, name='Install Super Cat PSP', icon='icon.ico', console=False, upx=False)
