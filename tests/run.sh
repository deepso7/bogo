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
#
# Every tool can be chosen with a variable:
#   BLOOD          blood
#   CLANG          clang 19 or newer: older ones refuse Blood's output, the NDK's 18 included
#   LLD            ld.lld from the NDK
#   ANDROID_HOME   the Android SDK, $HOME/Android/Sdk
#   NDK            the newest one in the SDK
#   BUILD_TOOLS    the newest folder in the SDK's build-tools
#   PLATFORM_JAR   android.jar of the newest platform in the SDK
#   ADB            adb from the SDK. ANDROID_SERIAL picks the device, which must already run
#   QEMU           qemu-aarch64
#   SYSROOT        folder that holds usr/aarch64-linux-gnu, from Debian's libc6-dev-arm64-cross and
#                  libgcc-*-dev-arm64-cross. / by default; unpacked packages do as well
#   ROUNDS         how often to repeat the threaded fixtures in qemu and shell, 20
#   APP_ROUNDS     the same for the app, 5
#   APP_TIMES      how often the app goes home and back, is rotated, and is left and reopened, 20
#   SCREENSHOT     file for a picture of the `scene3d` fixture in the app
#   VULKAN         folder with arm64 Vulkan for qemu: Debian's libvulkan1, mesa-vulkan-drivers,
#                  vulkan-validationlayers and what they depend on, unpacked. Graphics are then drawn
#                  in software and checked by the validation layer; without it they aren't tested there
#   WORK           where to build, $HOME/tmp/bogo-test. Kept, because it holds the signing key
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
newest() { ls -d "$1"/* | sort -V | tail -n 1; }
BLOOD=${BLOOD:-blood}
CLANG=${CLANG:-clang}
export ANDROID_HOME="${ANDROID_HOME:-$HOME/Android/Sdk}"
NDK=${NDK:-$(newest "$ANDROID_HOME/ndk")}
llvm=$NDK/toolchains/llvm/prebuilt/linux-x86_64
LLD=${LLD:-$llvm/bin/ld.lld}
BUILD_TOOLS=${BUILD_TOOLS:-$(newest "$ANDROID_HOME/build-tools")}
PLATFORM_JAR=${PLATFORM_JAR:-$(newest "$ANDROID_HOME/platforms")/android.jar}
ADB=${ADB:-$ANDROID_HOME/platform-tools/adb}
QEMU=${QEMU:-qemu-aarch64}
SYSROOT=${SYSROOT:-/}
ROUNDS=${ROUNDS:-20}
APP_ROUNDS=${APP_ROUNDS:-5}
APP_TIMES=${APP_TIMES:-20}
SCREENSHOT=${SCREENSHOT:-}
VULKAN=${VULKAN:-}
WORK=${WORK:-$HOME/tmp/bogo-test}

places=${*:-qemu shell app}
fixtures="threads memory functions endings missing bench scene graphics scene3d"
device=/data/local/tmp/bogo
app=dev.bogo.app
app_files=/sdcard/Android/data/$app/files
failures=0

fail() {
    failures=$((failures + 1))
    printf 'FAIL %s\n%s\n' "$1" "$2" | sed '2,$s/^/     /'
}

# Building

# A C compiler for Blood that links for `$1` with the rest of the arguments added.
write_compiler() {
    name=$WORK/$1
    shift
    printf '#!/bin/sh\nexec "%s" --ld-path="%s" -Wno-unused-command-line-argument %s "$@"\n' "$CLANG" "$LLD" "$*" >"$name"
    chmod +x "$name"
}

build() { (cd "$root" && "$BLOOD" build "$@"); }

build_fixture() {
    from=$WORK/source/$1
    rm -rf "$from" && mkdir -p "$from"
    cp -r "$root"/tests/fixtures/*.h "$root/tests/fixtures/start.S" "$root/tests/fixtures/module.ld" "$root/tests/fixtures/$1"/* "$from"
    "$WORK/bogo" fixture program --source "$from" -o "$WORK/modules/$1" >/dev/null
}

pack() {
    for f in program $fixtures; do "$WORK/bogo" pack "$WORK/modules/$f" -o "$WORK/packs-$1/$f" --target "$1" >/dev/null; done
}

build_apk() {
    "$BUILD_TOOLS/aapt2" compile -o "$WORK/resources.zip" --dir "$root/apps/android/res"
    "$BUILD_TOOLS/aapt2" link "$WORK/resources.zip" --manifest "$root/apps/android/AndroidManifest.xml" -I "$PLATFORM_JAR" -o "$WORK/base.apk"
    # Not compressed, so that Android maps the library straight from the APK.
    python3 -c 'import sys, zipfile; zipfile.ZipFile(sys.argv[1], "a").write(sys.argv[2], "lib/arm64-v8a/libbogo.so")' "$WORK/base.apk" "$WORK/libbogo.so"
    "$BUILD_TOOLS/zipalign" -f -P 16 4 "$WORK/base.apk" "$WORK/bogo.apk"
    [ -f "$WORK/key.jks" ] || keytool -genkeypair -keystore "$WORK/key.jks" -storepass android -alias bogo -dname CN=bogo -keyalg RSA -validity 10000 2>/dev/null
    "$BUILD_TOOLS/apksigner" sign --ks "$WORK/key.jks" --ks-pass pass:android "$WORK/bogo.apk"
}

# Running. Each `start_*` runs fixture $1 with number $2 and leaves its output in $output and its
# exit status in $status.

start_qemu() {
    rm -rf "$WORK/files/save" && mkdir -p "$WORK/files/save"
    status=0
    # Only the app has pictures, input and sound, which scene3d doesn't use while it checks itself.
    lenient=
    [ "$1" = scene3d ] && lenient=--lenient
    output=$(
        if [ -n "$VULKAN" ]; then
            export QEMU_SET_ENV="LD_LIBRARY_PATH=$VULKAN/usr/lib/aarch64-linux-gnu" VK_LOADER_LAYERS_DISABLE="~implicit~"
            export VK_DRIVER_FILES="$VULKAN/usr/share/vulkan/icd.d/lvp_icd.json" VK_LAYER_PATH="$VULKAN/usr/share/vulkan/explicit_layer.d" VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation
        fi
        timeout 600 "$QEMU" -L "$SYSROOT/usr/aarch64-linux-gnu" "$WORK/bogo-arm64" run "$WORK/packs-linux-test/$1" \
            --rom "$WORK/files/rom" --save "$WORK/files/save" --cache "$WORK/files/cache" --argument "$2" $lenient 2>&1
    ) || status=$?
}

start_shell() {
    status=0
    output=$("$ADB" shell "cd $device && rm -rf save && mkdir save && timeout 120 ./runner packs/$1 rom save $2 cache 2>&1") || status=$?
}

start_app() {
    "$ADB" shell "am force-stop $app; rm -rf $app_files/pack $app_files/save; mkdir $app_files/save; cp -r $app_files/packs/$1 $app_files/pack; echo $2 >$app_files/argument"
    since=$("$ADB" shell "date +'%m-%d %H:%M:%S.%3N'")
    "$ADB" shell am start -n "$app/android.app.NativeActivity" >/dev/null
    status= output=
    for _ in $(seq 240); do
        sleep 0.5
        output=$("$ADB" logcat -d -v raw -T "$since" -s bogo:V | sed '/^--------- beginning of/d')
        case $output in *"result: "* | *"bogo: "*) return ;; esac
    done
    output="$output
(no result. In front: $("$ADB" shell "dumpsys window | grep mCurrentFocus"))"
}

# Only `bogo run` has --lenient, so this is tested here.
prepare_qemu() {
    status=0
    output=$("$QEMU" -L "$SYSROOT/usr/aarch64-linux-gnu" "$WORK/bogo-arm64" run "$WORK/packs-linux-test/missing" --lenient 2>&1) || status=$?
    case $output in
    "warning: bogo_nobody_provides was called at main+0x"*"warning: system call 0x7f at main+0x"*"result: returned 0") ;;
    *) fail "qemu missing --lenient" "$output" ;;
    esac
}

# A link out of the folder, for the test that nothing follows it.
link_out='ln -sf ../secret.txt rom/link.txt && ln -sfn .. rom/linked && echo secret >secret.txt'

prepare_shell() {
    "$ADB" shell "rm -rf $device && mkdir -p $device"
    "$ADB" push "$WORK/runner" "$WORK/packs-android" "$root/tests/fixtures/rom" "$device/" >/dev/null
    "$ADB" shell "cd $device && mkdir cache && mv packs-android packs && $link_out"
}

prepare_app() {
    "$ADB" install -r "$WORK/bogo.apk" >/dev/null 2>&1 || {
        # Signed with another key.
        "$ADB" uninstall "$app" >/dev/null || true
        # Android removes the old app's folder a little later, and would take the new one's rights too.
        sleep 3
        "$ADB" install "$WORK/bogo.apk" >/dev/null
    }
    # The app makes its own folder, the first time it starts.
    "$ADB" shell "am start -W -n $app/android.app.NativeActivity" >/dev/null
    sleep 2
    "$ADB" shell "rm -rf $app_files/packs $app_files/rom"
    "$ADB" push "$WORK/packs-android" "$app_files/packs" >/dev/null
    "$ADB" push "$root/tests/fixtures/rom" "$app_files/rom" >/dev/null
}

clear_cache() {
    if [ "$1" = qemu ]; then rm -rf "$WORK/files/cache" && mkdir -p "$WORK/files/cache"; else "$ADB" shell "rm -rf $app_files/cache"; fi
}

# expect PLACE FIXTURE NUMBER STATUS PATTERN: the output must match, and so must the exit status
# where there is one.
expect() {
    "start_$1" "$2" "$3"
    case $output in $5) ;; *) fail "$1 $2 $3: expected '$5'" "$output"; return 1 ;; esac
    if [ -n "$status" ] && [ "$status" != "$4" ]; then
        fail "$1 $2 $3: exit status $status, not $4" "$output"
        return 1
    fi
}

test_endings() {
    while IFS='|' read -r number code pattern; do
        expect "$1" endings "$number" "$code" "$pattern" </dev/null || true
    done <<'TABLE'
1|0|result: exited
2|70|result: stopped: system call 0x7f at main+0x* (original code) isn't implemented
3|70|result: stopped: the program called Break at main+0x* (original code), reason 0x5, with 0x1234 and 0x8
4|71|crash: invalid memory access (signal 11) at address 0x10*in main+0x* (original code)*x30 0x*result: crashed: invalid memory access at main+0x*
5|71|crash: invalid memory access (signal 11) at address 0x20*in main+0x* (generated code for main+0x*)*guest x18 0x7*result: crashed: *
6|71|crash: invalid memory access (signal 11)*in main+0x* (original code)*result: crashed: *
7|70|result: stopped: GetInfo type 26 at main+0x* (original code) isn't implemented
8|0|the other thread ends*result: returned 0
9|71|crash: illegal instruction (signal 4)*in main+0x* (original code)*result: crashed: illegal instruction at main+0x*
10|70|result: stopped: guest callbacks are nested too deeply
11|71|crash: invalid memory access (signal 11) at address 0x123450*in a host call from main+0x* (generated code: the call to bogo_host_call)*result: crashed: *
12|71|crash: invalid memory access (signal 11) at address 0x0*guest thread 1*result: crashed: *
13|13|result: returned 13
TABLE
}

# The second start must take every shader from the cache that the first one filled.
test_graphics() {
    expect "$1" graphics 0 0 '*result: returned 0' || return 0
    case $output in *skipped*) echo "$1: no GPU, so graphics aren't tested"; return ;; esac
    clear_cache "$1"
    test_pictures "$1" "0 of 10" && test_pictures "$1" "10 of 10"
}

test_pictures() {
    expect "$1" scene3d 3 0 "*result: returned 0" || return
    cached=$(echo "$output" | awk '/^graphics: .* programs ready/ { all += $2; cached += $5 } END { print cached " of " all }')
    [ "$cached" = "$2" ] || { fail "$1 scene3d: $cached shader programs came from the cache, not $2" "$output"; return 1; }
    case $output in *"Validation Error"*) fail "$1 scene3d: Vulkan's validation layer" "$output"; return 1 ;; esac
    matched=$(echo "$output" | python3 "$root/tests/pictures.py") || { fail "$1 scene3d" "$matched"; return 1; }
    echo "$1: $matched"
    echo "$output" | sed -n "s/^scene: microseconds for \(.*\) \([0-9]*\) 0$/$1 (software graphics): \2 us for \1/p; s/^graphics: \(.* programs ready\)/$1 (software graphics): \1/p"
}

repeat() {
    place=$1 fixture=$2 rounds=$3 bad=0
    for _ in $(seq "$rounds"); do expect "$place" "$fixture" 0 0 '*result: returned 0' || bad=$((bad + 1)); done
    echo "$place: $fixture failed $bad of $rounds times"
}

# For the benchmark, whose numbers mean little when the code is translated.
processor() {
    if [ "$1" = qemu ]; then echo "translated by qemu"; else
        case $("$ADB" shell getprop ro.product.cpu.abi </dev/null) in arm64*) echo "arm64 processor" ;; *) echo "translated by an x86 device" ;; esac
    fi
}

test_place() {
    place=$1 rounds=$2
    before=$failures
    "prepare_$place"
    expect "$place" program 0 0 '*result: returned 0' || true
    expect "$place" memory 0 0 'result: returned 0' || true
    test_endings "$place"
    expect "$place" missing 0 1 '*nothing provides:*main needs bogo_nobody_provides*' || true
    repeat "$place" threads "$rounds"
    repeat "$place" functions "$rounds"
    # Programs in the adb shell have no picture, input or sound.
    if [ "$place" = shell ]; then expect shell graphics 0 0 '*result: returned 0' || true; else test_graphics "$place"; fi
    expect "$place" bench 0 0 '*result: returned 0' && echo "$output" | grep ' ns' | sed "s/^/$place ($(processor "$place")): /"
    if [ "$place" = app ]; then
        ADB=$ADB python3 "$root/tests/scene.py" scene "$APP_TIMES" </dev/null || fail "app scene" "see above"
        ADB=$ADB python3 "$root/tests/scene.py" scene3d "$APP_TIMES" ${SCREENSHOT:+"$SCREENSHOT"} </dev/null || fail "app scene3d" "see above"
    fi
    echo "$place: $((failures - before)) failures"
}

rm -rf "$WORK/files/cache" && mkdir -p "$WORK/files/cache"
build bogo.main -o "$WORK/bogo"
for f in $fixtures; do build_fixture "$f"; done
"$WORK/bogo" fixture program --source "$root/tests/fixtures" -o "$WORK/modules/program" >/dev/null

case " $places " in *" qemu "*)
    write_compiler cc-linux "--sysroot='$SYSROOT'"
    BLOOD_CC=$WORK/cc-linux build bogo.main --target linux-arm64 -o "$WORK/bogo-arm64"
    pack linux-test
    rm -rf "$WORK/files/rom" && cp -r "$root/tests/fixtures/rom" "$WORK/files/rom"
    (cd "$WORK/files" && eval "$link_out")
    ;;
esac
case " $places " in *" shell "* | *" app "*)
    # Clang's own runtime library and headers come from the NDK too: a distribution's clang has none
    # for Android.
    android_flags="--sysroot='$llvm/sysroot' -resource-dir='$(newest "$llvm/lib/clang")' --rtlib=compiler-rt --unwindlib=none"
    write_compiler cc-android "$android_flags -landroid -laaudio"
    BLOOD_CC=$WORK/cc-android build android.main --target android-arm64 -o "$WORK/runner"
    # The same program again, linked as a library. Not with `--emit cdylib`: there Blood wraps each
    # function that C calls so that a failure inside returns 0, and the program would go on as if
    # nothing had happened. The wrapper also makes every system call slower.
    write_compiler cc-app "$android_flags -shared -Wl,--undefined=ANativeActivity_onCreate -landroid -laaudio"
    BLOOD_CC=$WORK/cc-app build android.main --target android-arm64 -o "$WORK/libbogo.so"
    build_apk
    pack android
    ;;
esac

for place in $places; do
    case $place in
    app) test_place app "$APP_ROUNDS" ;;
    qemu | shell) test_place "$place" "$ROUNDS" ;;
    *) echo "unknown place '$place'" >&2 && exit 2 ;;
    esac
done

echo "$failures failures in all"
[ "$failures" = 0 ]
