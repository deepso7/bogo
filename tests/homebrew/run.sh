#!/bin/bash
# Runs the homebrew that build.sh made, in two places:
#   qemu   `bogo run` for arm64 Linux. The controller follows a script in input/, and pictures.txt has
#          the SHA-256 of what must be on the screen at certain pictures.
#   app    an app of its own, dev.bogo.homebrew, on the adb device: each program starts, shows what qemu
#          showed, and leaves when it is told to
#
# usage: run.sh FOLDER [qemu] [app]        both by default. FOLDER is where fetch.sh and build.sh worked
#
# Variables are those of tests/common.sh. PROGRAMS="izdoom" runs only that one in the app. SAVE=1 makes the pictures from qemu the expected ones, after
# looking at them in $WORK/pictures. KEEP_APP=1 leaves the app on the device, with Doom in it.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
folder=$(cd "$1" && pwd)
shift
. "$here/../common.sh"
root=$(cd "$here/../.." && pwd)
mkdir -p "$WORK/pictures" "$WORK/files"
places=${*:-qemu app}
programs="hello-world simplegfx read-controls playtone izdoom"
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
    run playtone hold-a 30 60 "result: stopped after 60 pictures"
    python3 "$here/sound.py" tone "$WORK/playtone.raw" 220 || fail "qemu playtone" "not the tone of button A"
    # A new game in the wide picture, some steps and shots, and a saved game. Then that game goes on.
    run izdoom izdoom 15,78,170,265,350,420,500 510 "result: stopped after 510 pictures"
    python3 "$here/sound.py" loud "$WORK/izdoom.raw" || fail "qemu izdoom" "no sound"
    run izdoom izdoom-again 38,110,155 160 "result: stopped after 160 pictures"
    echo "qemu: $matched pictures match, $failures failures"
}

test_app() {
    app=dev.bogo.homebrew
    app_files=/sdcard/Android/data/$app/files
    build_app
    # Folders that the app made can't be deleted over adb, only with the app.
    "$ADB" uninstall "$app" >/dev/null 2>&1 || true
    "$ADB" install "$WORK/homebrew.apk" >/dev/null
    for name in ${PROGRAMS:-$programs}; do run_app "$name"; done
    [ -n "${KEEP_APP:-}" ] || "$ADB" uninstall "$app" >/dev/null
    echo "app: $failures failures"
}

# The ordinary app under another name, so that a program of somebody else in it is left alone.
build_app() {
    android_flags="--sysroot='$llvm/sysroot' -resource-dir='$(newest "$llvm/lib/clang")' --rtlib=compiler-rt --unwindlib=none"
    write_compiler cc-app "$android_flags -shared -Wl,--undefined=ANativeActivity_onCreate -landroid -laaudio"
    BLOOD_CC=$WORK/cc-app build android.main --target android-arm64 -o "$WORK/libbogo.so"
    mkdir -p "$WORK/lib/lib/arm64-v8a" && cp "$WORK/libbogo.so" "$WORK/lib/lib/arm64-v8a/"
    "$BUILD_TOOLS/aapt2" compile -o "$WORK/resources.zip" --dir "$root/apps/android/res"
    "$BUILD_TOOLS/aapt2" link "$WORK/resources.zip" --manifest "$root/apps/android/AndroidManifest.xml" --rename-manifest-package dev.bogo.homebrew -I "$PLATFORM_JAR" -o "$WORK/base.apk"
    (cd "$WORK/lib" && python3 -c 'import sys, zipfile; zipfile.ZipFile(sys.argv[1], "a").write("lib/arm64-v8a/libbogo.so")' "$WORK/base.apk")
    "$BUILD_TOOLS/zipalign" -f -P 16 4 "$WORK/base.apk" "$WORK/homebrew.apk"
    mkdir -p "$(dirname "$KEY")"
    [ -f "$KEY" ] || keytool -genkeypair -keystore "$KEY" -storepass android -alias bogo -dname CN=bogo -keyalg RSA -validity 10000 2>/dev/null
    "$BUILD_TOOLS/apksigner" sign --ks "$KEY" --ks-pass pass:android "$WORK/homebrew.apk"
}

# Picture 20 is what the program shows while nobody touches anything: in Doom the title.
run_app() {
    name=$1 on_device=/data/local/tmp/bogo-homebrew
    "$ADB" shell "am force-stop $app; rm -rf $on_device && mkdir -p $on_device/rom"
    "$ADB" push "$WORK/homebrew-android/$name" "$on_device/pack" >/dev/null
    [ ! -e "$folder/nro/$name.romfs" ] || "$ADB" push "$folder/nro/$name.romfs" "$on_device/rom/romfs.bin" >/dev/null
    "$ADB" shell "am start -W -n $app/android.app.NativeActivity" >/dev/null
    "$ADB" shell "am force-stop $app; rm -rf $app_files/pack $app_files/rom $app_files/save && cp -r $on_device/* $app_files/ && mkdir $app_files/save && rm -rf $on_device"
    since=$("$ADB" shell "date +'%m-%d %H:%M:%S.%3N'")
    "$ADB" shell am start -W -n "$app/android.app.NativeActivity" >/dev/null
    sleep 4
    "$ADB" shell screencap >"$WORK/pictures/app-$name.raw"
    if [ "$name" != simplegfx ]; then
        still=$WORK/pictures/plus-$name-20.ppm
        [ "$name" != izdoom ] || still=$WORK/pictures/izdoom-izdoom-15.ppm
        python3 "$here/screen.py" "$WORK/pictures/app-$name.raw" "$still" || fail "app $name" "the screen shows something else than in qemu"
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
