#!/bin/sh
# Turns shaders/ into shaders.h. Only needed after changing them.
#
# usage: build-shaders.sh COMPILER        see ../scene3d/build-shaders.sh
#
# The compiler binds uniform block N to c[N + 1] and texture N to word 8 + N. NVN has uniform slot N in
# c[N + 3], the program's constants in c[1] and texture slot N in word 8 + 2 N, so the shaders ask for
# bindings that come out there.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
for file in lit.vert lit.frag; do
    { echo "#version 430"; cat "$here/shaders/$file"; } >"$work/$file"
done
"$1" "$work/lit.vert" "$work/lit.frag" "$work/out" >&2
{
    echo "// Made by build-shaders.sh from shaders/. Don't edit."
    for stage in vert frag; do
        echo "static const u32 lit_$stage[] = {"
        od -An -v -tx4 -w48 "$work/out.$stage.bin" | sed 's/ \([0-9a-f]\)/ 0x\1/g; s/\([0-9a-f]\) /\1, /g; s/^ */    /; s/$/,/'
        echo "};"
    done
} >"$work/shaders.h"
mv "$work/shaders.h" "$here/shaders.h"
