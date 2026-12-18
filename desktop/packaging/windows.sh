#!/usr/bin/env bash
set -euo pipefail
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMPV_ROOT="$MINGW_PREFIX"
cmake --build build --parallel 3
mkdir -p stage
cp build/FFVideo.exe "$MINGW_PREFIX/bin/ffmpeg.exe" stage/
deploy=$(find "$MINGW_PREFIX" -iname 'windeployqt*.exe' -print -quit)
"$deploy" --release --no-translations --no-compiler-runtime stage/FFVideo.exe
python packaging/windows_deps.py
test -f stage/platforms/qwindows.dll
test -f stage/libmpv-2.dll
cd stage
./ffmpeg.exe -version
