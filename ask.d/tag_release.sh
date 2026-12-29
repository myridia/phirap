#!/bin/sh
# id: 12
# group: TAG
# desc: Release a new version (tag and push)

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
cd "$SCRIPT_DIR/.." || exit 1
. "$SCRIPT_DIR/lib_tag.sh"

load_release_repo || exit 1
show_state

if [ -n "$LAST_VERSION" ]; then
  suggestion="${LAST_VERSION%.*}.$((${LAST_VERSION##*.} + 1))"
  printf "\n  last version: %s\n" "$LAST_VERSION"
else
  suggestion=0.1.0
  printf "\n  no version yet\n"
fi

printf "  Version to release [%s]: " "$suggestion"
read -r new
new=${new:-$suggestion}
new=${new#v}
if ! printf "%s\n" "$new" | grep -Eqx '[0-9]+\.[0-9]+\.[0-9]+'; then
  printf "FAIL write it like 0.1.2\n"
  exit 1
fi
if printf "%s\n" "$SERVER_TAGS" | grep -Fqx "v$new"; then
  printf "FAIL v%s is already on GitHub\n" "$new"
  exit 1
fi
if [ -n "$LAST_VERSION" ] &&
  [ "$(printf "%s\n%s\n" "$LAST_VERSION" "$new" | sort -V | tail -n 1)" != "$new" ]; then
  printf "FAIL %s is older than %s\n" "$new" "$LAST_VERSION"
  exit 1
fi

printf "\n  This puts the tag v%s on the main branch of %s\n" "$new" "$RELEASE_REPO"
printf "  and starts the builds there. Go on? [y/N] "
read -r answer
case "$answer" in
  y|Y|yes) ;;
  *) printf "  Stopped, nothing changed.\n"; exit 0 ;;
esac

printf "...pushing v%s\n" "$new"
if ! git push "$PUSH_URL" "$RELEASE_COMMIT:refs/tags/v$new"; then
  printf "FAIL not pushed. Your GitHub account needs write access to %s.\n" "$RELEASE_REPO"
  exit 1
fi

printf "\n  ok    v%s is on its way\n" "$new"
printf "  builds:  %s/actions\n" "$PAGE_URL"
printf "  release: %s/releases/tag/v%s\n" "$PAGE_URL" "$new"
printf "  The release appears when the first build is finished.\n"
