# Shared by run.sh, device.sh and apps/android/install.sh, which source this: building everything, and
# running fixtures on an adb device.
#
# Every tool can be chosen with a variable:
#   BLOOD          blood
#   BLOOD_FOLDER   the folder with Blood's licence, by default the one that blood itself is in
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

root=${root:-$(cd "$(dirname "$0")/.." && pwd)}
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
LOAD_SECONDS=${LOAD_SECONDS:-20}
SCREENSHOT=${SCREENSHOT:-}
VULKAN=${VULKAN:-}
WORK=${WORK:-$HOME/tmp/bogo-test}
KEY=${KEY:-$HOME/.local/share/bogo/key.jks}

fixtures="start threads jobs watch memory functions endings crash missing bench scene graphics scene3d nvn vulkan load audio renderer movie movie_older"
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
    cp -r "$root"/tests/fixtures/*.h "$root/tests/fixtures/start.S" "$root/tests/fixtures/module.ld" "$from"
    # `load` begins with what `vulkan` has.
    [ "$1" != load ] || cp "$root"/tests/fixtures/vulkan/*.h "$from"
    # The same programs, with a header of their own.
    [ "$1" != movie_older ] || cp "$root"/tests/fixtures/movie/*.[ch] "$from"
    cp -r "$root/tests/fixtures/$1"/* "$from"
    # Vulkan's headers.
    case $1 in vulkan | load) cp -r "$llvm/sysroot/usr/include/vulkan" "$from" && cp -r "$llvm/sysroot/usr/include/vk_video" "$from/vulkan" ;; esac
    "$WORK/bogo" fixture program --source "$from" -o "$WORK/modules/$1" >/dev/null
}

pack() {
    for f in program $fixtures; do "$WORK/bogo" pack "$WORK/modules/$f" -o "$WORK/packs-$1/$f" --target "$1" >/dev/null; done
}

# What must be passed on with the app: our licence, those of others, and the ones that came with Blood.
put_notices() {
    # Looked for from the same folder as in `build`.
    of_blood=${BLOOD_FOLDER:-$(cd "$root" && dirname "$(readlink -f "$(command -v "$BLOOD")")")}
    rm -rf "$WORK/assets" && mkdir -p "$WORK/assets/notices/blood"
    cp "$root/LICENSE" "$root/NOTICE" "$WORK/assets/notices"
    cp "$of_blood/LICENSE" "$of_blood/THIRD-PARTY-NOTICES.md" "$of_blood/UNICODE-LICENSE.txt" "$WORK/assets/notices/blood"
}

# Fails if an APK lacks one of them, or has another text.
check_notices() {
    said=$(python3 - "$1" "$root" "$WORK/assets" 2>&1 <<'EOF'
import sys, zipfile
apk, root, assets = sys.argv[1:]
has = zipfile.ZipFile(apk)
def look(name, path):
    text = open(path, "rb").read()
    if not text.strip() or name not in has.namelist() or has.read(name) != text: sys.exit(f"{name} isn't {path}")
for name in "LICENSE", "NOTICE": look(f"assets/notices/{name}", f"{root}/{name}")
for name in "LICENSE", "THIRD-PARTY-NOTICES.md", "UNICODE-LICENSE.txt": look(f"assets/notices/blood/{name}", f"{assets}/notices/blood/{name}")
EOF
    ) || fail "$(basename "$1") lacks what must be passed on with it" "$said"
}

build_apk() {
    put_notices
    "$BUILD_TOOLS/aapt2" compile -o "$WORK/resources.zip" --dir "$root/apps/android/res"
    "$BUILD_TOOLS/aapt2" link "$WORK/resources.zip" --manifest "$root/apps/android/AndroidManifest.xml" -A "$WORK/assets" -I "$PLATFORM_JAR" -o "$WORK/base.apk"
    # Not compressed, so that Android maps the library straight from the APK.
    python3 -c 'import sys, zipfile; zipfile.ZipFile(sys.argv[1], "a").write(sys.argv[2], "lib/arm64-v8a/libbogo.so")' "$WORK/base.apk" "$WORK/libbogo.so"
    "$BUILD_TOOLS/zipalign" -f -P 16 4 "$WORK/base.apk" "$WORK/bogo.apk"
    mkdir -p "$(dirname "$KEY")"
    [ -f "$KEY" ] || keytool -genkeypair -keystore "$KEY" -storepass android -alias bogo -dname CN=bogo -keyalg RSA -validity 10000 2>/dev/null
    "$BUILD_TOOLS/apksigner" sign --ks "$KEY" --ks-pass pass:android "$WORK/bogo.apk"
    check_notices "$WORK/bogo.apk"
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

# The runner and the app.
build_app() {
    # Clang's own runtime library and headers come from the NDK too: a distribution's clang has none
    # for Android.
    android_flags="--sysroot='$llvm/sysroot' -resource-dir='$(newest "$llvm/lib/clang")' --rtlib=compiler-rt --unwindlib=none"
    write_compiler cc-android "$android_flags -landroid -laaudio -lmediandk"
    BLOOD_CC=$WORK/cc-android build android.main --target android-arm64 -o "$WORK/runner"
    # The same program again, linked as a library. Not with `--emit cdylib`: there Blood wraps each
    # function that C calls so that a failure inside returns 0, and the program would go on as if
    # nothing had happened. The wrapper also makes every system call slower.
    write_compiler cc-app "$android_flags -shared -Wl,--undefined=ANativeActivity_onCreate -landroid -laaudio -lmediandk"
    BLOOD_CC=$WORK/cc-app build android.main --target android-arm64 -o "$WORK/libbogo.so"
    build_apk
    check_symbols "$WORK/runner" "$WORK/libbogo.so"
}

# The device

stop() {
    echo "stopped: $1" >&2
    exit 1
}

on_device() { "$ADB" shell "$1" </dev/null; }

# Waits until no other run uses the device, and keeps it until this script ends. A run replaces and stops
# the app, so two at once spoil each other. The lock is $HOME/tmp/SERIAL.lock, and a script started by
# one that has it, or by `flock $HOME/tmp/SERIAL.lock COMMAND`, has it too.
lock_device() {
    # Before the lock is open here: adb's server would keep it for as long as it lives.
    "$ADB" start-server >/dev/null 2>&1 || true
    lock=$HOME/tmp/${ANDROID_SERIAL:-$("$ADB" get-serialno 2>/dev/null || echo unknown)}.lock
    mkdir -p "$HOME/tmp"
    for file in /proc/$$/fd/*; do
        [ "$(readlink "$file")" != "$(readlink -m "$lock")" ] || { flock "${file##*/}"; return; }
    done
    exec 9>>"$lock"
    flock -n 9 || { echo "waiting for another run that uses the device ($lock)" >&2; flock 9; }
}

