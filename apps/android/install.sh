#!/bin/sh
# Puts a game on a phone or a handheld console and starts it, or fetches the report of its last run.
#
# usage: apps/android/install.sh SERIAL GAME [--incomplete] [--start]   GAME is what `bogo pack EXEFS ROMFS -o GAME` wrote
#        apps/android/install.sh SERIAL --report [FILE]       into FILE, report.txt
#
# Only --incomplete and --start are accepted for GAME (other options such as --check or --make-way are
# refused), and --report takes at most one file name.
# SERIAL is as `adb devices` lists it. If anything interrupts the copy, start the same again: what is
# there already stays, and a large file goes on where it stopped. Another program that is in the app,
# with its files and saves, is kept aside on the device and comes back when it is installed again.
# --incomplete starts a game that needs functions nobody provides yet, until it calls one.
# The game starts only if a home screen or the settings are in front, or with --start. If a game is running
# in the app and on the screen, nothing happens at all: leave it first. --start ends it, once its last
# save is on the disk.
#
# APK is an app that is built already; otherwise this builds it, with the tools tests/common.sh names.
# BOGO is the matching host `bogo` binary for verifying the local pack when APK is set. Without it,
# install.py still checks pack.json and every module header against this repository's pack version.
# APP is the name of an app beside bogo's own, for a game that shouldn't share it. It needs an APK of that name.
set -eu
[ $# -ge 2 ] || { sed -n '2,/^set -eu/s/^# \{0,1\}//p' "$0" | sed '$d' >&2; exit 2; }
root=$(cd "$(dirname "$0")/../.." && pwd)
. "$root/tests/common.sh"
export ANDROID_SERIAL="$1" ADB
shift
case ${APP:=dev.bogo.app} in
    dev.bogo.app) ;;
    dev.bogo.*) [ "$1" = --report ] || [ -n "${APK:-}" ] || stop "$APP needs an APK of its own" ;;
    *) stop "$APP isn't one of bogo's apps" ;;
esac
export APP
app=$APP
[ -z "${APK:-}" ] || [ "$("$BUILD_TOOLS/aapt2" dump packagename "$APK")" = "$APP" ] || stop "$APK isn't $APP"

if [ "$1" = --report ]; then
    [ $# -le 2 ] || stop "--report takes at most one file name, and no other options"
    case ${2:-} in -*) stop "--report takes at most one file name, and no other options" ;; esac
else
    [ -f "$1/pack/pack.json" ] && [ -d "$1/rom" ] || stop "$1 isn't what 'bogo pack EXEFS ROMFS -o $1' writes: it needs the folders pack and rom"
    python3 "$root/apps/android/install.py" --check "$@"
    if [ -z "${APK:-}" ]; then
        mkdir -p "$WORK"
        build bogo.main -o "$WORK/bogo"
        said=$("$WORK/bogo" verify "$1/pack" 2>&1) || stop "$said"
    elif [ -n "${BOGO:-}" ]; then
        said=$("$BOGO" verify "$1/pack" 2>&1) || stop "$said"
    else
        echo "note: APK was given without BOGO, so only pack.json and the module headers were checked against this repo's pack version" >&2
    fi
fi

lock_device
check_android
if [ "$1" = --report ]; then
    exec python3 "$root/apps/android/install.py" "$@"
fi
mkdir -p "$WORK"
[ -n "${APK:-}" ] || build_app
python3 "$root/apps/android/install.py" --make-way "$@"
install_app "${APK:-$WORK/bogo.apk}"
exec python3 "$root/apps/android/install.py" --install "$@"
