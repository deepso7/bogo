#!/bin/sh
# Compares the decoder with llvm-objdump. Usage: run.sh [COUNT] [SEED]
# Needs blood, clang and llvm-objdump 21 (or its path in $LLVM_OBJDUMP).
set -eu
objdump=${LLVM_OBJDUMP:-llvm-objdump}
here=$(cd "$(dirname "$0")" && pwd)
count=${1:-1000000}
seed=${2:-1}
out=$(mktemp -d "${TMPDIR:-$HOME/tmp}/a64-oracle.XXXXXX")
trap 'rm -rf "$out"' EXIT

# The oracle is not a member of the project's workspace, so it gets one of its own.
mkdir "$out/a64"
cp -r "$here/../." "$out/a64/"
echo 'Workspace { members: ["a64", "a64/tests-oracle"] }' > "$out/workspace.blood"
(cd "$out/a64/tests-oracle" && blood build -o "$out/oracle" >/dev/null)
"$out/oracle" sample "$out/words.s" "$count" "$seed"
clang --target=aarch64-linux-gnu -c "$out/words.s" -o "$out/words.o"

# What a Switch 1 core has: here every word llvm knows must be known to the decoder too.
echo "Armv8.0-A with CRC32 and crypto:"
"$objdump" -d --triple=aarch64 --mattr=-all,+v8a,+crc,+aes,+sha2,+neon,+fp-armv8 "$out/words.o" > "$out/v8.txt"
"$out/oracle" compare "$out/v8.txt" base
echo "Every extension, registers only:"
"$objdump" -d --triple=aarch64 --mattr=+all "$out/words.o" > "$out/all.txt"
"$out/oracle" compare "$out/all.txt" extensions
