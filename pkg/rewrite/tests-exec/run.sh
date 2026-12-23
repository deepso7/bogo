#!/bin/sh
# Runs rewritten code under qemu and compares it with the original.
# Usage: run.sh [RANDOM_CASES] [SEED]    random instructions and the programs in guest.s
#        run.sh switches                jumps through x18, compiled in many ways
#        run.sh bench
# Needs blood, clang, python3, lld, llvm-objcopy, llvm-nm and qemu-aarch64; $QEMU, $LLD, $LLVM_OBJCOPY and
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
    "$out/exec" bench 50 1000 plain
    "$out/exec" bench 50 20 plain
    "$out/exec" bench 50 1000 switches
    exit
fi

for module in guest second; do
    clang --target=aarch64-linux-gnu -static -nostdlib --ld-path="${LLD:-ld.lld}" -Wl,-Ttext=0,-e,0 "$here/$module.s" -o "$out/$module.elf"
    "${LLVM_OBJCOPY:-llvm-objcopy}" -O binary -j .text "$out/$module.elf" "$out/$module.bin"
    "${LLVM_NM:-llvm-nm}" --extern-only --defined-only "$out/$module.elf" | awk '{ print "#define " $3 " 0x" $1 "ul" }'
done > "$out/guest-labels.h"
cp "$out/guest-labels.h" "$out/labels.h"
build_harness() {
    clang --target=aarch64-linux-gnu -O2 -Wall -Wextra -ffreestanding -fno-stack-protector -ffixed-x18 -mno-outline-atomics \
    -static -nostdlib --ld-path="${LLD:-ld.lld}" -I "$out" "$here/start.s" "$here/harness.c" -o "$out/harness"
}

# Compiles the switches one way, sends their jumps through x18, and compares both forms.
# Usage: switches NAME MODE unwind|bare TARGET CLANG_FLAGS...
switches() {
    name=$1 mode=$2 unwind=$3 to=$4
    shift 4
    for f in switches refused; do
        clang --target=aarch64-linux-gnu -ffreestanding -fno-stack-protector -fno-asynchronous-unwind-tables -ffixed-x18 -Wall -Wextra -Wno-unused-parameter "$@" -S "$here/$f.c" -o - |
            python3 "$here/to_x18.py" "$mode" > "$out/$f.s"
    done
    for f in switches refused; do
        more=$here/$([ $f = switches ] && echo shapes.s || echo refused.s)
        clang --target=aarch64-linux-gnu -nostdlib -static --ld-path="${LLD:-ld.lld}" -Wl,-T,"$here/switches.ld",-e,0 "$out/$f.s" $more -o "$out/$f.elf"
        "${LLVM_OBJCOPY:-llvm-objcopy}" -O binary "$out/$f.elf" "$out/$f.bin"
        "${LLVM_NM:-llvm-nm}" --defined-only -S "$out/$f.elf" > "$out/$f.nm"
    done
    cp "$out/guest-labels.h" "$out/labels.h"
    awk 'NF == 4 && $3 == "T" { print "#define " $4 " 0x" $1 "ul" }' "$out/switches.nm" >> "$out/labels.h"
    awk 'BEGIN { printf "#define SWITCHES " } NF == 4 && $4 ~ /^s_/ { printf "{ \"%s\", %s }, ", $4, $4 }' "$out/switches.nm" >> "$out/labels.h"
    build_harness
    printf '%s: ' "$name"
    "$out/exec" switches "$out/switches.bin" "$out/switches.nm" "$out/switches.img" "$unwind" "$to"
    "$qemu" -cpu $cpu "$out/harness" switches "$out/switches.img"
    "$out/exec" switches "$out/refused.bin" "$out/refused.nm" "$out/refused.img" "$unwind" "$to" | sort -u > "$out/refusals"
    {
        sed -n 's|^function \(r_[a-z_]*\) *// |\1: |p' "$here/refused.s"
        for f in s_no_default s_remainder s_labels; do echo "$f: it jumps to an address that can't be determined"; done
    } | sed 's/^/refused /' | sort -u > "$out/expected"
    diff "$out/expected" "$out/refusals" || { echo "FAILED: these refusals are not the expected ones"; exit 1; }
}

# Without SVE and SME: with them the signal frame holds a second copy of the vector registers.
cpu=max,sve=off,sme=off
if [ "$count" = switches ]; then
    crowd="-ffixed-x9 -ffixed-x10 -ffixed-x11 -ffixed-x12 -ffixed-x13 -ffixed-x14 -ffixed-x15"
    words="-mllvm -aarch64-enable-compress-jump-tables=false"
    for level in -O1 -O2 -Os; do for mode in whole offset base index; do
        switches "$level $mode" $mode unwind linux $level
        switches "$level $mode, few registers, no unwind data" $mode bare android $level $crowd
        switches "$level $mode, word tables" $mode bare linux $level $words
        switches "$level $mode, few registers, word tables" $mode unwind android $level $crowd $words
    done; done
    exit
fi
build_harness
for target in linux android; do
    echo "$target:"
    "$out/exec" pack "$out/guest.bin" "$out/guest.img" 4 $target
    "$out/exec" pack "$out/second.bin" "$out/second.img" 1 $target
    "$qemu" -cpu $cpu "$out/harness" guest "$out/guest.img" "$out/second.img"
    "$out/exec" fuzz "$out/random.img" "$count" "$seed" $target
    "$qemu" -cpu $cpu "$out/harness" cases "$out/random.img" "$out/random.img.cases"
done
