#!/bin/bash
# Compiles like clang, but makes every computed jump go through x18, in one of the four ways of
# to_x18.py; the source's name decides which. Real compilers rarely choose x18 for that.
#
# usage: jumps-through-x18.sh COMPILER... -c SOURCE -o OBJECT
set -eu -o pipefail
source=${*: -3:1} object=${*: -1}
compiler=("${@:1:$#-4}")
modes=(whole offset base index)
mode=${modes[$(($(printf %s "$source" | cksum | cut -d ' ' -f 1) % 4))]}
"${compiler[@]}" -ffixed-x18 -S "$source" -o - | python3 /c/src/glue/to_x18.py "$mode" > "$object.s"
clang --target=aarch64-linux-gnu -c "$object.s" -o "$object"
rm "$object.s"
