# Shared by run.sh and device.sh, which source this: building everything, and running fixtures on an
# adb device.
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
#   WORK           where to build, $HOME/tmp/bogo-test
#   KEY            what the app is signed with, made the first time. A device only takes a new version
#                  signed with the same key, and otherwise the app must go first, with its saves.
#                  $HOME/.local/share/bogo/key.jks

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
KEY=${KEY:-$HOME/.local/share/bogo/key.jks}

fixtures="start threads memory functions endings missing bench scene graphics scene3d nvn vulkan"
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
    # Vulkan's headers, which only that fixture uses.
    [ "$1" != vulkan ] || { cp -r "$llvm/sysroot/usr/include/vulkan" "$from" && cp -r "$llvm/sysroot/usr/include/vk_video" "$from/vulkan"; }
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
    mkdir -p "$(dirname "$KEY")"
    [ -f "$KEY" ] || keytool -genkeypair -keystore "$KEY" -storepass android -alias bogo -dname CN=bogo -keyalg RSA -validity 10000 2>/dev/null
    "$BUILD_TOOLS/apksigner" sign --ks "$KEY" --ks-pass pass:android "$WORK/bogo.apk"
}

build_fixtures() {
    build bogo.main -o "$WORK/bogo"
    for f in $fixtures; do build_fixture "$f"; done
    "$WORK/bogo" fixture program --source "$root/tests/fixtures" -o "$WORK/modules/program" >/dev/null
}

# Fails if a program needs functions that the oldest Android in the manifest doesn't have.
check_symbols() {
    oldest=$(sed -n 's/.*minSdkVersion="\([0-9]*\)".*/\1/p' "$root/apps/android/AndroidManifest.xml")
    "$llvm/bin/llvm-nm" -D --defined-only --format=just-symbols "$llvm/sysroot/usr/lib/aarch64-linux-android/$oldest"/lib[a-z]*.so 2>/dev/null | sed 's/@.*//' | sort -u >"$WORK/symbols"
    for program; do
        missing=$("$llvm/bin/llvm-nm" -D --undefined-only --format=just-symbols "$program" | sed 's/@.*//' | sort -u | comm -23 - "$WORK/symbols" | tr '\n' ' ')
        [ -z "$missing" ] || fail "$(basename "$program") needs what Android API $oldest doesn't have" "$missing"
    done
}

# The runner, the app and the packs for both.
build_android() {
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
    check_symbols "$WORK/runner" "$WORK/libbogo.so"
    pack android
}

# Running. Each `start_*`, some of which run.sh has, runs fixture $1 with number $2 and leaves its output
# in $output and its exit status in $status. It starts with an empty save, unless keep_save is set. The
# others in `save*` are those that `switch.sdk` keeps beside it.
keep_save=
empty_save='rm -rf save save.* && mkdir save'

start_shell() {
    status=0
    output=$("$ADB" shell "cd $device && ${keep_save:-$empty_save} && timeout 120 ./runner packs/$1 rom save $2 cache 2>&1") || status=$?
}

open_app() {
    "$ADB" shell "am force-stop $app; cd $app_files; ${keep_save:-$empty_save}; rm -rf pack; cp -r packs/$1 pack; touch pack/from-tests; echo $2 >argument" </dev/null
    since=$("$ADB" shell "date +'%m-%d %H:%M:%S.%3N'" </dev/null)
    "$ADB" shell am start -n "$app/android.app.NativeActivity" >/dev/null </dev/null
}

start_app() {
    open_app "$1" "$2"
    status= output=
    for _ in $(seq 240); do
        sleep 0.5
        output=$("$ADB" logcat -d -v raw -T "$since" -s bogo:V | sed '/^--------- beginning of/d; /^device: /d; /^vulkan: .*, driver version /d; /^vulkan: [0-9]* extensions/d; /^bc: /d; /^shaders: /d; /^frames: /d')
        case $output in *"result: "* | *"bogo: "*) return ;; esac
    done
    output="$output
(no result. In front: $("$ADB" shell "dumpsys window | grep mCurrentFocus"))"
}

