#!/bin/bash
set -euo pipefail
export HOMEBREW_NO_AUTO_UPDATE=1
brew install qtbase mpv ffmpeg
qt="$(brew --prefix qtbase)"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$qt" -DMPV_ROOT="$(brew --prefix mpv)"
cmake --build build --parallel 3
app=build/FFVideo.app
bin="$app/Contents/MacOS"
cp -L "$(brew --prefix ffmpeg)/bin/ffmpeg" "$bin/ffmpeg"
"$qt/bin/macdeployqt" "$app" -executable="$bin/ffmpeg" -always-overwrite
test -f "$app/Contents/Frameworks/libmpv.2.dylib"
python3 packaging/fix_macos.py "$app"
if find "$app/Contents" -type f \( -name '*.dylib' -o -perm -111 \) -print0 | xargs -0 otool -L 2>/dev/null | grep -E '^[[:space:]]+/(opt/homebrew|usr/local)/'; then
  echo "Unbundled dependencies remain"
  exit 1
fi
codesign --force --deep --sign - "$app"
codesign --verify --strict --deep "$app"
"$bin/ffmpeg" -version
test "$(plutil -extract CFBundleShortVersionString raw "$app/Contents/Info.plist")" = 1.1.0
mkdir -p dist dmg
ditto "$app" dmg/FFTV.app
ln -s /Applications dmg/Applications
hdiutil create -volname "FFTV 1.1.0" -srcfolder dmg -format UDZO dist/FFTV-1.1.0-macOS-arm64.dmg
hdiutil verify dist/FFTV-1.1.0-macOS-arm64.dmg
