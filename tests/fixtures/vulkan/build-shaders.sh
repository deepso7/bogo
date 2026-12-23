#!/bin/sh
# Makes shaders.h from shaders/, with glslc from the NDK's shader-tools.
#
# usage: tests/fixtures/vulkan/build-shaders.sh GLSLC
set -eu
cd "$(dirname "$0")"
{
    echo "// Made by build-shaders.sh; don't edit."
    echo "#pragma once"
    for f in shaders/full.vert shaders/plain.frag shaders/night.frag shaders/varied.frag; do
        name=$(basename "$f")
        echo "static const unsigned int ${name%.*}_code[] = {"
        "$1" --target-env=vulkan1.1 -O -mfmt=num "$f" -o - | sed 's/^/    /; s/$/,/; s/,,$/,/'
        echo "};"
    done
} >shaders.h