check_android() {
    state=$("$ADB" get-state 2>&1) || stop "adb can't use $ANDROID_SERIAL: $state"
    api=$(on_device 'getprop ro.build.version.sdk')
    [ "$api" -ge 28 ] || stop "Android API $api is too old, the app needs 28"
    case $(on_device 'getprop ro.product.cpu.abilist') in *arm64-v8a*) ;; *) stop "this device can't run arm64 programs" ;; esac
}

# Never uninstalls anything: the app may hold somebody's game and saves.
install_app() {
    said=$("$ADB" install -r "$1" 2>&1) && return
    case $said in
    *INSTALL_FAILED_UPDATE_INCOMPATIBLE*) stop "$app is installed with another key. 'adb ${ANDROID_SERIAL:+-s $ANDROID_SERIAL }uninstall $app' removes it with its files" ;;
    *) stop "the app can't be installed: $said" ;;
    esac
}

# Running. Each `start_*`, some of which run.sh has, runs fixture $1 with number $2 and leaves its output
# in $output and its exit status in $status. It starts with an empty save, unless keep_save is set. The
# others in `save*` are those that `switch.sdk` keeps beside it.
# With `faults` set, the fixture can break the host.
keep_save=
faults=
empty_save='rm -rf save save.* && mkdir save'

start_shell() {
    status=0
    output=$("$ADB" shell "cd $device && ${keep_save:-$empty_save} && timeout 120 ./runner packs/$1 rom save $2 cache 2>&1") || status=$?
}

open_app() {
    "$ADB" shell "am force-stop $app; cd $app_files; ${keep_save:-$empty_save}; rm -rf pack; cp -r packs/$1 pack; touch pack/from-tests; echo $2 >argument; rm -f faults; ${faults:+touch faults}" </dev/null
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

# Files for the load test to read. Nobody needs to copy them, so each place makes its own.
make_stream='mkdir -p rom/stream && for i in $(seq -w 0 31); do head -c 1048576 /dev/urandom >rom/stream/$i; done'

# A link out of the folder, for the test that nothing follows it.
link_out='ln -sf ../secret.txt rom/link.txt && ln -sfn .. rom/linked && echo secret >secret.txt'

prepare_shell() {
    "$ADB" shell "rm -rf $device && mkdir -p $device"
    "$ADB" push "$WORK/runner" "$WORK/packs-android" "$root/tests/fixtures/rom" "$device/" >/dev/null
    "$ADB" shell "cd $device && mkdir cache && mv packs-android packs && $link_out"
}

# A program of somebody else in the app's folder must not be lost, nor its saves.
check_folder() {
    "$ADB" shell "[ ! -e $app_files/pack ] || [ -e $app_files/pack/from-tests ]" </dev/null ||
        stop "$app_files/pack holds a program that isn't from these tests. Move pack and save away first"
}

prepare_app() {
    check_folder
    install_app "$WORK/bogo.apk"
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
    "$ADB" shell "cp -r $device/packs-android $app_files/packs && cp -r $device/rom $app_files/rom && rm -rf $device && cd $app_files && $make_stream"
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

# Leaves in $output what the last run in qemu or the app left in its report.
read_report() { if [ "$1" = qemu ]; then output=$(cat "$WORK/files/report.txt"); else output=$(on_device "cat $app_files/report.txt"); fi; }

# What the report of a crash says about the other threads: one runs, one waits for a lock, one gets no
# signals, and one has a wrong frame pointer. The rest must be there even if finding that out crashes.
test_crash_report() {
    expect "$1" crash 0 1 '*nothing provides:*main needs bogo_host_spoil*' || true
    faults=yes
    whole="crash: invalid memory access (signal 11) at address 0x30*guest thread 0,*result: crashed: *" at="  at main+0x* (original code)*perhaps called by main+0x"
    said="$whole*where the program's threads were at the crash:*guest thread 0 (bogo guest 0) crashed, see above*guest thread 1 (bogo guest 1) runs*$at*  called by main+0x*guest thread 2 (bogo guest 2) is in the host*  in a host call from main+0x*guest thread 3 (bogo guest 3) didn't answer within 500 ms*guest thread 4 (bogo guest 4) runs*$at"
    waits="*what they waited for just after it:*  guest thread 2 waits for the lock at 0x*, which thread 0 has"
    crash_and_read "$1" 0 "$said$waits"
    # The list of threads is cut off, and then the function that says what they wait for.
    crash_and_read "$1" 1 "$whole*threads were at the crash isn't known"
    case $output in *"didn't answer"*) fail "$1 crash 1: it says something about threads that nobody asked" "$output" ;; esac
    crash_and_read "$1" 2 "$said"
    # Another thread ends the program meanwhile, and then the first one returns.
    for ending in 3 4; do
        crash_and_read "$1" $ending "*result: crashed: *"
        case $output in *"result: exited"* | *"result: returned"*) fail "$1 crash $ending: the program ended twice" "$output" ;; esac
    done
    faults=
}

