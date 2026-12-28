#!/bin/sh
# id: 2
# group: SETUP
# desc: Install NAppGUI for macOS
set -e

NAPPGUI_SRC="${NAPPGUI_SRC:-$HOME/.cache/phirap/nappgui_src}"
mkdir -p "$(dirname "$NAPPGUI_SRC")"
if [ ! -d "$NAPPGUI_SRC" ]; then
  git clone --depth 1 https://github.com/frang75/nappgui_src.git "$NAPPGUI_SRC"
fi

cd "$NAPPGUI_SRC"

OPENSSL_ARG=""
if command -v brew >/dev/null 2>&1; then
  brew install openssl@3
  OPENSSL_ROOT=$(brew --prefix openssl@3 2>/dev/null || true)
  if [ -n "$OPENSSL_ROOT" ]; then
    OPENSSL_ARG="-DOPENSSL_ROOT_DIR=$OPENSSL_ROOT"
  fi
fi

cmake -G Xcode -S . -B build -DNAPPGUI_DEMO=NO -DDEPLOYMENT_TARGET_OSX=14.0 $OPENSSL_ARG
cmake --build build --config Release -j 4
sudo cmake --install build --config Release --prefix /usr/local/nappgui

if [ ! -f "/usr/local/nappgui/cmake/nappgui-config.cmake" ]; then
  printf "NAppGUI install failed: /usr/local/nappgui/cmake/nappgui-config.cmake was not created\n" >&2
  exit 1
fi

printf "NAppGUI installed at /usr/local/nappgui\n"
