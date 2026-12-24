#!/bin/bash
# Installs Doom on a phone or a handheld console as an app of its own, "Doom", to be played with the
# device's own controls. Then watches it play its demo and says how evenly the pictures come.
#
# usage: doom.sh SERIAL FOLDER        SERIAL as `adb devices` lists it. FOLDER is where fetch.sh and
#                                     build.sh worked
#
# Needs no root, and changes nothing but the app and its folder. Running it again updates the app and
# keeps the saves. What the device said is kept in $WORK/doom-SERIAL.
#
# Variables, besides those of tests/common.sh:
#   SECONDS_WATCHED   how long to watch, 40
#   LAYOUT=label      a button is what Android calls it. Without it the right button is A, the lower one B,
#                     the upper one X and the left one Y, whatever is printed on them
set -eu
[ $# = 2 ] || { sed -n '2,/^set -eu/s/^# \{0,1\}//p' "$0" | sed '$d' >&2; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
folder=$(cd "$2" && pwd)
. "$here/../common.sh"
root=$(cd "$here/../.." && pwd)
. "$here/app.sh"
export ANDROID_SERIAL=$1
results=$WORK/doom-$(printf %s "$1" | tr -c 'A-Za-z0-9._-' _)
[ -e "$folder/nro/izdoom.nro" ] || stop "$folder/nro has no izdoom.nro. fetch.sh and build.sh make it"

on_device() { "$ADB" shell "$1" </dev/null; }

lock_device
state=$("$ADB" get-state 2>&1) || stop "adb can't use $ANDROID_SERIAL: $state"
[ "$(on_device 'getprop ro.build.version.sdk')" -ge 28 ] || stop "the app needs Android API 28"
case $(on_device 'getprop ro.product.cpu.abilist') in *arm64-v8a*) ;; *) stop "this device can't run arm64 programs" ;; esac
on_device 'dumpsys power' | grep -q 'mWakefulness=Awake' || { on_device 'input keyevent KEYCODE_WAKEUP'; sleep 2; }
! on_device 'dumpsys window' | grep -Eq 'mDreamingLockscreen=true|isKeyguardShowing=true|mKeyguardShowing=true' || stop "the screen is locked. Unlock it and start this again"

mkdir -p "$results"
build bogo.main -o "$WORK/bogo"
"$WORK/bogo" pack "$folder/nro/izdoom.nro" -o "$WORK/homebrew-android/izdoom" --target android >/dev/null
build_app dev.bogo.doom Doom
said=$("$ADB" install -r "$WORK/homebrew.apk" 2>&1) || stop "the app can't be installed: $said"
put_program izdoom
case ${LAYOUT:-} in
label) on_device "echo '{ \"nintendo_layout\": false }' >$app_files/settings.json" ;;
*) on_device "rm -f $app_files/settings.json" ;;
esac

since=$(on_device "date +'%m-%d %H:%M:%S.%3N'")
on_device "am start -W -n $app/android.app.NativeActivity" >/dev/null
sleep 2
"$ADB" exec-out screencap -p >"$results/title.png" </dev/null
sleep "${SECONDS_WATCHED:-40}"
"$ADB" exec-out screencap -p >"$results/demo.png" </dev/null
alive=$(on_device "pidof $app") || true
"$ADB" logcat -d -v raw -T "$since" -s bogo:V | sed '/^--------- beginning of/d' >"$results/log.txt"
on_device 'dumpsys input; dumpsys display; dumpsys thermalservice' >"$results/system.txt"
on_device "am force-stop $app"

grep -E '^(frames|sound|warning|crash|result|bogo): ' "$results/log.txt" || true
[ -n "$alive" ] || fail "Doom ended by itself" "$(tail -n 20 "$results/log.txt")"
grep -q '^frames: ' "$results/log.txt" || fail "no frame times" "$(tail -n 20 "$results/log.txt")"
! grep -E '^(warning|crash|bogo): ' "$results/log.txt" >/dev/null || fail "Doom has problems" "see above"
echo "$failures failures. Everything it said, and two screenshots, are in $results"
[ "${LAYOUT:-}" != label ] || echo "With LAYOUT=label, A and B are where Android has them."
cat <<'TEXT'
"Doom" is installed on the device.
  Left stick or direction pad: move        Right stick: turn
  R2: shoot        L2: run                 L1, R1: change weapon
  Right button (A): open doors, choose in menus
  Lowest button (B): back
  Start: menu, with saving and leaving     Select: map
TEXT
[ "$failures" = 0 ]