# A link out of the folder, for the test that nothing follows it.
link_out='ln -sf ../secret.txt rom/link.txt && ln -sfn .. rom/linked && echo secret >secret.txt'

prepare_shell() {
    "$ADB" shell "rm -rf $device && mkdir -p $device"
    "$ADB" push "$WORK/runner" "$WORK/packs-android" "$root/tests/fixtures/rom" "$device/" >/dev/null
    "$ADB" shell "cd $device && mkdir cache && mv packs-android packs && $link_out"
}

stop() {
    echo "stopped: $1" >&2
    exit 1
}

# A program of somebody else in the app's folder must not be lost, nor its saves.
check_folder() {
    "$ADB" shell "[ ! -e $app_files/pack ] || [ -e $app_files/pack/from-tests ]" </dev/null ||
        stop "$app_files/pack holds a program that isn't from these tests. Move pack and save away first"
}

prepare_app() {
    check_folder
    "$ADB" install -r "$WORK/bogo.apk" >/dev/null 2>&1 || {
        # Signed with another key.
        "$ADB" uninstall "$app" >/dev/null || true
        # Android removes the old app's folder a little later, and would take the new one's rights too.
        sleep 3
        "$ADB" install "$WORK/bogo.apk" >/dev/null
    }
    push_files
}

# Gives the installed app every pack and the fixtures' files.
push_files() {
    # The app makes its own folder, the first time it starts.
    "$ADB" shell "am start -W -n $app/android.app.NativeActivity" >/dev/null
    sleep 2
    # Android 14 doesn't let adb make folders in the app's own, but its shell may.
    "$ADB" shell "rm -rf $app_files/packs $app_files/rom $device && mkdir -p $device"
    "$ADB" push "$WORK/packs-android" "$root/tests/fixtures/rom" "$device/" >/dev/null
    "$ADB" shell "cp -r $device/packs-android $app_files/packs && cp -r $device/rom $app_files/rom && rm -rf $device"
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

# Some graphics drivers print lines of their own first, under the app's name.
test_endings() {
    while IFS='|' read -r number code pattern; do
        expect "$1" endings "$number" "$code" "*$pattern" </dev/null || true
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

repeat() {
    place=$1 fixture=$2 rounds=$3 bad=0
    for _ in $(seq "$rounds"); do expect "$place" "$fixture" 0 0 '*result: returned 0' || bad=$((bad + 1)); done
    echo "$place: $fixture failed $bad of $rounds times"
}

clear_cache() {
    if [ "$1" = qemu ]; then rm -rf "$WORK/files/cache" && mkdir -p "$WORK/files/cache"; else "$ADB" shell "rm -rf $app_files/cache"; fi
}

# The second start must take every shader from the cache that the first one filled.
test_graphics() {
    expect "$1" graphics 0 0 '*result: returned 0' || return 0
    case $output in *skipped*) echo "$1: no GPU, so graphics aren't tested"; return ;; esac
    test_nvn "$1"
    clear_cache "$1"
    test_pictures "$1" "0 of 10" && test_pictures "$1" "10 of 10"
}

# Right after the `graphics` fixture, whose output says whether there is a GPU.
test_nvn() {
    case $output in *skipped*) return ;; esac
    expect "$1" nvn 0 0 "*result: returned 0" || return 0
    case $output in *"Validation Error"*) fail "$1 nvn: Vulkan's validation layer" "$output" ;; esac
    for name in nvnNobodyHasThis nvnCommandBufferDrawTexture; do
        [ "$(echo "$output" | grep -c "not supported yet: $name")" = 1 ] || fail "$1 nvn: one line must say that $name isn't supported" "$output"
    done
}

# The second run must find what the driver compiled in the first.
test_vulkan() {
    clear_cache "$1"
    for try in first second; do
        expect "$1" vulkan 3 0 "*scene: all right 0 0*result: returned 0" || return 0
        case $output in *"Validation Error"*) fail "$1 vulkan: Vulkan's validation layer" "$output"; return 0 ;; esac
        case $try$output in second*"of compiled pipelines"*) ;; second*) fail "$1 vulkan: no pipelines were kept" "$output"; return 0 ;; esac
    done
    echo "$1: $(echo "$output" | sed -n 's/^scene: \(bytes that long rows got wrong [0-9]*\) 0$/\1/p')"
}

