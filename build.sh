#!/bin/sh
set -e

cd "$(dirname "$0")"
ROOT=$(pwd)
rm -rf build dist

case "$(uname)" in
  Darwin) NAPPGUI_PREFIX="${NAPPGUI_DIR:-/usr/local/nappgui}" ;;
  MINGW*|MSYS*|CYGWIN*) NAPPGUI_PREFIX="${NAPPGUI_DIR:-C:/nappgui}" ;;
  *) NAPPGUI_PREFIX="${NAPPGUI_DIR:-/usr/local/nappgui}" ;;
esac

set --
case "$(uname)" in
  MINGW*|MSYS*|CYGWIN*)
    PREFIX_PATHS=""
    if [ -d "$ROOT/vendor/windows-deps" ]; then
      PREFIX_PATHS="$ROOT/vendor/windows-deps"
    fi
    if [ -n "$VCPKG_INSTALLATION_ROOT" ]; then
      VCPKG_PREFIX="$VCPKG_INSTALLATION_ROOT/installed/x64-windows"
      if [ -d "$VCPKG_PREFIX" ]; then
        if [ -n "$PREFIX_PATHS" ]; then
          PREFIX_PATHS="$PREFIX_PATHS;$VCPKG_PREFIX"
        else
          PREFIX_PATHS="$VCPKG_PREFIX"
        fi
      fi
      VCPKG_TOOLCHAIN="$VCPKG_INSTALLATION_ROOT/scripts/buildsystems/vcpkg.cmake"
      if [ -f "$VCPKG_TOOLCHAIN" ]; then
        set -- "$@" "-DCMAKE_TOOLCHAIN_FILE=$VCPKG_TOOLCHAIN" "-DVCPKG_TARGET_TRIPLET=x64-windows"
      fi
    fi
    if [ -n "$PREFIX_PATHS" ]; then
      set -- "$@" "-DCMAKE_PREFIX_PATH=$PREFIX_PATHS"
    fi
    ;;
esac

if [ "$(uname)" = "Darwin" ]; then
  OPENSSL_ARG=""
  LIBSTROPHE_ARG=""
  if command -v brew >/dev/null 2>&1; then
    OPENSSL_ROOT=$(brew --prefix openssl@3 2>/dev/null || true)
    if [ -n "$OPENSSL_ROOT" ]; then
      OPENSSL_ARG="-DOPENSSL_ROOT_DIR=$OPENSSL_ROOT"
    fi
    LIBSTROPHE_PREFIX=$(brew --prefix libstrophe 2>/dev/null || true)
    if [ -n "$LIBSTROPHE_PREFIX" ]; then
      LIBSTROPHE_ARG="-DCMAKE_PREFIX_PATH=$LIBSTROPHE_PREFIX"
      PKG_CONFIG_PATH="$LIBSTROPHE_PREFIX/lib/pkgconfig:$PKG_CONFIG_PATH"
      export PKG_CONFIG_PATH
    fi
  fi

  cmake -G Xcode -S . -B build -DCMAKE_INSTALL_PREFIX="$NAPPGUI_PREFIX" -Dnappgui_DIR="$NAPPGUI_PREFIX/cmake" -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DDEPLOYMENT_TARGET_OSX=14.0 $OPENSSL_ARG $LIBSTROPHE_ARG
  cmake --build build --config Release
else
  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$NAPPGUI_PREFIX" -Dnappgui_DIR="$NAPPGUI_PREFIX/cmake" "$@"
  cmake --build build
fi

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
