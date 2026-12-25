#!/usr/bin/env bash
# Runs the random test of pkg/gfx on this code and on that of another commit, with the same seeds and the
# tests of this one, and tells which seeds are wrong only here.
#   tests/worse.sh [COMMIT [SEEDS [STEPS]]]    (main, 300, 12)
# Few steps tell more than many: older code gets nearly every long list wrong somewhere.
set -euo pipefail
cd "$(dirname "$0")/.."
commit=${1:-main} seeds=${2:-300} steps=${3:-12}
work=$(mktemp -d "${TMPDIR:-$HOME/tmp}/worse.XXXXXX")
trap 'git worktree remove --force "$work/here" 2>/dev/null; git worktree remove --force "$work/there" 2>/dev/null; rm -rf "$work"' EXIT

git worktree add -q --detach "$work/here" HEAD
git worktree add -q --detach "$work/there" "$commit"
rm -r "$work/here/pkg/gfx"
cp -r pkg/gfx "$work/here/pkg/gfx"
cp pkg/gfx/{random_tests,shaders_tests}.blood "$work/there/pkg/gfx/"
# Older code sends each list as a whole.
grep -rq "patience:" "$work/there/pkg/gfx/gpu.blood" || sed -i '/b\.g\.patience = patience/d' "$work/there/pkg/gfx/random_tests.blood"

# Leaves a file for each seed: empty if all was right, else the step and what was wrong.
run() {
    mkdir "$work/$1.out"
    cat >> "$work/$1/pkg/gfx/random_tests.blood" <<T

test "one seed of many" (seed: u64) {
    provide { C, std.Unsafe } { provide { vk.Calls, Stacked } {
        let d = Dice { r: seed * 2 + 1 }
        let steps = d.steps($steps)?
        let said = if first_wrong(steps, 30_000_000_000)? is .Some(w) { "\${w.0} \${w.1}\n\${std.text.join(["\$s" for s in steps], "\n")}" } else { "" }
        provide { std.sys.Host } { let _ = try std.sys.Fs.write_atomic("$work/$1.out/\$seed", std.bytes.of_str(said)) }
    } }
}
T
    local at=0
    while [ "$at" -lt "$seeds" ]; do
        (cd "$work/$1" && BLOOD_NO_VERDICT_CACHE=1 blood test pkg/gfx -k "one seed of many" --engine native --release --seeds "$at:$((seeds - at))") > "$work/$1.log" 2>&1 || true
        while [ -e "$work/$1.out/$at" ]; do at=$((at + 1)); done
        if [ "$at" -lt "$seeds" ]; then
            if grep -q "refused=[1-9]" "$work/$1.log"; then cat "$work/$1.log"; exit 1; fi
            echo "0 crashed or failed" > "$work/$1.out/$at"
        fi
    done
}
run here
run there

right=0 better=0 same=0 worse=0
for ((k = 0; k < seeds; k++)); do
    a="$work/here.out/$k" b="$work/there.out/$k"
    if [ ! -s "$a" ] && [ ! -s "$b" ]; then right=$((right + 1))
    elif [ ! -s "$a" ]; then better=$((better + 1))
    # Wrong at an earlier step than there is worse too.
    elif [ ! -s "$b" ] || [ "$(head -1 "$a" | cut -d' ' -f1)" -lt "$(head -1 "$b" | cut -d' ' -f1)" ]; then
        worse=$((worse + 1))
        echo "seed $k: $(cat "$a")"
    else
        same=$((same + 1))
        echo "seed $k is wrong in both, which can hide something: here $(head -1 "$a"); there $(head -1 "$b")"
    fi
done
echo "of $seeds lists of $steps steps: $right right in both, $better wrong only in $commit, $same wrong in both, $worse worse here"
[ "$worse" = 0 ]
