#!/bin/sh
# id: 13
# group: TAG
# desc: Open the releases page

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
. "$SCRIPT_DIR/lib_tag.sh"

printf "  %s/releases\n" "$PAGE_URL"
case "$(uname -s)" in
  Darwin) open "$PAGE_URL/releases" ;;
  MINGW*|MSYS*|CYGWIN*) start "" "$PAGE_URL/releases" ;;
  *)
    if command -v xdg-open >/dev/null 2>&1; then
      xdg-open "$PAGE_URL/releases" >/dev/null 2>&1 &
    fi
    ;;
esac
