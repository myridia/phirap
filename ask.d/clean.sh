#!/bin/sh
# id: 6
# group: RUN
# desc: Clean build files
set -e

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$SCRIPT_DIR/.." && pwd)

cd "$ROOT"
rm -rf build dist
printf "Build files removed.\n"
