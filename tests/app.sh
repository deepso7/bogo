#!/bin/sh
# Builds the app, and looks at it without a device: whether it needs anything that the oldest Android lacks, and
# whether it has all licences that must be passed on with it.
#
#   tests/app.sh
#
# tests/common.sh has the variables.
set -eu
. "$(dirname "$0")/common.sh"
mkdir -p "$WORK"
build_app
echo "$failures failures"
[ "$failures" = 0 ]
