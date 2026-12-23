#!/bin/bash
# Builds the homebrew in FOLDER/src into FOLDER/nro, in devkitPro's container: one build at a time,
# on two processors and with 3 GB of memory, because the machine is shared.
#
# usage: build.sh FOLDER
set -eu
here=$(cd "$(dirname "$0")" && pwd)
folder=$(cd "$1" && pwd)
exec 9>"$folder/.building"
flock -n 9 || { echo "another build is running" >&2; exit 1; }
image=devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282
exec nice -n 19 docker run --rm --init --cpus 2 --memory 3g --memory-swap 3g -u "$(id -u):$(id -g)" -e HOME=/tmp \
    -v "$folder:/c" -v "$here:/scripts:ro" -w /c "$image" python3 /scripts/build.py
