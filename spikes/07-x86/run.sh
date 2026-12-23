#!/bin/sh
# Translates test programs and random instructions, runs both forms, and compares them.
# Usage: run.sh [RANDOM_CASES] [SEED]
# Needs an x86-64 Linux machine with blood, clang, lld and qemu-aarch64. The arm64 build needs a C
# library for it: $SYSROOT names one, and $QEMU, $LLD, $LLD_LINK and $LLVM_DLLTOOL name the tools if
# they are not on PATH.
#
# qemu shows that the instructions do the right thing. It doesn't show speed, nor the order in which
# other threads see memory change.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
count=${1:-12000}
seed=${2:-1}
out=$(mktemp -d "${TMPDIR:-$HOME/tmp}/x86.XXXXXX")
trap 'rm -rf "$out"' EXIT
sysroot=${SYSROOT:-/usr/aarch64-linux-gnu}
arm="${QEMU:-qemu-aarch64} -L ${QEMU_LIBS:-$sysroot} $out/x86-arm64"

# A workspace can't have members outside itself, so `a64` is copied beside this package.
cp -r "$here/x86" "$here/workspace.blood" "$here/../../pkg/a64" "$out/"
printf '#!/bin/sh\nexec clang --sysroot=%s --ld-path=%s -Wno-unused-command-line-argument "$@"\n' "$sysroot" "$(command -v "${LLD:-ld.lld}")" > "$out/cc"
chmod +x "$out/cc"
cd "$out"
blood build x86.main -o "$out/x86-native" > /dev/null
BLOOD_CC=$out/cc blood build x86.main --target linux-arm64 -o "$out/x86-arm64" > /dev/null

printf 'LIBRARY kernel32.dll\nEXPORTS\nGetStdHandle\nWriteFile\nExitProcess\n' > k.def
"${LLVM_DLLTOOL:-llvm-dlltool}" -m i386:x86-64 -d k.def -l kernel32.lib
for program in basics floats data; do for level in O1 O2 O3 Os; do
    clang --target=x86_64-pc-windows-msvc -funwind-tables -$level -ffreestanding -fno-math-errno -fno-stack-protector -mno-stack-arg-probe \
        -Wall -Wno-unused-function -Wno-unused-variable -c "$here/programs/$program.c" -o p.obj
    "${LLD_LINK:-lld-link}" /entry:start /subsystem:console /nodefaultlib p.obj kernel32.lib /out:p.exe
    printf '%s -%s: ' $program $level
    ./x86-native translate p.exe p.img
    want=0 got=0
    ./x86-native run p.exe > want.txt || want=$?
    $arm run p.img > got.txt || got=$?
    cmp want.txt got.txt
    [ $want = $got ] || { echo "FAILED: exit code $got instead of $want"; exit 1; }
done; done

./x86-native gen r.exe "$count" "$seed"
./x86-native translate r.exe r.img
./x86-native cases r.exe want.bin 4 "$seed"
$arm cases r.img got.bin 4 "$seed"
./x86-native compare r.exe want.bin got.bin 4 | tee result.txt
grep -q ': 0 wrong' result.txt
