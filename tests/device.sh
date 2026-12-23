#!/bin/sh
# Tries the app on a phone or a handheld console: builds it, installs it, asks the device what it is,
# runs every fixture once, and plays the `scene3d` demo while it counts frames.
#
# usage: tests/device.sh SERIAL        as `adb devices` lists it
#
# Needs no root, and changes nothing on the device but the app and its folder. The demo stays
# installed, to be played with the device's own controls. Everything the device said is kept in
# $WORK/device-SERIAL. common.sh has the variables that choose tools; SECONDS_PLAYED is how long the
# demo runs, 40.
set -eu
[ $# = 1 ] || { sed -n '2,/^set -eu/s/^# \{0,1\}//p' "$0" | sed '$d' >&2; exit 2; }
. "$(dirname "$0")/common.sh"

export ANDROID_SERIAL="$1"
SECONDS_PLAYED=${SECONDS_PLAYED:-40}
results=$WORK/device-$(printf %s "$1" | tr -c 'A-Za-z0-9._-' _)

on_device() { "$ADB" shell "$1" </dev/null; }

# What must be right before anything is installed

check_device() {
    state=$("$ADB" get-state 2>&1) || stop "adb can't use $ANDROID_SERIAL: $state"
    api=$(on_device 'getprop ro.build.version.sdk')
    [ "$api" -ge 28 ] || stop "Android API $api is too old, the app needs 28"
    case $(on_device 'getprop ro.product.cpu.abilist') in *arm64-v8a*) ;; *) stop "this device can't run arm64 programs" ;; esac
    check_folder
}

is_awake() { on_device 'dumpsys power' | grep -q 'mWakefulness=Awake'; }
is_locked() { on_device 'dumpsys window' | grep -Eq 'mDreamingLockscreen=true|isKeyguardShowing=true|mKeyguardShowing=true'; }

wake() {
    slept=
    if ! is_awake; then
        slept=yes
        on_device 'input keyevent KEYCODE_WAKEUP'
        sleep 2
    fi
    if is_locked; then
        on_device 'wm dismiss-keyguard'
        sleep 2
        ! is_locked || stop "the screen is locked. Unlock it and start this again"
    fi
}

install_app() {
    said=$("$ADB" install -r "$WORK/bogo.apk" 2>&1) && return
    case $said in
    *INSTALL_FAILED_UPDATE_INCOMPATIBLE*) stop "$app is installed with another key. 'adb -s $ANDROID_SERIAL uninstall $app' removes it with its files" ;;
    *) stop "the app can't be installed: $said" ;;
    esac
}

# Leaves the demo ready to start from the launcher.
tidy() {
    code=$?
    trap - EXIT
    set +e
    on_device "am force-stop $app; rm -rf $device $app_files/packs $app_files/rom" >/dev/null 2>&1
    [ -n "$finished" ] || echo "stopped early: the last message above says why" >&2
    [ -z "${slept:-}" ] || on_device 'input keyevent KEYCODE_SLEEP'
    exit "$code"
}

# Steps

describe() {
    start_app scene3d measure
    raw_log >"$results/device.txt"
    sed '/^extensions: /d; /^result: /d' "$results/device.txt"
    grep -q '^bc: textureCompressionBC yes, and all' "$results/device.txt" || fail 'BC textures, which games need' "$(grep '^bc: textureCompressionBC' "$results/device.txt")"
    case $output in *"result: measured"*) ;; *) fail "measuring the GPU" "$output" ;; esac
    {
        on_device 'dumpsys display' | grep -E 'mBaseDisplayInfo|renderFrameRate|supportedModes' | head -n 5
        on_device 'dumpsys battery; dumpsys thermalservice'
        on_device 'dumpsys input' | sed -n '/^Input Manager State/,/^Input Classifier\|^Input Dispatcher State/p'
    } >"$results/system.txt" 2>&1 || true
    echo "screen: $(on_device 'dumpsys display' | grep -Eo 'renderFrameRate [0-9.]+' | head -n 1), $(on_device 'wm size' | tr '\n' ' ')"
}

raw_log() { "$ADB" logcat -d -v raw -T "$since" -s bogo:V | sed '/^--------- beginning of/d'; }

# `where` is a fixture's place, `shell` or `app`.
run_once() {
    where=$1 before=$failures
    expect "$where" program 0 0 '*result: returned 0' || true
    expect "$where" start 0 0 '*started well*result: returned 0' || true
    [ "$where" = shell ] || { echo "$output" | grep '^sound: ' || true; test_killed_save app; test_controller; }
    expect "$where" memory 0 0 '*result: returned 0' || true
    test_endings "$where"
    expect "$where" missing 0 1 '*nothing provides:*main needs bogo_nobody_provides*' || true
    expect "$where" threads 0 0 '*result: returned 0' || true
    expect "$where" functions 0 0 '*result: returned 0' || true
    if [ "$where" = app ]; then test_graphics app && test_vulkan app; else expect shell graphics 0 0 '*result: returned 0' || true; fi
    echo "$where: $((failures - before)) failures"
}

