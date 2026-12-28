#!/bin/sh
# id: 5
# group: RUN
# desc: Run phirap
set -e

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)

"$SCRIPT_DIR/../run.sh"