crash_and_read() { expect "$1" crash "$2" 71 '*result: crashed: *' && wait_for_report "$1" "$3" || true; }

# Without the test hooks, asking for the watcher under translation must leave it off.
test_translated_watch() (
    settings=$app_files/settings.json
    on_device "test ! -e $settings.before-watch && { test ! -e $settings || mv $settings $settings.before-watch; }" || exit 1
    trap 'on_device "if test -e $settings.before-watch; then mv $settings.before-watch $settings; else rm -f $settings; fi" || exit 1' EXIT
    on_device "echo '{\"write_watch\":\"on\"}' >$settings" || exit 1
    faults=
    expect app program 0 0 '*write-watch: off,*result: returned 0' || exit 1
    echo "app: write_watch=on under translation: watcher off, program returned 0"
)

# Watching for writes. A crash meanwhile must be reported as ever, also one that could have been a late fault.
test_watch() {
    if [ "$1" = app ]; then
        case $(on_device 'getprop ro.product.cpu.abi') in
        x86*)
            echo "app: skipping watch under Android translation: native memcpy faults may not reach the arm64 handler"
            test_translated_watch || fail "app: write_watch=on under translation" "expected the watcher off and a normal return"
            return
            ;;
        esac
    fi
    faults=yes
    expect "$1" watch 0 0 '*watch: ok*result: returned 0' && wait_for_report "$1" '*write-watch (check): * looks were clean, 0 missed (*' || true
    expect "$1" watch 1 71 '*crash: invalid memory access (signal 11)*guest thread 0*result: crashed: *' || true
    expect "$1" watch 2 71 '*crash: invalid memory access (signal 11) at address 0x30*guest thread 0*result: crashed: *' && wait_for_report "$1" '*where the program'\''s threads were at the crash:*guest thread 0 (bogo guest 0) crashed, see above*guest thread 1 (bogo guest 1) runs*' || true
    expect "$1" watch 3 71 '*crash: invalid memory access (signal 11)*in main+*guest thread 0*result: crashed: *' || true
    faults=
}

# Fetching a report, and starting a game, with a device that needs a second to end a report after a crash.
test_late_report() {
    late=$WORK/late-report
    rm -rf "$late" && mkdir -p "$late"
    cat >"$late/adb" <<'ADB'
#!/bin/sh
here=$(dirname "$0")
case $3 in
pidof*) echo >>"$here/asked"; [ "$(wc -l <"$here/asked")" -ge 3 ] || echo 123 ;;
cat*report.txt*)
    echo "00:00:00.00 result: crashed: at main+0x10"
    [ ! -f "$here/asked" ] || [ "$(wc -l <"$here/asked")" -lt 3 ] || echo "00:00:00.90 guest thread 1 runs" ;;
*mWakefulness*) echo "mWakefulness=Awake" ;;
esac
ADB
    chmod +x "$late/adb"
    said=$(ADB=$late/adb ANDROID_SERIAL=none python3 "$root/apps/android/install.py" --report "$late/report.txt" 2>&1 && cat "$late/report.txt") || true
    case $said in *"guest thread 1 runs"*) ;; *) fail "fetching a report that isn't whole yet" "$said" ;; esac
    rm -f "$late/asked"
    said=$(ADB=$late/adb ANDROID_SERIAL=none python3 -c 'import runpy, sys
sys.argv = [sys.argv[1], "--report", sys.argv[2]]
install = runpy.run_path(sys.argv[0])
import os; os.remove(sys.argv[2].replace("report.txt", "asked"))
install["start"](True)' "$root/apps/android/install.py" "$late/report.txt" 2>&1) || true
    case $said in *"  00:00:00.90 guest thread 1 runs"*) ;; *) fail "starting a game that crashes" "$said" ;; esac
}

# The end of a report is written after the result that ends a run in the app.
wait_for_report() {
    for _ in 1 2 3 4 5 6 7 8 9 10; do
        read_report "$1"
        case $output in *$2*) return ;; esac
        sleep 0.5
    done
    fail "$1 report: a crash among threads" "$output"
}

# What the report of a run must say, and that nothing the program printed is in it.
test_report() {
    before=$failures
    expect "$1" start 0 0 '*started well*' || return 0
    read_report "$1"
    case $output in *"started well"*) fail "$1 report: it has the program's own words" "$output" ;; esac
    case $output in *"module: main, build "*": only a stand-in: "*"result: returned 0"*) ;; *) fail "$1 report: a run that ends well" "$output" ;; esac
    # Asked for three times, a folder, and in the save. What is there isn't named.
    absent=$(echo "$output" | sed -n 's/^[^ ]* sdk: not found: //p')
    for name in "folder/nothing" "linked" "Profile1.sav in the save"; do [ "$(echo "$absent" | grep -cFx "$name")" = 1 ] || fail "$1 report: $name isn't there, which it must say once" "$absent"; done
    [ -z "$(echo "$absent" | sort | uniq -d)" ] || fail "$1 report: names more than once" "$absent"
    ! echo "$absent" | grep -qFx "folder" || fail "$1 report: a folder that is there" "$absent"
    expect "$1" endings 11 71 '*result: crashed: *' || return 0
    read_report "$1"
    case $output in *"last calls of guest thread 0:"*"  bogo_host_call"*"crash: invalid memory access"*"which returns to main+0x"*"result: crashed: "*) ;; *) fail "$1 report: a crash" "$output" ;; esac
    test_crash_report "$1"
    [ "$failures" != "$before" ] || echo "$1: the reports are complete"
}

