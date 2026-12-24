#!/bin/sh
# Puts a game on a phone or a handheld console and starts it, or fetches the report of its last run.
#
# usage: apps/android/install.sh SERIAL GAME [--incomplete] [--start]   GAME is what `bogo pack EXEFS ROMFS -o GAME` wrote
#        apps/android/install.sh SERIAL --report [FILE]       into FILE, report.txt
#
# SERIAL is as `adb devices` lists it. If anything interrupts the copy, start the same again: what is
# there already stays, and a large file goes on where it stopped. Another program that is in the app,
# with its files and saves, is kept aside on the device and comes back when it is installed again.
# --incomplete starts a game that needs functions nobody provides yet, until it calls one.
# The game starts only if a home screen, the settings or the app itself is in front, or with --start.
#
# APK is an app that is built already; otherwise this builds it, with the tools tests/common.sh names.
set -eu
[ $# -ge 2 ] || { sed -n '2,/^set -eu/s/^# \{0,1\}//p' "$0" | sed '$d' >&2; exit 2; }
root=$(cd "$(dirname "$0")/../.." && pwd)
. "$root/tests/common.sh"
export ANDROID_SERIAL="$1" ADB
shift

lock_device
check_android
if [ "$1" != --report ]; then
    [ -f "$1/pack/pack.json" ] && [ -d "$1/rom" ] || stop "$1 isn't what 'bogo pack EXEFS ROMFS -o $1' writes: it needs the folders pack and rom"
    mkdir -p "$WORK"
    [ -n "${APK:-}" ] || build_app
    install_app "${APK:-$WORK/bogo.apk}"
fi
exec python3 "$root/apps/android/install.py" "$@"
