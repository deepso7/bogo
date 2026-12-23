#!/bin/sh
# Runs rewritten code under qemu and compares it with the original.
# Usage: run.sh [RANDOM_CASES] [SEED]
# Needs blood, clang, lld, llvm-objcopy, llvm-nm and qemu-aarch64; $QEMU, $LLD, $LLVM_OBJCOPY and
# $LLVM_NM name them if they are not on PATH.
#
# qemu shows that the instructions do the right thing. It does not show that they are correctly
# ordered on a weakly ordered core, or that instruction caches are handled: only hardware can.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
count=${1:-200000}
seed=${2:-1}
out=$(mktemp -d "${TMPDIR:-$HOME/tmp}/rewrite-exec.XXXXXX")
trap 'rm -rf "$out"' EXIT
qemu=${QEMU:-qemu-aarch64}

# The tool is not a member of the project's workspace, so it gets one of its own.
mkdir "$out/pkg"
for p in image a64 rewrite; do cp -r "$here/../../$p" "$out/pkg/$p"; done
echo 'Workspace { members: ["pkg/image", "pkg/a64", "pkg/rewrite", "pkg/rewrite/tests-exec"] }' > "$out/workspace.blood"
(cd "$out/pkg/rewrite/tests-exec" && blood build -o "$out/exec" >/dev/null)
if [ "$count" = bench ]; then
    "$out/exec" bench 50 1000
    "$out/exec" bench 50 20
    exit
fi

for module in guest second; do
    clang --target=aarch64-linux-gnu -static -nostdlib --ld-path="${LLD:-ld.lld}" -Wl,-Ttext=0,-e,0 "$here/$module.s" -o "$out/$module.elf"
    "${LLVM_OBJCOPY:-llvm-objcopy}" -O binary -j .text "$out/$module.elf" "$out/$module.bin"
    "${LLVM_NM:-llvm-nm}" --extern-only --defined-only "$out/$module.elf" | awk '{ print "#define " $3 " 0x" $1 "ul" }'
done > "$out/labels.h"
clang --target=aarch64-linux-gnu -O2 -Wall -Wextra -ffreestanding -fno-stack-protector -ffixed-x18 -mno-outline-atomics \
    -static -nostdlib --ld-path="${LLD:-ld.lld}" -I "$out" "$here/start.s" "$here/harness.c" -o "$out/harness"

# Without SVE and SME: with them the signal frame holds a second copy of the vector registers.
cpu=max,sve=off,sme=off
for target in linux android; do
    echo "$target:"
    "$out/exec" pack "$out/guest.bin" "$out/guest.img" 4 $target
    "$out/exec" pack "$out/second.bin" "$out/second.img" 1 $target
    "$qemu" -cpu $cpu "$out/harness" guest "$out/guest.img" "$out/second.img"
    "$out/exec" fuzz "$out/random.img" "$count" "$seed" $target
    "$qemu" -cpu $cpu "$out/harness" cases "$out/random.img" "$out/random.img.cases"
done
