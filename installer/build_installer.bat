@echo off
rem Builds the installer and the release ZIP on Windows. Needs 64-bit Python 3.12 from python.org, and build.sh must have been run before (it makes dist\ and build_info.json).
cd /d "%~dp0"
if not exist build_info.json (echo Run build.sh first. & exit /b 1)
py -3.12 -m venv build\venv || exit /b 1
call build\venv\Scripts\activate.bat
python -m pip install -r requirements-build.txt || exit /b 1
if exist build\licenses rmdir /s /q build\licenses
python collect_licenses.py build\licenses || exit /b 1
copy LICENSE-GPL-3.0.txt build\licenses\Installer-GPL-3.0.txt >nul
xcopy /y /q notices\psp build\licenses\ >nul
python -m PyInstaller --clean --noconfirm --distpath build\exe --workpath build\work installer.spec || exit /b 1
"build\exe\Install Super Cat PSP.exe" --smoke-test build\smoke.json || (type build\smoke.json & exit /b 1)
python package.py release "build\exe\Install Super Cat PSP.exe" ..\dist\PSP\GAME\SuperCat\EBOOT.PBP build\licenses ..\release
