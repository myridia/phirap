#!/bin/sh
# id: 11
# group: TAG
# desc: Show the release tags

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
cd "$SCRIPT_DIR/.." || exit 1
. "$SCRIPT_DIR/lib_tag.sh"

load_release_repo || exit 1
show_state
printf "\n  tags:\n"
if [ -n "$SERVER_TAGS" ]; then
  printf "%s\n" "$SERVER_TAGS" | sed 's/^/    /'
else
  printf "    none yet\n"
fi
