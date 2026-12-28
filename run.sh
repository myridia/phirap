#!/bin/sh
set -e

cd "$(dirname "$0")"

if [ -x "build/Release/bin/phirap" ]; then
  exec "build/Release/bin/phirap"
elif [ -x "build/Release/bin/phirap.exe" ]; then
  exec "build/Release/bin/phirap.exe"
elif [ -x "build/Release/bin/phirap.app/Contents/MacOS/phirap" ]; then
  exec "build/Release/bin/phirap.app/Contents/MacOS/phirap"
elif [ -d "build/Release/bin/phirap.app" ]; then
  open "build/Release/bin/phirap.app"
else
  printf "No phirap binary found. Run ./build.sh first.\n"
  exit 1
fi
