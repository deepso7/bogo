#!/bin/bash
# Downloads the corpus's sources, at pinned versions, into CORPUS/src. Skips what is already there.
#
# usage: fetch.sh CORPUS
#
# None of it belongs in this repository; docs/research/05-real-code.md lists the licences.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1/src"
cd "$1/src"

# get NAME OWNER/REPO COMMIT
get() {
    [ -e "$1/.fetched" ] && return
    rm -rf "$1"
    git init -q "$1"
    git -C "$1" fetch -q --depth 1 "https://github.com/$2" "$3"
    git -C "$1" checkout -q FETCH_HEAD
    [ "${4:-}" != submodules ] || git -C "$1" submodule update -q --init --recursive --depth 1
    touch "$1/.fetched"
    echo "$1 fetched"
}

get switch-examples switchbrew/switch-examples 669786898205b7beb25ff1731e72982e6d0397d3
get nx-hbmenu switchbrew/nx-hbmenu fd26270a4e4b6994886a57b0738d98229ab4094e
get Checkpoint BernardoGiordano/Checkpoint 740f221a853db784401458fe74276977afcfa8b0 submodules
get JKSV J-D-K/JKSV d39fd80a208b7c802d12edb12f362506a0addb47 submodules
get scummvm scummvm/scummvm 7d2709da5136866589f7602f5f5a7b17de03420e
get lua lua/lua 7579fc9d7ed90240487251dfb69168f8e64e9294
get zlib madler/zlib da607da739fa6047df13e66a2af6b8bec7c2a498
get zstd facebook/zstd f8745da6ff1ad1e7bab384bd1f9d742439278e99
get brotli google/brotli 028fb5a23661f123017c060daa546b55cf4bde29
get quickjs bellard/quickjs 6daaa0f12ac4614ffe81376f6f86cc962d4693e7
get box2d erincatto/box2d 178495ba35695aefe9c321e569d2277f06db3b90
get bullet3 bulletphysics/bullet3 2c204c49e56ed15ec5fcfa71d199ab6d6570b3f5
get JoltPhysics jrouwe/JoltPhysics e77f175595e64cb44218cc9d9d56fc365ad0e36a
get json nlohmann/json 55f93686c01528224f448c19128836e7df245f72
get sqlite sqlite/sqlite c2aa8e3875907d84540af7624534e326b26b82ee

if [ ! -e sqlite-amalgamation/sqlite3.c ]; then
    curl -fsSo sqlite.zip https://sqlite.org/2025/sqlite-amalgamation-3510000.zip
    echo "1caf7116f2910600d04473ad69d37ec538fa62fa36adccd37b5e0e43647c98be  sqlite.zip" | sha256sum -c --quiet
    unzip -q sqlite.zip
    mv sqlite-amalgamation-3510000 sqlite-amalgamation
    rm sqlite.zip
fi

rm -rf glue
cp -r "$here/glue" glue
cp "$here/../../pkg/rewrite/tests-exec/to_x18.py" glue/
