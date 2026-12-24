#!/bin/bash
# Fetches and builds a corpus of open source programs, and measures the rewriter on it.
#
# usage: run.sh CORPUS [STEP...]      CORPUS is a folder outside the repository; it grows to 10 GB
#
#   fetch     download the sources
#   build     compile them in a container (hours; finished programs are skipped)
#   measure   sites, refusals, times and memory of every program, into CORPUS/results.tsv
#   check     compare a sample with what llvm-objdump makes of it
#   run       run the Linux programs, original and rewritten, under qemu
#
# Without steps, all of them. $SKIP names programs to leave out of the build, such as scummvm, by far
# the largest. Needs blood, docker, clang, python3, llvm-objdump, llvm-objcopy and qemu-aarch64;
# $LLVM_OBJDUMP, $LLVM_OBJCOPY and $QEMU name the last three if they are not on PATH.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
mkdir -p "$1"
corpus=$(cd "$1" && pwd)
shift
[ $# -gt 0 ] || set -- fetch build measure check run

# The survey is not a member of the project's workspace, so it gets one of its own.
build_survey() {
    work=$(mktemp -d "$corpus/survey.XXXXXX")
    (cd "$root" && cp -r --parents pkg/image pkg/a64 pkg/rewrite systems/switch/formats tests/real-code package.lock "$work/")
    echo 'Workspace { members: ["pkg/image", "pkg/a64", "pkg/rewrite", "systems/switch/formats", "tests/real-code"] }' > "$work/workspace.blood"
    (cd "$work/tests/real-code" && blood build --release -o "$corpus/survey" > /dev/null)
    rm -rf "$work"
}

build() {
    docker build -q -t bogo-corpus - < "$here/Dockerfile" > /dev/null
    cp "$here"/build-*.sh "$here/runner.c" "$root/pkg/rewrite/tests-exec/start.s" "$corpus/"
    "$here/in-container.sh" "$corpus" "export SKIP='${SKIP:-}'; bash build-switch.sh; bash build-linux.sh"
    "$here/in-container.sh" "$corpus" "clang --target=aarch64-linux-gnu -O2 -ffreestanding -fno-stack-protector -mno-outline-atomics -nostdlib -static -fuse-ld=lld -o runner start.s runner.c"
}

# Each line of results.tsv is what `survey measure` prints, then the file, seconds and KB of memory.
measure() {
    build_survey
    cd "$corpus"
    for f in linux/*/*; do
        [[ $f == *.flat ]] || python3 "$here/elf2module.py" "$f" "$f.flat"
    done
    for f in switch/*/*.nro switch/*/*.nso linux/*/*.flat; do
        line=$(/usr/bin/time -f '%e	%M' -o usage ./survey measure "$f") || line="FAILED"
        printf '%s\t%s\t%s\n' "$line" "$f" "$(tail -1 usage)"
    done > results.tsv
    rm usage
    echo "$(wc -l < results.tsv) programs measured; those not accepted:"
    grep -v -P '\tok\t' results.tsv || echo none
}

check() {
    [ -e "$corpus/survey" ] || build_survey
    cd "$corpus"
    for f in ${SAMPLE:-switch/homebrew/nx-hbmenu switch/homebrew/Checkpoint switch/homebrew/JKSV switch/libraries/ffmpeg}; do
        ./survey dump "$f.nro" dump
        python3 "$here/data-in-text.py" "$f.elf" dump
        python3 "$here/check.py" dump
    done
    rm -f dump.*
}

for step in "$@"; do
    case $step in
        fetch) "$here/fetch.sh" "$corpus" ;;
        build) build ;;
        measure) (measure) ;;
        check) (check) ;;
        run) [ -e "$corpus/survey" ] || build_survey; "$here/run-linux.sh" "$corpus" "$corpus"/linux/* ;;
        *) echo "no step called $step" >&2; exit 2 ;;
    esac
done
