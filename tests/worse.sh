#!/usr/bin/env bash
# Runs the random test of pkg/gfx on this code and on that of another commit, with the same seeds and the
# tests of this one, and tells which seeds are wrong only here, or earlier here.
#   tests/worse.sh [COMMIT [SEEDS [STEPS [FIRST SEED]]]]    (main, 300, 12, 0)
# Few steps tell more than many: older code gets nearly every long list wrong somewhere.
# Ends with 0 if nothing is worse, 1 if something is, 2 if it can't tell for a seed, 3 if a side didn't run.
set -euo pipefail
cd "$(dirname "$0")/.."
commit=${1:-main} seeds=${2:-300} steps=${3:-12} first=${4:-0}
command -v blood > /dev/null || { echo "blood isn't in PATH" >&2; exit 3; }
work=$(mktemp -d "${TMPDIR:-$HOME/tmp}/worse.XXXXXX")
trap 'git worktree remove --force "$work/here" 2>/dev/null; git worktree remove --force "$work/there" 2>/dev/null; rm -rf "$work"' EXIT

git worktree add -q --detach "$work/here" HEAD
git worktree add -q --detach "$work/there" "$commit"
rm -r "$work/here/pkg/gfx"
cp -r pkg/gfx "$work/here/pkg/gfx"
cp pkg/gfx/{random_tests,shaders_tests}.blood "$work/there/pkg/gfx/"
# Older code sends each list as a whole.
grep -rq "patience:" "$work/there/pkg/gfx/gpu.blood" || sed -i '/b\.g\.patience = patience/d' "$work/there/pkg/gfx/random_tests.blood"

# The tests leave a file for each seed: "right", or the step and what was wrong. The first runs a whole list.
# The second is for lists that ended the test. It runs the first step, then the first two and so on, to find the
# step that does. The last shows that a side works at all.
for side in here there; do
    mkdir "$work/$side.whole" "$work/$side.steps" "$work/$side.works"
    cat >> "$work/$side/pkg/gfx/random_tests.blood" <<T

priv fn say_of(kind: str, seed: u64, what: str) needs { std.sys.Fs } {
    let _ = try std.sys.Fs.write_atomic("$work/$side.\$kind/\$seed", std.bytes.of_str(what))
}

test "one seed at once" (seed: u64) {
    provide { C, std.Unsafe, std.sys.Host } { provide { vk.Calls, Stacked } {
        let d = Dice { r: seed * 2 + 1 }
        let steps = d.steps($steps)?
        say_of("whole", seed, if first_wrong(steps, 30_000_000_000)? is .Some(w) { "\${w.0} \${w.1}\n\${std.text.join(["\$s" for s in steps], "\n")}\n" } else { "right\n" })
    } }
}

test "one seed step by step" (seed: u64) {
    provide { C, std.Unsafe, std.sys.Host } { provide { vk.Calls, Stacked } {
        let d = Dice { r: seed * 2 + 1 }
        let steps = d.steps($steps)?
        for k in 0..steps.len() {
            say_of("steps", seed, "\$k ended the test\n")
            let some = [steps[n] for n in 0..=k]
            some.push(.Guest { at: 0, bytes: 4, value: 0 })
            if first_wrong(some, 30_000_000_000)? is .Some(w) {
                say_of("steps", seed, "\$k \${w.1}\n")
                return
            }
        }
        say_of("steps", seed, "right\n")
    } }
}

test "this side works" {
    provide { C, std.Unsafe, std.sys.Host } { provide { vk.Calls, Stacked } {
        if first_wrong([.Read(Spot { n: 0 }), .Guest { at: 0, bytes: 4, value: 0 }], 30_000_000_000)? is .None { say_of("works", 0, "yes\n") }
    } }
}
T
done

didnt_run() {
    echo "The test didn't run on the side of $1:" >&2
    tail -40 "$work/$1.log" >&2
    exit 3
}

# run SIDE TEST [SEEDS]: runs a test, which may end in any way, but must have started.
run() {
    (cd "$work/$1" && BLOOD_NO_VERDICT_CACHE=1 blood test pkg/gfx -k "$2" --engine native --release ${3:+--seeds "$3"}) > "$work/$1.log" 2>&1 || true
    grep -q "picked=1 executed=1 .*refused=0" "$work/$1.log" || didnt_run "$1"
}

for side in here there; do
    run "$side" "this side works"
    [ -e "$work/$side.works/0" ] || didnt_run "$side"
    at=$first
    while [ "$at" -lt $((first + seeds)) ]; do
        run "$side" "one seed at once" "$at:$((first + seeds - at))"
        while [ -e "$work/$side.whole/$at" ] && [ "$at" -lt $((first + seeds)) ]; do at=$((at + 1)); done
        # What is missing now ended the test.
        at=$((at + 1))
    done
done

# state SIDE SEED: right, wrong or ended.
state() {
    if [ ! -e "$work/$1.whole/$2" ]; then echo ended
    elif [ "$(head -1 "$work/$1.whole/$2")" = right ]; then echo right
    else echo wrong; fi
}

# step SIDE SEED STATE: the step and what was wrong, or nothing if a list that ended the test doesn't do so again.
step() {
    if [ "$3" = wrong ]; then head -1 "$work/$1.whole/$2"; return; fi
    run "$1" "one seed step by step" "$2:1"
    grep -m1 "ended the test" "$work/$1.steps/$2" || true
}

right=0 better=0 same=0 worse=0 unknown=0 ended=0
for ((k = first; k < first + seeds; k++)); do
    a=$(state here $k) b=$(state there $k)
    [ "$b" = ended ] && ended=$((ended + 1))
    if [ "$a" = right ] && [ "$b" = right ]; then right=$((right + 1))
    elif [ "$a" = right ]; then better=$((better + 1))
    elif [ "$b" = right ]; then
        worse=$((worse + 1))
        echo "seed $k is wrong only here: $(cat "$work/here.whole/$k" 2>/dev/null || echo "the test ended")"
    else
        # Wrong on both sides: the one that is wrong at an earlier step is worse.
        x=$(step here $k "$a")
        y=$(step there $k "$b")
        if [ -z "$x" ] || [ -z "$y" ]; then
            unknown=$((unknown + 1))
            echo "seed $k can't be told, as step by step the test doesn't end: here $a ${x:-?}; there $b ${y:-?}"
        elif [ "${x%% *}" -lt "${y%% *}" ]; then
            worse=$((worse + 1))
            echo "seed $k is wrong earlier here: step $x; there step $y"
        else
            same=$((same + 1))
            echo "seed $k is wrong on both sides, and not earlier here: step $x; there step $y"
        fi
    fi
done
echo "of $seeds lists of $steps steps: $right right on both sides, $better wrong only in $commit, $same wrong on both, $worse worse here, $unknown can't be told; $ended ended the test in $commit"
[ "$worse" = 0 ] || exit 1
[ "$unknown" = 0 ] || exit 2