# With another app in front, the game in $1 starts only when told to. One that is being played is left alone.
test_start_politely() {
    on_device "am start -W -a android.intent.action.OPEN_DOCUMENT_TREE" >/dev/null
    install_again "$1" || true
    case $output in *"result: "*) fail "installing with another app in front" "$output" ;; *"not started: "*"documentsui is in front"*) ;; *) fail "installing with another app in front" "$output" ;; esac
    case $(on_device "dumpsys activity activities | grep topResumedActivity") in *documentsui*) ;; *) fail "installing took the screen from another app" "$output" ;; esac
    install_again "$1" --start || true
    case $output in *"result: returned 0"*) echo "app: a game waited while another app was in front" ;; *) fail "installing with --start" "$output" ;; esac
    open_app scene 0 && sleep 3
    playing=$(on_device "pidof $app")
    install_again "$1" || true
    case $output in *"leave it first"*) ;; *) fail "installing while a game is played" "$output" ;; esac
    [ -n "$playing" ] && [ "$(on_device "pidof $app")" = "$playing" ] || fail "installing ended a game" "$output"
    # As if it were in the middle of a save, which takes five seconds more.
    on_device "mkdir -p $app_files/save.part && { (sleep 5; rmdir $app_files/save.part) >/dev/null 2>&1 & }"
    asked=$(date +%s)
    install_again "$1" --start || true
    case $output in *"ending the game"*"result: returned 0"*) ;; *) fail "installing over a game with --start" "$output" ;; esac
    [ $(($(date +%s) - asked)) -ge 5 ] && echo "app: a game that was played was left alone, and ended after its save" || fail "installing didn't wait for a save" "$output"
}

install_again() { output=$(APK=$WORK/bogo.apk "$root/apps/android/install.sh" "$ANDROID_SERIAL" "$@" 2>&1); }

# An old, wrong-target, cut-off or damaged pack, and internal or extra options, are refused before adb is ever called.
test_install_check() {
    game=$WORK/install-check
    rm -rf "$game" && mkdir -p "$game/exefs" "$game/romfs"
    cp "$WORK/modules/start/"* "$game/exefs"
    cp -r "$root/tests/fixtures/rom/." "$game/romfs"
    "$WORK/bogo" pack "$game/exefs" "$game/romfs" -o "$game/out" >/dev/null
    printf '#!/bin/sh\necho "$*" >>"%s/adb-called"\nexit 99\n' "$game" >"$game/no-adb"
    chmod +x "$game/no-adb"
    # Version 2 module (with matching SHA-256 in pack.json): refused by install.sh and by install.py --make-way (without BOGO).
    cp -r "$game/out" "$game/old"
    python3 -c 'import hashlib,json,sys; d=sys.argv[1]; m=d+"/modules/00-main.bmod"; b=bytearray(open(m,"rb").read()); b[4]=2; open(m,"wb").write(b); j=json.load(open(d+"/pack.json")); j["modules"][0]["sha256"]=hashlib.sha256(b).hexdigest(); json.dump(j,open(d+"/pack.json","w"))' "$game/old/pack"
    output=$(ADB=$game/no-adb WORK=$WORK "$root/apps/android/install.sh" no-device "$game/old" 2>&1) && fail "install.sh accepted an older pack" "$output" || true
    case $output in *"older bogo"*"version 2, not 3"*"bogo pack"*) ;; *) fail "install.sh with an older pack" "$output" ;; esac
    output=$(ADB=$game/no-adb BOGO= python3 "$root/apps/android/install.py" --make-way "$game/old" 2>&1) && fail "install.py --make-way accepted an older pack" "$output" || true
    case $output in *"older bogo"*"version 2, not 3"*"bogo pack"*) ;; *) fail "install.py --make-way with an older pack" "$output" ;; esac
    # With a matching BOGO (e.g. an older APK and its own bogo), that bogo judges the version, while target is still checked.
    printf '#!/bin/sh\necho "$*" >>"%s/old-bogo-used"\nexit 0\n' "$game" >"$game/old-bogo"
    chmod +x "$game/old-bogo"
    output=$(ADB=$game/no-adb BOGO=$game/old-bogo python3 "$root/apps/android/install.py" --check "$game/old" 2>&1) || fail "install.py with matching BOGO refused its own pack" "$output"
    [ -e "$game/old-bogo-used" ] || fail "install.py did not run BOGO verify" "$output"
    # Cut-off v3 modules (inside the 160-byte header and behind it), checked without BOGO.
    for size in 100 200; do
        cp -r "$game/out" "$game/cut-$size"
        truncate -s "$size" "$game/cut-$size/pack/modules/00-main.bmod"
        output=$(ADB=$game/no-adb BOGO= python3 "$root/apps/android/install.py" --check "$game/cut-$size" 2>&1) && fail "install.py accepted a module cut off at $size bytes" "$output" || true
        case $output in *"cut off"*) ;; *) fail "install.py with a module cut off at $size bytes" "$output" ;; esac
    done
    # Module path leaving the pack, and missing rom folder with --incomplete.
    cp -r "$game/out" "$game/escape"
    sed -i 's|modules/00-main.bmod|../rom/hello.txt|' "$game/escape/pack/pack.json"
    output=$(ADB=$game/no-adb BOGO= python3 "$root/apps/android/install.py" --check "$game/escape" 2>&1) && fail "install.py accepted a module outside the pack" "$output" || true
    case $output in *"leaves the pack"*) ;; *) fail "install.py with a module outside the pack" "$output" ;; esac
    cp -r "$game/out" "$game/norom" && rm -rf "$game/norom/rom"
    output=$(ADB=$game/no-adb WORK=$WORK "$root/apps/android/install.sh" no-device "$game/norom" --incomplete 2>&1) && fail "install.sh accepted a missing rom folder" "$output" || true
    case $output in *"needs the folders pack and rom"*) ;; *) fail "install.sh with a missing rom folder" "$output" ;; esac
    # Internal options passed by a user must not skip make_way or reach adb.
    for opt in --check --make-way; do
        output=$(ADB=$game/no-adb WORK=$WORK "$root/apps/android/install.sh" no-device "$game/out" "$opt" 2>&1) && fail "install.sh accepted $opt" "$output" || true
        case $output in *"unknown option $opt"*) ;; *) fail "install.sh with $opt" "$output" ;; esac
    done
    output=$(ADB=$game/no-adb WORK=$WORK "$root/apps/android/install.sh" no-device --report out.txt --start 2>&1) && fail "install.sh accepted --report with --start" "$output" || true
    case $output in *"--report takes at most one file name"*) ;; *) fail "install.sh --report with --start" "$output" ;; esac
    output=$(ADB=$game/no-adb WORK=$WORK "$root/apps/android/install.sh" no-device --report --start 2>&1) && fail "install.sh accepted --report --start" "$output" || true
    case $output in *"--report takes at most one file name"*) ;; *) fail "install.sh --report --start" "$output" ;; esac
    # Wrong target (linux-test), also when BOGO would accept it.
    cp -r "$game/out" "$game/linux"
    sed -i 's/"android"/"linux-test"/' "$game/linux/pack/pack.json"
    output=$(ADB=$game/no-adb WORK=$WORK "$root/apps/android/install.sh" no-device "$game/linux" 2>&1) && fail "install.sh accepted a linux-test pack" "$output" || true
    case $output in *"not android"*) ;; *) fail "install.sh with a linux-test pack" "$output" ;; esac
    output=$(ADB=$game/no-adb BOGO=$game/old-bogo python3 "$root/apps/android/install.py" --check "$game/linux" 2>&1) && fail "install.py with BOGO accepted a linux-test pack" "$output" || true
    case $output in *"not android"*) ;; *) fail "install.py with BOGO and linux-test pack" "$output" ;; esac
    # Valid v3 header, damaged body: caught by bogo verify before touching the device.
    cp -r "$game/out" "$game/damaged"
    python3 -c 'import sys; p=sys.argv[1]; b=bytearray(open(p,"rb").read()); b[-1]^=1; open(p,"wb").write(b)' "$game/damaged/pack/modules/00-main.bmod"
    output=$(ADB=$game/no-adb WORK=$WORK "$root/apps/android/install.sh" no-device "$game/damaged" 2>&1) && fail "install.sh accepted a damaged pack" "$output" || true
    case $output in *"SHA-256"*) ;; *) fail "install.sh with a damaged pack" "$output" ;; esac
    [ ! -e "$game/adb-called" ] || fail "install.sh called adb on a refused invocation" "$(cat "$game/adb-called")"
    rm -rf "$game"
    echo "qemu: the installer refuses old, wrong-target, cut-off and damaged packs and bad options without calling adb"
}

