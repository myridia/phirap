#!/bin/sh
set -e

cd "$(dirname "$0")/.."
BIN="build/Release/bin"
NAME="phirap-linux-$(uname -m)"
OUT="dist/$NAME"

printf "Packing %s\n" "$OUT.tar.gz"
rm -rf "$OUT" "$OUT.tar.gz"
mkdir -p "$OUT/lib"
cp "$BIN/phirap" "$BIN/phirap-whatsapp" LICENSE phirap.svg "$OUT/"

for name in libtdjson libstrophe libotr libwebp libenchant-2; do
  ldd "$BIN/phirap" | awk -v name="$name" 'index($1, name ".") == 1 && $3 ~ /^\// { print $1, $3 }' > "$OUT/lib/list"
  if [ ! -s "$OUT/lib/list" ]; then
    printf "%s is not linked into phirap.\n" "$name" >&2
    exit 1
  fi
  while read -r file path; do
    printf "  library %s\n" "$file"
    cp -L "$path" "$OUT/lib/$file"
  done < "$OUT/lib/list"
done
rm -f "$OUT/lib/list"

patchelf --set-rpath '$ORIGIN/lib' "$OUT/phirap"
tar -czf "$OUT.tar.gz" -C dist "$NAME"
ls -l "$OUT.tar.gz"
