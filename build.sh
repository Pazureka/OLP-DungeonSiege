#!/bin/bash
# ./build.sh                  builds build/ddraw.dll
# ./build.sh <game folder>    also builds the options page (from the files of your own game) and the zip for a release
set -e
cd "$(dirname "$0")"
GAME="$1"
CXX="${CXX:-i686-w64-mingw32-g++}"
PYTHON="${PYTHON:-python3}"
VERSION=$(sed -n 's/.*OLP-DungeonSiege \([0-9.]*\)".*/\1/p' src/main.cpp)
mkdir -p build

# x87 math on purpose: the game sets the rounding mode of the FPU and expects it to stay that way
"$CXX" -std=c++17 -O2 -fpermissive -w -msse2 -mfpmath=387 -mstackrealign -shared -static -s -o build/ddraw.dll \
    src/d3d9back.cpp src/hooks.cpp src/main.cpp src/watchdog.cpp src/ddraw.def -Wl,--enable-stdcall-fixup -Wl,--no-insert-timestamp -lgdi32 -luser32 -luuid
echo "build/ddraw.dll ($VERSION)"
[ -n "$GAME" ] || exit 0

rm -rf build/res build/package; mkdir -p build/res build/package/DSLOA build/package/Resources
"$PYTHON" tools/mkoptions.py "$GAME" build/res
"$PYTHON" tools/mkstatusbar.py "$GAME" build/res
"$PYTHON" tools/mktank.py build/res build/OLP.dsres "OLP-DungeonSiege" 0x4000
cp build/ddraw.dll OLP.ini OLP_README.txt build/package/
cp build/OLP.dsres build/package/Resources/   # read by DungeonSiege.exe
cp build/OLP.dsres build/package/DSLOA/       # read by DSLOA.exe
(cd build/package && "$PYTHON" -m zipfile -c "../OLP-DungeonSiege_$VERSION.zip" ddraw.dll OLP.ini OLP_README.txt DSLOA Resources)
echo "build/OLP-DungeonSiege_$VERSION.zip"
