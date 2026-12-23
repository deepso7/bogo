#!/bin/bash
# Runs the homebrew that build.sh made, in two places:
#   qemu   `bogo run` for arm64 Linux. The controller follows a script in input/, and pictures.txt has
#          the SHA-256 of what must be on the screen at certain pictures.
#   app    an app of its own, dev.bogo.homebrew, on the adb device: each program starts, shows what qemu
#          showed, and leaves when it is told to
#
# usage: run.sh FOLDER [qemu] [app]        both by default. FOLDER is where fetch.sh and build.sh worked
#
# Variables are those of tests/common.sh. PROGRAMS="izdoom" runs only that one in the app. SAVE=1 makes
# the pictures from qemu the expected ones, after looking at them in $WORK/pictures. KEEP_APP=1 leaves
# the app on the device.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
folder=$(cd "$1" && pwd)
shift
. "$here/../common.sh"
. "$here/app.sh"
root=$(cd "$here/../.." && pwd)
mkdir -p "$WORK/pictures" "$WORK/files"
places=${*:-qemu app}
programs="hello-world simplegfx read-controls playtone touch-screen barrier izdoom"
expected=$here/pictures.txt

# run NAME INPUT PICTURES UNTIL PATTERN: PICTURES are numbers with commas. Saves stay between runs.
run() {
    name=$1 input=$2 keep=$3 until=$4 pattern=$5
    files=$WORK/files/$name
    mkdir -p "$files/rom" "$files/save"
    [ ! -e "$folder/nro/$name.romfs" ] || cp "$folder/nro/$name.romfs" "$files/rom/romfs.bin"
    output=$(timeout 300 "$QEMU" -L "$SYSROOT/usr/aarch64-linux-gnu" "$WORK/bogo-arm64" run "$WORK/homebrew-linux-test/$name" \
        --rom "$files/rom" --save "$files/save" --input "$here/input/$input.txt" --keep "$keep" --pictures "$WORK/pictures" --until "$until" --sound "$WORK/$name.raw" 2>&1) || true
    [ "$output" = "$pattern" ] || { fail "qemu $name $input: expected '$pattern'" "$output"; return 0; }
    for n in ${keep//,/ }; do
        mv "$WORK/pictures/$n.ppm" "$WORK/pictures/$input-$name-$n.ppm"
        line="$name $input $n $(sha256sum <"$WORK/pictures/$input-$name-$n.ppm" | cut -c 1-64)"
        if [ -n "${SAVE:-}" ]; then echo "$line" >>"$expected"; else
            grep -qxF "$line" "$expected" && matched=$((matched + 1)) || fail "qemu $name $input" "picture $n isn't the expected one"
        fi
    done
}

test_qemu() {
    write_compiler cc-linux "--sysroot='$SYSROOT'"
    BLOOD_CC=$WORK/cc-linux build bogo.main --target linux-arm64 -o "$WORK/bogo-arm64"
    rm -rf "$WORK/files"
    [ -z "${SAVE:-}" ] || : >"$expected"
    matched=0
    for name in hello-world simplegfx read-controls playtone; do run "$name" plus 1,20 0 "result: exited"; done
    run simplegfx plus 7 7 "result: stopped after 7 pictures"
    run read-controls hold-a 30 30 "result: stopped after 30 pictures"
    run touch-screen touch 20,30,40 50 "result: stopped after 50 pictures"
    # Four threads that wait for each other twice. Their order isn't fixed, so only the end is checked.
    run barrier plus "" 0 "result: exited"
    run playtone hold-a 30 60 "result: stopped after 60 pictures"
    python3 "$here/sound.py" tone "$WORK/playtone.raw" 220 || fail "qemu playtone" "not the tone of button A"
    # A new game in the wide picture, some steps and shots, and a saved game. Then that game goes on.
    run izdoom izdoom 15,78,170,265,350,420,500 510 "result: stopped after 510 pictures"
    python3 "$here/sound.py" loud "$WORK/izdoom.raw" || fail "qemu izdoom" "no sound"
    run izdoom izdoom-again 38,110,155 160 "result: stopped after 160 pictures"
    run izdoom izdoom-quit 60 0 "result: exited"
    echo "qemu: $matched pictures match, $failures failures"
}

test_app() {
    lock_device
    build_app dev.bogo.homebrew homebrew
    # Folders that the app made can't be deleted over adb, only with the app.
    "$ADB" uninstall "$app" >/dev/null 2>&1 || true
    "$ADB" install "$WORK/homebrew.apk" >/dev/null
    for name in ${PROGRAMS:-$programs}; do run_app "$name"; done
    [ -n "${KEEP_APP:-}" ] || "$ADB" uninstall "$app" >/dev/null
    echo "app: $failures failures"
}

# Picture 20 is what the program shows while nobody touches anything: in Doom the title.
run_app() {
    name=$1
    put_program "$name"
    "$ADB" shell "rm -rf $app_files/save && mkdir $app_files/save"
    since=$("$ADB" shell "date +'%m-%d %H:%M:%S.%3N'")
    "$ADB" shell am start -W -n "$app/android.app.NativeActivity" >/dev/null
    sleep 4
    "$ADB" shell screencap >"$WORK/pictures/app-$name.raw"
    case $name in
    # These don't look the same every time.
    simplegfx | barrier) still= ;;
    izdoom) still=izdoom-izdoom-15 ;;
    touch-screen) still=touch-touch-screen-40 ;;
    *) still=plus-$name-20 ;;
    esac
    if [ -n "$still" ]; then
        python3 "$here/screen.py" "$WORK/pictures/app-$name.raw" "$WORK/pictures/$still.ppm" || fail "app $name" "the screen shows something else than in qemu"
    fi
    if [ "$name" != izdoom ]; then
        "$ADB" shell input keyevent --duration 100 BUTTON_START
        sleep 2
        result=$("$ADB" logcat -d -v raw -T "$since" -s bogo:V | grep -E '^(result|warning|crash|bogo):' || true)
        [ "$result" = "result: exited" ] || fail "app $name: expected 'result: exited'" "$result"
    fi
}

build bogo.main -o "$WORK/bogo"
for place in $places; do
    case $place in qemu) target=linux-test ;; app) target=android ;; *) stop "no such place: $place" ;; esac
    for name in $programs; do "$WORK/bogo" pack "$folder/nro/$name.nro" -o "$WORK/homebrew-$target/$name" --target "$target" >/dev/null; done
    "test_$place"
done
[ "$failures" = 0 ]