# From two folders to a game that runs in the app, after a copy that was cut off.
test_install() {
    game=$WORK/game
    rm -rf "$game" && mkdir -p "$game/exefs" "$game/romfs/a folder"
    cp "$WORK/modules/start/"* "$game/exefs"
    cp -r "$root/tests/fixtures/rom/." "$game/romfs"
    head -c 40000000 /dev/urandom >"$game/romfs/a folder/large é.bin"
    "$WORK/bogo" pack "$game/exefs" "$game/romfs" -o "$game/out" >/dev/null
    on_device "rm -rf $app_files/rom $app_files/save* && mkdir -p '$app_files/rom/a folder' && echo left >$app_files/rom/left.txt"
    head -c 1500000 "$game/romfs/a folder/large é.bin" | "$ADB" shell "cat >'$app_files/rom/a folder/large é.bin.part'"
    on_device "am force-stop $app"
    install_again "$game/out" || { fail "installing a game" "$output"; return; }
    case $output in *"going on after 1 MB"*"result: returned 0"*) ;; *) fail "installing a game" "$output" ;; esac
    test_start_politely "$game/out"
    # An older or cut-off pack with a ready APK (no BOGO) is refused before anything on the device is touched.
    cp -r "$game/out" "$game/old"
    python3 -c 'import sys; p=sys.argv[1]; b=bytearray(open(p,"rb").read()); b[4]=2; open(p,"wb").write(b)' "$game/old/pack/modules/00-main.bmod"
    install_again "$game/old" && fail "installing an older pack with a ready APK" "$output" || true
    case $output in *"older bogo"*"version 2, not 3"*"bogo pack"*) ;; *) fail "installing an older pack with a ready APK" "$output" ;; esac
    for size in 100 200; do
        cp -r "$game/out" "$game/cut-$size"
        truncate -s "$size" "$game/cut-$size/pack/modules/00-main.bmod"
        install_again "$game/cut-$size" && fail "installing a module cut off at $size bytes with a ready APK" "$output" || true
        case $output in *"cut off"*) ;; *) fail "installing a module cut off at $size bytes with a ready APK" "$output" ;; esac
    done
    # With a matching BOGO, that bogo's verify decides the version instead of this checkout.
    printf '#!/bin/sh\necho "$*" >>"%s/old-bogo-used"\nexit 0\n' "$game" >"$game/old-bogo"
    printf '#!/bin/sh\necho "$*" >>"%s/adb-called"\nexit 99\n' "$game" >"$game/no-adb"
    chmod +x "$game/old-bogo" "$game/no-adb"
    output=$(APK=$WORK/bogo.apk BOGO=$game/old-bogo ADB=$game/no-adb "$root/apps/android/install.sh" no-device "$game/old" 2>&1) || true
    [ -e "$game/old-bogo-used" ] && [ -e "$game/adb-called" ] || fail "installing with ready APK and matching BOGO refused its own pack" "$output"
    on_device "[ -f $app_files/pack/pack.json ]" || fail "installing an older pack removed the installed pack" ""
    on_device "touch $app_files/pack/from-tests"
    there=$(on_device "cd $app_files/rom && find . -type f -exec sha256sum {} +" | LC_ALL=C sort)
    here=$(cd "$game/out/rom" && find . -type f -exec sha256sum {} + | LC_ALL=C sort)
    [ "$there" = "$here" ] && echo "app: a game was packed, copied and started" || fail "installing a game: its files" "expected $here
