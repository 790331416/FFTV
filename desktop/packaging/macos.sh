#!/bin/bash
set -euo pipefail
export HOMEBREW_NO_AUTO_UPDATE=1
brew install qtbase mpv ffmpeg dylibbundler
qt="$(brew --prefix qtbase)"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$qt" -DMPV_ROOT="$(brew --prefix mpv)"
cmake --build build --parallel 3
app=build/FFVideo.app
bin="$app/Contents/MacOS"
cp -L "$(brew --prefix ffmpeg)/bin/ffmpeg" "$bin/ffmpeg"
"$qt/bin/macdeployqt" "$app" -executable="$bin/ffmpeg" -always-overwrite
mkdir -p "$app/Contents/Frameworks"
dylibbundler -od -b -x "$bin/FFVideo" -x "$bin/ffmpeg" -d "$app/Contents/Frameworks/" -p '@executable_path/../Frameworks/'
codesign --force --deep --sign - "$app"
codesign --verify --strict --deep "$app"
test "$(plutil -extract CFBundleShortVersionString raw "$app/Contents/Info.plist")" = 1.1.0
mkdir -p dist dmg
ditto "$app" dmg/FFTV.app
ln -s /Applications dmg/Applications
hdiutil create -volname "FFTV 1.1.0" -srcfolder dmg -format UDZO dist/FFTV-1.1.0-macOS-arm64.dmg
hdiutil verify dist/FFTV-1.1.0-macOS-arm64.dmg