test_pictures() {
    expect "$1" scene3d 3 0 "*result: returned 0" || return
    cached=$(echo "$output" | awk '/^graphics: .* programs ready/ { all += $2; cached += $5 } END { print cached " of " all }')
    [ "$cached" = "$2" ] || { fail "$1 scene3d: $cached shader programs came from the cache, not $2" "$output"; return 1; }
    case $output in *"Validation Error"*) fail "$1 scene3d: Vulkan's validation layer" "$output"; return 1 ;; esac
    matched=$(echo "$output" | python3 "$root/tests/pictures.py") || { fail "$1 scene3d" "$matched"; return 1; }
    echo "$1: $matched"
    echo "$output" | sed -n "s/^scene: microseconds for \(.*\) \([0-9]*\) 0$/$1: \2 us for \1/p; s/^graphics: \(.* programs ready\)/$1: \1/p"
}

# kill_PLACE SECONDS: kills the program while it saves again and again, and leaves its output in $output.
kill_qemu() {
    limit="-s KILL $1"
    start_qemu start 1
    limit=600
}

kill_app() {
    open_app start 1
    # Android needs a moment to start an app at all.
    sleep "$1" && sleep 1
    "$ADB" shell am force-stop "$app"
    output=$("$ADB" logcat -d -v raw -T "$since" -s bogo:V)
}

# Whenever the program is killed, its save must be whole and hold at least what it was told is stored.
test_killed_save() {
    checked=0 bad=0
    for seconds in 1.1 1.23 1.37 1.42 1.58 1.61 1.75 1.89 1.94 2.07; do
        keep_save=
        "kill_$1" "$seconds"
        stored=$(echo "$output" | sed -n 's/^stored 0*\([0-9]\)/\1/p' | tail -n 1)
        [ -n "$stored" ] || continue
        checked=$((checked + 1)) keep_save=true
        expect "$1" start 2 0 '*found *result: returned 0' || { bad=$((bad + 1)); continue; }
        found=$(echo "$output" | sed -n 's/^found 0*\([0-9]\)/\1/p')
        [ "$found" -ge "$stored" ] || { bad=$((bad + 1)); fail "$1: a killed program's save" "number $stored was stored, and $found was found"; }
    done
    keep_save=
    [ "$checked" -ge 5 ] || fail "$1: a killed program's save" "only $checked programs had saved anything before they were killed"
    echo "$1: $bad of $checked saves were wrong after the program was killed"
}

# The app's controller and its way to the background and back, as the program hears of them.
test_controller() {
    open_app start 3
    for _ in $(seq 40); do
        sleep 0.5
        case $("$ADB" logcat -d -v raw -T "$since" -s bogo:V) in *watching*) break ;; esac
    done
    for key in BUTTON_A BUTTON_X DPAD_UP BUTTON_R2; do "$ADB" shell input keyevent "KEYCODE_$key" </dev/null && sleep 0.3; done
    "$ADB" shell input keyevent KEYCODE_HOME </dev/null && sleep 2
    "$ADB" shell am start -n "$app/android.app.NativeActivity" </dev/null >/dev/null 2>&1 && sleep 2
    "$ADB" shell input keyevent KEYCODE_BUTTON_SELECT </dev/null && sleep 1
    output=$("$ADB" logcat -d -v raw -T "$since" -s bogo:V)
    heard=$(echo "$output" | sed -n 's/^\(pressed\|message\) 0*/\1 /p' | tr '\n' ' ')
    expected="pressed 1 pressed 4 pressed 8192 pressed 512 message 15 message 16 pressed 2048 "
    [ "$heard" = "$expected" ] && echo "app: the controller's buttons and the way back arrived" || fail "app: controller" "expected $expected
heard    $heard"
}

# For the benchmark, whose numbers mean little when the code is translated.
processor() {
    if [ "$1" = qemu ]; then echo "translated by qemu"; else
        case $("$ADB" shell getprop ro.product.cpu.abi </dev/null) in arm64*) echo "arm64 processor" ;; *) echo "translated by an x86 device" ;; esac
    fi
}