found    $there"
    rm -rf "$game"
}

repeat() {
    place=$1 fixture=$2 rounds=$3 bad=0
    for _ in $(seq "$rounds"); do
        expect "$place" "$fixture" 0 0 '*result: returned 0' || bad=$((bad + 1))
        # What `threads` can't tell from a busy machine.
        echo "$output" | sed -n "s/^clock loops: \(.* loses as much .*\)/$place: $fixture: \1/p"
    done
    echo "$place: $fixture failed $bad of $rounds times"
}

clear_cache() {
    if [ "$1" = qemu ]; then rm -rf "$WORK/files/cache" && mkdir -p "$WORK/files/cache"; else "$ADB" shell "rm -rf $app_files/cache"; fi
}

# The second start must take every shader from the cache that the first one filled.
test_graphics() {
    expect "$1" graphics 0 0 '*result: returned 0' || return 0
    case $output in
    *skipped*)
        # With Vulkan for qemu there is a GPU, unless it lacks what it needs, like the validation layer.
        if [ "$1" = qemu ] && [ -n "$VULKAN" ]; then fail "qemu: no GPU in spite of VULKAN" "$output"; else echo "$1: no GPU, so graphics aren't tested"; fi
        return
        ;;
    esac
    test_nvn "$1"
    clear_cache "$1"
    test_pictures "$1" "0 of 10" && test_pictures "$1" "10 of 10"
}

# Right after the `graphics` fixture, whose output says whether there is a GPU.
test_nvn() {
    case $output in *skipped*) return ;; esac
    # Then with every draw that covers its target done twice, to see whether it does.
    for how in usual prove; do
        capture "$1" "$how"
        expect "$1" nvn 0 0 "*result: returned 0" || break
        case $output in *"Validation Error"*) fail "$1 nvn, $how: Vulkan's validation layer" "$output" ;; esac
        for name in nvnNobodyHasThis nvnCommandBufferDrawTexture; do
            [ "$(echo "$output" | grep -c "not supported yet: $name")" = 1 ] || fail "$1 nvn, $how: one line must say that $name isn't supported" "$output"
        done
        case $output in *"a draw covers its target"*) ;; *) fail "$1 nvn, $how: no draw covered its target, so nothing tests that" "$output" ;; esac
        [ "$(echo "$output" | grep -c "so it gets a stand-in")" = 1 ] || fail "$1 nvn, $how: one line must say that a texture has a stand-in" "$output"
        case $output in *"doesn't cover"*) fail "$1 nvn, $how: a draw doesn't cover its target" "$output" ;; esac
        case $output in *"a pass draws only depth"*) ;; *) fail "$1 nvn, $how: no pass left out its colours, so nothing tests that" "$output" ;; esac
        case $output in *"had to end early"*) fail "$1 nvn, $how: a pass without its colours had to end early" "$output" ;; esac
        # The same for a triangle whose calculated depth is exactly that of the far plane.
        expect "$1" nvn 2 0 "*result: returned 0" || break
        case $output in *"Validation Error"*) fail "$1 nvn 2, $how: Vulkan's validation layer" "$output" ;; esac
        case $output in *"a draw covers its target"*) ;; *) fail "$1 nvn 2, $how: a triangle on the far plane didn't cover its target" "$output" ;; esac
        case $output in *"doesn't cover"*) fail "$1 nvn 2, $how: a draw doesn't cover its target" "$output" ;; esac
    done
    capture "$1" usual
    # Which command buffers came before the crash.
    [ "$1" = shell ] && return
    nvn="guest thread 0, nvnCommandBuffer"
    expect "$1" nvn 3 71 "*crash: invalid memory access*result: crashed: *" && wait_for_report "$1" "*only one may use*: ${nvn}BeginRecording with 0x*: ${nvn}Finalize with 0x*  0: ${nvn}EndRecording with 0x0*result: crashed: *" || true
}

# What the graphics do besides drawing: `usual` for nothing, or a word that systems/switch/graphics/capture.blood knows.
capture() {
    set -- "$1" "$([ "$2" = usual ] && echo "rm -rf cache/capture" || echo "mkdir -p cache/capture && echo $2 >cache/capture/when")"
    case $1 in
    qemu) (cd "$WORK/files" && eval "$2") ;;
    shell) on_device "cd $device && $2" ;;
    app) on_device "cd $app_files && $2" ;;
    esac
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

