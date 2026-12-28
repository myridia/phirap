#!/bin/sh
# id: 3
# group: SETUP
# desc: Install NAppGUI for Linux
set -e

if ! command -v pkg-config >/dev/null 2>&1 || ! pkg-config --exists gtk+-3.0; then
  sudo apt install -y libgtk-3-dev pkg-config
fi

NAPPGUI_SRC="${NAPPGUI_SRC:-$HOME/.cache/phirap/nappgui_src}"
mkdir -p "$(dirname "$NAPPGUI_SRC")"
if [ ! -d "$NAPPGUI_SRC" ]; then
  git clone --depth 1 https://github.com/frang75/nappgui_src.git "$NAPPGUI_SRC"
fi

cd "$NAPPGUI_SRC"
cmake -S . -B build -DNAPPGUI_DEMO=NO -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
sudo cmake --install build --config Release --prefix /usr/local/nappgui

if [ ! -f "/usr/local/nappgui/cmake/nappgui-config.cmake" ]; then
  printf "NAppGUI install failed: /usr/local/nappgui/cmake/nappgui-config.cmake was not created\n" >&2
  exit 1
fi

printf "NAppGUI installed at /usr/local/nappgui\n"
