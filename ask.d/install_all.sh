#!/bin/sh
# id: 8
# group: SETUP
# desc: Install all dependencies (NAppGUI, XMPP, Telegram, ActivityPub)
set -e

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)

run_sudo() {
  if [ "$(id -u)" = "0" ]; then
    "$@"
  else
    sudo "$@"
  fi
}

has_tdjson() {
  if command -v pkg-config >/dev/null 2>&1 && pkg-config --exists tdjson; then
    return 0
  fi
  if command -v ldconfig >/dev/null 2>&1 && ldconfig -p 2>/dev/null | grep -q 'libtdjson'; then
    return 0
  fi
  return 1
}

install_nappgui() {
  case "$(uname -s)" in
    Darwin) sh "$SCRIPT_DIR/install_nappgui_macos.sh" ;;
    Linux) sh "$SCRIPT_DIR/install_nappgui_linux.sh" ;;
    MINGW*|MSYS*|CYGWIN*) sh "$SCRIPT_DIR/install_nappgui_windows.sh" ;;
    *)
      printf "Unsupported platform. Install NAppGUI manually.\n" >&2
      return 1
      ;;
  esac
}

install_tdlib_source() {
  TDLIB_SRC="${TDLIB_SRC:-$HOME/.cache/phirap/tdlib_src}"
  mkdir -p "$(dirname "$TDLIB_SRC")"
  if [ ! -d "$TDLIB_SRC/.git" ]; then
    git clone --depth 1 https://github.com/tdlib/td.git "$TDLIB_SRC"
  fi

  cd "$TDLIB_SRC"
  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DTD_ENABLE_JNI=OFF -DTD_ENABLE_DOTNET=OFF
  cmake --build build -j 4
  run_sudo cmake --install build
  if command -v ldconfig >/dev/null 2>&1; then
    run_sudo ldconfig
  fi
}

case "$(uname -s)" in
  Darwin)
    if ! command -v brew >/dev/null 2>&1; then
      printf "Homebrew is required. Install it from https://brew.sh\n" >&2
      exit 1
    fi
    brew install cmake git pkg-config openssl@3 expat libstrophe libotr curl cjson tdlib webp go
    install_nappgui
    ;;

  Linux)
    if command -v apt-get >/dev/null 2>&1; then
      run_sudo apt-get update
      run_sudo apt-get install -y build-essential git cmake pkg-config libgtk-3-dev mesa-common-dev libglu1-mesa-dev libstrophe-dev libotr5-dev libssl-dev libexpat1-dev zlib1g-dev libcurl4-openssl-dev libcjson-dev gperf libwebp-dev libenchant-2-dev golang-go
    elif command -v dnf >/dev/null 2>&1; then
      run_sudo dnf install -y gcc gcc-c++ git cmake pkgconf-pkg-config gtk3-devel mesa-libGL-devel mesa-libGLU-devel libstrophe-devel libotr-devel openssl-devel expat-devel zlib-devel libcurl-devel cjson-devel gperf libwebp-devel enchant2-devel golang
    elif command -v pacman >/dev/null 2>&1; then
      run_sudo pacman -S --noconfirm --needed base-devel git cmake pkgconf gtk3 mesa libstrophe libotr openssl expat zlib curl cjson gperf libwebp enchant go
    else
      printf "Unsupported Linux package manager. Install NAppGUI, libstrophe, TDLib, libcurl, cJSON, OpenSSL, Expat, zlib and pkg-config manually.\n" >&2
      exit 1
    fi

    if ! has_tdjson; then
      install_tdlib_source
    fi
    install_nappgui
    ;;

  MINGW*|MSYS*|CYGWIN*)
    if ! command -v vcpkg >/dev/null 2>&1; then
      printf "Install vcpkg, then run:\n" >&2
      printf "  vcpkg install openssl:x64-windows expat:x64-windows zlib:x64-windows curl:x64-windows cjson:x64-windows libwebp:x64-windows tdlib:x64-windows\n" >&2
      exit 1
    fi
    vcpkg install openssl:x64-windows expat:x64-windows zlib:x64-windows curl:x64-windows cjson:x64-windows libwebp:x64-windows tdlib:x64-windows
    install_nappgui
    printf "\nSet VCPKG_INSTALLATION_ROOT to the vcpkg folder before running build.sh.\n"
    ;;

  *)
    printf "Unsupported platform. Install NAppGUI, libstrophe, TDLib, libcurl, cJSON, OpenSSL, Expat, zlib and pkg-config manually.\n" >&2
    exit 1
    ;;
esac

printf "\nAll dependencies installed. Run task 6 to clean, then task 4 to rebuild.\n"
