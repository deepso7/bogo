#!/bin/sh
# Turns shaders/*.vert and *.frag into shaders.h. Only needed after changing them.
#
# usage: build-shaders.sh COMPILER        COMPILER A.vert B.frag OUT writes OUT.vert.bin and
#                                         OUT.frag.bin: Maxwell code with its header
#
# The committed shaders.h was made with Mesa 26.2.4's nouveau driver, which compiles GLSL without the
# real GPU when its kernel interface is replaced by a pretend one, as Mesa's own drm-shim does. Mesa
# moves varyings around when it links two shaders, so each pair only works together. The compiler must
# bind uniform block N to c[N + 1] and texture N to word 8 + N of c15.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
{
    echo "// Made by build-shaders.sh from shaders/. Don't edit."
    for pair in world:world shadow:none sky:sky water:water world:crystal glow:glow copy:bright copy:blur copy:finish; do
        vertex=${pair%:*} fragment=${pair#*:} name=${pair#*:}
        [ "$name" = none ] && name=$vertex
        for file in "$vertex.vert" "$fragment.frag"; do
            { echo "#version 430"; case $file in copy.* | none.* | bright.* | blur.* | finish.* | glow.frag) ;; *) cat "$here/shaders/frame.glsl" ;; esac; cat "$here/shaders/$file"; } >"$work/$file"
        done
        "$1" "$work/$vertex.vert" "$work/$fragment.frag" "$work/out" >&2
        for stage in vert frag; do
            echo "static const u32 ${name}_$stage[] = {"
            od -An -v -tx4 -w48 "$work/out.$stage.bin" | sed 's/ \([0-9a-f]\)/ 0x\1/g; s/\([0-9a-f]\) /\1, /g; s/^ */    /; s/$/,/'
            echo "};"
        done
    done
} >"$work/shaders.h"
mv "$work/shaders.h" "$here/shaders.h"
