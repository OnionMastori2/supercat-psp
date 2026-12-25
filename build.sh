#!/bin/bash
# Builds the PSP game from your own copy of the Android APK (Super Cat Bros. 1.0.13).
#   ./build.sh path/to/super-cat-bros-1-0-13.apk [extra compiler flags, e.g. -DDEVLOG=1]
# Needs: pspdev (PSPDEV set), java, python3 with miniaudio (pip install miniaudio), unzip, curl.
set -e
[ -f "$1" ] || { sed -n 2,4p "$0"; exit 1; }
APK=$(realpath "$1"); EXTRA="$2"; HERE=$(cd "$(dirname "$0")" && pwd); W=${WORK:-$HOME/.cache/supercat-psp}
export PSPDEV=${PSPDEV:-/usr/local/pspdev}; export PATH=$PSPDEV/bin:$PATH
command -v psp-gcc >/dev/null || { echo "pspdev not found: set PSPDEV"; exit 1; }
mkdir -p "$W"; cd "$W"
unzip -l "$APK" | grep -q 'assets/CatGame_android.swf' || { echo "This APK is not the game (no CatGame_android.swf inside)."; exit 1; }
V=26.6.0; if [ ! -f ffdec/ffdec-cli.jar ]; then echo "== downloading the JPEXS SWF decompiler"; curl -fL -o ffdec.zip https://github.com/jindrapetrik/jpexs-decompiler/releases/download/version$V/ffdec_$V.zip; mkdir -p ffdec; unzip -qo ffdec.zip -d ffdec; fi
S=$(sha1sum "$APK" | cut -c1-12)
if [ ! -f as/.$S ]; then echo "== unpacking and decompiling"; rm -rf apk as; mkdir -p apk; unzip -qo "$APK" 'assets/*' -d apk; java -Xss1g -Xmx2g -jar ffdec/ffdec-cli.jar -export script "$W/as" apk/assets/CatGame_android.swf | tail -1; touch as/.$S; fi
echo "== translating ActionScript to C++"; python3 "$HERE/tools/transpile.py" as/scripts gen | tail -1
if [ ! -f data/.$S ] || [ "$HERE/tools/convert.py" -nt data/.$S ] || ! cmp -s gen/embed.json data/.embed; then echo "== converting graphics, levels and sound"; rm -rf data; rm -f ICON0.PNG; python3 "$HERE/tools/convert.py" apk/assets/CatGame_android.swf gen/embed.json data; cp gen/embed.json data/.embed; touch data/.$S; fi
echo "== compiling"; ln -sfn "$HERE/src" src; ln -sf "$HERE/Makefile" Makefile; [ "$(cat .extra 2>/dev/null)" = "$EXTRA" ] || rm -rf obj; echo "$EXTRA" > .extra; rm -f EBOOT.PBP SuperCat.elf SuperCat.prx
make -j$(nproc) EXTRA="$EXTRA" > make.log 2>&1 || { tail -20 make.log; exit 1; }
D="$HERE/dist/PSP/GAME/SuperCat"; mkdir -p "$D/data/maps" "$D/data/music"; cp EBOOT.PBP "$D/"; cp data/*.bin "$D/data/"; cp data/maps/* "$D/data/maps/"; cp data/music/* "$D/data/music/"
python3 "$HERE/installer/package.py" info gen/embed.json EBOOT.PBP apk/assets/CatGame_android.swf data        # tells the installer which program and files belong together
echo "== done: copy dist/PSP to the root of your Memory Stick"; du -sh "$D"
