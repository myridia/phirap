RELEASE_REPO=${PHIRAP_RELEASE_REPO:-myridia/phirap}
READ_URL="https://github.com/$RELEASE_REPO.git"
PUSH_URL="git@github.com:$RELEASE_REPO.git"
PAGE_URL="https://github.com/$RELEASE_REPO"

load_release_repo() {
  printf "...asking GitHub: %s\n" "$RELEASE_REPO"
  if ! git fetch --quiet --no-tags "$READ_URL" main; then
    printf "FAIL GitHub not reached\n"
    return 1
  fi
  RELEASE_COMMIT=$(git rev-parse FETCH_HEAD)
  refs=$(git ls-remote --tags --refs "$READ_URL") || return 1
  SERVER_TAGS=$(printf "%s\n" "$refs" | sed -n 's#.*refs/tags/##p' | sort -V)
  LAST_VERSION=$(printf "%s\n" "$SERVER_TAGS" | sed -n 's/^v\([0-9][0-9]*\.[0-9][0-9]*\.[0-9][0-9]*\)$/\1/p' | tail -n 1)
}

show_state() {
  printf "\n  %s, main is at: %s\n" "$RELEASE_REPO" "$(git log -1 --format='%h %s' "$RELEASE_COMMIT")"
  if ! git merge-base --is-ancestor HEAD "$RELEASE_COMMIT"; then
    printf "  WARN: these commits of this computer are not there yet:\n"
    git log --format='    %h %s' "$RELEASE_COMMIT..HEAD"
  fi
  if [ -n "$(git status --porcelain)" ]; then
    printf "  WARN: this folder has changes that are not committed\n"
  fi
  off=$(git show "$RELEASE_COMMIT:.github/workflows/control.yml" |
    sed -nE 's/^ *# *(linux|debian|mac|windows):.*/\1/p' | tr '\n' ' ')
  if [ -n "$off" ]; then
    printf "  WARN: switched off in control.yml, no file in the release: %s\n" "$off"
  fi
}