# The processors of a chip differ a lot, so once on the first and once on the last.
measure_calls() {
    last=$(($(on_device 'ls -d /sys/devices/system/cpu/cpu[0-9]*' | wc -l) - 1))
    for n in 0 "$last"; do
        costs=$(on_device "cd $device && taskset $(printf %x $((1 << n))) ./runner packs/bench") || { fail "bench on processor $n" "$costs"; continue; }
        echo "$costs" | grep ' ns' | sed "s/^/processor $n ($(processor shell)): /"
    done | tee "$results/calls.txt"
}

# What passing Vulkan on costs, and whether the driver copies very long rows correctly.
measure_vulkan() {
    expect app vulkan 4 0 '*scene: all right 0 0*' || return 0
    echo "$output" | sed -n 's/^scene: \(.*\(microseconds\|nanoseconds\|rows\).*\)/vulkan: \1/p; /^scene: into the image/p' | tee "$results/vulkan.txt"
}

play() {
    on_device "am force-stop $app; rm -rf $app_files/pack $app_files/save; mkdir $app_files/save; cp -r $app_files/packs/scene3d $app_files/pack; touch $app_files/pack/from-tests; echo 0 >$app_files/argument"
    since=$(on_device "date +'%m-%d %H:%M:%S.%3N'")
    on_device "am start -W -n $app/android.app.NativeActivity" >"$results/start.txt"
    sample_threads >"$results/threads.txt"
    "$ADB" exec-out screencap -p >"$results/demo.png" </dev/null
    alive=$(on_device "pidof $app") || true
    raw_log >"$results/demo.txt"
    grep -E '^(graphics|frames|warning|crash|result|bogo): ' "$results/demo.txt" || true
    [ -n "$alive" ] || fail "the demo ended by itself" "$(tail -n 20 "$results/demo.txt")"
    grep -q '^frames: ' "$results/demo.txt" || fail "the demo showed too few pictures to count" "$(tail -n 20 "$results/demo.txt")"
    # What pkg/gfx refuses is left out of the picture, and said once.
    refused=$(grep '^warning: graphics' "$results/demo.txt") && fail "the demo isn't drawn completely" "$refused"
    if grep -q '^frames: ' "$results/demo.txt"; then check_screenshot; fi
    python3 "$root/tests/device_report.py" cores "$results/threads.txt" || fail "finding the processors our threads ran on" "see $results/threads.txt"
    check_shaders
    on_device 'dumpsys thermalservice' | grep -E 'Thermal Status' | head -n 1 | sed 's/^/after the demo: /'
}

# Where every thread of the app is and how long it has run, twice a second while the demo plays.
sample_threads() {
    on_device "for c in /sys/devices/system/cpu/cpu[0-9]*; do echo speed \${c##*cpu} \$(cat \$c/cpufreq/cpuinfo_max_freq 2>/dev/null); done
        p=\$(pidof $app); echo allowed \$(sed -n 's/^Cpus_allowed_list:[^0-9]*//p' /proc/\$p/status)
        end=\$((\$(date +%s) + $SECONDS_PLAYED)); while [ \$(date +%s) -lt \$end ]; do cat /proc/\$p/task/*/stat 2>/dev/null; sleep 0.5; done"
}

check_shaders() {
    rm -rf "$results/cache"
    "$ADB" pull "$app_files/cache" "$results/cache" >/dev/null 2>&1 || true
    said=$(python3 "$root/tests/device_report.py" shaders "$results/device.txt" "$results/cache") && echo "$said" || fail "the demo's shaders need more than this driver has" "$said"
}

# A picture that is all one colour means that nothing reached the screen.
check_screenshot() {
    [ "$(wc -c <"$results/demo.png")" -gt 50000 ] || fail "the demo's picture is empty" "see $results/demo.png"
}

finished=
check_device
mkdir -p "$results"
build_fixtures
build_android
trap tidy EXIT
trap 'exit 130' INT TERM HUP
wake
install_app
push_files
describe
prepare_shell
run_once shell
run_once app
measure_calls
measure_vulkan
play

finished=yes
echo "$failures failures. Everything it said is in $results"
echo "The demo is installed: open 'bogo' on the device to play it"
[ "$failures" = 0 ]