# As busy as a minute of Hades, for $2 seconds: first with nothing in the cache, then again, and then
# with pipelines made by the thread that draws. $3 is 2000 to spare a GPU that isn't one. The program says how even its frames were, and nothing
# here judges that: only a real device's numbers mean something.
test_load() {
    clear_cache "$1"
    for try in "$(($3 + $2)) first" "$(($3 + $2)) second" "$(($3 + 1000 + $2)) first,pipelines-while-drawing"; do
        case $try in *drawing) clear_cache "$1" ;; esac
        expect "$1" load "${try% *}" 0 "*scene: all right 0 0*result: returned 0" || return 0
        case $output in *"Validation Error"*) fail "$1 load: Vulkan's validation layer" "$output"; return 0 ;; esac
        echo "$output" | sed -n "/all right/d; s/^scene: /$1 load, ${try#* }: /p; s/^\(sdk: the save is on.*\)/$1 load, ${try#* }: \1/p"
    done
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

# kill_PLACE SECONDS NUMBER: kills `start NUMBER` that long after it said that a first save is stored, while it saves
# again and again, and leaves its output in $output.
kill_qemu() {
    (cd "$WORK/files" && eval "$empty_save")
    (in_qemu start "$2") >"$WORK/killed.txt" &
    running=$!
    wait_for_save cat "$WORK/killed.txt" && sleep "$1"
    # What `timeout` runs, for it can't pass this signal on.
    pkill -KILL -P "$running" || true
    wait "$running" 2>/dev/null || true
    output=$(cat "$WORK/killed.txt")
}

kill_app() {
    open_app start "$2"
    wait_for_save audio_log && sleep "$1"
    "$ADB" shell am force-stop "$app" </dev/null
    output=$(audio_log)
}

# However slow the machine is, but not for ever. $@ prints what the program has said so far.
wait_for_save() {
    for _ in $(seq 600); do
        case $("$@") in *"stored 0"*) return ;; *"result: "* | *"bogo: "*) return 1 ;; esac
        sleep 0.1
    done
    return 1
}

# Whenever the program is killed, its save must be whole and hold at least what it was told is stored. None
# of the kills may go unchecked. $2 is the number of the program that saves, and $3 of the one that checks. $4 is
# what the save is called here.
test_killed_save() {
    checked=0 bad=0
    for seconds in 0 0.03 0.07 0.12 0.18 0.31 0.45 0.59 0.74 0.97; do
        keep_save= checked=$((checked + 1))
        "kill_$1" "$seconds" "$2"
        stored=$(echo "$output" | sed -n 's/^stored 0*\([0-9]\)/\1/p' | tail -n 1)
        case $output in *"result: "*) stored= ;; esac
        [ -n "$stored" ] || { bad=$((bad + 1)); fail "$1: a killed program's $4" "the program stored nothing, or ended by itself: $output"; continue; }
        keep_save=true
        expect "$1" start "$3" 0 '*found *result: returned 0' || { bad=$((bad + 1)); continue; }
        found=$(echo "$output" | sed -n 's/^found 0*\([0-9]\)/\1/p')
        [ "$found" -ge "$stored" ] || { bad=$((bad + 1)); fail "$1: a killed program's $4" "number $stored was stored, and $found was found"; }
    done
    # And if it was killed in the one moment in which no save has its name.
    if [ "$1" = qemu ]; then (cd "$WORK/files" && mv save save.next); else on_device "cd $app_files && mv save save.next"; fi
    checked=$((checked + 1))
    expect "$1" start "$3" 0 '*found *result: returned 0' || bad=$((bad + 1))
    keep_save=
    echo "$1: $bad of $checked times the $4 was wrong after the program was killed"
}

# A program with an old SDK, which never asks for a save: it has one at its first start, with no folder there yet, and
# later starts leave what is in it as it was.
test_old_save() {
    keep_save='rm -rf save save.*'
    expect "$1" start 12 0 '*saved well*result: returned 0' || true
    keep_save=true sums=
    for _ in 1 2; do
        expect "$1" start 13 0 '*saved well*result: returned 0' || true
        earlier=$sums command="find save -type f -exec sha256sum {} + | sort"
        if [ "$1" = qemu ]; then sums=$(cd "$WORK/files" && eval "$command"); else sums=$(on_device "cd $app_files && $command"); fi
    done
    keep_save=
    [ "$(echo "$sums" | wc -l)" = 2 ] && [ "$sums" = "$earlier" ] || fail "$1: the save of an old program" "$earlier, and then $sums"
}

# Sound that the program's own SDK renders, and what is said when it can't. $2 is how often the app goes home.
test_audio() {
    expect "$1" audio 0 0 '*sound: all right*result: returned 0' || return 0
    if [ "$1" != shell ]; then
        read_report "$1"
        case $output in *"sound: renderer 0 made "*" frames of 5 ms in "*) ;; *) fail "$1 audio: the report has no line about the renderer" "$output" ;; esac
    fi
    expect "$1" audio 2 0 "*what the program's SDK renders isn't where bogo looks for it*sound: all right*" || true
    expect "$1" audio 3 0 "*no revision where it should be*refuses to render on the main processor*unknown processor or mode*sound: all right*" || true
    if [ "$1" = app ]; then test_audio_pauses "$2"; else echo "$1: the program's SDK rendered its sound"; fi
}

# The renderer that bogo has itself.
test_renderer() {
    expect "$1" renderer 0 0 '*audio: bogo renders 48000 Hz*renderer: all right*result: returned 0' || return 0
    expect "$1" renderer 2 0 "*bogo's renderer only knows them up to*The program goes on in silence*renderer: all right*" || true
    echo "$1: bogo rendered a program's sound"
}

audio_log() { "$ADB" logcat -d -v raw -T "$since" -s bogo:V </dev/null; }

# Waits until the tone has played for $1 more seconds, about.
tone_goes_on() {
    wanted=$(($(audio_log | grep -c '^milliseconds for 200 frames') + $1))
    for _ in $(seq 60); do
        [ "$(audio_log | grep -c '^milliseconds for 200 frames')" -lt "$wanted" ] || return 0
        sleep 0.5
    done
    return 1
}

