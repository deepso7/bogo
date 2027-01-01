#!/bin/sh
# Builds everything and runs the fixtures in three places:
#   qemu   `bogo run` for arm64 Linux, under qemu-aarch64
#   shell  the Android runner, started through adb
#   app    the installed app, which finds its pack in its external files folder
#
# usage: tests/run.sh [qemu] [shell] [app]        all three by default
#
# Nothing here runs on a real arm64 processor unless the adb device has one. Emulators and qemu
# translate the code, so a pass doesn't prove memory ordering or cache handling, and the times that
# `bench` prints say nothing about a phone.
set -eu
. "$(dirname "$0")/common.sh"

places=${*:-qemu shell app}
limit=600
start_qemu() {
    (cd "$WORK/files" && eval "${keep_save:-$empty_save}")
    status=0
    output=$(in_qemu "$1" "$2") || status=$?
}

# Takes the place of the shell it runs in.
in_qemu() {
    # Only the app has pictures, input and sound, which scene3d doesn't use while it checks itself.
    lenient=
    case $1 in scene3d | vulkan | load) lenient=--lenient ;; esac
    [ -z "$faults" ] || lenient=--faults # The two are never needed together.
    if [ -n "$VULKAN" ]; then
        export QEMU_SET_ENV="LD_LIBRARY_PATH=$VULKAN/usr/lib/aarch64-linux-gnu" VK_LOADER_LAYERS_DISABLE="~implicit~"
        export VK_DRIVER_FILES="$VULKAN/usr/share/vulkan/icd.d/lvp_icd.json" VK_LAYER_PATH="$VULKAN/usr/share/vulkan/explicit_layer.d" VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation
        export BOGO_NEED_VALIDATION=1 # Without the layer nothing would complain.
    fi
    exec timeout $limit "$QEMU" -L "$SYSROOT/usr/aarch64-linux-gnu" "$WORK/bogo-arm64" run "$WORK/packs-linux-test/$1" \
        --rom "$WORK/files/rom" --save "$WORK/files/save" --cache "$WORK/files/cache" --argument "$2" --report "$WORK/files/report.txt" $lenient 2>&1
}

# Only `bogo run` has --lenient, so this is tested here.
prepare_qemu() {
    status=0
    output=$("$QEMU" -L "$SYSROOT/usr/aarch64-linux-gnu" "$WORK/bogo-arm64" run "$WORK/packs-linux-test/missing" --lenient 2>&1) || status=$?
    case $output in
    "warning: bogo_nobody_provides was called at main+0x"*"warning: system call 0x7f at main+0x"*"result: returned 0") ;;
    *) fail "qemu missing --lenient" "$output" ;;
    esac
    output=$("$QEMU" -L "$SYSROOT/usr/aarch64-linux-gnu" "$WORK/bogo-arm64" run "$WORK/packs-linux-test/missing" --incomplete 2>&1) || status=$?
    case $status$output in
    "70warning: nothing provides:"*"main needs bogo_nobody_provides"*"result: stopped: bogo_nobody_provides was called at main+0x"*) ;;
    *) fail "qemu missing --incomplete" "$output" ;;
    esac
}

test_place() {
    place=$1 rounds=$2
    before=$failures
    "prepare_$place"
    expect "$place" program 0 0 '*result: returned 0' || true
    expect "$place" start 0 0 '*started well*result: returned 0' || true
    [ "$place" = shell ] || test_old_save "$place"
    [ "$place" = shell ] || test_killed_save "$place" 1 2 "small save"
    expect "$place" start 100 0 '*worked well*result: returned 0' || true
    # As large as those of large games.
    [ "$place" = shell ] || test_killed_save "$place" 5 6 "big save"
    # A place without many open files, where a commit runs out of them. The suite itself needs few.
    if [ "$place" = qemu ]; then
        most=$(ulimit -Sn)
        ulimit -Sn 200
        expect qemu start 11 0 '*commits that failed 0000000[1-9]*failed well*result: returned 0' || true
        ulimit -Sn "$most"
        if command -v strace >/dev/null; then
            matched=$(WORK=$WORK QEMU=$QEMU SYSROOT=$SYSROOT bash "$root/tests/faults.sh" 2>&1) || fail "qemu: a save after a call failed" "$matched"
            echo "qemu: $(echo "$matched" | tail -n 1)"
        else
            echo "qemu: no strace, so no call was made to fail while a save is mounted"
        fi
    fi
    # Programs in the adb shell have no services, and so no shared memory.
    expect "$place" memory "$([ "$place" = shell ] && echo 0 || echo 1)" 0 'result: returned 0' || true
    test_endings "$place"
    [ "$place" = shell ] || test_report "$place"
    [ "$place" = shell ] || test_watch "$place"
    [ "$place" != qemu ] || test_late_report
    [ "$place" != qemu ] || test_install_check
    expect "$place" missing 0 1 '*nothing provides:*main needs bogo_nobody_provides*' || true
    repeat "$place" threads "$rounds"
    expect "$place" jobs 0 0 '*jobs taken more than once: 0*result: returned 0' || true
    repeat "$place" functions "$rounds"
    # Programs in the adb shell have no picture, input or sound.
    if [ "$place" = shell ]; then expect shell graphics 0 0 '*result: returned 0' && test_nvn shell; else test_graphics "$place" && test_vulkan "$place"; fi
    case $place in qemu) expect qemu load 2002 0 "*scene: all right 0 0*result: returned 0" || true ;; app) test_load app "$LOAD_SECONDS" 2000 ;; esac
    test_audio "$place" "$APP_TIMES"
    test_renderer "$place"
    test_movie "$place" "$APP_TIMES"
    expect "$place" bench 0 0 '*result: returned 0' && echo "$output" | grep ' ns' | sed "s/^/$place ($(processor "$place")): /"
    if [ "$place" = app ]; then
        test_controller
        test_install
        ADB=$ADB python3 "$root/tests/scene.py" scene "$APP_TIMES" </dev/null || fail "app scene" "see above"
        ADB=$ADB python3 "$root/tests/scene.py" vulkan "$APP_TIMES" </dev/null || fail "app vulkan" "see above"
        ADB=$ADB python3 "$root/tests/scene.py" scene3d "$APP_TIMES" ${SCREENSHOT:+"$SCREENSHOT"} </dev/null || fail "app scene3d" "see above"
    fi
    echo "$place: $((failures - before)) failures"
}

rm -rf "$WORK/files/cache" && mkdir -p "$WORK/files/cache"
build_fixtures
case " $places " in *" qemu "*)
    write_compiler cc-linux "--sysroot='$SYSROOT'"
    BLOOD_CC=$WORK/cc-linux build bogo.main --target linux-arm64 -o "$WORK/bogo-arm64"
    pack linux-test
    rm -rf "$WORK/files/rom" && cp -r "$root/tests/fixtures/rom" "$WORK/files/rom"
    (cd "$WORK/files" && eval "$link_out && $make_stream")
    ;;
esac
case " $places " in *" shell "* | *" app "*)
    build_app
    pack android
    ;;
esac

for place in $places; do
    [ "$place" = qemu ] || lock_device
    case $place in
    app) test_place app "$APP_ROUNDS" ;;
    qemu | shell) test_place "$place" "$ROUNDS" ;;
    *) echo "unknown place '$place'" >&2 && exit 2 ;;
    esac
done

echo "$failures failures in all"
[ "$failures" = 0 ]
