#!/bin/bash
# Runs the programs build-linux.sh made, original and rewritten, on the same input under qemu, and
# compares what they print, the files they leave and how they exit.
#
# usage: run-linux.sh CORPUS PROGRAM_DIR...      CORPUS holds src/, survey and runner
#
# The processor is a Cortex-A57 as in the Switch, so atomics are exclusive loops and not the
# instructions later processors have. Set CPU for another. qemu proves nothing about memory ordering.
set -u
here=$(cd "$(dirname "$0")" && pwd)
corpus=$(cd "$1" && pwd)
shift
src=$corpus/src
emulate="${QEMU:-qemu-aarch64} -cpu ${CPU:-cortex-a57}"
work=$(mktemp -d "${TMPDIR:-$HOME/tmp}/real-code.XXXXXX")
trap 'rm -rf "$work"' EXIT
head -c 1500000 "$src/sqlite-amalgamation/sqlite3.c" > "$work/text"
head -c 1500000 "$src/lua/onelua.c" "$0" /bin/bash > "$work/binary"

# Times, addresses that differ from run to run, and progress that is shown every so often.
steady() { sed -E 's/0x[0-9a-f]{6,}/ADDRESS/g; s/[0-9]+\.[0-9]+ ?(s|ms|msec|seconds|us)\b/TIME/g; s/\r/\n/g' | sed -E '/^ *[0-9]+\/ *[0-9]+ *$/d'; }

bad=0 good=0
# try PROGRAM SHELL_COMMAND: the command runs `$p` for the program, in an empty folder.
try() {
    [ -e "$dir/$1" ] || return
    if [ ! -e "$work/$1.img" ]; then
        python3 "$here/elf2module.py" "$dir/$1" "$work/$1.flat" && "$corpus/survey" linux "$work/$1.flat" "$work/$1.img" || { bad=$((bad + 1)); return; }
    fi
    for form in original rewritten; do
        rm -rf "$work/$form"; mkdir "$work/$form"
        if [ $form = original ]; then p="$emulate $dir/$1"; else p="$emulate $corpus/runner $work/$1.img"; fi
        (cd "$work/$form" && p=$p src=$src work=$work here=$here timeout 600 bash -c "$2" > "$work/$form.raw" 2>&1; echo "exit $?" >> "$work/$form.raw")
        steady < "$work/$form.raw" > "$work/$form/output"
    done
    if diff -r "$work/original" "$work/rewritten" > "$work/diff"; then
        good=$((good + 1))
        printf 'same    %-14s %7d bytes, %s: %s\n' "$1" "$(wc -c < "$work/original/output")" "$(tail -1 "$work/original/output")" "$2"
    else
        bad=$((bad + 1))
        printf 'DIFFERS %-14s %s\n' "$1" "$2"
        head -c 1500 "$work/diff"
    fi
}

for dir in "$@"; do
    dir=$(cd "$dir" && pwd)
    echo "$(basename "$dir"):"
    rm -f "$work"/*.img
    try sqlite3 '$p new.db < $here/glue/queries.sql'
    try speedtest1 '$p --size 8 --verify --memdb'
    try speedtest1 '$p --size 4 --verify --testset cte; $p --size 4 --verify --testset fp; $p --size 4 --verify --testset rtree'
    for t in strings math sort nextvar tpack utf8 pm calls closure constructs events goto literals locals vararg coroutine errors bitwise code api db; do
        try lua "cp \$src/lua/testes/*.lua .; \$p -e '_U=true _port=true' $t.lua"
    done
    for t in language builtin closure loop bigint; do try quickjs "\$p --std \$src/quickjs/tests/test_$t.js"; done
    try zlib-example '$p'
    try minigzip 'for l in 1 6 9; do $p -$l < $work/text > $l.gz; $p -d < $l.gz | cmp - $work/text; done; $p < $work/binary > b.gz; $p -d < b.gz | cmp - $work/binary'
    try zstd 'for l in 1 7 19; do $p -T3 -q -$l $work/text -o $l.zst; $p -q -d -c $l.zst | cmp - $work/text; done; $p -q --train $src/lua/*.c -o dictionary; $p -q -D dictionary $src/lua/lvm.c -c | $p -q -d -D dictionary | cmp - $src/lua/lvm.c; $p -d < $work/binary'
    try zstd-fuzzer '$p -s5389 -i200 --no-big-tests'
    try brotli 'for q in 1 5 11; do $p -q $q -c $work/text > $q.br; $p -d -c $q.br | cmp - $work/text; done; $p -d -c $work/binary'
    try box2d '$p'
    try jolt-tests '$p'
    try json-tests '$p --duration=false'
    try bullet '$p'
done
echo "$good the same, $bad different"
[ $bad = 0 ]