test_audio_pauses() {
    open_app audio 1
    going=yes
    tone_goes_on 12 || going=
    for i in $(seq "$1"); do
        "$ADB" shell input keyevent KEYCODE_HOME </dev/null && sleep "1.$((i % 10))"
        "$ADB" shell am start -n "$app/android.app.NativeActivity" </dev/null >/dev/null 2>&1
        [ -n "$going" ] && tone_goes_on 2 || going=
    done
    tone_goes_on 6 || going=
    "$ADB" shell input keyevent KEYCODE_BACK </dev/null && sleep 2
    output=$(audio_log)
    case $going$output in yes*"no frame for two seconds"*) fail "app audio: a program waited for a frame that didn't come" "$output" ;; yes*"result: closed"*) ;; *) fail "app audio: the sound didn't go on, or the app didn't close" "$output"; return ;; esac
    read_report app
    echo "$output" | sed -n 's/^.*sound: renderer/app: renderer/p'
    check_lateness "$output"
}

# Prints how many frames came late in the report $1, and how far ahead the renderer was at the end. A busy
# machine makes some late, so only the most it can be ahead is a failure: then it was late again and again.
check_lateness() {
    late=$(echo "$1" | sed -n 's/^.*sound: renderer .* \([0-9]*\) late, .*/\1/p' | awk '{ n += $1 } END { print n + 0 }')
    lead=$(echo "$1" | sed -n 's/^.*sound: renderer .* \([0-9]*\) ms ahead.*/\1/p' | tail -1)
    echo "app: late frames, and milliseconds ahead at the end $late ${lead:-none}"
    [ "${lead:-200}" -lt 200 ] || fail "app audio: the renderer was late until it was as far ahead as it can be" "$1"
}

# Movies through the machine's decoder, which only the app has. $2 is how often the app goes home.
test_movie() {
    # Also with the library as old SDKs have it.
    for fixture in movie movie_older; do
        if [ "$1" != app ]; then
            expect "$1" $fixture 0 70 '*result: stopped: the program plays a movie, and this machine has no video decoder for it: VP9*' && echo "$1: $fixture stopped the program, as there is no decoder"
            continue
        fi
        texture="a texture (format 4, mode 2)"
        [ $fixture = movie ] || texture="format 2"
        expect app $fixture 0 0 '*movie: all right*result: returned 0' && echo "app: $fixture shows every picture" || return 0
        expect app $fixture 2 70 "*H.264 isn't supported yet*the Switch's own decoder was used*result: stopped: *" || true
        expect app $fixture 3 70 "*$texture isn't supported yet*the Switch's own decoder was used*result: stopped: *" || true
    done
    [ "$1" = app ] || return 0
    open_app movie 1
    going=yes
    movie_goes_on 2 || going=
    for i in $(seq "$2"); do
        "$ADB" shell input keyevent KEYCODE_HOME </dev/null && sleep "1.$((i % 10))"
        "$ADB" shell am start -n "$app/android.app.NativeActivity" </dev/null >/dev/null 2>&1
        [ -n "$going" ] && movie_goes_on 2 || going=
    done
    "$ADB" shell input keyevent KEYCODE_BACK </dev/null && sleep 2
    output=$(audio_log)
    case $going$output in yes*"failed at line"*) fail "app movie: a picture was wrong or missing" "$output" ;; yes*"result: closed"*) echo "app: movies went on after $2 times in the background" ;; *) fail "app movie: it didn't go on, or the app didn't close" "$output" ;; esac
}

# Waits until the movies have played $1 more times.
movie_goes_on() {
    wanted=$(($(audio_log | grep -c '^movie: once more') + $1))
    for _ in $(seq 60); do
        [ "$(audio_log | grep -c '^movie: once more')" -lt "$wanted" ] || return 0
        sleep 0.5
    done
    return 1
}

# The app's controller and its way to the background and back, as the program hears of them.
test_controller() {
    open_app start 3
    for _ in $(seq 40); do
        sleep 0.5
        case $("$ADB" logcat -d -v raw -T "$since" -s bogo:V) in *watching*) break ;; esac
    done
    # The lowest button is B, and the left one Y.
    for key in BUTTON_A BUTTON_X DPAD_UP BUTTON_R2; do "$ADB" shell input keyevent "KEYCODE_$key" </dev/null && sleep 0.3; done
    "$ADB" shell input keyevent KEYCODE_HOME </dev/null && sleep 2
    "$ADB" shell am start -n "$app/android.app.NativeActivity" </dev/null >/dev/null 2>&1 && sleep 2
    "$ADB" shell input keyevent KEYCODE_BUTTON_SELECT </dev/null && sleep 1
    output=$("$ADB" logcat -d -v raw -T "$since" -s bogo:V)
    heard=$(echo "$output" | sed -n 's/^\(pressed\|message\) 0*/\1 /p' | tr '\n' ' ')
    expected="pressed 2 pressed 8 pressed 8192 pressed 512 message 15 message 16 pressed 2048 "
    [ "$heard" = "$expected" ] && echo "app: the controller's buttons and the way back arrived" || fail "app: controller" "expected $expected
heard    $heard
$(echo "$output" | tail -n 6)"
}

# For the benchmark, whose numbers mean little when the code is translated.
processor() {
    if [ "$1" = qemu ]; then echo "translated by qemu"; else
        case $("$ADB" shell getprop ro.product.cpu.abi </dev/null) in arm64*) echo "arm64 processor" ;; *) echo "translated by an x86 device" ;; esac
    fi
}

