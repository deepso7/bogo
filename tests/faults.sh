#!/bin/bash
# Starts a program on each state that a kill can leave its save in, while one call for a file fails: the Nth of
# each thread, for every N, and then all of them. The program must find the newest commit or hear that something
# is wrong, and the start after it must find the newest commit. If only `fsync` fails, the program must find it
# at once, and go on saving from start to start. run.sh calls this with WORK, QEMU and SYSROOT. Needs strace.
set -u
root=$(cd "$(dirname "$0")/.." && pwd)
at=$WORK/faults
rm -rf "$at" && mkdir -p "$at/states" "$at/cache"
fresh() { rm -rf "$at/files" && if [ $# = 0 ]; then mkdir -p "$at/files/save"; else cp -r "$1" "$at/files"; fi; }
start() {
    before=() number=$1 && shift
    [ $# = 0 ] || before=("$@")
    "${before[@]}" "$QEMU" -L "$SYSROOT/usr/aarch64-linux-gnu" "$WORK/bogo-arm64" run "$WORK/packs-linux-test/start" \
        --rom "$root/tests/fixtures/rom" --save "$at/files/save" --cache "$at/cache" --argument "$number" 2>&1
}
found() { sed -n 's/^found 0*\([0-9][0-9]*\)$/\1/p'; }

# Two commits that follow each other: the older in its place, and the newer not yet.
for i in $(seq 100); do
    fresh && start 1 timeout -s KILL "1.$((i % 10))" >/dev/null
    new=$(cd "$at/files" && ls -d save.new.* 2>/dev/null)
    [ -f "$at/files/save/a" ] && [ "$(echo "$new" | wc -w)" = 1 ] && [ ! -e "$at/files/save.next" ] && break
    new=
done
[ -n "$new" ] || { echo "no program was killed between two commits" && exit 1; }
# state NAME FOLDER-OF-THE-OLDER FOLDER-OF-THE-NEWER
state() {
    mkdir "$at/states/$1"
    [ -z "$2" ] || cp -r "$at/files/save" "$at/states/$1/$2"
    cp -r "$at/files/$new" "$at/states/$1/$3"
}
state new save "$new"
state old-and-new save.old "$new"
state next save save.next
state old-and-next save.old save.next
state only-old "" save.old
# Killed just before the newer one becomes `save`. If the disk refuses then, it has to be found where it is.
state only-new "" "$new"

# try_state FOLDER: prints what went wrong, and at the end how many faults there were.
try_state() {
    state=$(basename "$1") kept=$1 at=$at/$(basename "$1") faults=0
    mkdir -p "$at/cache"
    # strace looks for these names only, not for what is below them.
    places=(-P "$at/files")
    for folder in save save.work save.next save.old "$new"; do for entry in "" /a /b /c; do places+=(-P "$at/files/$folder$entry"); done; done
    fresh "$kept" && newest=$(start 2 | found)
    [ -n "$newest" ] || { echo "wrong: $state: not found even without a fault" && return; }
    for fault in openat:error=EMFILE newfstatat:error=EMFILE getdents64:error=EIO read:error=EIO pread64:error=EIO; do
        for n in $(seq 200); do
            fresh "$kept"
            first=$(start 2 strace -f -qq -o "$at/calls" "${places[@]}" -e "trace=${fault%%:*}" -e "inject=$fault:when=$n" | found)
            grep -q INJECTED "$at/calls" || break
            faults=$((faults + 1)) then=$(start 2 | found)
            [ "${first:-$newest}" = "$newest" ] && [ "$then" = "$newest" ] && continue
            echo "wrong: $state, $fault, call $n: found ${first:-nothing} and then ${then:-nothing}, not $newest"
        done
    done
    # For good. Nothing but `fsync` may fail and still leave a save that can be read.
    for fault in fsync:error={EINVAL,EOPNOTSUPP,EIO,ENOSPC} {openat,newfstatat}:error=EMFILE {getdents64,read,pread64,renameat,unlinkat}:error=EIO; do
        fresh "$kept"
        first=$(start 2 strace -f -qq -o "$at/calls" "${places[@]}" -e "trace=${fault%%:*}" -e "inject=$fault" | found)
        faults=$((faults + 1)) then=$(start 2 | found)
        case $fault in fsync*) ;; *) first=${first:-$newest} ;; esac
        [ "$first" = "$newest" ] && [ "$then" = "$newest" ] && continue
        echo "wrong: $state, $fault, always: found ${first:-nothing} and then ${then:-nothing}, not $newest"
    done
    echo "faults $faults"
}

# try_storage ERROR: a big save on storage where every `fsync` answers that. Three programs save until they are
# killed, and the next one goes on each time.
try_storage() {
    at=$at/$1 before=0
    fresh && mkdir -p "$at/cache"
    never=(strace -f -qq -o "$at/calls" -e trace=fsync -e "inject=fsync:error=$1")
    for round in 1 2 3; do
        : >"$at/said"
        (start 5 "${never[@]}" timeout -s KILL 600 >>"$at/said") 2>/dev/null &
        # A minute at most. A program that stored nothing by then is wrong, which is said below.
        for i in $(seq 600); do [ "$(grep -c '^stored' "$at/said")" -lt 2 ] || break; sleep 0.1; done
        pkill -KILL -f "^$QEMU .*--save $at/files/save "
        wait 2>/dev/null
        stored=$(sed -n 's/^stored 0*\([0-9][0-9]*\)$/\1/p' "$at/said" | tail -n 1)
        found=$(start 6 "${never[@]}" | found)
        [ -n "$stored" ] && [ "$stored" -gt "$before" ] && [ "${found:-0}" -ge "$stored" ] || echo "wrong: storage with $1, round $round: stored ${stored:-nothing} after $before, and found ${found:-nothing}"
        before=${found:-0}
    done
    found=$(start 6 | found)
    [ "$found" = "$before" ] || echo "wrong: storage with $1 no more: found ${found:-nothing}, not $before"
    echo "faults 3"
}

for kept in "$at"/states/*; do (try_state "$kept" >"$kept.txt") & done
wait
for error in EINVAL EIO; do (try_storage "$error" >"$at/states/$error.txt") & done
wait
cat "$at"/states/*.txt | grep '^wrong'
wrong=$(cat "$at"/states/*.txt | grep -c '^wrong')
faults=$(cat "$at"/states/*.txt | awk '/^faults/ { all += $2 } END { print all + 0 }')
rm -rf "$at"
echo "$wrong of $faults times a save was wrong after a call failed"
[ "$wrong" = 0 ] && [ "$faults" -ge 100 ]
