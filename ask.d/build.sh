#!/bin/sh
# id: 4
# group: RUN
# desc: Build and run phirap
set -e

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)

"$SCRIPT_DIR/../build.sh"
