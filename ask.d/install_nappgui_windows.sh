#!/bin/sh
# id: 1
# group: SETUP
# desc: Install NAppGUI for Windows
set -e

NAPPGUI_SRC="${NAPPGUI_SRC:-$HOME/.cache/phirap/nappgui_src}"
mkdir -p "$(dirname "$NAPPGUI_SRC")"
if [ ! -d "$NAPPGUI_SRC" ]; then
  git clone --depth 1 https://github.com/frang75/nappgui_src.git "$NAPPGUI_SRC"
fi

cd "$NAPPGUI_SRC"
cmake -S . -B build -DNAPPGUI_DEMO=NO
cmake --build build --config Release -j 4
cmake --install build --config Release --prefix C:/nappgui

if [ ! -f "C:/nappgui/cmake/nappgui-config.cmake" ]; then
  printf "NAppGUI install failed: C:/nappgui/cmake/nappgui-config.cmake was not created\n" >&2
  exit 1
fi

printf "NAppGUI installed at C:/nappgui\n"
