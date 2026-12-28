#!/bin/sh
set -e

cd "$(dirname "$0")"
rm -rf build dist

build_linux() {
  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
  cmake --build build -j 4
}

build_macos() {
  cmake -G Xcode -S . -B build -DCMAKE_POLICY_VERSION_MINIMUM=3.5
  cmake --build build --config Release
}

build_windows() {
  TRIPLET="${VCPKG_TRIPLET:-x64-windows}"
  set --
  if [ -f "$VCPKG_INSTALLATION_ROOT/scripts/buildsystems/vcpkg.cmake" ]; then
    set -- "-DCMAKE_TOOLCHAIN_FILE=$VCPKG_INSTALLATION_ROOT/scripts/buildsystems/vcpkg.cmake" "-DVCPKG_TARGET_TRIPLET=$TRIPLET"
  else
    printf "VCPKG_INSTALLATION_ROOT is not set to a vcpkg folder; XMPP and Telegram may be missing.\n"
  fi
  cmake -S . -B build "$@"
  cmake --build build --config Release
}

case "$(uname)" in
  Darwin) build_macos ;;
  MINGW*|MSYS*|CYGWIN*) build_windows ;;
  *) build_linux ;;
esac

if [ -x "build/Release/bin/phirap" ]; then
  "build/Release/bin/phirap"
elif [ -x "build/Release/bin/phirap.exe" ]; then
  "build/Release/bin/phirap.exe"
elif [ -x "build/Release/bin/phirap.app/Contents/MacOS/phirap" ]; then
  "build/Release/bin/phirap.app/Contents/MacOS/phirap"
elif [ -d "build/Release/bin/phirap.app" ]; then
  open "build/Release/bin/phirap.app"
else
  printf "No phirap binary found.\n"
  exit 1
fi
