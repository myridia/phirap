#!/bin/sh
set -e

cd "$(dirname "$0")/.."
APP="dist/dmg/phirap.app"
DMG="dist/phirap-macos-$(uname -m).dmg"

printf "Packing %s\n" "$DMG"
rm -rf dist/dmg "$DMG"
mkdir -p dist/dmg
cp -R build/Release/bin/phirap.app "$APP"
if [ ! -x "$APP/Contents/MacOS/phirap-whatsapp" ]; then
  printf "phirap-whatsapp is missing in the app.\n" >&2
  exit 1
fi

printf "Copying the libraries into the app\n"
dylibbundler -od -b -x "$APP/Contents/MacOS/phirap" -d "$APP/Contents/Frameworks/" \
  -p @executable_path/../Frameworks/ -s "$(brew --prefix)/lib" < /dev/null

for name in libtdjson libstrophe libotr; do
  if ! ls "$APP/Contents/Frameworks/" | grep -q "^$name"; then
    printf "%s is not in the app.\n" "$name" >&2
    exit 1
  fi
done
for file in "$APP/Contents/MacOS/phirap" "$APP"/Contents/Frameworks/*.dylib; do
  if otool -L "$file" | tail -n +2 | grep -E '/opt/homebrew|/usr/local'; then
    printf "%s still needs a library from Homebrew.\n" "$file" >&2
    exit 1
  fi
done

printf "Signing the app for this computer type\n"
for file in "$APP"/Contents/Frameworks/*.dylib "$APP/Contents/MacOS/phirap-whatsapp"; do
  codesign --force --sign - "$file"
done
codesign --force --sign - "$APP"

ln -s /Applications dist/dmg/Applications
hdiutil create -volname "Phirap" -srcfolder dist/dmg -ov -format UDZO "$DMG"
ls -l "$DMG"
