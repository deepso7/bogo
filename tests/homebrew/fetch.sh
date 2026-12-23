#!/bin/bash
# Downloads the homebrew the tests run, at pinned versions, into FOLDER/src. Skips what is there.
#
# usage: fetch.sh FOLDER
#
# None of it belongs in this repository; docs/research/08-homebrew.md lists the licences.
set -eu
mkdir -p "$1/src"
cd "$1/src"

# get NAME OWNER/REPO COMMIT
get() {
    [ -e "$1/.fetched" ] && return
    rm -rf "$1"
    git init -q "$1"
    git -C "$1" fetch -q --depth 1 "https://github.com/$2" "$3"
    git -C "$1" checkout -q FETCH_HEAD
    touch "$1/.fetched"
    echo "$1 fetched"
}

get switch-examples switchbrew/switch-examples 669786898205b7beb25ff1731e72982e6d0397d3
get izdoom byizmysh/IZDOOM 6ff8dbc5a1f2c7ed973c677b1ef19afe55e6f856
