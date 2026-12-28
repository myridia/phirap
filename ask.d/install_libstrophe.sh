#!/bin/sh
# id: 7
# group: SETUP
# desc: Install libstrophe and XMPP dependencies
set -e

run_sudo() {
  if [ "$(id -u)" = "0" ]; then
    "$@"
  else
    sudo "$@"
  fi
}

case "$(uname -s)" in
  Darwin)
    if ! command -v brew >/dev/null 2>&1; then
      printf "Homebrew is required. Install it from https://brew.sh\n"
      exit 1
    fi
    brew install pkg-config libstrophe openssl@3 expat
    ;;

  Linux)
    if command -v apt-get >/dev/null 2>&1; then
      run_sudo apt-get update
      run_sudo apt-get install -y pkg-config libstrophe-dev libssl-dev libexpat1-dev zlib1g-dev
    elif command -v dnf >/dev/null 2>&1; then
      run_sudo dnf install -y pkgconf-pkg-config libstrophe-devel openssl-devel expat-devel zlib-devel
    elif command -v pacman >/dev/null 2>&1; then
      run_sudo pacman -S --noconfirm --needed pkgconf libstrophe openssl expat zlib
    else
      printf "Unsupported Linux package manager. Install libstrophe, OpenSSL, Expat, zlib and pkg-config manually.\n"
      exit 1
    fi
    ;;

  MINGW*|MSYS*|CYGWIN*)
    if command -v vcpkg >/dev/null 2>&1; then
      vcpkg install openssl:x64-windows expat:x64-windows zlib:x64-windows
      printf "vcpkg packages installed. libstrophe itself is downloaded and compiled by the build (cmake/libstrophe.cmake).\n"
      printf "Set VCPKG_INSTALLATION_ROOT to the vcpkg folder before running build.sh.\n"
    else
      printf "Install vcpkg, then run:\n"
      printf "  vcpkg install openssl:x64-windows expat:x64-windows zlib:x64-windows\n"
      exit 1
    fi
    ;;

  *)
    printf "Unsupported platform. Install libstrophe, OpenSSL, Expat, zlib and pkg-config manually.\n"
    exit 1
    ;;
esac

printf "\nXMPP dependencies installed. Run task 6 to clean, then task 4 to rebuild.\n"
